# arduino_display.py
# Minimal Flask receiver that prints the 4 Arduino IoT fields
# Usage:
#   pip install flask
#   python3 arduino_display.py

from flask import Flask, request, jsonify
import json
from datetime import datetime
import sys
import logging

app = Flask(__name__)

# Suppress Flask logging
log = logging.getLogger('werkzeug')
log.setLevel(logging.ERROR)

@app.route('/sensor', methods=['POST'])
def sensor():
    data = request.get_json(force=True, silent=True)
    now = datetime.now().strftime("%H:%M:%S")
    print("\n=== Snapshot received:", now, "===", flush=True)

    if not data:
        print("No JSON or malformed payload", flush=True)
        return jsonify({"status":"bad payload"}), 400

    # Print exactly the JSON + one-line summary with only the 4 fields
    print(json.dumps(data, indent=2), flush=True)
    print(
        f"Summary -> airQuality={data.get('airQuality')} | "
        f"gases={data.get('gases')} | "
        f"humidity={data.get('humidity')} | "
        f"roomTemp={data.get('roomTemperature')}",
        flush=True
    )

    return jsonify({"status":"ok"}), 200

if __name__ == "__main__":
    print("[Arduino Display] Listening on 0.0.0.0:5000", flush=True)
    # Listen on all interfaces so ESP32 can reach this machine on LAN
    app.run(host="0.0.0.0", port=5000, debug=False)
