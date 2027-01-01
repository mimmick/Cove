#!/bin/bash
set -eu
cd -- "$(dirname -- "$0")"
dir="$HOME/.local/opt/Cove-SteamOS"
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
        kdialog) kdialog --title "Cove Setup" --"$1" "$2" ;;
        zenity) zenity --title="Cove Setup" --"${1/msgbox/info}" --no-markup --text="$2" ;;
        xmessage) xmessage -center "$2" ;;
        notify) notify-send "Cove Setup" "$2" ;;
        *) echo "$2" ;;
    esac
}
fail() { message error "$1"; exit 1; }
[[ $(uname -m) == x86_64 ]] || fail "These apps require an x86-64 Linux device."
files=(electron run.sh resources/app/main.js resources/app/player.webp resources/app/bar.html)
for f in "${files[@]}"; do
    [[ -s $f ]] || fail "Missing $f. Extract the entire archive before installing."
done
prompt="Install or update Cove and Cove Player for your user? Close both apps first. Profiles and settings are kept."
case $ui in
    kdialog) kdialog --title "Cove Setup" --yes-label Install --no-label Cancel --yesno "$prompt" || exit 0 ;;
    zenity) zenity --question --title="Cove Setup" --ok-label=Install --text="$prompt" || exit 0 ;;
    xmessage) xmessage -center -buttons Install:0,Cancel:1 "$prompt" || exit 0 ;;
esac
mkdir -p "$dir" "$apps"
if [[ "$PWD" != "$dir" ]]; then
    stage=$(mktemp -d "$dir/.update.XXXXXXXX")
    trap 'rm -rf -- "$stage"; message error "Could not complete installation. Check free space, close both apps and try again."' ERR
    cp -a . "$stage/"
    chmod +x "$stage/electron" "$stage/run.sh"
    for f in "$stage"/*; do
        if [[ -d $f ]]; then
            mkdir -p "$dir/${f##*/}"
            cp -a "$f/." "$dir/${f##*/}/"
        else
            mv -fT "$f" "$dir/${f##*/}"
        fi
    done
    rm -rf -- "$stage"
    trap - ERR
fi
for name in Cove "Cove Player"; do
    bin=${name// /}
    option=""
    if [[ "$bin" == CovePlayer ]]; then option=--player; fi
    cat > "$dir/$bin" <<SCRIPT
#!/bin/bash
exec "\$(dirname -- "\$0")/run.sh" $option "\$@"
SCRIPT
    chmod +x "$dir/$bin"
    cat > "$apps/$name.desktop" <<ENTRY
[Desktop Entry]
Type=Application
Name=$name
Exec="$dir/$bin"
Icon=$dir/resources/app/player.webp
Categories=AudioVideo;
Terminal=false
ENTRY
done
games=""
if [[ -d "$HOME/.local/opt/Cove-Games" ]]; then
    result=$(python3 -I "$dir/resources/app/steam_games.py" 2>/dev/null || echo retry)
    case "$result" in
        added|ready) games=" Your games are registered in Steam." ;;
        pending) games=" Exit Steam fully to finish adding the games." ;;
        retry|no-account) games=" Sign in to Steam, exit it fully and reopen Cove to register your games." ;;
    esac
fi
message msgbox "Cove and Cove Player are installed.$games

For Gaming Mode open Steam → Add a Game → Add a Non-Steam Game. Select Cove and Cove Player, then choose Add Selected Programs. Leave Proton off."
