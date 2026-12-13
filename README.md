# send-combo

A tiny macOS command-line tool that posts a keyboard combo such as `ctrl+alt+shift+f1` with `CGEventPost`. It exists to fill a gap in [Karabiner-Elements](https://karabiner-elements.pqrs.org/): sending a function key together with Control/Option/Shift.

English | [日本語](#日本語)

## The problem

- On macOS with "Use F1, F2, etc. keys as standard function keys" **off** (the default), an F1 sent by Karabiner-Elements (virtual HID keyboard) is read by macOS as the brightness key (macOS keycode 144/145), not as F1.
- Karabiner's documented fix is to send `fn`+F1 ([docs](https://karabiner-elements.pqrs.org/docs/help/how-to/function-keys/)). But when `to.modifiers` also contains control/option/shift together with fn, Karabiner (observed on 17.0.0, macOS 14.5, captured with Karabiner-EventViewer) releases control, option and shift **before** pressing fn+F1, so the app receives a plain F1. Setting the profile's `fn_function_keys` f1 -> f1 did not help.
- So combos like Ctrl+Option+Shift+F1 cannot be sent with Karabiner config alone. Real example: [Sunshine](https://github.com/LizardByte/Sunshine) (game-stream host) switches the streamed monitor on Ctrl+Alt+Shift+F1..F12, and Moonlight on a Mac forwards it to Windows; this failed via Karabiner.

**Workaround:** a Karabiner `shell_command` runs `send-combo`, which posts the combo with `CGEventPost` (`kCGHIDEventTap`). macOS does not remap CGEvent F-keys. Verified working end-to-end with Moonlight -> Sunshine.

## Install

```sh
make && make install            # installs to ~/.local/bin/send-combo
make install PREFIX=/usr/local  # or elsewhere
make test                       # dry-run based tests, no permissions needed
```

Requires Xcode command line tools (`clang`). Pure C, no dependencies.

## Accessibility permission

The process that launches `send-combo` needs Accessibility permission, otherwise macOS **silently drops** the events. When launched from Karabiner-Elements, that is Karabiner's console user server: add `karabiner_console_user_server` (inside `/Library/Application Support/org.pqrs/Karabiner-Elements/bin/`) in System Settings > Privacy & Security > Accessibility. From a terminal, the terminal app needs it.

`send-combo` checks this (and shows the system prompt). If not trusted it prints a message to stderr and exits with 1.

## Usage

```
send-combo [options] <combo> [<combo> ...]
```

Combos are `+`-joined, case-insensitive: `ctrl+alt+shift+f1`, `cmd+shift+4`, `f5`. Multiple combos are sent in order.

- Modifiers: `ctrl|control`, `alt|opt|option`, `shift`, `cmd|command`, `fn`
- Keys: `f1`-`f20`, `a`-`z`, `0`-`9`, `return|enter`, `tab`, `space`, `escape|esc`, `delete|backspace`, `forwarddelete`, `up`, `down`, `left`, `right`, `home`, `end`, `pageup`, `pagedown`, `minus`, `equal`, `leftbracket`, `rightbracket`, `semicolon`, `quote`, `comma`, `period`, `slash`, `backslash`, `grave`

Parse rules: exactly one key per combo; a repeated modifier (`ctrl+ctrl+a`), empty token (`ctrl+`), missing key (`ctrl`), or unknown name is an error (exit 2). Modifiers are pressed in canonical order ctrl, alt, shift, cmd, fn regardless of how you write them, and released in reverse.

| Option | Meaning |
|---|---|
| `--delay-ms N` | delay between events (default 8) |
| `--keep-held` | do not lift held modifiers (see below) |
| `--log FILE` | append one line per run: ISO timestamp, combos, trusted, result |
| `--dry-run` | print the exact event sequence, post nothing, no permission needed |
| `--assume-held cmd,shift` | with `--dry-run`: simulate held modifiers |
| `--help`, `--version` | |

Exit codes: 0 ok, 1 Accessibility not granted, 2 usage/parse error.

Function keys (`f1`-`f20`) automatically carry `kCGEventFlagMaskSecondaryFn`, as real F-keys do. Real modifier key events are posted (with cumulative flags), then the key down/up, then modifiers are released.

```
$ send-combo --dry-run ctrl+alt+shift+f1
down ctrl flags=ctrl
down alt flags=ctrl,alt
down shift flags=ctrl,alt,shift
down f1 flags=ctrl,alt,shift,fn
up f1 flags=ctrl,alt,shift,fn
up shift flags=ctrl,alt
up alt flags=ctrl
up ctrl flags=none
```

### Held-modifier lifting (default on)

A Karabiner `shell_command` fires while the trigger's modifier (e.g. Cmd in Cmd+1) is still physically held. Remote-desktop clients such as Moonlight forward that to the remote host, where a lone Windows-key tap opens the Start menu. So before sending, `send-combo` reads the physically held cmd/ctrl/alt/shift; each one that is **not** part of the combo gets a key-up right after the combo's first modifier is pressed (with the held flag still set, so the remote sees Win+Ctrl, then Win up, never a lone Win tap). If the combo has no modifiers, the key-ups are posted first. Lifting applies before the first combo only. Disable with `--keep-held`.

```
$ send-combo --dry-run --assume-held cmd ctrl+alt+shift+f2
down ctrl flags=ctrl,cmd
up cmd(held) flags=ctrl
down alt flags=ctrl,alt
...
```

## Karabiner example

See [`examples/karabiner-generic.json`](examples/karabiner-generic.json) (Caps Lock + 5 -> Ctrl+Alt+Shift+F5). Import it by copying into `~/.config/karabiner/assets/complex_modifications/` and enabling it under Complex Modifications. `shell_command` runs via `/bin/sh`, so use `$HOME/...` rather than `~`:

```json
{ "to": [ { "shell_command": "$HOME/.local/bin/send-combo ctrl+alt+shift+f5" } ] }
```

## Sunshine / Moonlight example

[`examples/karabiner-sunshine-moonlight.json`](examples/karabiner-sunshine-moonlight.json) maps Cmd+1..Cmd+4 to Ctrl+Alt+Shift+F1..F4 only while Moonlight (`com.moonlight-stream.Moonlight`) is frontmost. Moonlight forwards the combo to the Sunshine host, which switches the streamed monitor.

## Troubleshooting

- Nothing happens: check Accessibility (above). Run with `--log /tmp/send-combo.log` from the `shell_command` and look for `trusted=0`.
- Verify what macOS sees: open Karabiner-EventViewer, "macOS key events" tab (not only "Karabiner-Elements key events"), and trigger the shortcut. You should see ctrl/option/shift down, F1 down/up with those modifiers, then releases.
- `--dry-run` shows what would be posted without needing permission.
- Remote end opens a Start menu or misses a modifier: try a larger `--delay-ms` (e.g. 20).
- No log line at all (not even `trusted=0`): Karabiner did not run the `shell_command`. We observed Karabiner's console user server losing its connection to the core service (`receiver: peer_invalidated` in `~/.local/share/karabiner/log/console_user_server.log`), after which no `shell_command` ran. Restarting it fixed it: `launchctl kickstart -k gui/$(id -u)/org.pqrs.service.agent.Karabiner-Console-User-Server-v3`. If it still does not run, use an absolute path instead of `$HOME` in `shell_command`.
- macOS's own modifier-key settings (e.g. Caps Lock -> Control in System Settings > Keyboard) stop working once Karabiner grabs the keyboard. Recreate them in Karabiner's Simple Modifications. This is Karabiner behavior, not send-combo, but it is easy to mistake for a side effect.

## Alternatives

[cliclick](https://github.com/BlueM/cliclick) can also post key presses. It was not tested for this exact case (Ctrl+Option+Shift+F-key through Karabiner into Moonlight). Differences of `send-combo`: a whole combo in one argument, lifting of held modifiers, and an Accessibility check/prompt with logging.

## License

MIT, see [LICENSE](LICENSE).

---

# 日本語

Karabiner-Elements だけでは送れない「ファンクションキー + Control/Option/Shift」の組み合わせ（例: `ctrl+alt+shift+f1`）を、`CGEventPost` で送る小さな macOS コマンドです。

## 問題

- 「F1、F2 などのキーを標準のファンクションキーとして使用」が OFF（既定）のとき、Karabiner（仮想 HID キーボード）が送った F1 は、macOS には F1 ではなく輝度キー（keycode 144/145）として読まれます。
- Karabiner 公式の対処は fn+F1 を送ることです。しかし `to.modifiers` に fn と一緒に control/option/shift も入れると、Karabiner は fn+F1 を押す**前**に control/option/shift を離してしまい、アプリには素の F1 しか届きません（Karabiner 17.0.0・macOS 14.5、Karabiner-EventViewer で確認）。プロファイルの `fn_function_keys` を f1 -> f1 にしても直りませんでした。
- そのため Ctrl+Option+Shift+F1 のような組み合わせは Karabiner の設定だけでは送れません。実例: Sunshine（ゲームストリーム配信側）は Ctrl+Alt+Shift+F1〜F12 で配信モニターを切り替え、Mac の Moonlight はそれを Windows へ転送しますが、Karabiner 経由では失敗しました。

**回避策:** Karabiner の `shell_command` から `send-combo` を呼び、`CGEventPost`（`kCGHIDEventTap`）で送ります。macOS は CGEvent の F キーを書き換えません。Moonlight -> Sunshine で端から端まで動作確認済みです。

## インストール

```sh
make && make install            # ~/.local/bin/send-combo に入る
make install PREFIX=/usr/local
make test
```

## アクセシビリティ許可

起動元のプロセスにアクセシビリティ許可が必要です（無いと macOS はイベントを黙って捨てます）。Karabiner から呼ぶ場合は `karabiner_console_user_server` を「システム設定 > プライバシーとセキュリティ > アクセシビリティ」に追加します。未許可なら stderr にメッセージを出して終了コード 1 で終わります。

## 使い方

`send-combo [options] <combo> [<combo> ...]`。combo は `ctrl+alt+shift+f1`、`cmd+shift+4`、`f5` のように `+` でつなぎ、大文字小文字は区別しません。複数指定すると順に送ります。キーは 1 combo に 1 つだけで、修飾キーの重複・空要素・未知の名前は終了コード 2 です。修飾キーは書いた順に関係なく ctrl, alt, shift, cmd, fn の順に押し、逆順に離します。F キーには自動で fn フラグが付きます。

オプション: `--delay-ms N`（既定 8）、`--keep-held`、`--log FILE`、`--dry-run`（送らず手順だけ表示。許可不要）、`--assume-held cmd,shift`（dry-run 用）、`--help`、`--version`。

**押しっぱなしの修飾キーを離す（既定 ON）:** Karabiner の `shell_command` はトリガーの修飾キー（例: Cmd+1 の Cmd）が押されたまま実行されます。Moonlight のようなリモート接続はそれを相手へ転送し、Windows では Win キー単押しでスタートメニューが開いてしまいます。そこで、combo に含まれない押下中の cmd/ctrl/alt/shift は、combo の最初の修飾キーを押した直後に key-up します（相手には Win+Ctrl のあと Win を離す、と見える）。無効化は `--keep-held`。

## Karabiner の設定例

`examples/karabiner-generic.json`（Caps Lock + 5 -> Ctrl+Alt+Shift+F5）と `examples/karabiner-sunshine-moonlight.json`（Moonlight が前面のとき Cmd+1〜4 -> Ctrl+Alt+Shift+F1〜F4）。`shell_command` は `/bin/sh` で動くので `~` ではなく `$HOME/.local/bin/send-combo` と書きます。

## トラブルシュート

- 何も起きない: アクセシビリティを確認し、`--log /tmp/send-combo.log` を付けて `trusted=0` が無いか見る。
- macOS が実際に受け取ったキーは Karabiner-EventViewer の「macOS key events」タブで確認。
- 相手側で取りこぼす: `--delay-ms 20` などに増やす。
- ログが1行も出ない（`trusted=0` すら無い）: Karabiner が `shell_command` を実行していません。Karabiner のコマンド実行部分（console user server）が内部で切断され（`~/.local/share/karabiner/log/console_user_server.log` に `receiver: peer_invalidated`）、以後 `shell_command` が動かなくなった例を確認しています。`launchctl kickstart -k gui/$(id -u)/org.pqrs.service.agent.Karabiner-Console-User-Server-v3` で再起動すると直りました。それでも動かなければ `$HOME` の代わりに絶対パスを書いてください。
- macOS 側の修飾キー設定（例: キーボード設定の Caps Lock -> Control）は、Karabiner がキーボードをつかむと効かなくなります。Karabiner の Simple Modifications で同じ割り当てを作り直してください（send-combo ではなく Karabiner の仕様ですが、副作用と間違えやすい点です）。

## 代替

[cliclick](https://github.com/BlueM/cliclick) もキー送信ができます（この組み合わせでの動作は未検証）。`send-combo` の違いは、combo を 1 引数で書けること、押下中の修飾キーを離す機能、アクセシビリティの確認・許可要求とログです。

## ライセンス

MIT
