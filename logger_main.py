# logger_main.py
# Single script: reads OD from Arduino, sends time to LCD, logs 1 Hz data,
# and creates 1-minute archive averages.

import os
import csv
import time
from datetime import datetime
import serial

# -----------------------
# CONFIG
# -----------------------
PORT = "COM8"        # your Mega 2560 port
BAUD = 115200
DELIM = ';'

BASE_DIR = os.path.dirname(os.path.abspath(__file__))
BUFFER_DIR = os.path.join(BASE_DIR, "buffer")
ARCHIVE_DIR = os.path.join(BASE_DIR, "archive")

BUFFER_FILE = os.path.join(BUFFER_DIR, "od_buffer.csv")
ARCHIVE_FILE = os.path.join(ARCHIVE_DIR, "od_archive.csv")

# -----------------------
# SETUP FILES / FOLDERS
# -----------------------
os.makedirs(BUFFER_DIR, exist_ok=True)
os.makedirs(ARCHIVE_DIR, exist_ok=True)

# buffer CSV header
if not os.path.exists(BUFFER_FILE) or os.path.getsize(BUFFER_FILE) == 0:
    with open(BUFFER_FILE, 'w', newline='') as f:
        writer = csv.writer(f, delimiter=DELIM)
        writer.writerow(["Timestamp", "OD"])

# archive CSV header
if not os.path.exists(ARCHIVE_FILE) or os.path.getsize(ARCHIVE_FILE) == 0:
    with open(ARCHIVE_FILE, 'w', newline='') as f:
        writer = csv.writer(f, delimiter=DELIM)
        writer.writerow(["Minute_Timestamp", "OD_Avg", "OD_Min", "OD_Max"])

# -----------------------
# CONNECT TO ARDUINO
# -----------------------
try:
    ser = serial.Serial(PORT, BAUD, timeout=1)
    time.sleep(2)  # allow Arduino reset
    print(f"[Arduino] Connected on {PORT}")
except Exception as e:
    print("[ERROR] Could not open serial port:", e)
    raise SystemExit(1)

print("\n[TuRAC] Combined REALTIME + ARCHIVE logger started")
print("  - Sends time to Arduino LCD")
print("  - Logs 1 Hz OD to buffer/od_buffer.csv")
print("  - Writes 1-min averages to archive/od_archive.csv\n")

# -----------------------
# ARCHIVE STATE
# -----------------------
sec_count = 0
od_values_last_minute = []


def read_od_from_arduino():
    """Read one OD value from Arduino. Returns float or None."""
    try:
        line = ser.readline().decode("utf-8", errors="ignore").strip()
        if not line:
            return None
        line = line.replace(",", ".")
        return round(float(line), 3)
    except:
        return None


while True:
    try:
        # Current timestamps
        ts_full = datetime.now().strftime("%Y-%m-%d %H:%M:%S")
        ts_lcd = datetime.now().strftime("%H:%M")  # This goes to Arduino

        # 1) Send real time (HH:MM) to Arduino so LCD shows actual time
        try:
            ser.write((ts_lcd + "\n").encode("utf-8"))
        except:
            pass

        # 2) Read OD from Arduino (Arduino prints OD once per second)
        od = read_od_from_arduino()

        if od is not None:
            # 3) Log 1 Hz OD to buffer CSV
            with open(BUFFER_FILE, 'a', newline='') as f:
                writer = csv.writer(f, delimiter=DELIM)
                writer.writerow([ts_full, od])

            print(f"{ts_full} | OD: {od:.3f} | LCD Time: {ts_lcd}")

            # Add to 1-minute window
            od_values_last_minute.append(od)
            sec_count += 1
        else:
            print(f"{ts_full} | No valid OD reading")

        # 4) Every 60 seconds → compute and write 1-minute average
        if sec_count >= 60 and od_values_last_minute:
            minute_ts = datetime.now().strftime("%Y-%m-%d %H:%M")
            od_avg = round(sum(od_values_last_minute) / len(od_values_last_minute), 3)
            od_min = round(min(od_values_last_minute), 3)
            od_max = round(max(od_values_last_minute), 3)

            with open(ARCHIVE_FILE, 'a', newline='') as f:
                writer = csv.writer(f, delimiter=DELIM)
                writer.writerow([minute_ts, od_avg, od_min, od_max])

            print(f"\n[ARCHIVE] {minute_ts} -> Avg:{od_avg}, Min:{od_min}, Max:{od_max}\n")

            # reset window
            sec_count = 0
            od_values_last_minute = []

        time.sleep(1)

    except KeyboardInterrupt:
        print("\n[TuRAC] Logger stopped by user.")
        break

# cleanup
try:
    ser.close()
except:
    pass