"""macOS host integration test with a loopback, range-capable WebDAV origin."""
import http.server
import os
import re
import subprocess
import sys
import tempfile
import threading
import time

data = (bytes(range(251)) * 51000)[:6*(2**21)+971]
requests = []

class Origin(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def do_GET(self):
        m = re.fullmatch(r'bytes=(\d+)-(\d+)', self.headers.get('Range',''))
        if not m:
            return self.send_error(400)
        start, end = map(int, m.groups())
        assert 0 <= start <= end < len(data)
        requests.append((self.path, start, end))
        if self.path == '/short':
            end = min(end, start+384001)
        self.send_response(206)
        self.send_header('Content-Length', str(end-start+1))
        self.send_header('Content-Range', f'bytes {start}-{end}/{len(data)}')
        self.send_header('ETag', '"file-1"')
        self.end_headers()
        try:
            while start <= end:
                count = min(65536, end+1-start)
                self.wfile.write(data[start:start+count])
                start += count
                if start == 65536:
                    time.sleep(.55)
        except (ConnectionResetError, BrokenPipeError):
            self.close_connection = True

if __name__ == '__main__':
    with tempfile.TemporaryDirectory() as root, http.server.ThreadingHTTPServer(('127.0.0.1',0), Origin) as srv:
        threading.Thread(target=srv.serve_forever,daemon=True).start()
        env = dict(os.environ, KP_TEST_ROOT=root, KP_BASE=f'http://127.0.0.1:{srv.server_port}/')
        subprocess.run([sys.argv[1]],env=env,check=True,timeout=65)
        srv.shutdown()
        print('Requested ranges:',requests)
        assert [r for r in requests if r[0]=='/film']==[('/film',0,len(data)-1)]
