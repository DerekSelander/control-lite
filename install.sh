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

# In zsh vi mode, Option+Left/Right (what f + , and f + . send) is read as
# Escape followed by a delete command. Bind the sequences to word motions.
# CONTROL_LITE_ZSHRC=0 skips this, CONTROL_LITE_ZSHRC=1 skips the checks.
setup_zsh() {
    mode=${CONTROL_LITE_ZSHRC:-auto}
    rc=${ZDOTDIR:-$HOME}/.zshrc
    [ "$mode" != 0 ] || return 0

    if [ "$mode" != 1 ]; then
        case ${SHELL:-} in
            */zsh) ;;
            *) return 0 ;;
        esac
        [ -f "$rc" ] || return 0
        grep -Eq '^[[:space:]]*(set -o vi|setopt vi|bindkey -v)([[:space:]]|$)|^[[:space:]]*plugins=\(.*vi-mode' "$rc" || {
            echo "zsh: no vi mode found in $rc, left it alone."
            return 0
        }
    fi

    if [ -f "$rc" ] && grep -Fq '[1;3D' "$rc"; then
        echo "zsh: $rc already binds Option+Left/Right, left it alone."
        return 0
    fi

    # Start on a new line if the file does not end with one.
    if [ -s "$rc" ] && [ -n "$(tail -c1 "$rc")" ]; then echo >>"$rc"; fi
    cat >>"$rc" <<'ZSH'
# >>> control-lite >>>
# Option+Left/Right jump by word in vi mode. Removed by control-lite's uninstall.
for m in viins vicmd; do
  bindkey -M $m '^[[1;3D' backward-word
  bindkey -M $m '^[[1;3C' forward-word
done
# <<< control-lite <<<
ZSH
    echo "zsh: added Option+Left/Right word bindings to $rc. Open a new terminal to pick them up."

    case ${TERM_PROGRAM:-} in
        iTerm.app) ;;
        *) echo "zsh: the bindings match what iTerm2 sends. In another terminal, run 'cat -v' and"
           echo "     press Option+Left; if it does not print ^[[1;3D, edit the block in $rc." ;;
    esac
}
setup_zsh

cat <<EOF

control-lite is installed and running. Source is in $DIR.

Last step: turn on "control-lite" in
  System Settings > Privacy & Security > Accessibility
If it is not listed, click + and add $HOME/.local/bin/control-lite

To remove: make -C "$DIR" uninstall
EOF
