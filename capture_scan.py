import serial
import csv
import os
import sys
import time

# Configuration
PORT = '/dev/ttyUSB0'  # Change to /dev/ttyUSB1 if monitoring Primary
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
    print("Press Ctrl+C to stop.")

    # Ensure header exists if file is new
    file_exists = os.path.isfile(OUTPUT_FILE)

    with open(OUTPUT_FILE, 'a', newline='') as f:
        writer = csv.writer(f)
        if not file_exists:
            writer.writerow(['Timestamp', 'Type', 'Field1', 'Field2', 'Field3', 'Field4', 'Field5', 'Field6', 'Field7'])

        try:
            while True:
                line = ser.readline().decode('utf-8', errors='ignore').strip()
                if not line:
                    continue

                # Handle both direct and mirrored output
                if line.startswith('[B] '):
                    line = line[4:]

                if line.startswith('CSV:'):
                    parts = line[4:].split(',')
                    timestamp = time.strftime('%Y-%m-%d %H:%M:%S')
                    writer.writerow([timestamp] + parts)
                    f.flush()
                    print(f"[{timestamp}] Saved: {parts}")
                else:
                    # Print normal logs to console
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
