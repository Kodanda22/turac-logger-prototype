# od_sensor_arduino.py

import serial
import time

class ArduinoOD:
    def __init__(self, port="COM8", baud=115200):
        self.port = port
        self.baud = baud
        try:
            self.ser = serial.Serial(port, baud, timeout=1)
            time.sleep(2)  # wait for Arduino reset
            print(f"[Arduino] Connected on {port}")
        except Exception as e:
            print("[ERROR] Could not open serial port:", e)
            self.ser = None

    def read_od(self):
        """Reads one OD value from Arduino."""
        if not self.ser:
            return None
        try:
            line = self.ser.readline().decode().strip()
            if line == "":
                return None
            return float(line)
        except:
            return None

    def send_time(self, timestr):
        """Sends HH:MM to Arduino so LCD can show real time."""
        if not self.ser:
            return
        try:
            self.ser.write((timestr + "\n").encode())
        except:
            pass
