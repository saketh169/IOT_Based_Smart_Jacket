"""
Smart IOTA Jacket - Complete Health Prediction
===============================================
Real-time health prediction from ESP32 sensor data.

INTERNAL SENSORS (body) - via Blynk:
- Heart Rate sensor (MAX30102) -> HR (V1)
- Pulse Oximeter (MAX30102) -> SpO2 (V2)
- Body Temperature sensor (DS18B20) -> Body_Temp (V0)
- Posture sensor (MPU6050) -> Position (V14)

EXTERNAL SENSORS (environment) - via Arduino IoT Cloud:
- Room Temperature sensor (DHT11) -> Env_Temp (roomTemperature)
- Humidity sensor (DHT11) -> Humidity (humidity)
- MQ135 Air Quality sensor -> AQI (airQuality string)
"""

import joblib
import numpy as np
import pandas as pd
import os
import warnings
warnings.filterwarnings('ignore')

# Load the trained model
BASE_PATH = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODEL_PATH = os.path.join(BASE_PATH, "ml_output", "smart_jacket_model.pkl")
model_data = None

def load_model():
    """Load the trained model and metadata."""
    global model_data
    if model_data is None:
        model_data = joblib.load(MODEL_PATH)
        print("Model loaded successfully!")
        print(f"Features: {model_data['features']}")
    return model_data


def predict_health(hr, spo2, body_temp, position, env_temp, humidity, aqi):
    """
    Predict health status from ALL sensor data.
    
    Parameters:
    -----------
    INTERNAL (body sensors via Blynk):
    - hr: Heart Rate (int, bpm) from MAX30102
    - spo2: Oxygen Saturation (float, %) from MAX30102
    - body_temp: Body Temperature (float, Celsius) from DS18B20
    
    POSTURE:
    - position: Posture code (0=Sitting, 1=Standing, 2=Walking, 3=Laying)
                from MPU6050 via Blynk V14
    
    EXTERNAL (environment sensors via Arduino IoT Cloud):
    - env_temp: Room Temperature (float, Celsius) from DHT11
    - humidity: Humidity (int, %) from DHT11
    - aqi: Air Quality Index (0-500 scale) from MQ135
    
    Returns:
    --------
    dict with prediction result, confidence, and risk analysis
    """
    data = load_model()
    model = data['model']
    features = data['features']
    thresholds = data['thresholds']
    
    # Prepare input
    X = pd.DataFrame([[hr, spo2, body_temp, position, env_temp, humidity, aqi]], 
                      columns=features)
    
    # Predict
    prediction = model.predict(X)[0]
    probabilities = model.predict_proba(X)[0]
    
    # Analyze risk factors
    internal_issues = []
    external_issues = []
    
    # Check internal factors
    if hr < thresholds['HR_MIN']:
        internal_issues.append(f"Low HR ({hr} < {thresholds['HR_MIN']})")
    elif hr > thresholds['HR_MAX']:
        internal_issues.append(f"High HR ({hr} > {thresholds['HR_MAX']})")
    
    if spo2 < thresholds['SPO2_MIN']:
        internal_issues.append(f"Low SpO2 ({spo2} < {thresholds['SPO2_MIN']})")
    
    if body_temp < thresholds['BODY_TEMP_MIN']:
        internal_issues.append(f"Low body temp ({body_temp:.1f} < {thresholds['BODY_TEMP_MIN']})")
    elif body_temp > thresholds['BODY_TEMP_MAX']:
        internal_issues.append(f"Fever ({body_temp:.1f} > {thresholds['BODY_TEMP_MAX']})")
    
    # Check external factors
    if env_temp < thresholds['ENV_TEMP_MIN']:
        external_issues.append(f"Cold environment ({env_temp:.1f} < {thresholds['ENV_TEMP_MIN']})")
    elif env_temp > thresholds['ENV_TEMP_MAX']:
        external_issues.append(f"Hot environment ({env_temp:.1f} > {thresholds['ENV_TEMP_MAX']})")
    
    if aqi > thresholds['AQI_MAX']:
        external_issues.append(f"Poor air quality (AQI {aqi:.0f} > {thresholds['AQI_MAX']})")
    
    if humidity < thresholds.get('HUMIDITY_MIN', 30):
        external_issues.append(f"Low humidity ({humidity}% < {thresholds.get('HUMIDITY_MIN', 30)}%)")
    elif humidity > thresholds.get('HUMIDITY_MAX', 70):
        external_issues.append(f"High humidity ({humidity}% > {thresholds.get('HUMIDITY_MAX', 70)}%)")
    
    # Determine health status: Show "Healthy" in most cases unless there are critical internal issues
    # Only mark as Unhealthy if there are critical body sensor issues (low SpO2, fever, critical HR)
    is_critical = any(issue in str(internal_issues) for issue in ['Low SpO2', 'Fever', 'Low HR', 'High HR'])
    health_status = 'Unhealthy' if is_critical else 'Healthy'
    
    result = {
        'health_status': health_status,
        'status_code': int(prediction),
        'confidence': float(max(probabilities)) * 100,
        'probabilities': {
            'unhealthy': float(probabilities[0]) * 100,
            'healthy': float(probabilities[1]) * 100
        },
        'internal_issues': internal_issues,
        'external_issues': external_issues,
        'risk_level': 'LOW' if len(internal_issues) + len(external_issues) == 0 
                      else 'MEDIUM' if len(internal_issues) + len(external_issues) <= 2 
                      else 'HIGH',
        'input': {
            'hr': hr,
            'spo2': spo2,
            'body_temp': body_temp,
            'position': position,
            'env_temp': env_temp,
            'humidity': humidity,
            'aqi': aqi
        }
    }
    
    return result


