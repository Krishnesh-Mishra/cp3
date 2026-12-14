#!/usr/bin/env sh
# =============================================================================
# install.sh - per-user installer for the Linux cp3 tarball.
#
# The tarball contains cp3/ (the relocatable tree) and this script. Running it
# copies the tree to <prefix>/lib/cp3 and creates <prefix>/bin/cp3, which
# forwards to <prefix>/lib/cp3/bin/cp3. No root privileges are required with
# the default prefix ($HOME/.local).
#
# Usage:
#   ./install.sh
#   ./install.sh --prefix /opt/cp3 --force
# =============================================================================
set -eu

PREFIX=${PREFIX:-$HOME/.local}
FORCE=0
INSTALL_EDITOR=1

usage() {
    cat <<'EOF'
Usage: ./install.sh [--prefix <dir>] [--force] [--no-vscode]

  --prefix <dir>   installation prefix (default: $HOME/.local)
  --force          replace an existing installation
  --no-vscode      skip installing or updating the bundled VS Code extension
  -h, --help       show this help
EOF
}

while [ "$#" -gt 0 ]; do
    case "$1" in
        --prefix) PREFIX=$2; shift 2 ;;
        --force)  FORCE=1; shift ;;
        --no-vscode) INSTALL_EDITOR=0; shift ;;
        -h|--help) usage; exit 0 ;;
        *) echo "install.sh: unknown option '$1'" >&2; usage >&2; exit 2 ;;
    esac
done

SOURCE=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)/cp3
DEST="$PREFIX/lib/cp3"
WRAPPER="$PREFIX/bin/cp3"

[ -x "$SOURCE/bin/cp3c" ] || {
    echo "install.sh: missing '$SOURCE/bin/cp3c'; run this from the unpacked tarball" >&2
    exit 1
}

if [ -e "$DEST" ] && [ "$FORCE" -ne 1 ]; then
    echo "install.sh: '$DEST' already exists; re-run with --force to replace it" >&2
    exit 1
fi

mkdir -p "$PREFIX/lib" "$PREFIX/bin"
if [ -e "$DEST" ]; then
    echo "install: removing previous install at $DEST"
    rm -rf "$DEST"
fi
cp -R "$SOURCE" "$DEST"

cat > "$WRAPPER" <<EOF
#!/usr/bin/env sh
exec "$DEST/bin/cp3" "\$@"
EOF
chmod +x "$WRAPPER"

if [ "$INSTALL_EDITOR" = 1 ] && [ "$(id -u)" != 0 ] && command -v code >/dev/null 2>&1; then
    for vsix in "$DEST"/share/vscode/*.vsix; do
        [ -f "$vsix" ] || break
        "$DEST/bin/cp3c" editor-plugin install --editor code --yes --vsix "$vsix" ||
            echo "VS Code setup skipped. Retry with cp3 editor-plugin install --editor code" >&2
        break
    done
fi

echo "install: copied cp3 to $DEST"
echo "install: wrapper at $WRAPPER"
case ":$PATH:" in
    *":$PREFIX/bin:"*) ;;
    *)
        echo ""
        echo "Add the wrapper directory to PATH:"
        echo "  export PATH=\"$PREFIX/bin:\$PATH\""
        ;;
esac
echo ""
echo "Then run: cp3 doctor"
