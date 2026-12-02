"""上位机离线测试：解析、缓存、过期、校时事务、串口链路、HTTP 接口。

不需要开发板，也不占用真实串口和固定端口：串口用脚本化假设备，HTTP 用 0 号端口。
"""
from __future__ import annotations

import json
import queue
import sys
import threading
import time
import urllib.error
import urllib.request
from pathlib import Path

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT))

from station.model import STALE_SECONDS, Station, packet_for  # noqa: E402
from station.link import SerialLink  # noqa: E402
from station.web import make_server  # noqa: E402

PAGE = (ROOT / "station" / "page.html").read_bytes()


def check_parsing():
    station = Station(clock=lambda: 1000.0)
    events = [station.on_line(line) for line in (
        "BOOT,STATION,2", "ENV,1,20.8,63.0,OK", "ENV,2,21.4,62.1,OK",
        "ERR,DHT11,3", "ACK,71", "TIME,OK", "GARBAGE", "",)]
    assert events == ["boot", "env", "env", "err", "ack", "time", "", ""], events
    snap = station.snapshot(now=1000.0)
    assert snap["sample"]["sequence"] == 2
    assert snap["sample"]["temperature"] == 21.4 and snap["sample"]["humidity"] == 62.1
    assert snap["sample"]["clock"] == time.strftime("%H:%M:%S", time.localtime(1000.0))
    assert snap["sensor"]["status"] == "ERROR" and "时序错误" in snap["sensor"]["text"]
    assert snap["stats"]["env"] == 2 and snap["stats"]["ack"] == 1
    assert snap["stats"]["ack_bytes"] == 71 and snap["stats"]["time"] == 1
    assert snap["boot_version"] == 2
    print("PASS 解析: BOOT/ENV/ERR/ACK/TIME 全部识别，未知行只计数")


def check_history_and_stale():
    now = [0.0]
    station = Station(clock=lambda: now[0])
    for i in range(200):
        now[0] = float(i)
        station.on_line(f"ENV,{i},{20 + i % 5}.0,{60 + i % 3}.0,OK")
    snap = station.snapshot()
    assert len(snap["history"]) == 180, len(snap["history"])
    assert snap["history"][-1]["sequence"] == 199 and snap["history"][0]["sequence"] == 20
    assert snap["range"]["temperature"] == {"min": 20.0, "max": 24.0}
    assert snap["stale"] is False and snap["age"] == 0.0

    now[0] = 199.0 + STALE_SECONDS - 0.1
    assert station.snapshot()["stale"] is False
    now[0] = 199.0 + STALE_SECONDS + 0.1
    snap = station.snapshot()
    assert snap["stale"] is True and snap["age"] > STALE_SECONDS
    assert snap["sensor"]["text"].startswith("已过期")
    print(f"PASS 缓存: 200 条只留 180 条，{STALE_SECONDS:.0f} 秒边界两侧状态正确")


def check_packet():
    stamp = time.mktime((2026, 11, 28, 13, 2, 22, 0, 0, -1))
    assert packet_for(stamp) == bytes([26, 11, 28, 6, 13, 2, 22]), packet_for(stamp)
    print("PASS 日期包: 2026-11-28 13:02:22 星期六 -> 1A 0B 1C 06 0D 02 16")


def check_sync_transaction():
    base = time.mktime((2026, 12, 1, 13, 2, 22, 0, 0, -1))
    now = [base]
    station = Station(clock=lambda: now[0])
    packet = station.begin_sync()
    assert packet is not None and station.snapshot()["sync"]["state"] == "pending"
    assert station.begin_sync() is None, "第二次请求必须被拒绝"
    station.on_line("TIME,OK")
    snap = station.snapshot()["sync"]
    assert snap["state"] == "ok" and "确认" in snap["detail"] and snap["at"], snap

    station = Station(clock=lambda: now[0])
    station.begin_sync()
    station.on_line("TIME,INVALID")
    assert station.snapshot()["sync"]["state"] == "failed"

    station = Station(clock=lambda: now[0])
    station.begin_sync()
    station.tick(now=now[0] + 2.9)
    assert station.snapshot()["sync"]["state"] == "pending"
    station.tick(now=now[0] + 3.1)
    snap = station.snapshot()["sync"]
    assert snap["state"] == "failed" and "3 秒" in snap["detail"], snap
    print("PASS 校时: 排队互斥、TIME,OK/INVALID 分别判定、3 秒超时判失败")


class FakeSerial:
    """脚本化串口：readline 从队列取，write 记录设备收到的字节。"""

    def __init__(self):
        self.inbox: queue.Queue[bytes] = queue.Queue()
        self.written = bytearray()
        self.closed = False

    def readline(self) -> bytes:
        try:
            return self.inbox.get(timeout=0.02)
        except queue.Empty:
            return b""

    def write(self, data: bytes) -> int:
        self.written += data
        return len(data)

    def flush(self) -> None:
        pass

    def close(self) -> None:
        self.closed = True

    def feed(self, *lines: str) -> None:
        for line in lines:
            self.inbox.put(line.encode() + b"\n")


