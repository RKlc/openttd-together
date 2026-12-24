"""For test.sh: serves the pinned packages on 127.0.0.1:8099, with byte ranges as the real servers have.

Files in the folder given decide how it behaves: `cut-<name>` sends only half of that package, once; `bad-<name>` sends it
with one byte changed; `norange` answers every request from the start.
"""
import http.server, os, re, sys
SRC = ["/opt/px/pinned/gz", "/opt/px/downloads"]; HOW = sys.argv[1]
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def do_GET(self):
        n = os.path.basename(self.path); p = next((os.path.join(d, n) for d in SRC if os.path.isfile(os.path.join(d, n))), None)
        if not p: return self.send_error(404)
        b = bytearray(open(p, "rb").read()); size = len(b)
        if os.path.exists(HOW + "/bad-" + n): b[size // 2] ^= 1
        m = re.match(r"bytes=(\d+)-", self.headers.get("Range") or ""); at = int(m.group(1)) if m and not os.path.exists(HOW + "/norange") else 0
        if at >= size: self.send_response(416); self.send_header("Content-Range", "bytes */%d" % size); self.end_headers(); return
        self.send_response(206 if at else 200); self.send_header("Content-Length", str(size - at))
        if at: self.send_header("Content-Range", "bytes %d-%d/%d" % (at, size - 1, size))
        self.end_headers(); cut = HOW + "/cut-" + n
        if os.path.exists(cut): os.remove(cut); self.wfile.write(b[at:at + (size - at) // 2]); self.close_connection = True; self.connection.close(); return
        self.wfile.write(b[at:])
class S(http.server.ThreadingHTTPServer):
    def handle_error(self, *a): pass    # a client that was stopped on purpose
S(("127.0.0.1", 8099), H).serve_forever()