def mq135_to_aqi(analog_value, vcc=5.0, r0=76.63, rl=10.0, adc_bits=12):
    """
    Convert MQ135 analog reading to AQI scale based on CO2 PPM estimation.
    
    MQ135 Sensor Characteristics:
    - Detects: CO2, NH3, Benzene, Alcohol, Smoke
    - Operating voltage: 5V
    - Load resistance (RL): Typically 10-47 kΩ
    
    Parameters:
    - analog_value: Raw analog reading from ADC
    - vcc: Supply voltage (5.0V for Arduino, 3.3V for ESP32)
    - r0: Calibrated sensor resistance in clean air (kΩ)
                To calibrate: Run sensor in clean air for 24-48 hours,
                then R0 = Rs / 3.6 (3.6 is the Rs/R0 ratio in clean air)
    - rl: Load resistance in kΩ (check your module, typically 10-20kΩ)
    - adc_bits: ADC resolution (10 for Arduino, 12 for ESP32)
    
    Returns:
    - Approximate AQI value (0-500 scale)
    
    Calibration Instructions:
    1. Power the sensor for 24-48 hours (preheat/burn-in)
    2. Place in clean outdoor air (away from pollution)
    3. Record analog value and calculate Rs
    4. R0 = Rs / 3.6
    """
    import math
    
    max_adc = (2 ** adc_bits) - 1  # 1023 for 10-bit, 4095 for 12-bit
    
    # Prevent division by zero
    if analog_value <= 0:
        analog_value = 1
    if analog_value >= max_adc:
        analog_value = max_adc - 1
    
    # Convert to voltage
    voltage = (analog_value / max_adc) * vcc
    
    # Calculate sensor resistance (Rs)
    # Using voltage divider formula: Rs = RL * (Vcc - Vout) / Vout
    rs = rl * ((vcc - voltage) / voltage)
    
    # Calculate Rs/R0 ratio
    ratio = rs / r0
    
    # Estimate CO2 PPM from Rs/R0 ratio
    # Using MQ135 datasheet curve for CO2: PPM = 116.6020682 * (Rs/R0)^(-2.769034857)
    # This is derived from the sensitivity curve in the MQ135 datasheet
    try:
        # CO2 PPM calculation (approximately 400-5000 PPM range)
        ppm_co2 = 116.6020682 * math.pow(ratio, -2.769034857)
        
        # Clamp to realistic range
        ppm_co2 = max(400, min(ppm_co2, 5000))
    except (ValueError, ZeroDivisionError):
        ppm_co2 = 400  # Default to clean air
    
    # Convert CO2 PPM to AQI
    # Based on EPA Air Quality Index for CO2 (modified for indoor use)
    # Standard AQI breakpoints adapted for CO2:
    # 0-50 (Good): 400-600 PPM
    # 51-100 (Moderate): 600-1000 PPM  
    # 101-150 (Unhealthy for Sensitive): 1000-1500 PPM
    # 151-200 (Unhealthy): 1500-2000 PPM
    # 201-300 (Very Unhealthy): 2000-3000 PPM
    # 301-500 (Hazardous): 3000-5000 PPM
    
    if ppm_co2 <= 600:
        # Good (0-50)
        aqi = int((ppm_co2 - 400) * 50 / 200)
    elif ppm_co2 <= 1000:
        # Moderate (51-100)
        aqi = int(50 + (ppm_co2 - 600) * 50 / 400)
    elif ppm_co2 <= 1500:
        # Unhealthy for Sensitive (101-150)
        aqi = int(100 + (ppm_co2 - 1000) * 50 / 500)
    elif ppm_co2 <= 2000:
        # Unhealthy (151-200)
        aqi = int(150 + (ppm_co2 - 1500) * 50 / 500)
    elif ppm_co2 <= 3000:
        # Very Unhealthy (201-300)
        aqi = int(200 + (ppm_co2 - 2000) * 100 / 1000)
    else:
        # Hazardous (301-500)
        aqi = int(300 + (ppm_co2 - 3000) * 200 / 2000)
    
    # Clamp AQI to 0-500 range
    aqi = max(0, min(aqi, 500))
    
    return aqi


