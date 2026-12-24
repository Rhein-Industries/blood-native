#!/usr/bin/env python3
"""Servers for the checks of the network, on this machine: HTTP, HTTPS with a certificate of our own,
one that knows only TLS 1.2, one whose certificate is for another name, a proxy, and IPv6.

Usage: server.py FOLDER    makes the certificates there with openssl, writes `ports` and serves until it is killed.
"""
import base64, hashlib, http.server, os, select, socket, socketserver, ssl, struct, subprocess, sys, threading, time

folder = sys.argv[1]
gone = 0  # connections that the other side closed while this one waited
proxied = []


def make(name, args):
    subprocess.run(["openssl", *args], check=True, cwd=folder, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


def certificates():
    make("ca", "req -x509 -newkey rsa:2048 -nodes -keyout ca.key -out ca.pem -days 2 -subj /CN=blood-native-check "
         "-addext basicConstraints=critical,CA:true".split())
    for name, alt in (("good", "DNS:localhost,IP:127.0.0.1,IP:::1"), ("other", "DNS:example.com")):
        with open(f"{folder}/{name}.ext", "w") as f:
            f.write(f"subjectAltName={alt}\n")
        make(name, f"req -newkey rsa:2048 -nodes -keyout {name}.key -out {name}.csr -subj /CN={name}".split())
        make(name, f"x509 -req -in {name}.csr -CA ca.pem -CAkey ca.key -CAcreateserial -out {name}.pem -days 2 -extfile {name}.ext".split())


class Web(http.server.BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def reply(self, status, body, *headers):
        body = body if isinstance(body, bytes) else body.encode()
        self.send_response(status)
        for k, v in headers:
            self.send_header(k, v)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        if self.command != "HEAD":
            self.wfile.write(body)

    def body(self):
        if self.headers.get("Transfer-Encoding") == "chunked":
            out = b""
            while n := int(self.rfile.readline(), 16):
                out += self.rfile.read(n)
                self.rfile.readline()
            self.rfile.readline()
            return out
        return self.rfile.read(int(self.headers.get("Content-Length") or 0))

    def do(self):
        global gone
        path, _, query = self.path.partition("?")
        if path == "/ws":
            return self.chat()
        sent = self.body()
        if path == "/hello":
            self.reply(200, "hello", ("X-Two", "a"), ("X-Two", "b"))
        elif path == "/echo":
            self.reply(200, f"{self.command} {self.path}\n{self.headers}".encode() + sent)
        elif path == "/tls":
            self.reply(200, self.connection.version() or "" if isinstance(self.connection, ssl.SSLSocket) else "none")
        elif path == "/size":
            self.reply(200, str(len(sent)))
        elif path == "/big":
            self.reply(200, b"x" * int(query))
        elif path == "/gone":
            self.reply(404, "not here")
        elif path == "/count":
            self.reply(200, f"{gone}")
        elif path == "/proxied":
            self.reply(200, " ".join(proxied))
        elif path == "/to":
            self.reply(302, "", ("Location", "/hello"), ("Set-Cookie", "a=1; Path=/"))
        elif path == "/cookie":
            self.reply(200, self.headers.get("Cookie") or "none")
        elif path == "/packed":
            import gzip
            self.reply(200, gzip.compress(b"hello"), ("Content-Encoding", "gzip"))
        elif path == "/cut":
            self.send_response(200)
            self.send_header("Content-Length", "100")
            self.end_headers()
            self.wfile.write(b"only this")
            self.close_connection = True
        elif path == "/drip":
            self.send_response(200)
            self.send_header("Transfer-Encoding", "chunked")
            self.end_headers()
            for i in range(5):
                self.wfile.write(b"2\r\n%d,\r\n" % i)
                time.sleep(0.05)
            self.wfile.write(b"0\r\n\r\n")
        elif path in ("/silent", "/endless"):
            try:
                if path == "/endless":
                    self.send_response(200)
                    self.send_header("Connection", "close")
                    self.end_headers()
                    while True:
                        self.wfile.write(b"x" * 65536)
                while self.connection.recv(1000):
                    pass
            except OSError:
                pass
            gone += 1
            self.close_connection = True
        else:
            self.reply(404, "")

    do_GET = do_POST = do_PUT = do_PATCH = do_DELETE = do_HEAD = do

    def frame(self, kind, data):
        n = len(data)
        head = struct.pack("!BB", 128 | kind, n) if n < 126 else struct.pack("!BBH", 128 | kind, 126, n) if n < 65536 else struct.pack("!BBQ", 128 | kind, 127, n)
        self.wfile.write(head + data)

    def chat(self):
        key = self.headers["Sec-WebSocket-Key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
        self.send_response(101)
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", base64.b64encode(hashlib.sha1(key.encode()).digest()).decode())
        if p := self.headers.get("Sec-WebSocket-Protocol"):
            self.send_header("Sec-WebSocket-Protocol", p.split(",")[0].strip())
        self.end_headers()
        self.close_connection = True
        while True:
            head = self.rfile.read(2)
            if len(head) < 2:
                return
            n = head[1] & 127
            if n == 126:
                n, = struct.unpack("!H", self.rfile.read(2))
            elif n == 127:
                n, = struct.unpack("!Q", self.rfile.read(8))
            mask = self.rfile.read(4)
            data = bytes(b ^ mask[i & 3] for i, b in enumerate(self.rfile.read(n)))
            kind = head[0] & 15
            if kind == 8:
                return self.frame(8, data)
            if data == b"close":
                self.frame(8, struct.pack("!H", 4001) + b"bye")
                self.rfile.read(2)
                return
            if data == b"cut":
                return
            if kind in (1, 2):
                self.frame(kind, data if n < 60000 else str(n).encode())


class Proxy(http.server.BaseHTTPRequestHandler):
    """Lets everything through, by CONNECT or with the whole address in the request, and notes it."""
    protocol_version = "HTTP/1.1"

    def log_message(self, *a):
        pass

    def do_CONNECT(self):
        if self.path.startswith("no."):
            return self.send_error(403)
        proxied.append(self.path)
        host, port = self.path.rsplit(":", 1)
        far = socket.create_connection((host.strip("[]"), int(port)))
        self.send_response(200)
        self.end_headers()
        self.carry(far)

    def do_GET(self):
        rest = self.path.split("://", 1)[1]
        host, _, path = rest.partition("/")
        proxied.append(host)
        name, port = host.rsplit(":", 1)
        far = socket.create_connection((name, int(port)))
        far.sendall(f"GET /{path} HTTP/1.1\r\nHost: {host}\r\nConnection: close\r\n\r\n".encode())
        self.carry(far)

    def carry(self, far):
        self.close_connection = True
        carry(self.connection, far)


def carry(near, far):
    while True:
        for s in select.select([near, far], [], [])[0]:
            data = s.recv(65536)
            if not data:
                return far.close()
            (far if s is near else near).sendall(data)


class Socks(socketserver.StreamRequestHandler):
    """SOCKS 5, which looks for the names itself. It wants the user `ada` with `p@w`."""
    rbufsize = 0

    def handle(self):
        ways = self.rfile.read(self.rfile.read(2)[1])
        if 2 not in ways:
            return self.wfile.write(b"\x05\xff")
        self.wfile.write(b"\x05\x02")
        self.rfile.read(1)
        user = self.rfile.read(self.rfile.read(1)[0])
        word = self.rfile.read(self.rfile.read(1)[0])
        if (user, word) != (b"ada", b"p@w"):
            return self.wfile.write(b"\x01\x01")
        self.wfile.write(b"\x01\x00")
        # Only a name, `5h`, and no address.
        if self.rfile.read(4) != b"\x05\x01\x00\x03":
            return self.wfile.write(b"\x05\x08\x00\x01" + bytes(6))
        self.rfile.read(self.rfile.read(1)[0])
        port = int.from_bytes(self.rfile.read(2), "big")
        far = socket.create_connection(("127.0.0.1", port))
        self.wfile.write(b"\x05\x00\x00\x01" + bytes(6))
        carry(self.connection, far)


class Modern(Web):
    """As most servers on the web: it would rather speak HTTP/2. Here that ends the talk."""
    def handle(self):
        if self.connection.selected_alpn_protocol() != "h2":
            super().handle()


class Lines(socketserver.StreamRequestHandler):
    """Sends each line back, and `bye` once the other side has said all."""
    def handle(self):
        for line in self.rfile:
            self.wfile.write(line)
        self.wfile.write(b"bye")


class Server(socketserver.ThreadingTCPServer):
    allow_reuse_address = True
    daemon_threads = True
    request_queue_size = 64

    def handle_error(self, *a):
        pass


class Server6(Server):
    address_family = socket.AF_INET6


def serve(what, cert=None, most=None, kind=Server, host="127.0.0.1", speaks=None):
    s = kind((host, 0), what)
    if cert:
        c = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        c.load_cert_chain(f"{folder}/{cert}.pem", f"{folder}/{cert}.key")
        if speaks:
            c.set_alpn_protocols(speaks)
        if most:
            c.maximum_version = most
        s.socket = c.wrap_socket(s.socket, server_side=True, do_handshake_on_connect=False)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return s.server_address[1]


certificates()
ports = {
    "HTTP": serve(Web), "TLS": serve(Web, "good"),
    "TLS12": serve(Web, "good", ssl.TLSVersion.TLSv1_2), "WRONG": serve(Web, "other"), "PROXY": serve(Proxy), "SOCKS": serve(Socks), "LINES": serve(Lines),
    "MODERN": serve(Modern, "good", speaks=["h2", "http/1.1"]),
}
try:
    ports["HTTP6"] = serve(Web, kind=Server6, host="::1")
except OSError:
    print("This machine has no IPv6: that is not checked.", flush=True)
with open(f"{folder}/ports.new", "w") as f:
    f.writelines(f"{k}={v}\n" for k, v in ports.items())
os.rename(f"{folder}/ports.new", f"{folder}/ports")
threading.Event().wait()
