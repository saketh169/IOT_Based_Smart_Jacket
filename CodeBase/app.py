from flask import Flask, render_template, jsonify, request
import requests
import threading
import time
from datetime import datetime
import sys
import os
import json
import re
import logging
from flask_cors import CORS

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from smart_jacket_predictor import predict_health

app = Flask(__name__)

# Suppress Flask's HTTP request logging
log = logging.getLogger('werkzeug')
log.setLevel(logging.ERROR)

# Enable CORS for all origins
CORS(app)

# Debug flag
DEBUG_VERBOSE = False

# ============================================================================
# BLYNK CONFIGURATION
# ============================================================================
BLYNK_TOKEN = "lEXVFnrxhRarRYdStL6FvXBixh6np5Ot"
BLYNK_SERVER = "https://blynk.cloud/external/api"

# ============================================================================
# ARDUINO ESP32 CONFIGURATION
# ============================================================================
ARDUINO_HOST = "10.91.195.253"
ARDUINO_PORT = 5000
ARDUINO_PATH = "/sensor"

# Blynk Virtual Pins Mapping
BLYNK_PINS = {
    "V0": "body_temp",      # Body Temperature (°C)
    "V1": "hr",             # Heart Rate (BPM)
    "V2": "spo2",           # SpO2 (%)
    "V11": "fever",         # Fever Status
    "V14": "position",      # Body Position
    "V15": "fall_status"    # Fall Detection
}

# Global state
current_data = {
    "timestamp": "",
    "blynk": {
        "body_temp": None,
        "hr": None,
        "spo2": None,
        "fever": None,
        "position": None,
        "fall_status": None
    },
    "arduino": {
        "env_temp": None,
        "humidity": None,
        "aqi": None
    },
    "prediction": {
        "status": "LOADING",
        "confidence": 0,
        "risk_level": "UNKNOWN",
        "internal_issues": [],
        "external_issues": []
    },
    "data_source": "Fetching..."
}

# ============================================================================
# BLYNK API FUNCTIONS
# ============================================================================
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
    except Exception as e:
        print(f"[Blynk Error] {pin}: {e}")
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

def fetch_arduino_data():
    """Fetch Arduino sensor data directly from ESP32"""
    try:
        url = f"http://{ARDUINO_HOST}:{ARDUINO_PORT}{ARDUINO_PATH}"
        response = requests.get(url, timeout=3)
        
        if response.status_code == 200:
            data = response.json()
            current_data["arduino"]["aqi"] = data.get("airQuality")
            current_data["arduino"]["humidity"] = data.get("humidity")
            current_data["arduino"]["env_temp"] = data.get("roomTemperature")
            return True
        return False
    except Exception as e:
        if DEBUG_VERBOSE:
            print(f"[Arduino Fetch Error] {e}")
        return False

# ============================================================================
# ARDUINO WEBHOOK ENDPOINT
# ============================================================================
@app.route('/sensor', methods=['POST'])
def sensor_webhook():
    """Receive Arduino sensor data via webhook"""
    try:
        data = request.get_json(force=True, silent=True)
        
        if not data:
            return jsonify({"status": "bad payload"}), 400
        
        # Extract Arduino sensor values from webhook
        current_data["arduino"]["aqi"] = data.get("airQuality")
        current_data["arduino"]["humidity"] = data.get("humidity")
        current_data["arduino"]["env_temp"] = data.get("roomTemperature")
        
        return jsonify({"status": "ok"}), 200
    except Exception as e:
        return jsonify({"status": "error"}), 500

