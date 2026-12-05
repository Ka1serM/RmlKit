#! Serves a web build on 127.0.0.1 with the headers that threads need, each .br file in place of its file, and /rpc from the app's server on port 9080: python3 tools/serve_web.py <build>/<app folder> [port]
import functools
import http.server
import os
import socket
import sys
import threading

RPC_PATH = "/rpc"
RPC_PORT = 9080


def pump(source: socket.socket, target: socket.socket):
    try:
        while data := source.recv(65536):
            target.sendall(data)
    except OSError:
        pass
    finally:
        for end in (source, target):
            try:
                end.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass


class Handler(http.server.SimpleHTTPRequestHandler):
    def end_headers(self):
        self.send_header("Cross-Origin-Opener-Policy", "same-origin")
        self.send_header("Cross-Origin-Embedder-Policy", "require-corp")
        self.send_header("Cache-Control", "no-cache")
        super().end_headers()

    def do_GET(self):
        if self.path.split("?")[0] == RPC_PATH and self.headers.get("Upgrade", "").lower() == "websocket":
            return self.proxy()
        super().do_GET()

    #! Passes the WebSocket to the server as it is, so the page reaches it at the same path as on the site.
    def proxy(self):
        try:
            upstream = socket.create_connection(("127.0.0.1", RPC_PORT))
        except OSError:
            return self.send_error(502, f"The server on port {RPC_PORT} does not answer.")
        request = f"{self.command} {self.path} {self.request_version}\r\n" + "".join(f"{name}: {value}\r\n" for name, value in self.headers.items()) + "\r\n"
        upstream.sendall(request.encode("latin-1"))
        back = threading.Thread(target=pump, args=(upstream, self.connection), daemon=True)
        back.start()
        pump(self.connection, upstream)
        back.join()
        upstream.close()
        self.close_connection = True

    def send_head(self):
        if not os.path.exists(self.translate_path(self.path)): self.path = "/index.html"
        path = self.translate_path(self.path)
        if os.path.isdir(path): path = os.path.join(path, "index.html")
        if "br" not in self.headers.get("Accept-Encoding", "") or not os.path.isfile(path + ".br"): return super().send_head()
        file = open(path + ".br", "rb")
        self.send_response(200)
        self.send_header("Content-Type", self.guess_type(path))
        self.send_header("Content-Encoding", "br")
        self.send_header("Content-Length", str(os.fstat(file.fileno()).st_size))
        self.send_header("Vary", "Accept-Encoding")
        self.end_headers()
        return file


directory = sys.argv[1]
port = int(sys.argv[2]) if len(sys.argv) > 2 else 8080
server = http.server.ThreadingHTTPServer(("127.0.0.1", port), functools.partial(Handler, directory=directory))
print(f"Open http://127.0.0.1:{port}/", flush=True)
server.serve_forever()
