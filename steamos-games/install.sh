#!/bin/bash
set -eu
cd -- "$(dirname -- "$0")"
dir="$HOME/.local/opt/Cove-Games"
apps="${XDG_DATA_HOME:-$HOME/.local/share}/applications"
ui=console
if [[ ${1:-} == --gui ]]; then
    if command -v kdialog >/dev/null; then ui=kdialog
    elif command -v zenity >/dev/null; then ui=zenity
    elif command -v xmessage >/dev/null; then ui=xmessage
    else ui=notify; fi
fi
message() {
    case $ui in
        kdialog) kdialog --title "Cove Games" --"$1" "$2" ;;
        zenity) zenity --title="Cove Games" --"${1/msgbox/info}" --no-markup --text="$2" ;;
        xmessage) xmessage -center "$2" ;;
        notify) notify-send "Cove Games" "$2" ;;
        *) echo "$2" ;;
    esac
}
fail() { message error "$1"; exit 1; }
[[ $(uname -m) == x86_64 ]] || fail "These games require an x86-64 Linux device."
files=(Boostline Driftline libSDL3.so.0 Boostline.png Driftline.png NOTICES.txt)
for f in "${files[@]}"; do
    [[ -s $f ]] || fail "Missing $f. Extract the entire archive before installing."
done
prompt="Install or update Boostline and Driftline for your user? Existing saves and Steam shortcuts are kept."
case $ui in
    kdialog) kdialog --title "Cove Games" --yes-label Install --no-label Cancel --yesno "$prompt" || exit 0 ;;
    zenity) zenity --question --title="Cove Games" --ok-label=Install --text="$prompt" || exit 0 ;;
    xmessage) xmessage -center -buttons Install:0,Cancel:1 "$prompt" || exit 0 ;;
esac
stage=
trap 'rc=$?; if [[ -n $stage ]]; then rm -rf -- "$stage"; fi; if ((rc)); then message error "Installation failed. Check free disk space and folder permissions, then try again."; fi' EXIT
mkdir -p "$dir" "$apps"
stage=$(mktemp -d "$dir/.install.XXXXXXXX")
cp -- "${files[@]}" "$stage/"
chmod 755 "$stage/Boostline" "$stage/Driftline"
for f in "${files[@]}"; do mv -fT "$stage/$f" "$dir/$f"; done
for game in Boostline Driftline; do
    cat > "$stage/$game.desktop" <<ENTRY
[Desktop Entry]
Type=Application
Name=$game
Exec="$dir/$game"
Icon=$dir/$game.png
Categories=Game;
Terminal=false
ENTRY
    mv -fT "$stage/$game.desktop" "$apps/$game.desktop"
done
rmdir "$stage"
trap - EXIT
message msgbox "Boostline and Driftline are installed in Applications → Games.

For Gaming Mode, open Steam → Add a Game → Add a Non-Steam Game. Select both games and choose Add Selected Programs. Leave Proton off.

Already added them? Your shortcuts are ready."
