"""Shared JSON-RPC client, reporting, and response helpers for LSP checks."""

import json
import os
from pathlib import Path
import queue
import subprocess
import threading

REPO = str(Path(__file__).resolve().parents[5])

# -----------------------------------------------------------------------------
# JSON-RPC over stdio
# -----------------------------------------------------------------------------

class Session:
    def __init__(self, cp3c, cwd):
        self.proc = subprocess.Popen(
            [cp3c, "lsp"],
            stdin=subprocess.PIPE,
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            cwd=cwd,
        )
        self.inbox = queue.Queue()
        self.transcript = []
        self.notifications = []
        self.stderr_lines = []
        self.next_id = 1
        self.reader = threading.Thread(target=self._read_loop, daemon=True)
        self.reader.start()
        self.err_reader = threading.Thread(target=self._read_stderr, daemon=True)
        self.err_reader.start()

    def _read_stderr(self):
        for line in self.proc.stderr:
            self.stderr_lines.append(line.decode("utf-8", "replace"))

    def _read_loop(self):
        stream = self.proc.stdout
        try:
            while True:
                line = stream.readline()
                if not line:
                    return
                length = None
                while line not in (b"\r\n", b"\n"):
                    if line.lower().startswith(b"content-length:"):
                        length = int(line.split(b":", 1)[1].strip())
                    line = stream.readline()
                    if not line:
                        return
                if length is None:
                    self.inbox.put(("fatal", "frame without Content-Length"))
                    return
                body = stream.read(length)
                if len(body) != length:
                    self.inbox.put(("fatal", "short frame body"))
                    return
                self.transcript.append(("recv", body))
                message = json.loads(body.decode("utf-8"))
                if "id" in message and ("result" in message or "error" in message):
                    self.inbox.put(("response", message))
                else:
                    self.inbox.put(("notification", message))
        except Exception as exc:  # pragma: no cover - diagnostic path
            self.inbox.put(("fatal", "reader failed: %s" % exc))

    def _send(self, message):
        payload = json.dumps(message, separators=(",", ":")).encode("utf-8")
        self.transcript.append(("sent", payload))
        self.proc.stdin.write(b"Content-Length: %d\r\n\r\n" % len(payload))
        self.proc.stdin.write(payload)
        self.proc.stdin.flush()

    def notify(self, method, params):
        self._send({"jsonrpc": "2.0", "method": method, "params": params})

    def request(self, method, params, timeout=60.0):
        request_id = self.next_id
        self.next_id += 1
        self._send({
            "jsonrpc": "2.0",
            "id": request_id,
            "method": method,
            "params": params,
        })
        while True:
            try:
                kind, message = self.inbox.get(timeout=timeout)
            except queue.Empty:
                raise RuntimeError(
                    "timeout waiting for %s (id %d)" % (method, request_id))
            if kind == "notification":
                self.notifications.append(message)
                continue
            if kind != "response":
                raise RuntimeError(
                    "protocol failure while waiting for %s: %r" % (method, message))
            if message.get("id") != request_id:
                raise RuntimeError(
                    "out-of-order response: expected id %d, got %r"
                    % (request_id, message.get("id")))
            return message

    def shutdown(self):
        response = self.request("shutdown", None)
        self.notify("exit", None)
        try:
            code = self.proc.wait(timeout=30)
        except subprocess.TimeoutExpired:
            self.proc.kill()
            code = None
        self.reader.join(timeout=5)
        self.err_reader.join(timeout=5)
        return response, code


# -----------------------------------------------------------------------------
# Small helpers
# -----------------------------------------------------------------------------

class Report:
    def __init__(self, path):
        self.path = path
        self.lines = []
        self.passed = 0
        self.failed = 0

    def check(self, name, ok, detail=""):
        if ok:
            self.passed += 1
            line = "PASS " + name
        else:
            self.failed += 1
            line = "FAIL " + name
            if detail:
                line += "  [" + str(detail)[:300] + "]"
        print(line)
        self.lines.append(line)

    def finish(self):
        total = self.passed + self.failed
        summary = "RESULT: %d/%d passed, %d failed" % (
            self.passed, total, self.failed)
        print(summary)
        self.lines.append(summary)
        with open(self.path, "w", encoding="utf-8", newline="\n") as handle:
            handle.write("\n".join(self.lines) + "\n")
        return self.failed == 0


def file_uri(path):
    return "file:///" + path.replace("\\", "/").lstrip("/")


def position(text, needle, offset=0, occurrence=0):
    index = -1
    for _ in range(occurrence + 1):
        index = text.find(needle, index + 1)
        if index < 0:
            raise RuntimeError("fixture needle not found: %r" % needle)
    index += offset
    line = text.count("\n", 0, index)
    start = text.rfind("\n", 0, index) + 1
    return {"line": line, "character": index - start}


def write_fixture(work, name, text):
    path = os.path.join(work, name)
    with open(path, "wb") as handle:
        handle.write(text.encode("utf-8"))
    return path


def labels(items):
    return [item.get("label", "") for item in items or []]


def diagnostics_for(session, uri):
    matches = [notification.get("params", {}).get("diagnostics", [])
               for notification in session.notifications
               if notification.get("method") == "textDocument/publishDiagnostics"
               and notification.get("params", {}).get("uri") == uri]
    return matches[-1] if matches else None


def completion_items(response):
    result = response.get("result")
    if not isinstance(result, dict):
        return None
    items = result.get("items")
    return items if isinstance(items, list) else None


def hover_value(response):
    result = response.get("result")
    if not isinstance(result, dict):
        return ""
    contents = result.get("contents")
    if isinstance(contents, dict):
        return contents.get("value", "")
    return ""


def item_documentation(item):
    """The documentation text of one completion item ("" when it has none)."""
    if not isinstance(item, dict):
        return ""
    documentation = item.get("documentation")
    if isinstance(documentation, dict):
        value = documentation.get("value")
        return value if isinstance(value, str) else ""
    if isinstance(documentation, str):
        return documentation
    return ""


def signature_documentation(response):
    """The documentation of the first signature of a signature-help answer."""
    result = response.get("result")
    if not isinstance(result, dict):
        return ""
    signatures = result.get("signatures")
    if not isinstance(signatures, list) or not signatures:
        return ""
    documentation = signatures[0].get("documentation")
    if isinstance(documentation, dict):
        value = documentation.get("value")
        return value if isinstance(value, str) else ""
    if isinstance(documentation, str):
        return documentation
    return ""


def locations(response):
    result = response.get("result")
    if result is None:
        return []
    if isinstance(result, list):
        return [item for item in result if isinstance(item, dict)]
    return []


def start_line(response, index=0):
    found = locations(response)
    if len(found) <= index:
        return None
    return found[index].get("range", {}).get("start")
