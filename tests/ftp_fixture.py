"""Loopback-only FTP and explicit FTPS fixtures for the DOSBox Staging guest."""
from pathlib import Path
import sys

from pyftpdlib.authorizers import DummyAuthorizer
from pyftpdlib.handlers import FTPHandler, TLS_FTPHandler
from pyftpdlib.servers import FTPServer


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
    (directory / "server.ready").touch()
    server.serve_forever()


if __name__ == "__main__":
    main()
