"""HTTP 服务：GET / 给页面，GET /api/data 读缓存，POST /api/sync 排队校时。

页面每秒拉一次 /api/data，服务端只回 Station 当前快照，从不因为一次网页访问
去开串口或触发新采样；POST 返回 202 只代表请求排进了队列。
"""
from __future__ import annotations

import json
import sys
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


class StationServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, address, station, page: bytes, request_sync):
        self.station = station
        self.page = page
        self.request_sync = request_sync
        super().__init__(address, Handler)

    @property
    def port(self) -> int:
        return self.server_address[1]

    def handle_error(self, request, client_address) -> None:
        """浏览器提前断开连接（刷新、关标签页）是常态，不该刷一屏回溯。"""
        if isinstance(sys.exc_info()[1], (ConnectionResetError, ConnectionAbortedError, BrokenPipeError)):
            return
        super().handle_error(request, client_address)


class Handler(BaseHTTPRequestHandler):
    server_version = "StationHTTP/1.0"
    protocol_version = "HTTP/1.1"

    def do_GET(self) -> None:  # noqa: N802（BaseHTTPRequestHandler 的命名约定）
        path = self.path.split("?", 1)[0]
        if path in ("/", "/index.html"):
            self._send(200, self.server.page, "text/html; charset=utf-8")
        elif path == "/api/data":
            self._send_json(200, self.server.station.snapshot())
        elif path == "/favicon.ico":
            self._send(204, b"", "image/x-icon")
        else:
            self._send_json(404, {"error": "not found", "path": path})

    def do_POST(self) -> None:  # noqa: N802
        path = self.path.split("?", 1)[0]
        if path != "/api/sync":
            self._send_json(404, {"error": "not found", "path": path})
            return
        if self.server.request_sync is None:
            # 没有串口就明确拒绝，绝不返回"成功"。
            self._send_json(503, {"queued": False,
                                  "detail": "未连接开发板，无法校时（请用 --port 指定串口）"})
            return
        queued = bool(self.server.request_sync())
        detail = ("已排队，等待开发板回复 TIME,OK" if queued
                  else "上一次校时还没有结论，请稍后再点")
        # 202 表示"已排队"，成功与否要看 /api/data 里的 sync.state。
        self._send_json(202, {"queued": queued, "detail": detail})

    # ---- 回包 --------------------------------------------------------
    def _send(self, code: int, body: bytes, content_type: str) -> None:
        self.send_response(code)
        self.send_header("Content-Type", content_type)
        self.send_header("Content-Length", str(len(body)))
        self.send_header("Cache-Control", "no-store")
        self.end_headers()
        if body:
            self.wfile.write(body)

    def _send_json(self, code: int, payload: dict) -> None:
        body = json.dumps(payload, ensure_ascii=False).encode("utf-8")
        self._send(code, body, "application/json; charset=utf-8")

    def log_request(self, code="-", size="-") -> None:
        stamp = time.strftime("%H:%M:%S")
        print(f"[http {stamp}] {self.command} {self.path} -> {code}")


def make_server(station, page: bytes, request_sync, bind="0.0.0.0", port=8765) -> StationServer:
    return StationServer((bind, port), station, page, request_sync)
