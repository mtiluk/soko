"""Set soko's Wi-Fi, home location and panel password over USB (no hotspot
needed). Everything else is in the web panel at http://soko.local.

Run:  python tools/usb_setup.py
It finds the board, asks for each setting (the password is typed hidden),
sends them, and the board saves and restarts. Press Enter to keep a value.
"""
import getpass
import json
import sys
import time

import serial
from serial.tools import list_ports

ADAFRUIT_VID = 0x239A


def find_port():
    ports = [p for p in list_ports.comports() if p.vid == ADAFRUIT_VID]
    if not ports:
        sys.exit("Board not found. Is it plugged in and running soko?")
    return ports[0].device


def ask(prompt, cast=str):
    while True:
        raw = input(prompt).strip()
        if not raw:
            return None
        try:
            return cast(raw)
        except ValueError:
            print("  Not a number, try again.")


def main():
    port = find_port()
    print(f"Board on {port}. Press Enter to keep the current value.\n")
    s = serial.Serial(port, 115200, timeout=0.5)
    time.sleep(0.3)
    s.reset_input_buffer()
    s.write(b"STATUS\n")
    time.sleep(0.5)
    for line in s.read(4096).decode("utf-8", "replace").splitlines():
        if line.startswith("OK "):
            print("Current:", line[3:], "\n")

    fields = {
        "ssid": ask("Wi-Fi network name: "),
        "password": getpass.getpass("Wi-Fi password (hidden): ") or None,
        "lat": ask("Home latitude: ", float),
        "lon": ask("Home longitude: ", float),
        "admin": getpass.getpass("Web panel password (hidden, optional): ") or None,
    }
    fields = {k: v for k, v in fields.items() if v is not None}
    if not fields:
        print("Nothing to change.")
        return

    s.reset_input_buffer()
    s.write(("SET " + json.dumps(fields) + "\n").encode())
    deadline = time.time() + 5
    while time.time() < deadline:
        line = s.readline().decode("utf-8", "replace").strip()
        if line.startswith("OK"):
            print("Saved. The board is restarting and joining Wi-Fi.")
            return
        if line.startswith("ERR"):
            sys.exit("Board refused: " + line[4:])
    sys.exit("No answer from the board.")


if __name__ == "__main__":
    main()
