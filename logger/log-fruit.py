import serial
import time
import csv

PORT = "COM5"   # Change to your port (Windows: COMx, Linux/Mac: /dev/ttyUSB0)
BAUD = 115200
LABEL = "clean_air"  # Label for dataset

# Prepare filename
filename = time.strftime(f"{LABEL}_log_%Y%m%d_%H%M%S.csv")

# Connect to serial
ser = serial.Serial(PORT, BAUD, timeout=1)

# Open a CSV file
csvfile = open(filename, "w", newline="")
writer = csv.writer(csvfile)
header = ["timestamp_ms", "raw_adc", "v_adc", "v_sensor", "Rs_ohms", "label"]
writer.writerow(header)

print(f"Sensor warm-up for 30 minutes before logging {LABEL} data...")
time.sleep(30 * 60)  # Wait 30 minutes

print(f"Logging {LABEL} data to {filename} for 30 minutes...")
start_time = time.time()
logging_duration = 30 * 60  # 30 minutes in seconds

try:
    while True:
        elapsed = time.time() - start_time
        if elapsed > logging_duration:
            print("\nLogging complete. 30 minutes elapsed.")
            break

        line = ser.readline().decode("utf-8").strip()
        if line and not line.startswith("ESP-ROM"):
            row = line.split(",")
            row.append(LABEL)  # Add label column
            writer.writerow(row)
            print(row)

except KeyboardInterrupt:
    print("\nStopped logging early.")
finally:
    csvfile.close()
    ser.close()