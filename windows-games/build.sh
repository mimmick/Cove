#!/bin/bash
# Builds the Windows versions on Linux, one folder and one installer for each game in windows-games/build/out.
#   ./build.sh                 both
#   ./build.sh boostline       one of them
#   BOOSTLINE_IDENTITY, DRIFTLINE_IDENTITY, PUBLISHER, PUBLISHER_NAME: for the Microsoft Store, see README.md
# Needs: apt install g++-mingw-w64-x86-64 nsis imagemagick libegl-dev libgles-dev curl unzip
set -euo pipefail
cd "$(dirname "$0")"
source ../lan/release-codes.sh
SDL=3.2.28 SDL_SUM=a907ad1bbae159929e6ce280fbdd1752e712b9fd1db25291ef3a98fb747cbfbc
ANGLE=2.1.27548.20260419 ANGLE_SUM=76d67901097e9173d155efc4c2b7d2c8e3122f2c2e0415028eb0c88478a386f9
CXX=x86_64-w64-mingw32-g++-posix
J=../lan/third_party/libjuice
OUT=build; mkdir -p $OUT/dep $OUT/out

fetch() { # url file sha256
    [ -f "$2" ] || curl -fsSL --retry 4 -o "$2" "$1"
    echo "$3  $2" | sha256sum -c --quiet
}
fetch https://github.com/libsdl-org/SDL/releases/download/release-$SDL/SDL3-devel-$SDL-mingw.tar.gz $OUT/dep/sdl-$SDL.tgz $SDL_SUM
fetch https://api.nuget.org/v3-flatcontainer/avalonia.angle.windows.natives/$ANGLE/avalonia.angle.windows.natives.$ANGLE.nupkg $OUT/dep/angle-$ANGLE.zip $ANGLE_SUM
[ -d $OUT/dep/SDL3-$SDL ] || tar xzf $OUT/dep/sdl-$SDL.tgz -C $OUT/dep
[ -d $OUT/dep/angle-$ANGLE ] || unzip -qo $OUT/dep/angle-$ANGLE.zip -d $OUT/dep/angle-$ANGLE
S=$OUT/dep/SDL3-$SDL/x86_64-w64-mingw32 A=$OUT/dep/angle-$ANGLE

# The headers of OpenGL ES, without the rest of Linux's
mkdir -p $OUT/include
for d in EGL GLES2 GLES3 KHR; do ln -sfn /usr/include/$d $OUT/include/$d; done
# ANGLE is one library here, in which the functions of EGL go by EGL_Initialize instead of eglInitialize
{
    echo 'LIBRARY av_libglesv2.dll'; echo EXPORTS
    x86_64-w64-mingw32-objdump -p $A/runtimes/win-x64/native/av_libglesv2.dll | sed -nE 's/^\s*\[ *[0-9]+\] (\+base\[ *[0-9]+\] +[0-9a-f]+ )?((EGL_|gl)[A-Za-z0-9]+)$/\2/p' | sort -u |
        sed -E 's/^EGL_(.*)$/egl\1 == EGL_\1/'
} > $OUT/angle.def
x86_64-w64-mingw32-dlltool -d $OUT/angle.def -l $OUT/libangle.a

