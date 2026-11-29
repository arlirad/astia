#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# Copyright (c) 2026 Arlirad

"""Throwaway HTTPS server for the Astia curl/TLS QEMU test.

Serves a directory over TLS with the certificates from
toolchain/tls/make-test-certs.sh.  It binds the QEMU user-net gateway address
in the guest, so the guest reaches it at https://10.0.2.2:PORT/.
"""

import argparse
import functools
import http.server
import ssl


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--root", required=True)
    parser.add_argument("--cert", required=True)
    parser.add_argument("--key", required=True)
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=0)
    args = parser.parse_args()

    context = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    context.minimum_version = ssl.TLSVersion.TLSv1_2
    context.load_cert_chain(args.cert, args.key)

    class Handler(http.server.SimpleHTTPRequestHandler):
        def log_message(self, *args):
            pass

    handler = functools.partial(Handler, directory=args.root)
    server = http.server.ThreadingHTTPServer((args.host, args.port), handler)
    server.socket = context.wrap_socket(server.socket, server_side=True)

    print(f"https-server: ready {args.host}:{server.server_port}", flush=True)
    server.serve_forever()


if __name__ == "__main__":
    main()