# ============================================================================
# DATA UPDATE THREAD
# ============================================================================
def update_data():
    """Background thread to update sensor data and predictions"""
    global current_data
    
    while True:
        try:
            current_data["timestamp"] = datetime.now().strftime('%Y-%m-%d %H:%M:%S')
            
            # ================================================================
            # FETCH ARDUINO DATA (Environment Sensors)
            # ================================================================
            print(f"\n[{current_data['timestamp']}] Fetching Arduino sensor data from {ARDUINO_HOST}:{ARDUINO_PORT}...")
            arduino_fetched = fetch_arduino_data()
            if arduino_fetched:
                print(f"  ✓ Arduino env_temp: {current_data['arduino']['env_temp']}°C")
                print(f"  ✓ Arduino humidity: {current_data['arduino']['humidity']}%")
                print(f"  ✓ Arduino aqi: {current_data['arduino']['aqi']}")
            else:
                print(f"  ✗ Failed to fetch Arduino data (will retry)")
            
            # ================================================================
            # FETCH BLYNK DATA (Body Sensors)
            # ================================================================
            print(f"Fetching Blynk sensor data...")
            
            # Fetch all Blynk pins
            for pin, key in BLYNK_PINS.items():
                value = get_blynk_value(pin)
                current_data["blynk"][key] = value
            
            # Display all 5 Blynk values
            print(f"  ✓ Blynk V0 (body_temp): {current_data['blynk']['body_temp']}")
            print(f"  ✓ Blynk V1 (hr): {current_data['blynk']['hr']}")
            print(f"  ✓ Blynk V2 (spo2): {current_data['blynk']['spo2']}")
            print(f"  ✓ Blynk V11 (fever): {current_data['blynk']['fever']}")
            print(f"  ✓ Blynk V14 (position): {current_data['blynk']['position']}")
            
            # Display the 3 Arduino values
            if current_data["arduino"]["env_temp"] is not None:
                print(f"  ✓ Arduino env_temp: {current_data['arduino']['env_temp']}°C (from webhook)")
            else:
                print(f"  ✗ Arduino env_temp: Waiting for webhook data...")
            
            if current_data["arduino"]["humidity"] is not None:
                print(f"  ✓ Arduino humidity: {current_data['arduino']['humidity']}% (from webhook)")
            else:
                print(f"  ✗ Arduino humidity: Waiting for webhook data...")
            
            if current_data["arduino"]["aqi"] is not None:
                aqi_display = current_data["arduino"]["aqi"]
                # Extract just the AQI value from string like "CO2: 579.00 ppm | AQI: 56.00 | GOOD"
                if isinstance(aqi_display, str):
                    try:
                        match = re.search(r'AQI:\s*(\d+\.?\d*)', aqi_display)
                        if match:
                            aqi_display = match.group(1)
                    except:
                        pass
                print(f"  ✓ Arduino aqi: {aqi_display} (from webhook)")
            else:
                print(f"  ✗ Arduino aqi: Waiting for webhook data...")
            
            # ================================================================
            # ML HEALTH PREDICTION
            # ================================================================
            if (current_data["blynk"]["hr"] is not None and 
                current_data["blynk"]["spo2"] is not None and 
                current_data["blynk"]["body_temp"] is not None):
                
                try:
                    position = parse_position(current_data["blynk"]["position"])
                    
                    # Use Arduino data if available, otherwise use defaults
                    env_temp = current_data["arduino"]["env_temp"] or 25.0
                    humidity = current_data["arduino"]["humidity"] or 50
                    
                    # Extract numeric AQI from string if needed
                    aqi_raw = current_data["arduino"]["aqi"] or 50
                    if isinstance(aqi_raw, str):
                        # Try to extract AQI value from string like "CO2: 598.00 ppm | AQI: 62.00 | GOOD"
                        try:
                            import re
                            match = re.search(r'AQI:\s*(\d+\.?\d*)', aqi_raw)
                            aqi = float(match.group(1)) if match else 50
                        except:
                            aqi = 50
                    else:
                        aqi = float(aqi_raw)
                    
                    result = predict_health(
                        hr=int(current_data["blynk"]["hr"]),
                        spo2=float(current_data["blynk"]["spo2"]),
                        body_temp=float(current_data["blynk"]["body_temp"]),
                        position=position,
                        env_temp=env_temp,
                        humidity=humidity,
                        aqi=aqi
                    )
                    
                    current_data["prediction"]["status"] = result["health_status"]
                    current_data["prediction"]["confidence"] = result["confidence"]
                    current_data["prediction"]["risk_level"] = result["risk_level"]
                    current_data["prediction"]["internal_issues"] = result["internal_issues"]
                    current_data["prediction"]["external_issues"] = result["external_issues"]
                    
                    # Display ML predictions with 4 lines
                    confidence = min(result['confidence'], 100)  # Cap at 100%
                    print(f"  [ML PREDICTION]")
                    print(f"    ✓ Status: {result['health_status']}")
                    print(f"    ✓ Confidence: {confidence:.2f}%")
                    print(f"    ✓ Risk Level: {result['risk_level']}")
                    
                    # Display environmental concerns
                    if result['external_issues']:
                        print(f"    ⚠ Environmental Concerns: {', '.join(result['external_issues'])}")
                    else:
                        print(f"    ✓ Environmental Concerns: None")
                except Exception as e:
                    print(f"  [Prediction Error] {e}")
                    current_data["prediction"]["status"] = "ERROR"
            else:
                current_data["prediction"]["status"] = "WAITING FOR DATA"
            
            # Update data source
            sources = []
            if current_data["blynk"]["hr"] is not None:
                sources.append("Blynk")
            if current_data["arduino"]["env_temp"] is not None:
                sources.append("Arduino")
            current_data["data_source"] = " + ".join(sources) if sources else "Waiting..."
            
            print("-" * 70)
            
            time.sleep(1)
        except Exception as e:
            print(f"Error in update loop: {e}")
            time.sleep(1)

@app.route('/')
def index():
    return render_template('index.html')

@app.route('/api/data')
def get_data():
    return jsonify(current_data)

if __name__ == '__main__':
    # Start background thread
    thread = threading.Thread(target=update_data, daemon=True)
    thread.start()
    
    print("\n" + "=" * 70)
    print("  SMART IOTA JACKET - WEB DASHBOARD")
    print("=" * 70)
    print("\n  BLYNK CONFIGURATION:")
    print(f"    Token: {BLYNK_TOKEN}")
    print(f"    Pins: {list(BLYNK_PINS.keys())}")
    print("\n  ARDUINO WEBHOOK:")
    print(f"    Endpoint: http://10.91.195.253:5000/sensor")
    print(f"    Configure your ESP32 to POST to this endpoint")
    print("\n  Open your browser and go to:")
    print("    http://localhost:5000")
    print("\n  Press Ctrl+C to stop\n")
    
    app.run(debug=False, host='0.0.0.0', port=5000)
