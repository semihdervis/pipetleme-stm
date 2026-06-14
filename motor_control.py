#!/usr/bin/env python3
"""
Raspberry Pi üzerinden CAN bus ile motor kontrol scripti.

Kurulum:
  sudo pip3 install python-can
  sudo ip link set can0 up type can bitrate 500000

Çalıştırma:
  python3 motor_control.py
"""

import curses
import can
import struct

CAN_CHANNEL = "can0"
CAN_ID = 0x101
TRIGGER_BYTE = 0x98
STEP_DEFAULT = 200


def send_position(bus, position):
    data = struct.pack(">i", position) + bytes([0x00, 0x00, 0x00, TRIGGER_BYTE])
    msg = can.Message(arbitration_id=CAN_ID, data=data, is_extended_id=False)
    try:
        bus.send(msg)
    except can.CanError:
        pass


def main(stdscr):
    curses.curs_set(0)
    stdscr.nodelay(True)
    stdscr.timeout(30)

    bus = can.interface.Bus(channel=CAN_CHANNEL, interface="socketcan")

    position = 0
    step = STEP_DEFAULT

    stdscr.addstr(0, 0, "=== Motor Kontrol ===")
    stdscr.addstr(2, 0, "RIGHT / LEFT  : Ileri / Geri  (basili tut = surekli)")
    stdscr.addstr(3, 0, "UP / DOWN     : Step buyut / kucult (x2)")
    stdscr.addstr(4, 0, "HOME          : Sifir konumuna don")
    stdscr.addstr(5, 0, "Q             : Cikis")
    stdscr.addstr(7, 0, "-" * 44)

    try:
        while True:
            key = stdscr.getch()
            moved = False

            if key == ord("q") or key == ord("Q"):
                break
            elif key == curses.KEY_RIGHT:
                position += step
                moved = True
            elif key == curses.KEY_LEFT:
                position -= step
                moved = True
            elif key == curses.KEY_UP:
                step = min(step * 2, 51200)
            elif key == curses.KEY_DOWN:
                step = max(step // 2, 1)
            elif key == curses.KEY_HOME:
                position = 0
                moved = True

            if moved:
                send_position(bus, position)

            stdscr.addstr(9,  0, f"  Konum : {position:>10} microstep")
            stdscr.addstr(10, 0, f"  Step  : {step:>10} microstep")
            stdscr.refresh()
    finally:
        bus.shutdown()


if __name__ == "__main__":
    curses.wrapper(main)
