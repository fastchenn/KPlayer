"""Ephemeral loopback-only WebDAV fixture for AVFoundation."""
import base64
import io
import re
import sys
import wave
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

out = io.BytesIO()
with wave.open(out, "wb") as sound:
    sound.setparams((1, 2, 44100, 0, "NONE", ""))
    sound.writeframes(b"\0" * (44100 * 2 * 20))
media = out.getvalue()


class Handler(BaseHTTPRequestHandler):
    def authorized(self):
        if self.headers.get("Authorization") == "Basic " + base64.b64encode(b"test:fixture").decode():
            return True
        self.send_error(401)
        return False

    def do_PROPFIND(self):
        if not self.authorized():
            return
        if self.path != "/dav/" or self.headers.get("Depth") != "1":
            return self.send_error(400)
        self.rfile.read(int(self.headers["Content-Length"]))
        data = b'<d:multistatus xmlns:d="DAV:"><d:response><d:href>/dav/test.wav</d:href></d:response></d:multistatus>'
        self.send_response(207)
        self.send_header("Content-Type", "application/xml")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)

    def do_GET(self):
        if not self.authorized():
            return
        match = re.fullmatch(r"bytes=(\d+)-(\d*)", self.headers.get("Range", ""))
        if self.path != "/dav/test.wav" or not match:
            return self.send_error(400)
        start = int(match[1])
        end = min(int(match[2] or len(media)), len(media)-1)
        if start > end:
            return self.send_error(416)
        self.send_response(206)
        self.send_header("Content-Length", str(end-start+1))
        self.send_header("Content-Range", f"bytes {start}-{end}/{len(media)}")
        self.send_header("Content-Type", "audio/wav")
        self.send_header("Accept-Ranges", "bytes")
        self.end_headers()
        try:
            self.wfile.write(media[start:end+1])
        except (ConnectionResetError, BrokenPipeError):
            pass


with ThreadingHTTPServer(("127.0.0.1", 0), Handler) as server:
    Path(sys.argv[1]).write_text(str(server.server_port))
    server.serve_forever()
