"""Send the seven-byte clock packet and read the board's text telemetry replies.

The board answers in text lines (LF terminated): BOOT, ENV, ERR, ACK and TIME.
Do not keep a terminal assistant open on the same COM port while this runs.
"""
import argparse
import time
from datetime import datetime

PROBE = b"\xff" * 6
DEADLINE = 3.0


def packet(moment):
    """Pack a local datetime into the seven date bytes the board expects."""
    if not 2000 <= moment.year <= 2099:
        raise ValueError("Year must be between 2000 and 2099")
    return bytes((moment.year - 2000, moment.month, moment.day,
                  moment.isoweekday(), moment.hour, moment.minute, moment.second))


def hex_bytes(data):
    return " ".join(f"{value:02X}" for value in data)


class Reader:
    """Read LF terminated lines from a pyserial port, one byte at a time."""

    def __init__(self, port, clock=time.monotonic):
        self.port = port
        self.clock = clock
        self.buffer = bytearray()

    def line(self, deadline):
        """Return the next complete line, or None when the deadline passes."""
        while True:
            if self.buffer and b"\n" in self.buffer:
                head, _, tail = bytes(self.buffer).partition(b"\n")
                self.buffer = bytearray(tail)
                return head.decode("utf-8", "replace").strip()
            if self.clock() >= deadline:
                return None
            chunk = self.port.read(1)
            if chunk:
                self.buffer.extend(chunk)


def drain(reader, seconds):
    """Print whatever the board already sent before a sync transaction."""
    deadline = time.monotonic() + seconds
    while True:
        line = reader.line(deadline)
        if line is None:
            return
        print(f"  <- {line}")


def sync_once(reader, port, moment, timeout=DEADLINE):
    """Send probe + packet once and wait for the board's TIME verdict."""
    frame = packet(moment)
    sent = PROBE + frame
    start = time.monotonic()
    port.write(sent)
    port.flush()
    print(f"TX {hex_bytes(sent)}   (probe 6x FF + {hex_bytes(frame)})")

    deadline = start + timeout
    verdict = None
    acks = 0
    while True:
        line = reader.line(deadline)
        if line is None:
            break
        print(f"  <- {line}")
        if line.startswith("ACK"):
            acks += 1
        if line.startswith("TIME"):
            verdict = line
            break
    elapsed = time.monotonic() - start
    if verdict is None:
        print(f"没有在 {timeout:.0f} 秒内收到 TIME,OK / TIME,INVALID，校时不算成功")
        return False
    print(f"{verdict}  ({elapsed * 1000:.0f} ms, {acks} 条 ACK)")
    return verdict == "TIME,OK"


def main():
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("port", help="Board serial port, for example COM9")
    parser.add_argument("--at", type=datetime.fromisoformat,
                        help="Local time to send, YYYY-MM-DDTHH:MM:SS")
    parser.add_argument("--stress", type=int, nargs="?", const=40, default=0,
                        metavar="N", help="Repeat the transaction N times (default 40)")
    parser.add_argument("--listen", type=float, default=1.0,
                        help="Seconds to print existing telemetry before sending (default 1.0)")
    parser.add_argument("--dry-run", action="store_true", help="Print the frame and exit")
    args = parser.parse_args()

    moment = args.at or datetime.now().replace(microsecond=0)
    if args.dry_run:
        print(f"probe {hex_bytes(PROBE)}  packet {hex_bytes(packet(moment))}")
        return

    try:
        import serial
    except ImportError:
        parser.exit(2, "Install pyserial with: python -m pip install pyserial\n")

    count = args.stress or 1
    ok = 0
    with serial.Serial(args.port, 115200, timeout=0.05, write_timeout=1) as port:
        port.reset_input_buffer()
        reader = Reader(port)
        if args.listen > 0:
            print(f"监听 {args.listen:.1f} 秒的上报数据…")
            drain(reader, args.listen)
        for index in range(count):
            print(f"[{index + 1:02}/{count:02}] {moment:%Y-%m-%d %H:%M:%S}")
            if sync_once(reader, port, moment):
                ok += 1
            if index + 1 < count:
                moment = args.at or datetime.now().replace(microsecond=0)
                time.sleep(0.2)
    print(f"{ok}/{count} 次校时收到 TIME,OK。请对照 LCD 上的日期与时间。")
    if ok != count:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
