"""Exercise the release resolver without external network access."""

import argparse
import hashlib
import io
import json
import os
import shutil
import subprocess
import tarfile
import tempfile
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlsplit


def archive(name, version, source, dependencies=None):
    metadata = {"formatVersion": 4, "name": name, "version": version,
                "type": "package", "main": "src/index.cp3", "native": [],
                "dependencies": dependencies or {}}
    buffer = io.BytesIO()
    with tarfile.open(fileobj=buffer, mode="w:gz") as pak:
        for path, text in (("cp3pak.json", json.dumps(metadata)), ("src/index.cp3", source)):
            data = text.encode()
            info = tarfile.TarInfo(path)
            info.size = len(data)
            pak.addfile(info, io.BytesIO(data))
    return buffer.getvalue()


def hash_of(data):
    return "sha256:" + hashlib.sha256(data).hexdigest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--cp3c", type=Path, required=True)
    cp3c = parser.parse_args().cp3c.resolve()
    second_id = "9007199254740993"
    one = archive("sdk", "1.0.0", "export function earlier(): i32 { return 1; }")
    two = archive("sdk", "2.0.0", "export function newer(): i32 { return 2; }")
    descriptor = {
        "name": "sdk", "requirement": "^1.0.0",
        "source": {"kind": "github-release", "repositoryId": "101",
                   "repository": "https://github.com/a/sdk"},
        "tested": {"version": "1.0.0", "tag": "v1.0.0", "asset": "sdk.cp3pak",
                   "integrity": hash_of(one)},
    }
    wrapper = archive("wrapper", "1.0.0",
                      'import { earlier } from "sdk";\nexport function first(): i32 { return earlier(); }',
                      {"sdk": descriptor})
    assets = {"a/sdk": ("101", "sdk", "1.0.0", one, False),
              "b/sdk": (second_id, "sdk", "2.0.0", two, False),
              "a/wrapper": ("303", "wrapper", "1.0.0", wrapper, False),
              "p/sdk": ("404", "sdk", "1.0.0", one, True)}

    class Api(BaseHTTPRequestHandler):
        def log_message(self, *_):
            pass

        def do_GET(self):
            parts = urlsplit(self.path).path.strip("/").split("/")
            payload = None
            if len(parts) >= 3 and parts[0] in ("repos", "assets"):
                key = "/".join(parts[1:3])
                repo = assets.get(key)
                if repo:
                    repo_id, name, version, data, private = repo
                    if parts[0] == "assets":
                        if private:
                            assert self.headers.get("Authorization") == "Bearer mock-token-for-test"
                            assert self.headers.get("Accept") == "application/octet-stream"
                        payload = data
                    elif len(parts) == 3:
                        payload = {"id": int(repo_id), "full_name": key, "private": private}
                    elif parts[3] == "releases":
                        release = {"tag_name": "v" + version, "draft": False, "prerelease": False,
                                   "assets": [{"name": name + ".cp3pak",
                                               "browser_download_url": base + "/assets/" + key,
                                               "url": base + "/assets/" + key}]}
                        payload = [release] if len(parts) == 4 else release
            if payload is None:
                self.send_error(404)
                return
            if not isinstance(payload, bytes):
                payload = json.dumps(payload).encode()
            self.send_response(200)
            self.send_header("Content-Length", str(len(payload)))
            self.end_headers()
            self.wfile.write(payload)

    server = ThreadingHTTPServer(("127.0.0.1", 0), Api)
    base = f"http://127.0.0.1:{server.server_port}"
    worker = threading.Thread(target=server.serve_forever, daemon=True)
    worker.start()
    env = dict(os.environ, CP3_GITHUB_API_URL=base, CP3_GITHUB_TOKEN="mock-token-for-test")
    scratch = Path.cwd() / "build"
    scratch.mkdir(exist_ok=True)

    def run(root, *command, error=None):
        result = subprocess.run([cp3c, *command], cwd=root, env=env, text=True,
                                capture_output=True, timeout=120)
        if error is None:
            assert result.returncode == 0, (command, result.stdout, result.stderr)
        else:
            assert result.returncode != 0 and error in result.stderr, (
                command, result.stdout, result.stderr)
        return result

    try:
        with tempfile.TemporaryDirectory(prefix="gh-", dir=scratch) as temp:
            root = Path(temp)
            (root / "src").mkdir()
            (root / "config").mkdir(parents=True, exist_ok=True)
            (root / "config/package.json").write_text('{"name":"app","version":"1.0.0","main":"src/index.cp3"}')
            (root / "src/index.cp3").write_text(
                'import { first } from "wrapper";\nimport { newer } from "sdk";\n'
                'const result = first() + newer();\n')
            run(root, "install", "https://github.com/a/wrapper")
            run(root, "install", "https://github.com/b/sdk", "--version", ">=2.0.0")
            run(root, "check")
            lock = json.loads((root / "config/lock.json").read_text())
            assert lock["root"]["dependencies"]["sdk"] == f"reference/G-{second_id}/sdk/2.0.0"
            assert (lock["packages"]["reference/G-303/wrapper/1.0.0"]["dependencies"]["sdk"]
                    == "reference/G-101/sdk/1.0.0")
            before = (root / "config/lock.json").read_bytes()
            run(root, "install", "https://github.com/p/sdk", "--name", "private-sdk", "--yes",
                error="private repository requires --reference or --embed")
            assert (root / "config/lock.json").read_bytes() == before
            run(root, "install", "https://github.com/p/sdk", "--name", "private-sdk", "--embed")
            assert (root / ".cp3/packages/embedded/private-sdk/1.0.0/cp3pak.json").is_file()
            shutil.rmtree(root / ".cp3/packages/reference")
            shutil.rmtree(root / ".cp3/cache/packages")
            run(root, "install")
            run(root, "check")
            before = (root / "config/lock.json").read_bytes()
            assets["b/sdk"] = (second_id, "sdk", "2.0.0",
                               archive("sdk", "2.0.0", "export function newer(): i32 { return 99; }"),
                               False)
            run(root, "install", "https://github.com/b/sdk", "--force", error="immutable package version")
            assert (root / "config/lock.json").read_bytes() == before

            author = root / "bundle-author"
            (author / "src").mkdir(parents=True)
            (author / "config").mkdir(parents=True, exist_ok=True)
            (author / "config/build.json").write_text(json.dumps({"bundleDependencies": True}))
            (author / "config/package.json").write_text(json.dumps({
                "name": "bundle", "version": "1.0.0", "type": "package",
            }), encoding="utf-8")
            (author / "src/index.cp3").write_text(
                'import { first } from "wrapper";\nexport function value(): i32 { return first(); }\n',
                encoding="utf-8")
            run(author, "install", "https://github.com/a/wrapper")
            run(author, "build")
            with tarfile.open(author / ".cp3/out/bundle.cp3pak") as published:
                manifests = [name for name in published.getnames() if name.endswith("cp3pak.json")]
                assert len(manifests) == 3, manifests
                assert all(not json.load(published.extractfile(name))["dependencies"] for name in manifests)
    finally:
        server.shutdown()
        server.server_close()
        worker.join()
    print("PASS scoped GitHub versions, transitive source identity, private embed, restore, immutability")


if __name__ == "__main__":
    main()
