"""上位机状态机：解析板端文本消息、缓存样本与历史、维护校时事务。

所有逻辑都在这一层，串口线程和 HTTP 线程只调用这里的方法，因此测试可以完全不
碰真实串口和网络，用注入的时钟验证 7 秒过期、180 样本上限与 3 秒校时截止。
"""
from __future__ import annotations

import threading
import time
from datetime import datetime

STALE_SECONDS = 7.0
HISTORY_LIMIT = 180
SYNC_DEADLINE = 3.0
SENSOR_ERRORS = {2: "测量超时", 3: "时序错误", 4: "校验和错误"}


def _stamp(now: float) -> str:
    return time.strftime("%Y-%m-%d %H:%M:%S", time.localtime(now))


def packet_for(now: float) -> bytes:
    """把电脑本地时间打包成板端要求的 7 字节日期包。"""
    local = datetime.fromtimestamp(now)
    if not 2000 <= local.year <= 2099:
        raise ValueError(f"电脑系统时间 {local.year} 年超出协议范围（2000–2099）")
    return bytes([
        local.year - 2000, local.month, local.day,
        local.isoweekday(), local.hour, local.minute, local.second,
    ])


class Station:
    """最新有效样本 + 历史 + 校时事务，线程安全。"""

    def __init__(self, clock=time.time, history_limit: int = HISTORY_LIMIT):
        self._clock = clock
        self._lock = threading.RLock()
        self.demo = False
        """演示模式标记：为 True 时页面会明示"模拟数据"，避免与实板结果混淆。"""
        self._history_limit = history_limit
        self._port = ""
        self._connected = False
        self._boot_version: int | None = None
        self._sample: dict | None = None
        self._history: list[dict] = []
        self._sensor_ok = False
        self._sensor_code: int | None = None
        self._ack_bytes = 0
        self._counts = {"env": 0, "err": 0, "ack": 0, "time": 0, "boot": 0, "unknown": 0}
        self._reconnects = 0
        self._disconnect_reason = ""
        self._sync = {"state": "idle", "requested": None, "finished": None, "detail": ""}
        self._started = self._clock()

    # ---- 连接状态 ----------------------------------------------------
    def note_connected(self, port: str) -> None:
        with self._lock:
            if self._port and self._port == port and not self._connected:
                self._reconnects += 1
            self._port, self._connected, self._disconnect_reason = port, True, ""

    def note_disconnected(self, reason: str) -> None:
        with self._lock:
            self._connected, self._disconnect_reason = False, reason

    # ---- 消息入口 ----------------------------------------------------
    def on_line(self, line: str, now: float | None = None) -> str:
        """吃一行板端文本，返回识别出的事件名（未知消息返回 ""）。"""
        now = self._clock() if now is None else now
        parts = line.strip().split(",")
        with self._lock:
            if parts[0] == "ENV" and len(parts) == 5:
                try:
                    sequence = int(parts[1])
                    temperature = float(parts[2])
                    humidity = float(parts[3])
                except ValueError:
                    self._counts["unknown"] += 1
                    return ""
                self._add_sample(sequence, temperature, humidity, now)
                return "env"
            if parts[0] == "ERR" and len(parts) == 3:
                self._counts["err"] += 1
                self._sensor_ok = False
                try:
                    self._sensor_code = int(parts[2])
                except ValueError:
                    self._sensor_code = None
                return "err"
            if parts[0] == "ACK" and len(parts) == 2:
                try:
                    value = int(parts[1])
                except ValueError:
                    self._counts["unknown"] += 1
                    return ""
                self._ack_bytes = value
                self._counts["ack"] += 1
                return "ack"
            if parts[0] == "TIME" and len(parts) == 2:
                self._counts["time"] += 1
                self._finish_sync(parts[1] == "OK", now)
                return "time"
            if parts[0] == "BOOT" and len(parts) == 3:
                self._counts["boot"] += 1
                try:
                    self._boot_version = int(parts[2])
                except ValueError:
                    self._boot_version = None
                return "boot"
            self._counts["unknown"] += 1
            return ""

    def _add_sample(self, sequence: int, temperature: float, humidity: float, now: float) -> None:
        sample = {
            "sequence": sequence,
            "temperature": temperature,
            "humidity": humidity,
            "received": now,
            "clock": time.strftime("%H:%M:%S", time.localtime(now)),
            "stamp": _stamp(now),
        }
        self._sample = sample
        self._sensor_ok = True
        self._sensor_code = None
        self._counts["env"] += 1
        self._history.append(sample)
        if len(self._history) > self._history_limit:
            del self._history[: len(self._history) - self._history_limit]

    # ---- 校时事务 ----------------------------------------------------
    def begin_sync(self, now: float | None = None) -> bytes | None:
        """排队一次校时；已有事务在进行时返回 None。"""
        now = self._clock() if now is None else now
        with self._lock:
            if self._sync["state"] == "pending":
                return None
            self._sync = {"state": "pending", "requested": now, "finished": None,
                          "detail": "已发出日期包，等待开发板回复 TIME,OK"}
            return packet_for(now)

    def tick(self, now: float | None = None) -> None:
        """主循环调用：事务超过 3 秒没有结论就判失败，绝不默认成功。"""
        now = self._clock() if now is None else now
        with self._lock:
            if self._sync["state"] != "pending":
                return
            if now - self._sync["requested"] > SYNC_DEADLINE:
                self._sync.update(state="failed", finished=now,
                                  detail="3 秒内没有收到 TIME,OK，校时失败")

    def _finish_sync(self, accepted: bool, now: float) -> None:
        if self._sync["state"] != "pending":
            return
        if accepted:
            self._sync.update(state="ok", finished=now, detail="开发板已确认校时成功")
        else:
            self._sync.update(state="failed", finished=now,
                              detail="开发板拒绝了日期包（TIME,INVALID）")

    # ---- 快照 --------------------------------------------------------
    def snapshot(self, now: float | None = None) -> dict:
        now = self._clock() if now is None else now
        with self._lock:
            sample = dict(self._sample) if self._sample else None
            age = None if sample is None else max(0.0, now - sample["received"])
            stale = age is None or age > STALE_SECONDS
            temperatures = [item["temperature"] for item in self._history]
            humidities = [item["humidity"] for item in self._history]
            if sample is None:
                sensor_status, sensor_text = "WAIT", "等待首个样本"
            else:
                sensor_status = "OK" if self._sensor_ok else "ERROR"
                sensor_text = ("测量正常" if self._sensor_ok else
                               "传感器异常：" + SENSOR_ERRORS.get(self._sensor_code or -1, "未知错误"))
            if stale and sample is not None:
                sensor_text = "已过期：" + sensor_text
            return {
                "demo": self.demo,
                "connected": self._connected,
                "port": self._port,
                "disconnect_reason": self._disconnect_reason,
                "boot_version": self._boot_version,
                "stale": stale,
                "stale_seconds": STALE_SECONDS,
                "age": None if age is None else round(age, 1),
                "sensor": {"status": sensor_status, "text": sensor_text,
                           "code": self._sensor_code},
                "sample": None if sample is None else {
                    "sequence": sample["sequence"],
                    "temperature": round(sample["temperature"], 1),
                    "humidity": round(sample["humidity"], 1),
                    "clock": sample["clock"],
                    "stamp": sample["stamp"],
                    "epoch": sample["received"],
                },
                "history": [
                    {"sequence": item["sequence"],
                     "temperature": round(item["temperature"], 1),
                     "humidity": round(item["humidity"], 1),
                     "clock": item["clock"]}
                    for item in self._history
                ],
                "history_limit": self._history_limit,
                "range": {
                    "temperature": {"min": round(min(temperatures), 1) if temperatures else None,
                                    "max": round(max(temperatures), 1) if temperatures else None},
                    "humidity": {"min": round(min(humidities), 1) if humidities else None,
                                 "max": round(max(humidities), 1) if humidities else None},
                },
                "sync": {
                    "state": self._sync["state"],
                    "at": None if self._sync["finished"] is None else _stamp(self._sync["finished"]),
                    "detail": self._sync["detail"],
                },
                "stats": dict(self._counts, ack_bytes=self._ack_bytes,
                              reconnects=self._reconnects),
                "server": {"started": _stamp(self._started),
                           "now": _stamp(now),
                           "uptime": round(now - self._started, 1)},
            }
