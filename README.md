# control-lite

A small keyboard remapper for macOS. One C file, no dependencies, and it sleeps until a key is pressed.

| Keys | Result |
|---|---|
| Caps Lock tapped alone | Escape |
| Caps Lock + key | Control + key |
| hold `f`, then `h` `j` `k` `l` | Left, Down, Up, Right |
| hold `f`, then `,` `.` | Option+Left, Option+Right (jump by word) |

Shift, Command and Option pass through the `f` layer, so Shift + `f` + `l` selects.

## Setup

1. Install:

   ```sh
   curl -fsSL https://raw.githubusercontent.com/DerekSelander/control-lite/main/install.sh | sh
   ```

2. Turn on `control-lite` in System Settings > Privacy & Security > Accessibility. If it is not listed, click `+` and add `~/.local/bin/control-lite`. It starts working within 2 seconds of the grant.

3. Open a new terminal if the installer says it edited `~/.zshrc`.

   When your login shell is zsh and `~/.zshrc` turns on vi mode (`set -o vi`, `bindkey -v` or the oh-my-zsh `vi-mode` plugin), the installer appends this block:

   ```zsh
   # >>> control-lite >>>
   for m in viins vicmd; do
     bindkey -M $m '^[[1;3D' backward-word
     bindkey -M $m '^[[1;3C' forward-word
   done
   # <<< control-lite <<<
   ```

   Without it, vi mode reads Option+Left/Right as Escape followed by a delete command, so `f` + `,` / `.` erases text. These are the sequences iTerm2 sends by default. Outside iTerm2 the installer still adds the block and tells you to check: run `cat -v`, press Option+Left, and edit the block if it prints something else.

   It skips the edit if `~/.zshrc` already binds `[1;3D`. `CONTROL_LITE_ZSHRC=0` skips it always; `CONTROL_LITE_ZSHRC=1` adds the block without checking the shell or vi mode (put the variable before `sh`, not before `curl`).

The install script needs the Xcode command line tools (`xcode-select --install`). It clones this repo to `~/.local/share/control-lite`, builds it, copies the binary to `~/.local/bin/control-lite` and loads a LaunchAgent (`local.control-lite`) that starts it at login. Running the same command again updates it.

From a checkout, `make install` does the same thing except for the `~/.zshrc` edit.

## Uninstall

```sh
make -C ~/.local/share/control-lite uninstall
```

This stops the agent, removes the binary, the LaunchAgent and the `~/.zshrc` block, and turns Caps Lock back into Caps Lock.

## How the `f` layer decides

`f` is also a letter, so the program has to tell typing from layer use:

- `f` held for 120 ms before a layer key: the layer is on immediately.
- A layer key pressed sooner: both keys are held back until one is released. `f` released first means typing ("fl" types "fl"). The other key released first, or held until it repeats, means layer.
- Any other key while `f` is held back: typing.
- Cmd+F, Ctrl+F and Option+F never start the layer.

The cost is that `f` appears when you release it, not when you press it, and holding `f` does not repeat.

To tune the timing, edit `LAYER_HOLD_MS` and `ESC_TAP_MS` at the top of `control-lite.c` and run `make install`.

## Limits

- Caps Lock is remapped to Right Control with `hidutil`, which replaces any other `hidutil` key mapping you have set. The physical Control keys are unaffected.
- While a password field has focus, macOS hides keystrokes from programs like this one, so Escape-on-tap and the `f` layer stop working there. Caps Lock as Control still works.
- If the Mac has no code-signing identity, the binary is signed ad hoc and the Accessibility permission has to be granted again after every rebuild. With an identity in the keychain the grant survives rebuilds.
- Errors are logged to `/tmp/control-lite.log`.

## Development

```sh
make test      # runs the key-handling logic against simulated key events
make           # builds and signs ./control-lite
```
