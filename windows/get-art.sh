#!/usr/bin/env bash
# Gets the gallery's pictures, which are kept in a release and not in the repository.
set -euo pipefail
cd "$(dirname "$0")/../android-test/app/src/main/assets"
[ -f art/carina.jpg ] && exit 0
apk=$(mktemp)
curl -fsSL -o "$apk" https://github.com/mimmick/Cove/releases/download/home-v0.9.36/Cove-0.9.36.apk
echo "855f3b442df279d08ba0afbe303d70b976dbdf63567acd91ab4222e48f0f0f20  $apk" | sha256sum -c -
mkdir -p art
if command -v unzip >/dev/null; then
  unzip -qoj "$apk" 'assets/art/*.jpg' -d art
else
  # Git Bash has no unzip, but Windows' own tar reads zip files.
  "$(cygpath "$SYSTEMROOT")/System32/tar.exe" -xf "$(cygpath -w "$apk")" -C art --strip-components 2 'assets/art/*.jpg'
fi
rm "$apk"
