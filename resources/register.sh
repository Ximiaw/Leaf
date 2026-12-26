#!/bin/sh
# Register only when invoked. Moving the bundle? Run this file again.
set -eu
here=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
test -x "$here/leaf" || { echo "请在解压后的 bin 目录运行。" >&2; exit 1; }
data=${XDG_DATA_HOME:-$HOME/.local/share}
mkdir -p "$data/applications" "$data/icons/hicolor/scalable/apps"
cp "$here/leaf.svg" "$data/icons/hicolor/scalable/apps/leaf.svg"
# Keep Exec unambiguous across both Desktop Entry quoting layers.
case "$here" in *'%'*|*'"'*|*'\'*|*'$'*|*'`'*|*'
'*) echo '请选择不含特殊符号的安装路径。' >&2; exit 1;; esac
while IFS= read -r line; do
    case "$line" in
        Exec=*) printf 'Exec="%s/leaf" -- %%f\n' "$here" ;;
        *) printf '%s\n' "$line" ;;
    esac
done < "$here/leaf.desktop" > "$data/applications/leaf.desktop"
if command -v update-desktop-database >/dev/null; then update-desktop-database "$data/applications"; fi
if [ "${1:-}" = "--default" ]; then
    mkdir -p "${XDG_CONFIG_HOME:-$HOME/.config}"
    xdg-mime default leaf.desktop text/markdown
    xdg-mime default leaf.desktop text/x-markdown
fi
