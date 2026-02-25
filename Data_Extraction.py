import firebase_admin
from firebase_admin import credentials, db
import time
from collections import deque
import os

# 1. Authenticate using your Service Account Key
cred = credentials.Certificate("serviceAccountKey.json")

# 2. Initialize the app with your exact database URL
firebase_admin.initialize_app(cred, {
    'databaseURL': 'https://crash-detection-v0-default-rtdb.firebaseio.com/'
})

# 3. Setup a buffer for real-time sliding window processing
WINDOW_SIZE = 50 
data_buffer = deque(maxlen=WINDOW_SIZE)

# 4. Open a CSV to store raw incoming data
csv_filename = "raw_sensor_data.csv"

# Write headers if the file is new
if not os.path.exists(csv_filename):
    with open(csv_filename, 'w') as f:
        f.write("timestamp,ax,ay,az,gx,gy,gz\n")

def process_and_save_row(data_dict):
    """
    Parses the nested 'accel' and 'gyro' dictionaries from Firebase.
    """
    if not isinstance(data_dict, dict):
        return
        
    # Safely extract the nested dictionaries, defaulting to empty dicts if missing
    accel = data_dict.get('accel', {})
    gyro = data_dict.get('gyro', {})
        
    # Extract x, y, z values. If a value is missing, it defaults to 0.0
    row = [
        time.time(),              # Generate a timestamp locally
        accel.get('x', 0.0),      # ax
        accel.get('y', 0.0),      # ay
        accel.get('z', 0.0),      # az
        gyro.get('x', 0.0),       # gx
        gyro.get('y', 0.0),       # gy
        gyro.get('z', 0.0)        # gz
    ]
    
    # Append to the live RAM buffer
    data_buffer.append(row)
    
    # Save to CSV
    with open(csv_filename, 'a') as f:
        f.write(",".join(map(str, row)) + "\n")
        
    print(f"Saved to CSV: ax={row[1]}, ay={row[2]}, az={row[3]} | gx={row[4]}, gy={row[5]}, gz={row[6]}")

def firebase_listener(event):
    """
    Triggered whenever data under 'sensor_data' changes.
    """
    data = event.data
    
    if not data:
        return 
        
    # Based on the image, the ESP32 is overwriting the 'sensor_data' node directly.
    # So 'data' will be the full dictionary containing 'accel' and 'gyro'.
    if isinstance(data, dict):
        # We check if 'accel' or 'gyro' is in the dictionary to confirm it's the right format
        if 'accel' in data or 'gyro' in data:
            process_and_save_row(data)
        else:
            print(f"Received unknown dictionary structure: {data}")
    else:
        print(f"Received non-dictionary data: {data}")

# 5. Attach the listener to the EXACT node shown in your screenshot ('sensor_data')
db.reference('sensor_data').listen(firebase_listener)

print("Successfully authenticated!")
print("Listening to Firebase Realtime Database at 'sensor_data' node...")
print("Waiting for ESP32 updates. (Press Ctrl+C to stop)")

# Keep the script running
try:
    while True:
        time.sleep(1)
except KeyboardInterrupt:
    print("\nListener stopped.")