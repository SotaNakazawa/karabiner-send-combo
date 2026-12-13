#!/bin/sh
# Tests use --dry-run only: no events are posted, no permission needed.
BIN=${1:-./send-combo}
pass=0; fail=0
ok()   { pass=$((pass+1)); }
bad()  { fail=$((fail+1)); echo "FAIL: $1"; }
eq() { # name expected actual
  if [ "$2" = "$3" ]; then ok; else bad "$1"; echo "--- expected"; echo "$2"; echo "--- actual"; echo "$3"; fi
}
code() { # name expected_exit args...
  n=$1; want=$2; shift 2
  "$BIN" --dry-run "$@" >/dev/null 2>&1; got=$?
  [ "$got" = "$want" ] && ok || bad "$n (exit $got, want $want)"
}

# F-key gets fn flag; modifier order is canonical and flags cumulative
eq "ctrl+alt+shift+f1" "down ctrl flags=ctrl
down alt flags=ctrl,alt
down shift flags=ctrl,alt,shift
down f1 flags=ctrl,alt,shift,fn
up f1 flags=ctrl,alt,shift,fn
up shift flags=ctrl,alt
up alt flags=ctrl
up ctrl flags=none" "$($BIN --dry-run ctrl+alt+shift+f1)"

# aliases, case, input order does not matter
a=$($BIN --dry-run Control+OPTION+Shift+F1)
b=$($BIN --dry-run shift+opt+ctrl+f1)
eq "aliases/case" "$($BIN --dry-run ctrl+alt+shift+f1)" "$a"
eq "order-insensitive" "$a" "$b"
eq "cmd alias" "$($BIN --dry-run cmd+a)" "$($BIN --dry-run Command+A)"

# plain key without fn flag
eq "plain a" "down a flags=none
up a flags=none" "$($BIN --dry-run a)"
eq "f5 alone" "down f5 flags=fn
up f5 flags=fn" "$($BIN --dry-run f5)"
eq "cmd+shift+4" "down shift flags=shift
down cmd flags=shift,cmd
down 4 flags=shift,cmd
up 4 flags=shift,cmd
up cmd flags=shift
up shift flags=none" "$($BIN --dry-run cmd+shift+4)"

# held cmd lifting: lifted after first modifier press, with held flag still set
eq "held cmd" "down ctrl flags=ctrl,cmd
up cmd(held) flags=ctrl
up rcmd(held) flags=ctrl
down alt flags=ctrl,alt
down shift flags=ctrl,alt,shift
down f2 flags=ctrl,alt,shift,fn
up f2 flags=ctrl,alt,shift,fn
up shift flags=ctrl,alt
up alt flags=ctrl
up ctrl flags=none" "$($BIN --dry-run --assume-held cmd ctrl+alt+shift+f2)"
eq "held no-mod combo" "up cmd(held) flags=none
up rcmd(held) flags=none
down f5 flags=fn
up f5 flags=fn" "$($BIN --dry-run --assume-held cmd f5)"
# held modifier that is part of the combo is not lifted
eq "held in combo" "$($BIN --dry-run cmd+a)" "$($BIN --dry-run --assume-held cmd cmd+a)"
eq "--keep-held" "$($BIN --dry-run ctrl+f1)" "$($BIN --dry-run --keep-held --assume-held cmd ctrl+f1)"

# multiple combos in order; lifting only before the first
out=$($BIN --dry-run --assume-held cmd f1 f2)
eq "multi order" "up cmd(held) flags=none
up rcmd(held) flags=none
down f1 flags=fn
up f1 flags=fn
down f2 flags=fn
up f2 flags=fn" "$out"

# errors -> exit 2
code "trailing +" 2 ctrl+
code "leading +" 2 +a
code "unknown key" 2 foo
code "dup modifier" 2 ctrl+ctrl+a
code "only modifiers" 2 ctrl+shift
code "two keys" 2 a+b
code "no args" 2
code "bad option" 2 --nope a
code "bad delay" 2 --delay-ms x a
code "assume-held needs dry-run" 2 --assume-held cmd
# success -> exit 0
code "ok" 0 ctrl+f1
"$BIN" --version | grep -q '0.1.0' && ok || bad version
"$BIN" --help >/dev/null && ok || bad help

# event-count limits: worst-case combos must not truncate
big=ctrl+alt+shift+cmd+fn+f1
args=""; i=0; while [ $i -lt 64 ]; do args="$args $big"; i=$((i+1)); done
n=$($BIN --dry-run --assume-held ctrl,alt,shift,cmd $args | wc -l | tr -d ' ')
eq "64 max combos, no truncation" "768" "$n"
n=$($BIN --dry-run --assume-held cmd,ctrl,alt,shift ctrl+alt+shift+cmd+fn+f1 | wc -l | tr -d ' ')
eq "12x combo count" "12" "$n"
code "65 combos rejected" 2 $args $big
code "assume-held too long" 2 --assume-held "$(printf 'cmd,%.0s' $(seq 1 60))cmd" a

echo "tests: $pass passed, $fail failed"
[ "$fail" = 0 ]
