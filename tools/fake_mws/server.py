"""Fake ModWorkshop API for testing the updater offline.

Serves, from tools/fake_mws/data/mods.json:
  GET /mods/{id}          -> {"id", "name", "version", "changelog"}
  GET /mods/{id}/files    -> {"data": [ {id, name, version, desc, type, created_at, download_url, size} ]}
  GET /files/{name}       -> the zip at tools/fake_mws/data/files/{name}
Unknown mods return 404. Modes (set with --mode): normal, corrupt (zips are garbage), down (every request 500).
Run: python -I tools/fake_mws/server.py [--port 8765] [--mode normal]
"""
import argparse
import json
import os
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

DATA = os.path.join(os.path.dirname(os.path.abspath(__file__)), "data")


def load_mods():
    with open(os.path.join(DATA, "mods.json"), encoding="utf-8") as f:
        return json.load(f)


class Handler(BaseHTTPRequestHandler):
    mode = "normal"
    port = 8765

    def send(self, status, body, ctype="application/json"):
        if isinstance(body, str):
            body = body.encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.mode == "down":
            return self.send(500, '{"message":"down"}')
        parts = [p for p in self.path.split("?")[0].split("/") if p]
        mods = load_mods()
        if len(parts) == 2 and parts[0] == "files":
            path = os.path.join(DATA, "files", os.path.basename(parts[1]))
            if not os.path.isfile(path):
                return self.send(404, "{}")
            if self.mode == "corrupt":
                return self.send(200, b"this is not a zip" * 100, "application/zip")
            with open(path, "rb") as f:
                return self.send(200, f.read(), "application/zip")
        if len(parts) >= 2 and parts[0] == "mods" and parts[1] in mods:
            m = mods[parts[1]]
            if len(parts) == 2:
                return self.send(200, json.dumps({"id": int(parts[1]), "name": m["name"], "version": m["version"],
                                                  "changelog": m.get("changelog", "")}))
            if len(parts) == 3 and parts[2] == "files":
                files = []
                for i, f in enumerate(m["files"]):
                    size = os.path.getsize(os.path.join(DATA, "files", f["file"]))
                    files.append({"id": 1000 + i, "name": f["name"], "version": f["version"], "desc": f.get("desc", ""),
                                  "type": "zip", "created_at": f.get("created_at", "2026-12-15T00:00:00.000000Z"),
                                  "download_url": f"http://127.0.0.1:{self.port}/files/{f['file']}", "size": size})
                return self.send(200, json.dumps({"data": files}))
        return self.send(404, '{"message":"Not found"}')

    def log_message(self, fmt, *args):
        print("[fake_mws]", self.address_string(), fmt % args, flush=True)


if __name__ == "__main__":
    ap = argparse.ArgumentParser()
    ap.add_argument("--port", type=int, default=8765)
    ap.add_argument("--mode", choices=["normal", "corrupt", "down"], default="normal")
    a = ap.parse_args()
    Handler.mode, Handler.port = a.mode, a.port
    print(f"fake ModWorkshop on http://127.0.0.1:{a.port} mode={a.mode}", flush=True)
    ThreadingHTTPServer(("127.0.0.1", a.port), Handler).serve_forever()