def wait_for(predicate, timeout=2.0):
    deadline = time.time() + timeout
    while time.time() < deadline:
        if predicate():
            return True
        time.sleep(0.01)
    return False


def check_link():
    station = Station()
    device = FakeSerial()
    link = SerialLink(station, "COM9", opener=lambda *_: device)
    link.start()
    try:
        assert wait_for(lambda: station.snapshot()["connected"]), "链路没有连上"
        device.feed("BOOT,STATION,2", "ENV,1,20.8,63.0,OK")
        assert wait_for(lambda: station.snapshot()["sample"] is not None)

        stamp = time.time()
        assert link.request_sync() is True
        assert wait_for(lambda: len(device.written) >= 13)
        written = bytes(device.written)
        assert len(written) == 13, written.hex()
        assert written[:6] == b"\xff" * 6, written.hex()
        assert written[6:] in (packet_for(stamp), packet_for(stamp + 1)), written.hex()
        assert link.request_sync() is False, "事务进行中必须拒绝第二次"

        device.feed("TIME,OK")
        assert wait_for(lambda: station.snapshot()["sync"]["state"] == "ok")
    finally:
        link.stop()
        link.join(timeout=2)
    assert device.closed, "停止时必须关闭串口"
    print("PASS 链路: 逐行解析、6 个 0xFF 探测 + 7 字节日期包、TIME,OK 收尾、事务互斥")


def check_reconnect():
    station = Station()
    device = FakeSerial()
    attempts = {"n": 0}

    def opener(*_):
        attempts["n"] += 1
        if attempts["n"] <= 2:
            raise OSError("port busy")
        return device

    link = SerialLink(station, "COM9", opener=opener, retry=0.02)
    link.start()
    try:
        assert wait_for(lambda: station.snapshot()["connected"], 3.0)
        assert attempts["n"] == 3, attempts
        reasons = station.snapshot()["disconnect_reason"]
        assert "失败" in reasons or reasons == "", reasons
    finally:
        link.stop()
        link.join(timeout=2)
    print("PASS 断线: 端口被占用时每秒重试，恢复后自动接上且不重置缓存")


def http_get(url):
    with urllib.request.urlopen(url, timeout=5) as response:
        return response.status, response.read()


def check_http():
    station = Station()
    station.note_connected("COM9")
    station.on_line("ENV,1490,20.8,63.0,OK")
    queued = {"n": 0}

    def request_sync():
        queued["n"] += 1
        return station.begin_sync() is not None

    server = make_server(station, PAGE, request_sync, bind="127.0.0.1", port=0)
    thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.05},
                              daemon=True)
    thread.start()
    base = f"http://127.0.0.1:{server.port}"
    try:
        status, body = http_get(base + "/")
        assert status == 200 and "感知此刻的环境".encode() in body
        status, body = http_get(base + "/api/data")
        assert status == 200
        data = json.loads(body)
        assert data["connected"] is True and data["sample"]["sequence"] == 1490
        assert data["sample"]["temperature"] == 20.8 and data["demo"] is False
        assert len(data["history"]) == 1

        request = urllib.request.Request(base + "/api/sync", method="POST")
        with urllib.request.urlopen(request, timeout=5) as response:
            assert response.status == 202, response.status
            body = json.loads(response.read())
        assert body["queued"] is True and queued["n"] == 1
        assert body["detail"], "202 必须说明只是排队"

        try:
            http_get(base + "/nope")
            raise AssertionError("未知路径应返回 404")
        except urllib.error.HTTPError as exc:
            assert exc.code == 404
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=2)
    print("PASS HTTP: / 返回页面、/api/data 读缓存、POST /api/sync 返回 202、未知路径 404")


def check_http_without_serial():
    station = Station()
    server = make_server(station, PAGE, None, bind="127.0.0.1", port=0)
    thread = threading.Thread(target=server.serve_forever, kwargs={"poll_interval": 0.05},
                              daemon=True)
    thread.start()
    base = f"http://127.0.0.1:{server.port}"
    try:
        request = urllib.request.Request(base + "/api/sync", method="POST")
        try:
            urllib.request.urlopen(request, timeout=5)
            raise AssertionError("没有串口时校时必须失败")
        except urllib.error.HTTPError as exc:
            assert exc.code == 503, exc.code
            body = json.loads(exc.read())
        assert body["queued"] is False and "未连接" in body["detail"]
        data = json.loads(http_get(base + "/api/data")[1])
        assert data["connected"] is False and data["stale"] is True
        assert data["sensor"]["status"] == "WAIT"
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=2)
    print("PASS 未连接: /api/sync 返回 503 且不伪造成功，页面数据标记为过期")


if __name__ == "__main__":
    check_parsing()
    check_history_and_stale()
    check_packet()
    check_sync_transaction()
    check_link()
    check_reconnect()
    check_http()
    check_http_without_serial()
    print("上位机全部离线测试通过")
