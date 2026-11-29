#!/usr/bin/env python3
"""A stand-in web site for the Browser's tests (net-test.sh): pages, a sign-in,
forms, an upload, files to save, cookies and errors, on 127.0.0.1.
Prints its port on the first line, then one line per request."""
import base64
import sys
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

USER, PASSWORD = "ada", 'lace "1815"'


class Site(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"

    def log_message(self, *args):
        pass

    def reply(self, code, body, ctype="text/html; charset=utf-8", headers=()):
        if isinstance(body, str):
            body = body.encode()
        self.send_response(code)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        for k, v in headers:
            self.send_header(k, v)
        self.end_headers()
        self.wfile.write(body)

    def handle_any(self, body=b""):
        path = self.path.split("?")[0]
        print(self.command, self.path, flush=True)
        h = self.headers
        if path == "/page":
            self.reply(200, "<title>Stand-in</title><h1>Hello</h1><p>A page.</p>")
        elif path == "/index":   # a page to try the app on by hand
            self.reply(200, "<title>Index</title><p><a href=/file.bin>a file</a> <a href=/private>private</a> "
                            "<a href=/page>a page</a></p><form action=/upload method=post enctype=multipart/form-data>"
                            "<input name=title value=hello><input type=file name=doc><input type=submit value=Send></form>")
        elif path == "/echo":   # what the browser sent
            self.reply(200, "\n".join([
                "method=" + self.command,
                "agent=" + h.get("User-Agent", ""),
                "referer=" + h.get("Referer", ""),
                "language=" + h.get("Accept-Language", ""),
                "cookie=" + h.get("Cookie", ""),
                "type=" + h.get("Content-Type", "").split(";")[0],
                "body=" + body.decode("utf-8", "replace"),
            ]), "text/plain; charset=utf-8")
        elif path == "/cookie":
            self.reply(200, "set", "text/plain", [("Set-Cookie", "session=abc123; Path=/")])
        elif path == "/redirect":
            self.reply(302, "", headers=[("Location", "/page")])
        elif path == "/loop":
            self.reply(302, "", headers=[("Location", "/loop")])
        elif path == "/private":
            want = "Basic " + base64.b64encode((USER + ":" + PASSWORD).encode()).decode()
            if h.get("Authorization") == want:
                self.reply(200, "<title>Private</title><p>Welcome, ada.</p>")
            else:
                self.reply(401, "<p>Sign in.</p>", headers=[("WWW-Authenticate", 'Basic realm="The vault"')])
        elif path == "/missing":
            self.reply(404, "<title>Lost</title><h1>No such page</h1><p>" + "The page you asked for is not here. " * 8 + "</p>")
        elif path == "/teapot":
            self.reply(418, "short")
        elif path == "/file.bin":
            self.reply(200, bytes(range(256)) * 400, "application/octet-stream")
        elif path == "/big":   # says it is 6 MB
            self.send_response(200)
            self.send_header("Content-Type", "application/octet-stream")
            self.send_header("Content-Length", str(6 * 1024 * 1024))
            self.end_headers()
            try:
                for _ in range(6 * 16):
                    self.wfile.write(b"\0" * 65536)
            except (BrokenPipeError, ConnectionResetError):
                pass
        elif path == "/upload":   # the parts of a multipart form, by name
            ctype = h.get("Content-Type", "")
            out = ["type=" + ctype.split(";")[0]]
            if "boundary=" in ctype:
                boundary = ("--" + ctype.split("boundary=")[1].strip('"')).encode()
                for part in body.split(boundary)[1:-1]:
                    head, _, data = part.partition(b"\r\n\r\n")
                    data = data[:-2]
                    head = head.decode("utf-8", "replace")
                    name = head.split('name="')[1].split('"')[0]
                    if 'filename="' in head:
                        out.append("file %s=%s (%d bytes) %r" % (name, head.split('filename="')[1].split('"')[0], len(data), data[:12]))
                    else:
                        out.append("field %s=%s" % (name, data.decode("utf-8", "replace")))
            self.reply(200, "\n".join(out), "text/plain; charset=utf-8")
        else:
            self.reply(404, "nothing here", "text/plain")

    def do_GET(self):
        self.handle_any()

    def do_POST(self):
        self.handle_any(self.rfile.read(int(self.headers.get("Content-Length", "0"))))


server = ThreadingHTTPServer(("127.0.0.1", 0), Site)
print(server.server_address[1], flush=True)
try:
    server.serve_forever()
except KeyboardInterrupt:
    sys.exit(0)
