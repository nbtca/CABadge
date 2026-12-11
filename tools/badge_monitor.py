"""Watch CABadge status over USB and read its on-board battery log."""
import argparse
from datetime import datetime
import json
from pathlib import Path
import sys
import time

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / 'firmware-v7' / 'usb_screen'))
from framing import Decoder, packet

PCB = 0xc7c59dff
RESET_REASONS = {1: 'power-on', 3: 'software', 4: 'panic', 5: 'interrupt watchdog', 6: 'task watchdog',
                 7: 'watchdog', 9: 'brownout', 11: 'USB', 14: 'power glitch', 15: 'CPU lockup'}
FLAGS = ((1, 'usb'), (2, 'charge-allowed'), (4, 'asleep'))


class Badge:
    def __init__(self, port):
        self.port = port
        self.decoder = Decoder()
        self.last_hello = 0.0

    def query(self, kind, payload, expected, timeout=3):
        self.port.write(packet(kind, payload))
        deadline = time.monotonic() + timeout
        while time.monotonic() < deadline:
            for reply, data in self.decoder.feed(self.port.read(self.port.in_waiting or 1)):
                if reply == expected:
                    return data
        raise TimeoutError('CABadge did not reply; close the workbench or other USB readers and retry.')

    def hello(self):
        ready = self.query(32, b'\x01', 33)
        if len(ready) != 12 or ready[0] != 1 or int.from_bytes(ready[8:12], 'little') != PCB:
            raise ValueError('not a compatible CABadge')
        self.last_hello = time.monotonic()

    def keep_alive(self):
        # The badge drops the session after 5 s without a request.
        if time.monotonic() - self.last_hello > 3:
            self.hello()

    def status(self):
        return json.loads(self.query(34, b'', 34))

    def telemetry(self, clear=False):
        return json.loads(self.query(48, b'\x01' if clear else b'', 48))


def open_badge(name):
    import serial
    from serial.tools import list_ports
    names = [name] if name else [p.device for p in list_ports.comports() if p.vid == 0x303A]
    for device in names:
        try:
            # Leave DTR/RTS asserted: forcing both low resets the chip through its USB Serial/JTAG.
            port = serial.Serial(device, 115200, timeout=0.1, write_timeout=2)
            badge = Badge(port)
            badge.hello()
            return badge
        except (OSError, ValueError, TimeoutError):
            if 'port' in locals():
                port.close()
    return None


def pick(status, fields):
    out = {}
    for field in fields:
        value = status
        for part in field.split('.'):
            value = value.get(part) if isinstance(value, dict) else None
        out[field] = value
    return out


def describe(record):
    boot, reason, uptime, mv, die, flags = record
    names = ','.join(name for bit, name in FLAGS if flags & bit) or '-'
    hours, rest = divmod(uptime, 3600)
    return (f'boot {boot:>4}  {RESET_REASONS.get(reason, reason)!s:<18} up {hours:>3}h{rest // 60:02}m  '
            f'{mv:>4} mV  {die:>3} °C  {names}')


def print_log(log):
    print(f'Current boot {log["boot"]}, reset reason {RESET_REASONS.get(log["reset_reason"], log["reset_reason"])}, '
          f'sample period {log["period_s"]} s on battery.')
    print(f'{len(log["records"])} samples:')
    for record in log['records']:
        print('  ' + describe(record))
    print(f'{len(log["events"])} abnormal resets (last sample before each):')
    for record in log['events']:
        print('  ' + describe(record))


def watch(args):
    badge = None
    while True:
        if badge is None:
            badge = open_badge(args.port)
            if badge is None:
                time.sleep(2)
                continue
            print(f'{datetime.now():%H:%M:%S} connected {badge.port.port}', flush=True)
        try:
            print(f'{datetime.now():%H:%M:%S} ' + json.dumps(pick(badge.status(), args.field), ensure_ascii=False), flush=True)
            deadline = time.monotonic() + args.interval
            while time.monotonic() < deadline:
                badge.keep_alive()
                time.sleep(min(1, max(0, deadline - time.monotonic())))
        except (OSError, TimeoutError, ValueError) as exc:
            print(f'{datetime.now():%H:%M:%S} disconnected: {exc}', flush=True)
            badge.port.close()
            badge = None


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--port', help='explicit port, e.g. /dev/cu.usbmodem3101 or COM3')
    sub = parser.add_subparsers(dest='command', required=True)
    w = sub.add_parser('watch', help='print status fields at an interval and reconnect after replugs')
    w.add_argument('--interval', type=float, default=30)
    w.add_argument('--field', action='append', default=None,
                   help='dotted status field; repeatable (default: battery_mv and charge)')
    log = sub.add_parser('log', help='print the on-board battery and reset log')
    log.add_argument('--json', action='store_true')
    log.add_argument('--clear', action='store_true', help='erase the log after reading it')
    args = parser.parse_args()
    if args.command == 'watch':
        args.field = args.field or ['battery_mv', 'charge']
        try:
            watch(args)
        except KeyboardInterrupt:
            pass
        return
    badge = open_badge(args.port)
    if badge is None:
        sys.exit('No CABadge found. Connect a data cable or pass --port.')
    data = badge.telemetry()
    if args.json:
        print(json.dumps(data))
    else:
        print_log(data)
    if args.clear:
        badge.telemetry(clear=True)


if __name__ == '__main__':
    main()