build() { # folder name
    local g=$1 name=$2 o=$OUT/$1 src=../$1/src rs=../boostline/third_party/RocketSim dir=$OUT/out/$2
    local VERSION=0.3.6
    if [[ "$g" == boostline ]]; then VERSION=0.3.7; fi
    local flags="-O2 -DNDEBUG -DVERSION_NAME=$VERSION -DGAME_NAME=\\\"$name\\\" -D${g^^} -DRS_DONT_LOG -DRS_MAX_SPEED -ffunction-sections -fdata-sections -fno-math-errno -ffp-contract=off -std=gnu++20"
    mkdir -p "$o" "$dir"
    local config=$o/build.flags
    if ! test -f "$config" || [[ $(cat "$config") != "$flags" ]]; then
        rm -f "$o"/*.o
        printf '%s\n' "$flags" > "$config"
    fi
    {
        find $rs -name '*.cpp' | while read -r f; do echo "$f $o/rs$(echo "${f#$rs}" | tr / _).o -w"; done
        for f in $src/*.cpp; do case $f in *main_android*) ;; *) echo "$f $o/$(basename "$f").o -w";; esac; done
        for f in lan far web; do echo "../lan/$f.cpp $o/lan_$f.o -Wall -DJUICE_STATIC -D_WIN32_WINNT=0x0A00 -DCODES_URL=\\\"${CODES_URL:-}\\\""; done
        echo "main_windows.cpp $o/main_windows.o -Wall -I$src -I$S/include"
    } | while read -r f obj more; do
        # only what changed, or whose headers did
        [ "$f" = ../lan/far.cpp ] || [ -n "${FORCE:-}" ] || [ ! -f "$obj" ] || [ -n "$(find "$f" $src ../lan build.sh -name '*.h' -newer "$obj" -o -samefile "$f" -newer "$obj")" ] || continue
        echo "$CXX $flags $more -DEGL_NO_PLATFORM_SPECIFIC_TYPES -I$OUT/include -c $f -o $obj"
    done | xargs -P "$(nproc)" -d '\n' -I{} sh -c '{}'
    for f in $J/src/*.c; do [ -f "$o/juice_$(basename "$f").o" ] || echo "${CXX/g++/gcc} -O2 -DNDEBUG -w -D_WIN32_WINNT=0x0A00 -DWIN32_LEAN_AND_MEAN -DJUICE_STATIC -DUSE_NETTLE=0 -DNO_SERVER -I$J/include/juice -I$J/include -c $f -o $o/juice_$(basename "$f").o"; done | xargs -P "$(nproc)" -d '\n' -I{} sh -c '{}'
    convert ../$g/android/res/drawable-xhdpi/icon.png -background none -define icon:auto-resize=256,64,48,32,24,16 $o/icon.ico
    local v=${VERSION//./,},0
    cat > $o/game.rc <<RC
1 ICON "$o/icon.ico"
1 24 "game.manifest"
1 VERSIONINFO FILEVERSION $v PRODUCTVERSION $v
{ BLOCK "StringFileInfo" { BLOCK "040904b0" { VALUE "FileDescription", "$name" VALUE "ProductName", "$name" VALUE "FileVersion", "$VERSION" VALUE "ProductVersion", "$VERSION" VALUE "OriginalFilename", "$name.exe" } }
  BLOCK "VarFileInfo" { VALUE "Translation", 0x409, 1200 } }
RC
    x86_64-w64-mingw32-windres $o/game.rc -O coff -o $o/game.res.o
    $CXX -mwindows -static -s -Wl,--gc-sections,--dynamicbase,--nxcompat,--high-entropy-va $o/*.o -o "$dir/$name.exe" -L$S/lib -Wl,-Bdynamic -lSDL3 -Wl,-Bstatic $OUT/libangle.a -lshell32 -lws2_32 -lwinhttp -lbcrypt
    verify_join_service "$dir/$name.exe"
    cp $S/bin/SDL3.dll $A/runtimes/win-x64/native/av_libglesv2.dll "$dir/"
    { echo "$name uses the following."; echo; echo "SDL"; cat $OUT/dep/SDL3-$SDL/LICENSE.txt; echo; echo "ANGLE"; cat $A/LICENSE; echo; echo "RocketSim"; cat $rs/LICENSE; echo; echo "Bullet"; cat $rs/libsrc/bullet3-3.24/LICENSE.txt; echo
      echo "Barlow Condensed"; cat ../boostline/third_party/BarlowCondensed-OFL.txt; } > "$dir/NOTICES.txt"
    makensis -V2 -DNAME="$name" -DVERSION=$VERSION -DDIR="$dir" -DICON="$o/icon.ico" -DOUT="$OUT/out/$name-Windows-$VERSION-x64-setup.exe" installer.nsi
    # The package for the Microsoft Store. Partner Center gives out the three names once the game's own name is reserved there
    local p=$o/package id=${g^^}_IDENTITY about
    [ $g = boostline ] && about="Rocket cars, one ball, two goals." || about="Neon anti-gravity racing for one to four."
    rm -rf $p; mkdir -p $p/Assets; cp "$dir"/* $p/
    local art=../$g/android/res/drawable-xhdpi
    convert $art/icon.png -resize 44x44 $p/Assets/Square44.png
    convert $art/icon.png -resize 50x50 $p/Assets/Store.png
    convert $art/icon.png -resize 150x150 $p/Assets/Square150.png
    convert $art/banner.png -resize 310x150^ -gravity center -extent 310x150 $p/Assets/Wide310.png
    sed -e "s/@IDENTITY@/${!id:-$name.Experimental}/; s/@PUBLISHER@/${PUBLISHER:-CN=Experimental}/; s/@PUBLISHER_NAME@/${PUBLISHER_NAME:-Experimental}/; s/@VERSION@/$VERSION/; s/@NAME@/$name/g; s/@ABOUT@/$about/" AppxManifest.xml > $p/AppxManifest.xml
    python3 msix.py $p "$OUT/out/$name-Windows-$VERSION-x64.msix"
    ls -l "$dir" "$OUT/out/$name-Windows-$VERSION-x64-setup.exe"
}
what=${1:-all}
case $what in all|boostline) build boostline Boostline;; esac
case $what in all|driftline) build driftline Driftline;; esac
