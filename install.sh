#!/bin/sh
# Installs or updates control-lite:
#   curl -fsSL https://raw.githubusercontent.com/DerekSelander/control-lite/main/install.sh | sh
set -eu

REPO=https://github.com/DerekSelander/control-lite.git
DIR=${CONTROL_LITE_DIR:-$HOME/.local/share/control-lite}

[ "$(uname)" = Darwin ] || { echo "control-lite only runs on macOS" >&2; exit 1; }
xcode-select -p >/dev/null 2>&1 || {
    echo "Xcode command line tools are missing. Run: xcode-select --install" >&2
    exit 1
}

if [ -d "$DIR/.git" ]; then
    git -C "$DIR" pull --ff-only
else
    mkdir -p "$(dirname "$DIR")"
    git clone --depth 1 "$REPO" "$DIR"
fi

make -C "$DIR" install

cat <<EOF

control-lite is installed and running. Source is in $DIR.

Last step: turn on "control-lite" in
  System Settings > Privacy & Security > Accessibility
If it is not listed, click + and add $HOME/.local/bin/control-lite

To remove: make -C "$DIR" uninstall
EOF
