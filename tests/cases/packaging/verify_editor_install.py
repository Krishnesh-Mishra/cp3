"""Exercise the installer command with an isolated home and a recording Code CLI."""
import argparse
import os
from pathlib import Path
import subprocess
import tempfile


def verify(stage):
    windows = os.name == "nt"
    compiler = stage / "bin" / ("cp3c.exe" if windows else "cp3c")
    vsix, = (stage / "share" / "vscode").glob("cp3-vscode-*.vsix")
    version = vsix.stem.removeprefix("cp3-vscode-")
    with tempfile.TemporaryDirectory(prefix="CP3 editor test ") as tmp:
        home = Path(tmp)
        log = home / "record.txt"
        cli = home / ("code.cmd" if windows else "code")
        cli.write_text('@echo %* > "%USERPROFILE%\\record.txt"\n' if windows else
                       '#!/bin/sh\necho "$@" > "$HOME/record.txt"\n', encoding="ascii")
        cli.chmod(0o755)
        env = dict(os.environ, USERPROFILE=tmp, HOME=tmp, LOCALAPPDATA=tmp,
                   PATH=tmp + os.pathsep + os.environ["PATH"], CP3_ROOT=str(stage))
        command = [compiler, "editor-plugin", "install", "--editor", "code",
                   "--yes", "--vsix", vsix]
        for installed, expected in [(None, True), ("0.0.1", True),
                                    (version, False), ("999.0.0", False)]:
            if installed:
                (home / ".vscode" / "extensions" / ("cp3.cp3-vscode-" + installed)).mkdir(
                    parents=True)
            dry = subprocess.check_output([*command, "--dry-run"], env=env, cwd=home, text=True)
            if expected and str(cli) not in dry:
                raise RuntimeError("Recording CLI was not selected: " + dry)
            subprocess.run(command, env=env, cwd=home, check=True, timeout=30)
            assert log.exists() == expected, installed
            if expected:
                args = log.read_text()
                assert "--install-extension" in args and str(vsix) in args, args
                log.unlink()
        print("PASS: fresh install, upgrade, current version, newer version")


if __name__ == "__main__":
    parser = argparse.ArgumentParser()
    parser.add_argument("stage", type=Path)
    verify(parser.parse_args().stage.resolve())
