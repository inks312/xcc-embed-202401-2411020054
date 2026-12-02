"""串口链路：只由这一个线程打开端口、读行、写校时包。

上位机的另外两个线程（HTTP）只读取 Station 的快照、把校时请求塞进队列，
因此串口永远不会被两个线程同时读写，网页访问也不会重开设备或触发采样。
"""
from __future__ import annotations

import queue
import threading
import time

PROBE = b"\xff" * 6
"""六个 0xFF：任何位置都不合法，板端收到就立刻回到分组边界。"""


class SerialLink(threading.Thread):
    """后台串口线程；断线后每秒用同一个端口名重试，直到 stop()。"""

    def __init__(self, station, port, baud=115200, opener=None,
                 clock=time.time, retry=1.0, read_timeout=0.2):
        super().__init__(name="serial-link", daemon=True)
        self.station = station
        self.port = port
        self.baud = baud
        self._opener = opener or _open_serial
        self._clock = clock
        self._retry = retry
        self._read_timeout = read_timeout
        self._stop = threading.Event()
        self._sync_writes: queue.Queue[bytes] = queue.Queue()
        self._serial = None
        self._writes = 0

    # ---- 对外接口（HTTP 线程调用） -----------------------------------
    def request_sync(self, now: float | None = None) -> bool:
        """排队一次校时；已有事务在进行时拒绝，返回 False。"""
        packet = self.station.begin_sync(now)
        if packet is None:
            return False
        self._sync_writes.put(packet)
        return True

    def stop(self) -> None:
        self._stop.set()

    @property
    def bytes_written(self) -> int:
        return self._writes

    # ---- 线程主体 ----------------------------------------------------
    def run(self) -> None:
        while not self._stop.is_set():
            if self._serial is None and not self._connect():
                self._stop.wait(self._retry)
                continue
            self._pump_sync()
            if self._serial is None:
                continue
            try:
                line = self._serial.readline()  # 超时返回 b""
            except Exception as exc:  # 拔线、驱动复位、端口被抢占
                self._drop(f"串口读失败：{exc}")
                continue
            if line:
                self.station.on_line(line.decode("ascii", "replace"))
            self.station.tick()
        self._drop("已停止")

    def _connect(self) -> bool:
        try:
            self._serial = self._opener(self.port, self.baud, self._read_timeout)
        except Exception as exc:
            self.station.note_disconnected(f"打开 {self.port} 失败：{exc}")
            return False
        self.station.note_connected(self.port)
        print(f"[link] 已连接 {self.port} @ {self.baud}")
        return True

    def _drop(self, reason: str) -> None:
        if self._serial is not None:
            try:
                self._serial.close()
            except Exception:
                pass
            self._serial = None
            self.station.note_disconnected(reason)
            if "已停止" not in reason:
                print(f"[link] {reason}")

    def _pump_sync(self) -> None:
        while True:
            try:
                packet = self._sync_writes.get_nowait()
            except queue.Empty:
                return
            try:
                # 先补齐边界再发日期包：板端逐字节自同步，两个动作要连着发。
                self._serial.write(PROBE + packet)
                self._serial.flush()
                self._writes += 1
                print(f"[link] 已发送校时包 {packet.hex(' ')}")
            except Exception as exc:
                self.station.note_disconnected(f"串口写失败：{exc}")
                self._drop(f"串口写失败：{exc}")
                return


def _open_serial(port: str, baud: int, timeout: float):
    import serial  # 只有真正用到串口时才要求安装 pyserial
    return serial.Serial(port, baud, timeout=timeout)


def list_ports() -> list[dict]:
    import serial.tools.list_ports
    return [{"device": p.device, "description": p.description or ""}
            for p in serial.tools.list_ports.comports()]
