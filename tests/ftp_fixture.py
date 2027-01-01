"""Loopback-only FTP, FTPS, and HTTPS fixtures for the DOSBox Staging guest."""
from datetime import datetime, timezone
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from ipaddress import IPv4Address
from pathlib import Path
import ssl
import sys
from threading import Thread
from websocket_fixture import start_peer

from cryptography import x509
from cryptography.hazmat.primitives import hashes, serialization
from cryptography.x509.oid import NameOID

from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler, TLS_FTPHandler
from pyftpdlib.servers import FTPServer


class TimeZoneHandler(BaseHTTPRequestHandler):
    def do_HEAD(self):
        self.send_response(200)
        self.end_headers()


def timezone_https(directory):
    key_path = directory / "server.key"
    key = serialization.load_pem_private_key(key_path.read_bytes(), password=None)
    name = x509.Name([x509.NameAttribute(NameOID.COMMON_NAME, "10.0.2.2")])
    cert = (
        x509.CertificateBuilder()
        .subject_name(name)
        .issuer_name(name)
        .public_key(key.public_key())
        .serial_number(x509.random_serial_number())
        .not_valid_before(datetime(2026, 7, 14, 12, 0, tzinfo=timezone.utc))
        .not_valid_after(datetime(2026, 7, 14, 12, 30, tzinfo=timezone.utc))
        .add_extension(x509.BasicConstraints(ca=True, path_length=None), critical=True)
        .add_extension(
            x509.SubjectAlternativeName([x509.IPAddress(IPv4Address("10.0.2.2"))]),
            critical=False,
        )
        .sign(key, hashes.SHA256())
    )
    cert_path = directory / "guest" / "TZCERT.PEM"
    cert_path.write_bytes(cert.public_bytes(serialization.Encoding.PEM))
    https = ThreadingHTTPServer(("127.0.0.1", 21212), TimeZoneHandler)
    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.load_cert_chain(cert_path, key_path)
    https.socket = context.wrap_socket(https.socket, server_side=True)
    Thread(target=https.serve_forever, daemon=True).start()


def main():
    directory = Path(sys.argv[1])
    authorizer = DummyAuthorizer()
    authorizer.add_user("finder", "fixture", str(directory / "server"), perm="elradfmw")
    TLS_FTPHandler.authorizer = authorizer
    TLS_FTPHandler.certfile = str(directory / "server.pem")
    TLS_FTPHandler.keyfile = str(directory / "server.key")
    TLS_FTPHandler.tls_control_required = True
    TLS_FTPHandler.tls_data_required = True
    TLS_FTPHandler.passive_ports = range(21400, 21404)
    server = FTPServer(("127.0.0.1", 21210), TLS_FTPHandler)
    FTPHandler.authorizer = authorizer
    FTPHandler.passive_ports = range(21404, 21408)
    FTPServer(("127.0.0.1", 21211), FTPHandler, ioloop=server.ioloop)
    timezone_https(directory)
    start_peer(21213)
    start_peer(21214, directory / "server.pem", directory / "server.key")
    (directory / "server.ready").touch()
    server.serve_forever()


if __name__ == "__main__":
    main()
