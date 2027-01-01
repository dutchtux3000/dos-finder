"""Loopback peer shared by the host and NE2000 transport checks."""
import base64
import hashlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
import ssl
import struct
import zlib
import subprocess
import sys
import tempfile
from threading import Event, Thread


class Peer(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def receive(self):
        # The probe sends only short masked frames.
        opcode, size = self.rfile.read(2)
        assert size & 128 and size & 127 < 126
        mask = self.rfile.read(4)
        data = self.rfile.read(size & 127)
        return opcode, bytes(b ^ mask[i % 4] for i, b in enumerate(data))

    def text(self, line):
        data = (line + "\n").encode()
        assert len(data) < 126
        self.wfile.write(bytes([0x81, len(data)]) + data)

    def snapshot(self, url):
        def chunk(name, data):
            return (struct.pack(">I", len(data)) + name + data
                    + struct.pack(">I", zlib.crc32(name + data)))

        png = (b"\x89PNG\r\n\x1a\n"
               + chunk(b"IHDR", struct.pack(">IIBBBBB", 1, 1, 8, 2, 0, 0, 0))
               + chunk(b"IDAT", zlib.compress(b"\0\xff\0\0"))
               + chunk(b"IEND", b""))
        self.text("TITLE 7 Local test")
        self.text("HISTORY 7 0 0")
        self.text("SIZE 7 1 1 0")
        self.text(f"FRAME 7 png 1 1 {len(png)}")
        # A WebSocket ping can interrupt a fragmented binary message.
        self.wfile.write(b"\x02\x08" + png[:8] + b"\x89\x01!"
                         + bytes([0x80, len(png) - 8]) + png[8:])
        self.text("MAP 7 0")
        self.text("FOCUS 7 none")
        self.text("STATUS 7 0 " + url)
        assert self.receive() == (0x8A, b"!")

    def prp(self):
        for line in (b"FEATURES scroll", b"FORMATS png", b"PREFER format png",
                     b"PREFER quality 75", b"READY"):
            assert self.receive() == (0x81, line + b"\n")
        for line in ("SESSION local", "FEATURES scroll", "FORMATS png",
                     "PAGE 7 about:blank"):
            self.text(line)
        self.snapshot("about:blank")
        assert self.receive() == (0x81, b"NAV 7 /fixture\n")
        self.text("PING")
        assert self.receive() == (0x81, b"PONG\n")
        self.snapshot("/fixture")
        assert self.receive() == (0x81, b"QUIT\n")
        self.wfile.write(b"\x88\x02\x03\xe8")

    def do_GET(self):
        self.connection.settimeout(10)
        if self.path == "/stream":
            self.send_response(200)
            self.send_header("Content-Length", "2")
            self.end_headers()
            self.wfile.write(b"A")
            # A blocking HTTP client cannot finish this transfer.
            if self.server.replied.wait(10):
                self.wfile.write(b"B")
            self.close_connection = True
            return
        assert self.path == "/prp"
        key = self.headers["Sec-WebSocket-Key"] + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11"
        accept = base64.b64encode(hashlib.sha1(key.encode("ascii")).digest())
        self.send_response(101)
        self.send_header("Upgrade", "websocket")
        self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", accept.decode("ascii"))
        self.end_headers()
        self.close_connection = True
        first = self.receive()
        if first == (0x81, b"HELLO 1 1 1 1.0\n"):
            self.prp()
            return
        assert first == (0x81, b"READY\n")
        # Fragmented text with a control ping between frames, then binary.
        self.wfile.write(b"\x01\x02PI\x89\x01!\x80\x03NG\n\x82\x04\x00\xffAB")
        assert self.receive() == (0x8A, b"!")
        assert self.receive() == (0x81, b"PONG\n")
        self.server.replied.set()
        assert self.receive() == (0x81, b"QUIT\n")
        self.wfile.write(b"\x88\x02\x03\xe8")


def start_peer(port, cert=None, key=None):
    server = ThreadingHTTPServer(("127.0.0.1", port), Peer)
    server.replied = Event()
    if cert:
        context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        context.load_cert_chain(cert, key)
        server.socket = context.wrap_socket(server.socket, server_side=True)
    Thread(target=server.serve_forever, daemon=True).start()
    return server.server_port


if __name__ == "__main__":
    with tempfile.TemporaryDirectory() as tmp:
        cert = Path(tmp) / "server.pem"
        key = Path(tmp) / "key.pem"
        subprocess.run(["openssl", "req", "-new", "-x509", "-nodes", "-days", "1",
                        "-newkey", "rsa:2048", "-subj", "/CN=127.0.0.1",
                        "-addext", "subjectAltName=IP:127.0.0.1",
                        "-out", cert, "-keyout", key], check=True, stderr=subprocess.PIPE)
        plain = start_peer(0)
        secure = start_peer(0, cert, key)
        subprocess.run([sys.argv[1], str(plain), str(secure), cert], check=True, timeout=40)
