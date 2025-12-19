import requests
import time
import sys
import os
from datetime import datetime

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from smart_jacket_predictor import predict_health

BLYNK_TOKEN = "lEXVFnrxhRarRYdStL6FvXBixh6np5Ot"
BLYNK_SERVER = "https://blynk.cloud/external/api"

def get_blynk_value(pin):
    """Fetch single pin value from Blynk"""
    try:
        url = f"{BLYNK_SERVER}/get?token={BLYNK_TOKEN}&{pin}"
        response = requests.get(url, timeout=5)
        
        if response.status_code == 200:
            text = response.text.strip()
            if not text:
                return None
            
            try:
                value = response.json()
                if isinstance(value, list) and len(value) > 0:
                    val = value[0]
                    if val is None:
                        return None
                    try:
                        return float(val)
                    except (ValueError, TypeError):
                        return str(val)
                else:
                    try:
                        return float(value)
                    except (ValueError, TypeError):
                        return str(value)
            except:
                return text
        return None
    except:
        return None

def parse_position(position_str):
    """Convert position string to numeric code"""
    if position_str is None:
        return 1
    pos_map = {
        "sitting": 0, "standing": 1, "walking": 1, "laying": 3,
        "back": 3, "stomach": 3, "side": 3, "down": 3, "up": 3
    }
    pos_lower = str(position_str).lower()
    for key, val in pos_map.items():
        if key in pos_lower:
            return val
    return 1

def main():
    print("\n" + "=" * 70)
    print("  IOT HEALTH MONITOR - UNIFIED DISPLAY")
    print("=" * 70)
    
    iteration = 0
    while True:
        try:
            iteration += 1
            print(f"\n[Iteration {iteration}] {datetime.now().strftime('%Y-%m-%d %H:%M:%S')}")
            print("-" * 70)
            
            # [1] BLYNK SENSORS
            print("\n[1] BLYNK SENSORS (Body Sensors)")
            print("-" * 70)
            body_temp = get_blynk_value("V0")
            hr = get_blynk_value("V1")
            spo2 = get_blynk_value("V2")
            fever = get_blynk_value("V11")
            position = get_blynk_value("V14")
            fall_status = get_blynk_value("V15")
            
            print(f"  Body Temperature: {body_temp}°C" if body_temp is not None else "  Body Temperature: N/A")
            print(f"  Heart Rate:       {hr} BPM" if hr is not None else "  Heart Rate:       N/A")
            print(f"  SpO2:             {spo2}%" if spo2 is not None else "  SpO2:             N/A")
            print(f"  Fever Status:     {fever}" if fever is not None else "  Fever Status:     N/A")
            print(f"  Body Position:    {position}" if position is not None else "  Body Position:    N/A")
            print(f"  Fall Detection:   {fall_status}" if fall_status is not None else "  Fall Detection:   N/A")
            
            # [2] ENVIRONMENT SENSORS
            print("\n[2] ENVIRONMENT SENSORS")
            print("-" * 70)
            env_temp = 25.0
            humidity = 50
            aqi = 50
            print(f"  Environment Temp: {env_temp}°C (default)")
            print(f"  Humidity:         {humidity}% (default)")
            print(f"  Air Quality (AQI):{aqi} (default)")
            
            # [3] ML HEALTH PREDICTION
            print("\n[3] ML HEALTH PREDICTION")
            print("-" * 70)
            
            if (hr is not None and spo2 is not None and body_temp is not None):
                position_code = parse_position(position)
                result = predict_health(
                    hr=int(hr),
                    spo2=float(spo2),
                    body_temp=float(body_temp),
                    position=position_code,
                    env_temp=env_temp,
                    humidity=humidity,
                    aqi=aqi
                )
                
                print(f"  Health Status:    {result['health_status']}")
                print(f"  Confidence:       {result['confidence']:.2%}")
                print(f"  Risk Level:       {result['risk_level']}")
                
                if result['internal_issues']:
                    print(f"  Health Issues:")
                    for issue in result['internal_issues']:
                        print(f"    - {issue}")
                else:
                    print(f"  Health Issues:    None")
                
                if result['external_issues']:
                    print(f"  Environmental Concerns:")
                    for issue in result['external_issues']:
                        print(f"    - {issue}")
                else:
                    print(f"  Environmental Concerns: None")
            else:
                print("  [PENDING] Waiting for sensor data from Blynk...")
            
            print("\n" + "=" * 70)
            time.sleep(5)
            
        except KeyboardInterrupt:
            print("\n\nExiting...")
            break
        except Exception as e:
            print(f"Error: {e}")
            time.sleep(5)

if __name__ == "__main__":
    main()
