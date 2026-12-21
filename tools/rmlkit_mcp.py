import json
import subprocess
import sys
import time
import urllib.error
import urllib.request
from base64 import b64decode


class ToolError(RuntimeError):
    pass


class McpClient:
    def __init__(self, port, host="127.0.0.1"):
        self.url = f"http://{host}:{port}/mcp"
        self.next_id = 0

    def request(self, method, params=None):
        self.next_id += 1
        body = json.dumps({"jsonrpc": "2.0", "id": self.next_id, "method": method, "params": params or {}}).encode()
        headers = {"Content-Type": "application/json", "Accept": "application/json, text/event-stream"}
        with urllib.request.urlopen(urllib.request.Request(self.url, body, headers), timeout=600) as response:
            message = json.load(response)
        if "error" in message:
            raise ToolError(message["error"]["message"])
        return message["result"]

    def wait_until_ready(self, timeout=60):
        deadline = time.monotonic() + timeout
        while True:
            try:
                return self.request("initialize", {"protocolVersion": "2025-06-18", "capabilities": {}, "clientInfo": {"name": "rmlkit_mcp", "version": "1"}})
            except (urllib.error.URLError, ConnectionError):
                if time.monotonic() > deadline:
                    raise
                time.sleep(0.2)

    def tools(self):
        return self.request("tools/list")["tools"]

    def call(self, name, **arguments):
        result = self.request("tools/call", {"name": name, "arguments": arguments})
        content = result["content"][0]
        if result.get("isError"):
            raise ToolError(f"{name}: {content['text']}")
        if content["type"] == "image":
            return b64decode(content["data"])
        return content["text"]

    def __getattr__(self, name):
        return lambda **arguments: self.call(name, **arguments)

    def screenshot(self, path):
        with open(path, "wb") as file:
            file.write(self.call("ui_screenshot"))


def launch(command, port, env=None):
    process = subprocess.Popen([*command, f"--mcp={port}"], env=env)
    client = McpClient(port)
    client.wait_until_ready()
    return process, client


def main():
    if len(sys.argv) < 3:
        sys.exit("usage: rmlkit_mcp.py <port> <tool> [json arguments]")
    client = McpClient(int(sys.argv[1]))
    arguments = json.loads(sys.argv[3]) if len(sys.argv) > 3 else {}
    if sys.argv[2] == "list":
        for tool in client.tools():
            print(f"{tool['name']}: {tool['description']}")
        return
    result = client.call(sys.argv[2], **arguments)
    if isinstance(result, bytes):
        sys.stdout.buffer.write(result)
        return
    print(result)


if __name__ == "__main__":
    main()
