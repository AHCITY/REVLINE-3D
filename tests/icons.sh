#!/usr/bin/env bash
set -euo pipefail
export SDL_VIDEO_DRIVER=$1
for kind in game manager; do
    id=io.github.ahcity.Revline
    if [[ $kind == manager ]]; then id+=Manager; fi
    if [[ $1 == x11 ]]; then
        ./build/PlatformTest --icon-$kind > "$kind.log" &
        pid=$!
        for i in {1..60}; do grep -q '^WINDOW=' "$kind.log" && break; sleep .025; done
        win=$(sed -n 's/^WINDOW=//p' "$kind.log")
        xprop -id "$win" WM_CLASS | grep -F "$id"
        xprop -len 262152 -id "$win" -f _NET_WM_ICON 32c _NET_WM_ICON > "$kind.icon"
        head -c 120 "$kind.icon"; echo
        grep -Eq '= 256, 256,|256 x 256' "$kind.icon"
        wait "$pid"
    else
        WAYLAND_DEBUG=client ./build/PlatformTest --icon-$kind 2>"$kind.log"
        grep -F "set_app_id(\"$id\")" "$kind.log" || { tail -50 "$kind.log"; exit 1; }
    fi
done
