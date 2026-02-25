import time
import math
import os
from collections import deque

# --- IMPORT YOUR NEW NOTIFICATION MODULE ---
import notification 

# --- 1. CONFIGURATION ---
CSV_FILE = "raw_sensor_data.csv"

# Physics Thresholds (Calibrated for your prototype)
ACCEL_POTHOLE_THRESHOLD = 2.0  # g-force
ACCEL_CRASH_THRESHOLD = 3.5    # g-force
GYRO_CRASH_TUMBLE = 150.0      # degrees per second

# Cooldown prevents spamming alerts for a single crash
COOLDOWN_SECONDS = 10.0  
last_alert_time = 0.0

# Buffer to evaluate a rolling window of the last 10 readings
WINDOW_SIZE = 10 
data_buffer = deque(maxlen=WINDOW_SIZE)

# --- 2. RULE-BASED LOGIC ---
def evaluate_buffer():
    global last_alert_time
    
    if len(data_buffer) < WINDOW_SIZE:
        return
        
    current_time = time.time()
    
    # Ignore new events if we are still in the cooldown period
    if (current_time - last_alert_time) < COOLDOWN_SECONDS:
        return

    max_a_mag = 0.0
    max_g_mag = 0.0
    
    # Scan the current window to find the peak forces
    for row in data_buffer:
        ax, ay, az = row[1], row[2], row[3]
        gx, gy, gz = row[4], row[5], row[6]
        
        a_mag = math.sqrt(ax**2 + ay**2 + az**2)
        g_mag = math.sqrt(gx**2 + gy**2 + gz**2)
        
        if a_mag > max_a_mag: max_a_mag = a_mag
        if g_mag > max_g_mag: max_g_mag = g_mag

    # --- DECISION TREE & ALERT TRIGGER ---
    if max_a_mag >= ACCEL_CRASH_THRESHOLD:
        
        is_tumble = max_g_mag >= GYRO_CRASH_TUMBLE
        
        if is_tumble:
            print(f"\n[🚨 CRASH DETECTED 🚨] Impact: {max_a_mag:.2f}g | Tumble: {max_g_mag:.2f}deg/s")
        else:
            print(f"\n[⚠️ SEVERE IMPACT ⚠️] Linear Force: {max_a_mag:.2f}g (No tumble)")
            
        # 1. Package the live data into a dictionary
        crash_packet = {
            "intensity_g": max_a_mag,
            "tumble_deg": max_g_mag,
            "is_tumble": is_tumble
        }
        
        # 2. Send it to your notification script to fire the WhatsApp alert!
        notification.trigger_crash_notification(crash_packet)
            
        last_alert_time = current_time
        data_buffer.clear() 
        
    elif max_a_mag >= ACCEL_POTHOLE_THRESHOLD:
        print(f"\n[🕳️ POTHOLE / BUMP 🕳️] Spike: {max_a_mag:.2f}g")
        last_alert_time = current_time
        data_buffer.clear()

# --- 3. REAL-TIME CSV MONITOR ---
def process_csv_realtime():
    print(f"Waiting for {CSV_FILE} to be created by the Data Extractor...")
    while not os.path.exists(CSV_FILE):
        time.sleep(1)
        
    print(f"Monitoring {CSV_FILE} for real-time events...")
    print(f"Listening for impacts > {ACCEL_POTHOLE_THRESHOLD}g ... (Press Ctrl+C to stop)")
    
    with open(CSV_FILE, 'r') as f:
        f.seek(0, 2)
        try:
            while True:
                line = f.readline()
                if not line:
                    time.sleep(0.05) 
                    continue
                    
                parts = line.strip().split(',')
                if len(parts) == 7 and parts[0] != 'timestamp':
                    try:
                        row = [float(x) for x in parts]
                        data_buffer.append(row)
                        evaluate_buffer()
                    except ValueError:
                        pass 
        except KeyboardInterrupt:
            print("\nProcessor stopped.")

if __name__ == "__main__":
    process_csv_realtime()