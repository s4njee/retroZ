#!/usr/bin/env python3
"""Run the HTTPS tests against two loopback-only servers."""

import os
import socketserver
import ssl
import subprocess
import sys
import threading
from pathlib import Path


class Listener(socketserver.ThreadingTCPServer):
    daemon_threads = True

    def __init__(self, handler):
        super().__init__(("127.0.0.1", 0), handler)
        self.connected = threading.Event()

    @property
    def url(self):
        return f"https://127.0.0.1:{self.server_address[1]}/"


class UntrustedTLS(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.settimeout(3)
        self.server.connected.set()
        try:
            with self.server.context.wrap_socket(self.request, server_side=True) as connection:
                connection.sendall(b"HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok")
        except OSError:
            pass  # The client should reject the test certificate.


class StalledTLS(socketserver.BaseRequestHandler):
    def handle(self):
        self.request.settimeout(5)
        self.server.connected.set()
        try:
            while self.request.recv(4096):
                pass
        except OSError:
            pass


def main():
    fixtures = Path(__file__).parent / "data" / "https"
    with Listener(UntrustedTLS) as tls, Listener(StalledTLS) as stall:
        tls.context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        tls.context.load_cert_chain(fixtures / "localhost-cert.pem",
                                    fixtures / "localhost-key.pem")
        for server in (tls, stall):
            threading.Thread(target=server.serve_forever, daemon=True).start()
        env = dict(os.environ, RETROZ_TEST_UNTRUSTED_TLS=tls.url,
                   RETROZ_TEST_STALLED_TLS=stall.url, NO_PROXY="127.0.0.1",
                   no_proxy="127.0.0.1")
        try:
            result = subprocess.run([sys.argv[1], "--test-case=HTTPS:*"], env=env, timeout=20)
            if result.returncode != 0:
                return result.returncode
            if not tls.connected.is_set() or not stall.connected.is_set():
                print("Expected the client to connect to both local test servers", file=sys.stderr)
                return 1
            return 0
        finally:
            for server in (tls, stall):
                server.shutdown()


if __name__ == "__main__":
    sys.exit(main())
