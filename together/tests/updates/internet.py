#!/usr/bin/env python3
"""A small internet for the tests of the updater: GitHub, and the content server of OpenTTD with the place where its files lie. with-internet.sh runs it.

    internet.py <folder>

    <folder>/github/<tag>/<file>     the files of our releases; <folder>/github/latest holds the tag of the one that is marked as the latest
    <folder>/elsewhere/<file>        what others have on GitHub, found by the last part of its address
    <folder>/store/<file>            what the content server has, named as there; store.csv beside them says kind, number and checksum
    <folder>/faults                  one fault in a line, read anew at every request:  <how often> <what> <pattern of the address>
                                     404, 500   that answer         cut <n>     the connection ends after n bytes        stall <n>   nothing more comes after n bytes, for ever
                                     whole      it does not begin in the middle, but sends all        wrong   one byte is another one        slow <n>   n bytes in a second
                                     away       nobody is there; for the content server its address is content.openttd.org
    <folder>/log                     what was asked for, and behind SENT how many bytes of a file went out when that came to its end
"""
import csv, http.server, os, re, socketserver, ssl, struct, sys, threading, time

F = os.path.abspath(sys.argv[1])
LOCK = threading.Lock()
used = {}


def say(text):
    with LOCK: open(F + "/log", "a").write(text + "\n")


def fault(address):
    """Get the fault for an address, if there is one that was not used up."""
    with LOCK:
        for line in open(F + "/faults") if os.path.exists(F + "/faults") else ():
            m = re.match(r"(\d+) (404|500|cut \d+|stall \d+|whole|wrong|slow \d+|away) (.+)", line.strip())
            if m and re.search(m[3], address) and used.get(line, 0) < int(m[1]):
                used[line] = used.get(line, 0) + 1
                return m[2].split(" ")
    return [""]


class Web(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a): pass

    def answer(self, code, data=b"", **headers):
        self.send_response(code)
        for k, v in headers.items(): self.send_header(k.replace("_", "-"), v)
        self.send_header("Content-Length", len(data)); self.end_headers(); self.wfile.write(data)

    def give(self, path, what):
        """Send a file, or the rest of it."""
        if not os.path.exists(path): return self.answer(404, b"Not Found")
        size = os.path.getsize(path); start = 0
        m = re.fullmatch(r"bytes=(\d+)-", self.headers.get("Range", ""))
        if m and what[0] != "whole":
            start = int(m[1])
            if start >= size: return self.answer(416)
        self.send_response(206 if start else 200)
        if start: self.send_header("Content-Range", "bytes %d-%d/%d" % (start, size - 1, size))
        self.send_header("Content-Length", size - start); self.end_headers()
        left = int(what[1]) if what[0] in ("cut", "stall") else None
        with open(path, "rb") as f:
            f.seek(start)
            while data := f.read(1 << 18):
                if what[0] == "wrong": data = bytes([data[0] ^ 1]) + data[1:]; what = [""]
                if left is not None:
                    self.wfile.write(data[:left]); left -= len(data[:left])
                    if left == 0:
                        self.wfile.flush()
                        if what[0] == "stall": time.sleep(3600)
                        self.close_connection = True; self.connection.close(); return
                else: self.wfile.write(data)
                if what[0] == "slow": time.sleep(len(data) / int(what[1]))
        say("SENT %d %s" % (size - start, os.path.basename(path)))

    def do_GET(self):
        host = self.headers["Host"]; address = host + self.path.split("?")[0]; what = fault(address)
        say("GET %s %s%s" % (address, self.headers.get("Range", ""), " [" + " ".join(what) + "]" if what[0] else ""))
        if what[0] == "away": self.close_connection = True; return self.connection.close()
        if what[0] in ("404", "500"): return self.answer(int(what[0]), b"no")
        if address in ("github.com/robots.txt", "www.openttd.org/"): return self.answer(200, b"User-agent: *\n")          # as in the real one: www.openttd.org has no robots.txt
        if m := re.fullmatch(r"github\.com/([\w.-]+/[\w.-]+)/releases/latest/download/([\w.-]+)", address):
            tag = open(F + "/github/latest").read().strip()
            return self.answer(302, Location="https://github.com/%s/releases/download/%s/%s" % (m[1], tag, m[2]))
        if m := re.fullmatch(r"github\.com/([\w.-]+/[\w.-]+)/releases/download/([\w.-]+)/([\w.-]+)", address):
            return self.answer(302, Location="https://release-assets.githubusercontent.com/%s/%s/%s?sp=r&sig=abc%%3D" % (m[1], m[2], m[3]))
        if m := re.fullmatch(r"release-assets\.githubusercontent\.com/([\w.-]+)/([\w.-]+)/([\w.-]+)/([\w.-]+)", address):
            return self.give("%s/github/%s/%s" % (F, m[3], m[4]) if m[2] == "openttd-together" else "%s/elsewhere/%s" % (F, m[4]), what)
        if host == "bananas-cdn.openttd.org": return self.give(F + "/store/" + os.path.basename(self.path), what)
        self.answer(404, b"Not Found")

    def do_POST(self):
        address = self.headers["Host"] + self.path; what = fault(address); ids = self.rfile.read(int(self.headers["Content-Length"])).decode().split()
        say("POST %s %d%s" % (address, len(ids), " [" + " ".join(what) + "]" if what[0] else ""))
        if what[0] == "away": self.close_connection = True; return self.connection.close()
        if what[0] in ("404", "500"): return self.answer(int(what[0]), b"no")
        rows = {r["id"]: r for r in STORE}
        self.answer(200, "".join("%s,%s,%d,https://bananas-cdn.openttd.org/x/%s\n" % (i, rows[i]["type"], os.path.getsize(F + "/store/" + rows[i]["file"]), rows[i]["file"]) for i in ids if i in rows).encode())


