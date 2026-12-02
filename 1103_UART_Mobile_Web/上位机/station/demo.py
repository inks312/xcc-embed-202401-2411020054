"""演示数据源：没有开发板时让页面可以演示，但绝不冒充实板结果。

页面会显示"模拟数据"横幅，报告里也必须把这类截图标注为模拟。
"""
from __future__ import annotations

import math
import random
import threading
import time

from .model import Station


class DemoBoard(threading.Thread):
    """每 2 秒喂一条 ENV，校时请求按板端时序回 TIME,OK。"""

    def __init__(self, station: Station, period: float = 2.0, clock=time.time):
        super().__init__(name="demo-board", daemon=True)
        self.station = station
        self.period = period
        self._clock = clock
        self._stop = threading.Event()
        self._sequence = 0
        self._temperature = 20.8
        self._humidity = 63.0
        station.demo = True
        station.note_connected("DEMO（模拟）")

    def request_sync(self) -> bool:
        """按真实时序：先排队，再等 0.25 秒回 TIME,OK。"""
        if self.station.begin_sync() is None:
            return False

        def reply() -> None:
            time.sleep(0.25)
            self.station.on_line("TIME,OK")

        threading.Thread(target=reply, daemon=True).start()
        return True

    def run(self) -> None:
        self.station.on_line("BOOT,STATION,2")
        while not self._stop.is_set():
            self._sequence += 1
            wave = math.sin(self._sequence / 6.0)
            self._temperature += wave * 0.35 + random.uniform(-0.2, 0.2)
            self._temperature = min(26.0, max(18.0, self._temperature))
            self._humidity += -wave * 1.1 + random.uniform(-0.6, 0.6)
            self._humidity = min(95.0, max(45.0, self._humidity))
            self.station.on_line(
                f"ENV,{self._sequence},{self._temperature:.1f},{self._humidity:.1f},OK")
            self.station.tick()
            self._stop.wait(self.period)

    def stop(self) -> None:
        self._stop.set()
