#!/bin/bash
# Run from the private staging directory. The old app is gone before we move its files.
set -eu
stage=$PWD
[[ $# == 2 && "$1" =~ ^[1-9][0-9]*$ && "$2" =~ ^Cove(Player)?$ ]] || exit 2
[[ ${stage%/*} == "$HOME/.local/opt" && ${stage##*/} =~ ^\.cove-update-[[:alnum:]]+$ ]] || exit 2
oldpid=$1
target="$HOME/.local/opt/Cove-SteamOS"
next="$stage/home/.local/opt/Cove-SteamOS"
report(){
  if command -v kdialog >/dev/null; then kdialog --error "$1" || true
  elif command -v zenity >/dev/null; then zenity --error --text="$1" || true
  else notify-send Cove "$1" || true; fi
}
for ((i=0;i<300;i++)); do
    if ! kill -0 "$oldpid" 2>/dev/null; then break; fi
    sleep .1
done
if kill -0 "$oldpid" 2>/dev/null; then report "Update cancelled. Close Cove and try again."; exit 1; fi
[[ -x "$next/electron" && -x "$target/electron" && ! -L "$target" ]] || exit 1
if ! mv -T "$target" "$stage/previous"; then report "Update failed. The installed apps were kept."; exit 1; fi
if mv -T "$next" "$target"; then
    COVE_START_CHECK="$stage/ready" "$target/$2" >/dev/null 2>&1 &
    pid=$!
    for ((i=0;i<450;i++)); do
        if [[ -f "$stage/ready" ]]; then
            cd "$HOME"
            rm -rf -- "$stage"
            exit 0
        fi
        if ! kill -0 "$pid" 2>/dev/null; then break; fi
        sleep .1
    done
    if kill -0 "$pid" 2>/dev/null; then
        report "Startup is taking longer than expected. The previous version was retained in $stage/previous."
        exit 1
    fi
    mv -T "$target" "$stage/incomplete"
fi
mv -T "$stage/previous" "$target"
"$target/$2" >/dev/null 2>&1 &
report "Cove could not start the update. Your previous version was restored."