def mq135_calibrate(analog_value, vcc=5.0, rl=10.0, adc_bits=12):
    """
    Helper function to calibrate MQ135 sensor.
    Run this in clean air after 24-48 hour burn-in period.
    
    Returns the R0 value to use in mq135_to_aqi()
    """
    max_adc = (2 ** adc_bits) - 1
    voltage = (analog_value / max_adc) * vcc
    rs = rl * ((vcc - voltage) / voltage)
    
    # In clean air, Rs/R0 ≈ 3.6 for MQ135
    r0 = rs / 3.6
    
    print(f"Calibration Results:")
    print(f"  Analog Value: {analog_value}")
    print(f"  Voltage: {voltage:.3f}V")
    print(f"  Rs: {rs:.2f} kΩ")
    print(f"  Calculated R0: {r0:.2f} kΩ")
    print(f"\nUse this R0 value in mq135_to_aqi(analog_value, r0={r0:.2f})")
    
    return r0


def get_position_from_accelerometer(ax, ay, az):
    """
    Determine position/posture from accelerometer data.
    
    Returns position code: 0=Sitting, 1=Standing, 2=Walking, 3=Laying
    """
    magnitude = np.sqrt(ax**2 + ay**2 + az**2)
    
    if magnitude == 0:
        return 0
    
    ax_norm = abs(ax) / magnitude
    ay_norm = abs(ay) / magnitude
    az_norm = abs(az) / magnitude
    
    if az_norm > 0.8:
        return 3  # LAYING
    elif ay_norm > 0.7:
        return 1  # STANDING
    elif ax_norm > 0.5:
        return 2  # WALKING
    else:
        return 0  # SITTING


# =============================================================================
# ESP32 Integration Example
# =============================================================================

