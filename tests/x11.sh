#!/bin/bash
# Run only inside the private display and bus created below. Use a disposable
# HOME so input method preferences, settings and associations are local to this test.
set -euo pipefail
exe=$(realpath "${1:?supply an absolute or relative Leaf executable}")
export HOME=$(mktemp -d)
export XDG_CONFIG_HOME=$HOME/.config XDG_DATA_HOME=$HOME/.local/share
export XDG_CACHE_HOME=$HOME/.cache XDG_RUNTIME_DIR=$HOME/run
mkdir -m 700 "$XDG_RUNTIME_DIR"
unset DBUS_SESSION_BUS_ADDRESS IBUS_ADDRESS IBUS_DAEMON_PID SESSION_MANAGER IBUS_USE_PORTAL
export QT_QPA_PLATFORM=xcb QT_IM_MODULE=ibus XMODIFIERS=@im=ibus GIO_USE_VFS=local
timeout 40 xvfb-run -a dbus-run-session -- bash -eu -s "$exe" <<'INNER'
cd "$HOME"
ibus-daemon --daemonize --panel=disable --emoji-extension=disable
trap 'ibus exit || true' EXIT
sleep 1
export IBUS_ADDRESS=$(ibus address)
ibus engine libpinyin || true
sleep .3
test "$(ibus engine)" = libpinyin
file="$HOME/中文测试.md"
printf '# Leaf\n\n测试正文\n' > "$file"
cp "$file" expected
for n in 1 2 3; do
    start=$EPOCHREALTIME
    "$1" --read "$file" &
    pid=$!
    # xdotool --sync polls at 500 ms intervals, too slow to time launch.
    while ! win=$(xdotool search --onlyvisible --pid "$pid"); do sleep .003; done
    win=${win%%$'\n'*}
    awk -v a="$start" -v b="$EPOCHREALTIME" 'BEGIN {printf "X11 map %.2f ms\n", (b-a)*1000}'
    xdotool windowfocus --sync "$win"
    sleep .2
    xdotool key ctrl+w
    wait "$pid"
    cmp "$file" expected
done
: > "$file"
"$1" --edit "$file" &
pid=$!
win=$(xdotool search --sync --onlyvisible --pid "$pid" | head -1)
xdotool windowfocus --sync "$win"
sleep .4
ibus engine libpinyin || true
sleep .3
sleep .4
xdotool getwindowname "$win"
xdotool type --delay 80 nihao
sleep .3
if test -n "${LEAF_SHOTS:-}"; then import -window "$win" "$LEAF_SHOTS/preedit.png"; fi
xdotool key space
sleep .3
xdotool type --delay 80 zhongguo
sleep .2
xdotool key space
sleep .3
xdotool key ctrl+s
sleep .4
if test -n "${LEAF_SHOTS:-}"; then import -window "$win" "$LEAF_SHOTS/ime.png"; fi
printf '你好中国' | cmp "$file" -
xdotool key ctrl+w
wait "$pid"
echo 'IBus libpinyin OK'
INNER
