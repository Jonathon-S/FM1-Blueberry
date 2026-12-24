#!/bin/bash
# SPDX-License-Identifier: GPL-3.0-only
set -eu
cd "$(dirname "$0")/../docs"
exec python3 - <<'PY'
import http.server
import subprocess

with http.server.ThreadingHTTPServer(('127.0.0.1', 0), http.server.SimpleHTTPRequestHandler) as server:
    url = f'http://127.0.0.1:{server.server_port}/'
    print(f'Blueberry Projects · {url}\nPress Control-C to close the local server.', flush=True)
    for browser in ('Google Chrome', 'Microsoft Edge'):
        if subprocess.run(['open', '-a', browser, url], stderr=subprocess.DEVNULL).returncode == 0:
            break
    else:
        print('Open the address above in desktop Chrome or Edge.')
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
PY
