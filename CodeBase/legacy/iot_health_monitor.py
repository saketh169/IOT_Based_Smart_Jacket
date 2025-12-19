import requests
import time
import sys
import os
from datetime import datetime

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))

class BlynkAPI:
    """Simple Blynk Cloud API wrapper"""
    def __init__(self, token):
        self.token = token
        self.server = "https://blynk.cloud/external/api"
    
    def get_value(self, pin):
        """Get value from virtual pin"""
        try:
            url = f"{self.server}/get?token={self.token}&{pin}"
            response = requests.get(url, timeout=5)
            if response.status_code == 200:
                return response.json()
            return None
        except:
            return None
    
    def set_value(self, pin, value):
        """Set value to virtual pin"""
        try:
            url = f"{self.server}/update?token={self.token}&{pin}={value}"
            requests.get(url, timeout=5)
            return True
        except:
            return False

class HealthPredictor:
    """Health prediction logic"""
    def __init__(self):
        self.load_model()
    
    def load_model(self):
        """Load ML model"""
        try:
            import joblib
            model_path = os.path.join(os.path.dirname(__file__), "ml_output", "smart_jacket_model.pkl")
            self.model = joblib.load(model_path)
        except Exception as e:
            print(f"Warning: Could not load model: {e}")
            self.model = None
    
    def predict(self, hr, spo2, body_temp, position, env_temp, humidity, aqi):
        """Predict health status"""
        if self.model is None:
            return {"status": "ERROR", "confidence": 0}
        
        try:
            from smart_jacket_predictor import predict_health
            return predict_health(hr, spo2, body_temp, position, env_temp, humidity, aqi)
        except Exception as e:
            print(f"Prediction error: {e}")
            return {"status": "ERROR", "confidence": 0}

class SmartJacketMonitor:
    """Main monitoring class"""
    def __init__(self):
        self.blynk = BlynkAPI("lEXVFnrxhRarRYdStL6FvXBixh6np5Ot")
        self.predictor = HealthPredictor()
    
    def run(self):
        """Main loop"""
        print("\n" + "=" * 80)
        print("  SMART IOTA JACKET - IOT HEALTH MONITORING SYSTEM")
        print("=" * 80)
        
        iteration = 0
        while True:
            try:
                iteration += 1
                timestamp = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
                print(f"\n[{timestamp}] Iteration {iteration}")
                print("-" * 80)
                
                # Get Blynk sensor values
                body_temp = self.get_value("V0", "Body Temp")
                hr = self.get_value("V1", "Heart Rate")
                spo2 = self.get_value("V2", "SpO2")
                fever = self.get_value("V11", "Fever")
                position = self.get_value("V14", "Position")
                fall = self.get_value("V15", "Fall Status")
                
                print("\n[BLYNK SENSORS]")
                print(f"  Body Temperature: {body_temp}°C")
                print(f"  Heart Rate:       {hr} BPM")
                print(f"  SpO2:             {spo2}%")
                print(f"  Fever Status:     {fever}")
                print(f"  Position:         {position}")
                print(f"  Fall Detection:   {fall}")
                
                # Environment data (defaults)
                print("\n[ENVIRONMENT]")
                print(f"  Temperature:      25.0°C (default)")
                print(f"  Humidity:         50% (default)")
                print(f"  AQI:              50 (default)")
                
                # Predict
                if all(v is not None for v in [body_temp, hr, spo2]):
                    result = self.predictor.predict(int(hr), float(spo2), float(body_temp), 1, 25.0, 50, 50)
                    print("\n[PREDICTION]")
                    print(f"  Status:           {result.get('health_status', 'N/A')}")
                    print(f"  Confidence:       {result.get('confidence', 0):.2%}")
                    print(f"  Risk Level:       {result.get('risk_level', 'N/A')}")
                
                print("-" * 80)
                time.sleep(5)
                
            except KeyboardInterrupt:
                print("\n\nShutting down...")
                break
            except Exception as e:
                print(f"Error: {e}")
                time.sleep(5)
    
    def get_value(self, pin, label):
        """Get and parse Blynk value"""
        try:
            val = self.blynk.get_value(pin)
            if isinstance(val, list) and len(val) > 0:
                return val[0]
            elif val:
                return val
            return None
        except:
            return None

if __name__ == "__main__":
    monitor = SmartJacketMonitor()
    monitor.run()
