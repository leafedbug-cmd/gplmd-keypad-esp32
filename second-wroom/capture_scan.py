import serial
import csv
import os
import sys
import time

# Configuration
PORT = '/dev/ttyUSB1'  # Monitoring Primary/Keypad board for combined stream
BAUD = 115200
OUTPUT_FILE = os.path.expanduser('~/Desktop/scan_results.csv')

def main():
    print(f"Connecting to {PORT} at {BAUD}...")
    try:
        ser = serial.Serial(PORT, BAUD, timeout=1)
    except Exception as e:
        print(f"Error opening serial port: {e}")
        return

    print(f"Logging to {OUTPUT_FILE}")
    print("Press PLAY on keypad to start, STOP to halt.")
    print("Press Ctrl+C here to stop the script.")

    file_exists = os.path.isfile(OUTPUT_FILE)

    with open(OUTPUT_FILE, 'a', newline='') as f:
        writer = csv.writer(f)
        if not file_exists:
            writer.writerow(['Timestamp', 'Type', 'ID/MAC', 'Name/SSID', 'RSSI', 'Field1', 'Field2', 'Field3'])

        try:
            while True:
                line = ser.readline().decode('utf-8', errors='ignore').strip()
                if not line:
                    continue

                # Handle mirrored logs
                if line.startswith('[B] '):
                    print(f"HELPER: {line[4:]}")
                    continue

                if line.startswith('CSV:'):
                    parts = line[4:].split(',')
                    timestamp = time.strftime('%Y-%m-%d %H:%M:%S')

                    # Normalized mapping for the CSV
                    # WIFI: SSID, BSSID, RSSI, Channel, Auth, 11b, 11g
                    # BT: ADDR, NAME, RSSI, COD, STATE
                    # BLE: ADDR, NAME, RSSI, STATE

                    writer.writerow([timestamp] + parts)
                    f.flush()

                    # Human readable display
                    dev_type = parts[0]
                    if dev_type == 'WIFI':
                        print(f"[{timestamp}] WiFi: {parts[1]:<20} | {parts[2]} | {parts[3]}dBm")
                    elif dev_type == 'BT_CLASSIC':
                        print(f"[{timestamp}] BT:   {parts[2]:<20} | {parts[1]} | {parts[3]}dBm")
                    elif dev_type == 'BLE':
                        print(f"[{timestamp}] BLE:  {parts[2]:<20} | {parts[1]} | {parts[3]}dBm")
                else:
                    if line:
                        print(f"LOG: {line}")

        except KeyboardInterrupt:
            print("\nStopping...")
        finally:
            ser.close()

if __name__ == '__main__':
    if len(sys.argv) > 1:
        PORT = sys.argv[1]
    main()
