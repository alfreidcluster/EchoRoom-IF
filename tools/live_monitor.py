#!/usr/bin/env python3
"""
EchoRoom Local Live Sensor Web Monitor
Reads /dev/ttyUSB0 at 115200 baud (without resetting ESP32) and serves a live
real-time HTML dashboard at http://127.0.0.1:8765 using Server-Sent Events.

Note: Stop this script (Ctrl+C) before running `arduino-cli upload` so the
serial port isn't busy during flashing.
"""

import fcntl
import http.server
import json
import os
import queue
import select
import socketserver
import struct
import sys
import termios
import threading
import time
from pathlib import Path

SERIAL_PORT = os.environ.get("ECHOROOM_PORT", "/dev/ttyUSB0")
HTTP_HOST = "127.0.0.1"
HTTP_PORT = int(os.environ.get("ECHOROOM_HTTP_PORT", "8765"))
HTML_PATH = Path(__file__).resolve().parent / "monitor.html"

state_lock = threading.Lock()
latest_state = {
    "connected": False,
    "port": SERIAL_PORT,
    "last_update_ts": None,
    "data": None,
    "recent_logs": [],
}
subscribers = set()
subscribers_lock = threading.Lock()


def broadcast(event_obj: dict) -> None:
    msg = f"data: {json.dumps(event_obj)}\n\n".encode("utf-8")
    with subscribers_lock:
        dead = []
        for q in subscribers:
            try:
                q.put_nowait(msg)
            except queue.Full:
                dead.append(q)
        for q in dead:
            subscribers.discard(q)


def open_serial_non_reset(port: str) -> int:
    fd = os.open(port, os.O_RDWR | os.O_NOCTTY | os.O_NONBLOCK)
    attrs = termios.tcgetattr(fd)
    attrs[0] = 0
    attrs[1] = 0
    attrs[2] = (attrs[2] & ~termios.HUPCL) | termios.CS8 | termios.CREAD | termios.CLOCAL
    attrs[3] = 0
    attrs[4] = termios.B115200
    attrs[5] = termios.B115200
    termios.tcsetattr(fd, termios.TCSANOW, attrs)
    # Deassert DTR & RTS so CP2102 never holds ESP32 in reset
    fcntl.ioctl(fd, 0x5417, struct.pack("I", 0x002 | 0x004))
    termios.tcflush(fd, termios.TCIFLUSH)
    return fd


def serial_reader_loop() -> None:
    fd = None
    line_buf = ""
    while True:
        if fd is None:
            try:
                fd = open_serial_non_reset(SERIAL_PORT)
                with state_lock:
                    latest_state["connected"] = True
                broadcast({"type": "status", "connected": True, "port": SERIAL_PORT})
            except OSError:
                with state_lock:
                    latest_state["connected"] = False
                broadcast({"type": "status", "connected": False, "port": SERIAL_PORT})
                time.sleep(1.5)
                continue

        try:
            r, _, _ = select.select([fd], [], [], 0.25)
            if not r:
                continue
            chunk = os.read(fd, 4096)
            if not chunk:
                raise OSError("EOF on serial port")
            line_buf += chunk.decode("utf-8", errors="replace")
            while "\n" in line_buf:
                raw_line, line_buf = line_buf.split("\n", 1)
                line = raw_line.strip()
                if not line:
                    continue

                if line.startswith("[LIVE_JSON] "):
                    json_str = line[len("[LIVE_JSON] "):].strip()
                    try:
                        parsed = json.loads(json_str)
                        now_ts = time.time()
                        with state_lock:
                            latest_state["data"] = parsed
                            latest_state["last_update_ts"] = now_ts
                        broadcast({"type": "sensor", "ts": now_ts, "data": parsed})
                    except json.JSONDecodeError:
                        pass
                else:
                    # Ignore noisy boot ROM bytes
                    if "\ufffd" not in line:
                        with state_lock:
                            logs = latest_state["recent_logs"]
                            logs.append(line)
                            if len(logs) > 60:
                                del logs[:-60]
                        broadcast({"type": "log", "line": line})
        except OSError:
            if fd is not None:
                try:
                    os.close(fd)
                except OSError:
                    pass
                fd = None
            with state_lock:
                latest_state["connected"] = False
            broadcast({"type": "status", "connected": False, "port": SERIAL_PORT})
            time.sleep(1.0)


class MonitorHandler(http.server.BaseHTTPRequestHandler):
    def log_message(self, fmt, *args):
        return  # Keep terminal clean

    def do_GET(self):
        if self.path in ("/", "/index.html"):
            content = HTML_PATH.read_bytes()
            self.send_response(200)
            self.send_header("Content-Type", "text/html; charset=utf-8")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(content)))
            self.end_headers()
            self.wfile.write(content)
            return

        if self.path == "/api/state":
            with state_lock:
                body = json.dumps(latest_state).encode("utf-8")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Cache-Control", "no-store")
            self.send_header("Content-Length", str(len(body)))
            self.end_headers()
            self.wfile.write(body)
            return

        if self.path == "/events":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream")
            self.send_header("Cache-Control", "no-cache")
            self.send_header("Connection", "keep-alive")
            self.end_headers()

            q = queue.Queue(maxsize=100)
            with subscribers_lock:
                subscribers.add(q)

            try:
                with state_lock:
                    snapshot = dict(latest_state)
                init_msg = f"data: {json.dumps({'type': 'init', 'state': snapshot})}\n\n".encode("utf-8")
                self.wfile.write(init_msg)
                self.wfile.flush()

                while True:
                    try:
                        msg = q.get(timeout=15.0)
                        self.wfile.write(msg)
                        self.wfile.flush()
                    except queue.Empty:
                        self.wfile.write(b": keepalive\n\n")
                        self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError, OSError):
                pass
            finally:
                with subscribers_lock:
                    subscribers.discard(q)
            return

        self.send_error(404)


class ThreadedHTTPServer(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True
    allow_reuse_address = True


def main() -> None:
    t = threading.Thread(target=serial_reader_loop, daemon=True)
    t.start()
    server = ThreadedHTTPServer((HTTP_HOST, HTTP_PORT), MonitorHandler)
    print(f"EchoRoom Live Monitor running at http://{HTTP_HOST}:{HTTP_PORT} (reading {SERIAL_PORT})")
    sys.stdout.flush()
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        print("\nStopping EchoRoom Live Monitor.")


if __name__ == "__main__":
    main()
