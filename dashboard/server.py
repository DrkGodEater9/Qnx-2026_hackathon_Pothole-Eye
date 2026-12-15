"""Pothole Eye dashboard server (runs on the PC, Python standard library only).

Listens for the UDP telemetry sent by the QNX services (or the PC simulator) and relays it to
the browser with Server-Sent Events.

    python3 dashboard/server.py [--udp 5005] [--http 8080]     then open http://localhost:8080
"""
import argparse, base64, http.server, json, pathlib, queue, socket, socketserver, threading

HERE = pathlib.Path(__file__).resolve().parent
CITY = HERE.parent / "data" / "city.json"
clients, lock = [], threading.Lock()
last = {}   # latest message per (type, car): a new browser starts from the current state


def broadcast(msg):
    data = ("data: " + json.dumps(msg) + "\n\n").encode()
    with lock:
        last[(msg.get("type"), msg.get("car"))] = data
        for q in list(clients):
            if q.qsize() < 200:
                q.put(data)


def udp_loop(port):
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 1 << 22)
    s.bind(("0.0.0.0", port))
    print(f"listening for UDP telemetry on :{port}")
    while True:
        pkt, addr = s.recvfrom(65535)
        head, _, binary = pkt.partition(b"\n")
        try:
            msg = json.loads(head)
        except ValueError:
            continue
        if binary:
            msg["img"] = base64.b64encode(binary).decode()
        msg["from"] = addr[0]
        broadcast(msg)


class Handler(http.server.BaseHTTPRequestHandler):
    def log_message(self, *args):   # keep the console quiet
        pass

    def do_GET(self):
        if self.path == "/events":
            self.send_response(200)
            self.send_header("Content-Type", "text/event-stream"); self.send_header("Cache-Control", "no-cache")
            self.end_headers()
            q = queue.Queue()
            with lock:
                for v in last.values():
                    q.put(v)
                clients.append(q)
            try:
                while True:
                    self.wfile.write(q.get()); self.wfile.flush()
            except (BrokenPipeError, ConnectionResetError):
                pass
            finally:
                with lock:
                    clients.remove(q)
            return
        if self.path == "/city.json":
            body, ctype = CITY.read_bytes(), "application/json"
        elif self.path in ("/", "/index.html"):
            body, ctype = (HERE / "static" / "index.html").read_bytes(), "text/html; charset=utf-8"
        else:
            self.send_error(404); return
        self.send_response(200); self.send_header("Content-Type", ctype); self.send_header("Content-Length", str(len(body)))
        self.end_headers(); self.wfile.write(body)


class Server(socketserver.ThreadingMixIn, http.server.HTTPServer):
    daemon_threads = True


if __name__ == "__main__":
    ap = argparse.ArgumentParser(description="Pothole Eye dashboard")
    ap.add_argument("--udp", type=int, default=5005, help="telemetry port")
    ap.add_argument("--http", type=int, default=8080, help="web port")
    a = ap.parse_args()
    threading.Thread(target=udp_loop, args=(a.udp,), daemon=True).start()
    print(f"dashboard at http://localhost:{a.http}")
    Server(("0.0.0.0", a.http), Handler).serve_forever()
