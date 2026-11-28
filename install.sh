#!/usr/bin/env sh
set -eu

cat << 'EOF'
  ███████╗ ██╗ ██╗   ██╗ ██╗  ██╗
  ██╔════╝███║ ██║   ██║ ╚██╗██╔╝
  █████╗  ╚██║ ██║   ██║  ╚███╔╝ 
  ██╔══╝   ██║ ██║   ██║  ██╔██╗ 
  ██║      ██║ ╚██████╔╝ ██╔╝ ██╗
  ╚═╝      ╚═╝  ╚═════╝  ╚═╝  ╚═╝
        f1ux-tui installer
EOF
echo ""

REPO="hecan3d/f1ux-tui"
OS="$(uname -s)"
ARCH="$(uname -m)"

case "$OS" in
    Linux)
        case "$ARCH" in
            x86_64|amd64) ASSET="f1ux-tui-linux-x86_64" ;;
            *)
                echo "Unsupported Linux architecture: $ARCH (only x86_64 is prebuilt)" >&2
                exit 1
                ;;
        esac
        ;;
    Darwin)
        case "$ARCH" in
            arm64|aarch64) ASSET="f1ux-tui-macos-arm64" ;;
            x86_64)        ASSET="f1ux-tui-macos-x86_64" ;;
            *)
                echo "Unsupported macOS architecture: $ARCH" >&2
                exit 1
                ;;
        esac
        ;;
    *)
        echo "Unsupported OS: $OS" >&2
        exit 1
        ;;
esac

INSTALL_DIR="${F1UX_TUI_INSTALL_DIR:-$HOME/.local/bin}"
mkdir -p "$INSTALL_DIR"
TARGET="$INSTALL_DIR/f1ux-tui"
URL="https://github.com/$REPO/releases/latest/download/$ASSET"

echo "Downloading $ASSET from $URL ..."
curl -fsSL "$URL" -o "$TARGET"
chmod +x "$TARGET"

if [ "$OS" = "Darwin" ]; then
    xattr -d com.apple.quarantine "$TARGET" 2>/dev/null || true
fi

echo "Installed to: $TARGET"

case ":$PATH:" in
    *":$INSTALL_DIR:"*)
        echo "Run: f1ux-tui"
        ;;
    *)
        echo "Adding $INSTALL_DIR to PATH..."
        SHELL_RC=""
        if [ -n "${ZSH_VERSION:-}" ] || [ "${SHELL:-}" = "/bin/zsh" ]; then
            SHELL_RC="$HOME/.zshrc"
        else
            SHELL_RC="$HOME/.bashrc"
        fi
        if [ -n "$SHELL_RC" ]; then
            echo "" >> "$SHELL_RC"
            echo "export PATH=\"$INSTALL_DIR:\$PATH\"" >> "$SHELL_RC"
            echo "Updated $SHELL_RC. Restart your terminal or run: export PATH=\"$INSTALL_DIR:\$PATH\""
        fi
        echo "Run: $TARGET"
        ;;
esac
