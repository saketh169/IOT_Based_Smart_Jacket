import requests
import time
from datetime import datetime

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
    except Exception as e:
        print(f"Error fetching Blynk value for {pin}: {e}")
        return None

def main():
    print("\n" + "=" * 60)
    print("  BLYNK IOT CLOUD - SENSOR DISPLAY")
    print("=" * 60)
    
    while True:
        try:
            print(f"\n[{datetime.now().strftime('%H:%M:%S')}] Fetching Blynk sensor data...")
            
            # Fetch all sensor values
            body_temp = get_blynk_value("V0")
            hr = get_blynk_value("V1")
            spo2 = get_blynk_value("V2")
            fever = get_blynk_value("V11")
            position = get_blynk_value("V14")
            fall_status = get_blynk_value("V15")
            
            print(f"  Body Temperature: {body_temp}°C" if body_temp else "  Body Temperature: --")
            print(f"  Heart Rate: {hr} BPM" if hr else "  Heart Rate: --")
            print(f"  SpO2: {spo2}%" if spo2 else "  SpO2: --")
            print(f"  Fever Status: {fever}" if fever else "  Fever Status: --")
            print(f"  Position: {position}" if position else "  Position: --")
            print(f"  Fall Detection: {fall_status}" if fall_status else "  Fall Detection: --")
            
            time.sleep(5)
        except KeyboardInterrupt:
            print("\n\nExiting...")
            break
        except Exception as e:
            print(f"Error: {e}")
            time.sleep(5)

if __name__ == "__main__":
    main()
