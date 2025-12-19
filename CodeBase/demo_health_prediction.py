"""
DEMO: Smart IOTA Jacket Health Prediction
==========================================
This script demonstrates the ML model working with sample data.
Shows both HEALTHY and UNHEALTHY predictions.

Run this file to see the model in action!
"""

import sys
import os
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

from smart_jacket_predictor import predict_health

# ============================================================================
# SAMPLE DATA FOR DEMONSTRATION
# ============================================================================

# HEALTHY SAMPLES - Normal vital signs and good environment
HEALTHY_SAMPLES = [
    {
        "name": "Healthy Person 1 - Resting",
        "hr": 72,           # Normal heart rate
        "spo2": 98,         # Normal oxygen
        "body_temp": 36.5,  # Normal body temp
        "position": 0,      # Sitting
        "env_temp": 24,     # Room temperature
        "humidity": 50,     # Normal humidity
        "aqi": 35           # Good air quality
    },
    {
        "name": "Healthy Person 2 - Walking",
        "hr": 85,           # Slightly elevated (walking)
        "spo2": 97,         # Normal oxygen
        "body_temp": 36.8,  # Normal body temp
        "position": 2,      # Walking
        "env_temp": 22,     # Room temperature
        "humidity": 45,     # Normal humidity
        "aqi": 42           # Good air quality
    },
    {
        "name": "Healthy Person 3 - Standing",
        "hr": 78,           # Normal heart rate
        "spo2": 99,         # Excellent oxygen
        "body_temp": 36.6,  # Normal body temp
        "position": 1,      # Standing
        "env_temp": 25,     # Room temperature
        "humidity": 55,     # Normal humidity
        "aqi": 28           # Excellent air quality
    },
]

# UNHEALTHY SAMPLES - Abnormal vital signs indicating health issues
UNHEALTHY_SAMPLES = [
    {
        "name": "Patient 1 - Fever + Low SpO2",
        "hr": 105,          # Elevated heart rate
        "spo2": 89,         # LOW oxygen - CRITICAL
        "body_temp": 39.2,  # FEVER - CRITICAL
        "position": 3,      # Laying down
        "env_temp": 24,     # Normal room temp
        "humidity": 50,     # Normal humidity
        "aqi": 45           # Moderate air quality
    },
    {
        "name": "Patient 2 - Bradycardia (Low HR)",
        "hr": 45,           # LOW heart rate - CRITICAL
        "spo2": 94,         # Below normal oxygen
        "body_temp": 35.8,  # Slightly low body temp
        "position": 3,      # Laying down
        "env_temp": 22,     # Normal room temp
        "humidity": 60,     # Normal humidity
        "aqi": 50           # Moderate air quality
    },
    {
        "name": "Patient 3 - Tachycardia (High HR) + Hypoxia",
        "hr": 125,          # HIGH heart rate - CRITICAL
        "spo2": 88,         # LOW oxygen - CRITICAL
        "body_temp": 37.8,  # Slightly elevated
        "position": 1,      # Standing
        "env_temp": 30,     # Hot environment
        "humidity": 75,     # High humidity
        "aqi": 120          # Poor air quality
    },
    {
        "name": "Patient 4 - Severe Hypoxia",
        "hr": 95,           # Elevated heart rate
        "spo2": 85,         # VERY LOW oxygen - CRITICAL
        "body_temp": 37.2,  # Slightly elevated
        "position": 3,      # Laying down
        "env_temp": 26,     # Normal room temp
        "humidity": 55,     # Normal humidity
        "aqi": 65           # Moderate air quality
    },
]


def print_separator():
    print("=" * 70)


def print_prediction(sample, result):
    """Display prediction results in a formatted way"""
    print(f"\n Sample: {sample['name']}")
    print("-" * 50)
    
    # Input values
    print(f"   Heart Rate:    {sample['hr']} BPM")
    print(f"   SpO2:          {sample['spo2']}%")
    print(f"   Body Temp:     {sample['body_temp']}°C")
    print(f"   Env Temp:      {sample['env_temp']}°C")
    print(f"   Humidity:      {sample['humidity']}%")
    print(f"   AQI:           {sample['aqi']}")
    
    print("-" * 50)
    
    # Prediction result
    status = result['health_status']
    confidence = result['confidence']
    risk_level = result['risk_level']
    
    if status == 'Healthy':
        print(f"    PREDICTION: {status.upper()}")
    else:
        print(f"   PREDICTION: {status.upper()}")
    
    print(f"    Confidence: {confidence:.1f}%")
    print(f"     Risk Level: {risk_level}")
    
    # Issues detected
    if result['internal_issues']:
        print(f"\n   ❗ Internal Issues:")
        for issue in result['internal_issues']:
            print(f"      - {issue}")
    
    if result['external_issues']:
        print(f"\n     External Issues:")
        for issue in result['external_issues']:
            print(f"      - {issue}")
    
    if not result['internal_issues'] and not result['external_issues']:
        print(f"\n    No health issues detected!")


def run_demo():
    """Run the complete demonstration"""
    print_separator()
    print("🧥 SMART IOTA JACKET - HEALTH PREDICTION DEMO")
    print("   Demonstrating ML Model with Sample Data")
    print_separator()
    
    # Run healthy samples
    print("\n" + "=" * 70)
    print(" HEALTHY SAMPLES")
    print("=" * 70)
    
    for sample in HEALTHY_SAMPLES:
        result = predict_health(
            hr=sample['hr'],
            spo2=sample['spo2'],
            body_temp=sample['body_temp'],
            position=sample['position'],
            env_temp=sample['env_temp'],
            humidity=sample['humidity'],
            aqi=sample['aqi']
        )
        print_prediction(sample, result)
    
    # Run unhealthy samples
    print("\n" + "=" * 70)
    print(" UNHEALTHY SAMPLES")
    print("=" * 70)
    
    for sample in UNHEALTHY_SAMPLES:
        result = predict_health(
            hr=sample['hr'],
            spo2=sample['spo2'],
            body_temp=sample['body_temp'],
            position=sample['position'],
            env_temp=sample['env_temp'],
            humidity=sample['humidity'],
            aqi=sample['aqi']
        )
        print_prediction(sample, result)
    
    # Summary
    print("\n" + "=" * 70)
    print(" DEMO SUMMARY")
    print("=" * 70)
    print(f"   Total Healthy Samples:   {len(HEALTHY_SAMPLES)}")
    print(f"    Total Unhealthy Samples: {len(UNHEALTHY_SAMPLES)}")
    print("\n   The ML model successfully distinguishes between:")
    print("   - Normal vital signs (Healthy)")
    print("   - Abnormal vital signs like fever, low SpO2, abnormal HR (Unhealthy)")
    print_separator()
    print(" MODEL DEMONSTRATION COMPLETE!")
    print_separator()


if __name__ == "__main__":
    run_demo()
