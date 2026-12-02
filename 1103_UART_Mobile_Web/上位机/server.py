"""环境监测站上位机入口。

    py server.py --list                 # 列出串口，确认开发板对应的 COM
    py server.py --port COM5            # 打开串口并启动 http://0.0.0.0:8765/
    py server.py --port COM5 --http-port 8765
    py server.py --no-serial            # 只看网页（串口未连接状态）
    py server.py --demo                 # 无板演示：模拟数据，页面会明示

板子通过 USART1 经板载 USB 串口桥连到电脑，电脑这一个进程同时负责：
读串口 → 解析 ENV/ERR/ACK/TIME → 缓存 → HTTP 给手机页面看。
"""
from __future__ import annotations

import argparse
from pathlib import Path
import signal
import socket
import sys
import time

from station.demo import DemoBoard
from station.link import SerialLink, list_ports
from station.model import Station
from station.web import make_server

PAGE = Path(__file__).resolve().parent / "station" / "page.html"


def lan_addresses() -> list[str]:
    """本机在局域网里的 IPv4 地址，用于给手机访问。"""
    found: list[str] = []
    try:
        probe = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        probe.connect(("8.8.8.8", 80))  # 不发包，只让内核选出口地址
        found.append(probe.getsockname()[0])
        probe.close()
    except OSError:
        pass
    try:
        for info in socket.getaddrinfo(socket.gethostname(), None, socket.AF_INET):
            address = info[4][0]
            if address not in found and not address.startswith("127."):
                found.append(address)
    except OSError:
        pass
    return found


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__,
                                     formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--list", action="store_true", help="列出串口后退出")
    parser.add_argument("--port", help="开发板串口，例如 COM5")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--http-port", type=int, default=8765)
    parser.add_argument("--bind", default="0.0.0.0", help="监听地址，0.0.0.0 才能被手机访问")
    parser.add_argument("--no-serial", action="store_true", help="不打开串口，只起网页")
    parser.add_argument("--demo", action="store_true", help="无板演示：生成模拟数据")
    parser.add_argument("--demo-period", type=float, default=2.0,
                        help="演示数据的生成间隔（秒），默认与板端采样一致")
    args = parser.parse_args()

    if args.list:
        ports = list_ports()
        if not ports:
            print("没有发现串口。请确认 USB 串口线已插好、CH340/STLink 驱动已安装。")
        for item in ports:
            print(f"{item['device']:<10} {item['description']}")
        return 0

    if not (args.no_serial or args.demo) and not args.port:
        parser.error("请用 --port 指定串口（可先 --list 查看），或加 --no-serial / --demo")

    page = PAGE.read_bytes()
    station = Station()
    link = demo = None
    request_sync = None

    if args.demo:
        demo = DemoBoard(station, period=args.demo_period)
        demo.start()
        request_sync = demo.request_sync
    elif not args.no_serial:
        link = SerialLink(station, args.port, args.baud)
        link.start()
        request_sync = link.request_sync

    server = make_server(station, page, request_sync, bind=args.bind, port=args.http_port)
    port = server.port
    print("环境监测站上位机已启动")
    print(f"  本机页面  http://127.0.0.1:{port}/")
    for address in lan_addresses():
        print(f"  手机页面  http://{address}:{port}/   （手机与电脑同一 Wi-Fi / 热点）")
    print(f"  串口      {args.port or '未打开'} @ {args.baud} 8N1"
          + ("（模拟数据）" if demo else ""))
    print("  按 Ctrl+C 停止")
    if args.bind not in ("0.0.0.0", "::"):
        print(f"  注意：--bind {args.bind} 只监听本机，手机访问不到")

    def shutdown(*_):
        raise KeyboardInterrupt

    for name in ("SIGINT", "SIGTERM"):
        try:
            signal.signal(getattr(signal, name), shutdown)
        except (AttributeError, ValueError):
            pass

    try:
        server.serve_forever(poll_interval=0.3)
    except KeyboardInterrupt:
        print("\n正在停止…")
    finally:
        server.shutdown()
        server.server_close()
        if link:
            link.stop()
            link.join(timeout=2)
        if demo:
            demo.stop()
    return 0


if __name__ == "__main__":
    sys.exit(main())