class Content(socketserver.BaseRequestHandler):
    """The content server: says what it knows about each thing that is named by kind, number and checksum."""

    def handle(self):
        if fault("content.openttd.org")[0] == "away": say("CONTENT [away]"); return
        data = b""
        while more := self.request.recv(65536):
            data += more
            while len(data) >= 2 and len(data) >= (n := struct.unpack("<H", data[:2])[0]):
                packet, data = data[2:n], data[n:]
                if packet[0] != 3: say("CONTENT packet %d" % packet[0]); continue
                found = 0
                for i in range(packet[1]):
                    kind, number, md5 = struct.unpack("<BI16s", packet[2 + i * 21:2 + (i + 1) * 21])
                    for r in STORE:
                        if int(r["type"]) == kind and int(r["number"], 16) == number and r["md5"] == md5.hex():
                            found += 1
                            body = struct.pack("<BBII", 4, kind, int(r["id"]), os.path.getsize(F + "/store/" + r["file"])) + r["file"].encode() + b"\0" + b"1\0" + b"\0" + b"\0" + struct.pack("<I", number) + md5 + b"\0" + b"\0"
                            self.request.sendall(struct.pack("<H", len(body) + 2) + body)
                say("CONTENT asked for %d, has %d" % (packet[1], found))


class Server(socketserver.ThreadingMixIn, socketserver.TCPServer): allow_reuse_address = True; daemon_threads = True


class Quiet(http.server.ThreadingHTTPServer):
    daemon_threads = True

    def handle_error(self, *a): pass      # whoever breaks off a connection does so on purpose here


STORE = [dict(r, id=str(1000 + i)) for i, r in enumerate(csv.DictReader(open(F + "/store.csv")))]
web = Quiet(("127.0.0.1", 443), Web)
tls = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER); tls.load_cert_chain(F + "/tls/server.crt", F + "/tls/server.key")
web.socket = tls.wrap_socket(web.socket, server_side=True, do_handshake_on_connect=False)
threading.Thread(target=Server(("127.0.0.1", 3978), Content).serve_forever, daemon=True).start()
say("the internet is there"); web.serve_forever()
