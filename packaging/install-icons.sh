#!/usr/bin/env bash
# Register menu launchers for this portable folder, for the current user only.
set -euo pipefail
root=$(cd -- "$(dirname -- "$0")" && pwd -P)
data=${XDG_DATA_HOME:-"$HOME/.local/share"}
icons=$data/icons/hicolor/256x256/apps
apps=$data/applications
case "$root" in
  *$'\n'*|*$'\r'*|*'"'*|*'\'*|*'$'*|*'`'*|*'%'*|*'='*)
    echo 'Move Revline to a simple folder path before registering its icons.' >&2
    exit 1 ;;
esac
mkdir -p -- "$apps" "$icons"
for exe in Revline RevlineManager; do
    id="io.github.ahcity.$exe"
    title=Revline
    if [[ $exe == RevlineManager ]]; then title="Revline Content Manager"; fi
    test -x "$root/$exe"
    install -m 644 -- "$root/assets/$exe.png" "$icons/$id.png"
    for size in 16 24 32 48 64 96 128; do
        dest="$data/icons/hicolor/${size}x${size}/apps"
        install -D -m 644 -- "$root/assets/icons/$size/$exe.png" "$dest/$id.png"
    done
    cat > "$apps/$id.desktop" <<EOF
[Desktop Entry]
Type=Application
Name=$title
Exec="$root/$exe"
Icon=$id
Terminal=false
Categories=Game;SportsGame;
StartupWMClass=$id
EOF
done
touch "$data/icons/hicolor"
if command -v update-desktop-database >/dev/null; then update-desktop-database "$apps" || true; fi
echo "Registered Revline and Content Manager in $apps."