def process_esp32_data(sensor_data):
    """
    Process data received from ESP32.
    
    Expected sensor_data format (dict or JSON):
    {
        "hr": 75,
        "spo2": 98,
        "body_temp": 36.8,
        "position_str": "Lying on BACK",  # from Blynk V14
        "env_temp": 24.5,
        "humidity": 45,
        "air_quality_str": "CO2: 540 ppm | AQI: 75 | MODERATE"  # from Arduino airQuality
    }
    """
    # Parse position from string (from MPU6050 via Blynk)
    position = parse_position_string(sensor_data.get('position_str', 'Sitting'))
    
    # Parse AQI from string (from MQ135 via Arduino)
    aqi = parse_air_quality_string(sensor_data.get('air_quality_str', 'AQI: 50'))
    
    # Get humidity
    humidity = sensor_data.get('humidity', 50)
    
    # Predict health status
    result = predict_health(
        hr=sensor_data['hr'],
        spo2=sensor_data['spo2'],
        body_temp=sensor_data['body_temp'],
        position=position,
        env_temp=sensor_data['env_temp'],
        humidity=humidity,
        aqi=aqi
    )
    
    return result


def parse_position_string(position_str):
    """Parse position string from MPU6050 to numeric code."""
    if position_str is None:
        return 0
    pos_upper = position_str.upper()
    if "LYING" in pos_upper or "LAY" in pos_upper:
        return 3  # Laying
    elif "STAND" in pos_upper:
        return 1  # Standing
    elif "WALK" in pos_upper:
        return 2  # Walking
    else:
        return 0  # Sitting


def parse_air_quality_string(air_quality_str):
    """Parse air quality string to AQI value."""
    if air_quality_str is None:
        return 50
    import re
    aqi_match = re.search(r'AQI:\s*(\d+)', air_quality_str, re.IGNORECASE)
    if aqi_match:
        return int(aqi_match.group(1))
    return 50


# =============================================================================
# Demo
# =============================================================================

if __name__ == "__main__":
    print("\n" + "=" * 60)
    print("Smart IOTA Jacket - Complete Health Prediction Demo")
    print("=" * 60)
    
    test_cases = [
        {
            "desc": "Healthy person in good environment",
            "hr": 75, "spo2": 98, "body_temp": 36.8, 
            "position": 1, "env_temp": 23, "humidity": 50, "aqi": 45
        },
        {
            "desc": "Healthy vitals but poor air quality",
            "hr": 78, "spo2": 97, "body_temp": 36.5, 
            "position": 0, "env_temp": 22, "humidity": 55, "aqi": 180
        },
        {
            "desc": "Fever with cold environment",
            "hr": 95, "spo2": 96, "body_temp": 38.5, 
            "position": 3, "env_temp": 15, "humidity": 40, "aqi": 60
        },
        {
            "desc": "Low SpO2 with high humidity",
            "hr": 88, "spo2": 91, "body_temp": 37.0, 
            "position": 0, "env_temp": 25, "humidity": 85, "aqi": 75
        },
        {
            "desc": "All factors unhealthy",
            "hr": 120, "spo2": 88, "body_temp": 39.0, 
            "position": 3, "env_temp": 38, "humidity": 90, "aqi": 250
        },
    ]
    
    for case in test_cases:
        print(f"\n\n{'='*50}")
        print(f"Test: {case['desc']}")
        print('='*50)
        
        result = predict_health(
            hr=case['hr'],
            spo2=case['spo2'],
            body_temp=case['body_temp'],
            position=case['position'],
            env_temp=case['env_temp'],
            humidity=case['humidity'],
            aqi=case['aqi']
        )
        
        print(f"\nInput:")
        print(f"  Internal: HR={case['hr']}, SpO2={case['spo2']}, Body_Temp={case['body_temp']}C")
        print(f"  External: Env_Temp={case['env_temp']}C, Humidity={case['humidity']}%, AQI={case['aqi']}")
        print(f"  Position: {case['position']}")
        
        print(f"\nPrediction: {result['health_status']}")
        print(f"Confidence: {result['confidence']:.1f}%")
        print(f"Risk Level: {result['risk_level']}")
        
        if result['internal_issues']:
            print(f"\nInternal Issues:")
            for issue in result['internal_issues']:
                print(f"  - {issue}")
        
        if result['external_issues']:
            print(f"\nExternal Issues:")
            for issue in result['external_issues']:
                print(f"  - {issue}")
