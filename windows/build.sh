#!/usr/bin/env bash
# Builds both apps for 64-bit Windows on Linux: an installer and a Microsoft Store package each, in windows/target/packages.
# Needs: rustup target add x86_64-pc-windows-gnu; apt install gcc-mingw-w64-x86-64 nsis curl unzip python3
# The Store gives each app its own name and publisher. Set these once they are known:
#   STORE_PREFIX="12345Name." PUBLISHER="CN=..." PUBLISHER_NAME="..." ./build.sh
set -euo pipefail
cd "$(dirname "$0")"
./get-art.sh
version=$(sed -n 's/^version = "\(.*\)"/\1/p' Cargo.toml | head -1)
target=x86_64-pc-windows-gnu out=target/packages
rm -rf $out; mkdir -p $out
export RUSTFLAGS="--remap-path-prefix=$HOME=/build --remap-path-prefix=$(cd .. && pwd)=/cove"
cargo build --release --locked --target $target
cargo build --release --locked --target $target --features store --target-dir target/store
# Microsoft's small library that finds WebView2, from the crate that this build uses.
loader=$(cargo metadata --format-version 1 --locked | python3 -c 'import json,os,sys; print(next(os.path.dirname(p["manifest_path"]) for p in json.load(sys.stdin)["packages"] if p["name"]=="webview2-com-sys"))')/x64/WebView2Loader.dll

for app in Cove CovePlayer; do
  if [ $app = Cove ]; then
    title="Cove" name=CoveTV about="A home screen for your apps, games, shows and photos."
    extensions='<Extensions><desktop:Extension Category="windows.startupTask" Executable="Cove.exe" EntryPoint="Windows.FullTrustApplication"><desktop:StartupTask TaskId="CoveStartup" Enabled="false" DisplayName="Cove"/></desktop:Extension></Extensions>'
  else
    title="Cove Player" name=CovePlayer extensions=
    about="A web browser with a built-in ad blocker, made for controllers and big screens."
  fi
  makensis -V2 -DAPP=$app "-DTITLE=$title" -DVERSION="$version" "-DEXE=$PWD/target/$target/release/$app.exe" "-DLOADER=$loader" "-DOUT=$PWD/$out/$app-Windows-$version-x64-setup.exe" package/installer.nsi

  dir=target/store/package-$app
  rm -rf "$dir"; mkdir -p "$dir"
  cp target/store/$target/release/$app.exe "$loader" "$dir/"
  cp -r package/images/$app "$dir/Images"
  NAME="${STORE_PREFIX:-Cove.}$name" PUBLISHER="${PUBLISHER:-CN=Cove}" PUBLISHERNAME="${PUBLISHER_NAME:-Cove}" VERSION=$version TITLE=$title APP=$app DESCRIPTION=$about EXTENSIONS=$extensions \
    python3 - "$dir/AppxManifest.xml" <<'PY'
import os, re, sys
from xml.sax.saxutils import escape
text = open('package/AppxManifest.xml').read()
text = re.sub(r'@([A-Z]+)@', lambda m: os.environ[m[1]] if m[1] == 'EXTENSIONS' else escape(os.environ[m[1]], {'"': '&quot;'}), text)
open(sys.argv[1], 'w').write(text)
PY
  python3 package/msix.py "$dir" "$out/$app-Windows-$version-x64.msix"
done
(cd $out && sha256sum -- *)
ls -l $out
