#!/bin/bash
# Builds one APK per CPU type in build/. Needs the Android NDK and SDK build tools, nothing else.
#   NDK=/path/to/ndk BUILD_TOOLS=/path/to/build-tools/35.0.0 PLATFORM=/path/to/platforms/android-35 ./build.sh
#   KEYSTORE, KEY_PASS: signing key. Without them a throwaway debug key is made.
#   UNSIGNED=1: leave aligned unsigned APKs for offline signing.
set -euo pipefail
cd "$(dirname "$0")"
source ../lan/release-codes.sh
VERSION=2.10.3 VERSION_CODE=34 MIN_SDK=26
: "${NDK:?}" "${BUILD_TOOLS:?}" "${PLATFORM:?}"
BIN=$(echo "$NDK"/toolchains/llvm/prebuilt/*/bin)
GLUE=$NDK/sources/android/native_app_glue
OUT=build; mkdir -p $OUT/apk
SHARED=../boostline/third_party   # the physics engine and the font are shared with Boostline
RS=$SHARED/RocketSim

build_abi() { # abi target flags
    local abi=$1 target=$2; shift 2
    local o=$OUT/$abi flags="--target=$target$MIN_SDK -O2 -flto -DNDEBUG -DVERSION_NAME=$VERSION -DRS_DONT_LOG -DRS_MAX_SPEED -fPIC -fvisibility=hidden -ffunction-sections -fdata-sections -fno-math-errno -ffp-contract=off $*"
    mkdir -p $o
    {
        find $RS -name '*.cpp' | while read -r f; do echo "$BIN/clang++ $flags -std=c++20 -w -c $f -o $o/rs$(echo "${f#$RS}" | tr / _).o"; done
        for f in track physics tricks race bot settings input audio cars world render game hud menu online main_android; do
            echo "$BIN/clang++ $flags -std=c++20 -Wall -Wno-overloaded-virtual -Wno-null-arithmetic -Wno-null-conversion -Wno-reorder-ctor -I$GLUE -c src/$f.cpp -o $o/$f.o"
        done
        for f in lan far web; do echo "$BIN/clang++ $flags -std=c++20 -Wall -DJUICE_STATIC -DCODES_URL='\"${CODES_URL:-}\"' -c ../lan/$f.cpp -o $o/lan_$f.o"; done
        for f in ../lan/third_party/libjuice/src/*.c; do echo "$BIN/clang $flags -w -DJUICE_STATIC -DUSE_NETTLE=0 -DNO_SERVER -I../lan/third_party/libjuice/include/juice -I../lan/third_party/libjuice/include -c $f -o $o/juice_$(basename $f).o"; done
        echo "$BIN/clang $flags -Wno-unused-parameter -c $GLUE/android_native_app_glue.c -o $o/glue.o"
    } | xargs -P "$(nproc)" -d '\n' -I{} sh -c '{} || exit 255'
    mkdir -p $OUT/apk/lib/$abi
    # Android looks for one function. Whatever else is visible outside (the C++ library, the physics) could not be left out when unused
    $BIN/clang++ $flags -shared $o/*.o -o $OUT/apk/lib/$abi/libdriftline.so -static-libstdc++ \
        -Wl,--gc-sections,--icf=all,--no-undefined,-s,-z,max-page-size=16384 -u ANativeActivity_onCreate \
        -Wl,--version-script=android/exports.map,-Bsymbolic,--hash-style=gnu,--pack-dyn-relocs=android \
        -landroid -lEGL -lGLESv2 -laaudio -llog -lm
    verify_join_service "$OUT/apk/lib/$abi/libdriftline.so"
}
rm -rf $OUT/apk
build_abi armeabi-v7a armv7a-linux-androideabi -march=armv7-a -mfpu=neon-vfpv4 -mthumb -mtune=cortex-a53
build_abi arm64-v8a aarch64-linux-android -mtune=cortex-a53

mkdir -p $OUT/assets
{ cat $RS/LICENSE; echo; cat $RS/libsrc/bullet3-3.24/LICENSE.txt; echo; cat $SHARED/BarlowCondensed-OFL.txt; } > $OUT/assets/NOTICES.txt
if [ "${UNSIGNED:-0}" != 1 ] && [ -z "${KEYSTORE:-}" ]; then
    KEYSTORE=$OUT/debug.p12 KEY_PASS=android
    [ -f $KEYSTORE ] || keytool -genkeypair -keystore $KEYSTORE -storetype PKCS12 -storepass android -alias driftline -keyalg RSA -keysize 2048 -validity 10000 -dname CN=Debug
fi
export KEY_PASS
"$BUILD_TOOLS"/aapt2 compile --dir android/res -o $OUT/res.zip
for abi in armeabi-v7a arm64-v8a; do
    apk=$OUT/Driftline-$VERSION-$abi.apk
    "$BUILD_TOOLS"/aapt2 link -I "$PLATFORM"/android.jar --manifest android/AndroidManifest.xml $OUT/res.zip -A $OUT/assets -o $OUT/raw.apk \
        --min-sdk-version $MIN_SDK --target-sdk-version 35 --version-code $VERSION_CODE --version-name $VERSION
    (cd $OUT/apk && zip -q -0 -X ../raw.apk lib/$abi/libdriftline.so)
    "$BUILD_TOOLS"/zipalign -f -P 16 4 $OUT/raw.apk $OUT/aligned.apk
    if [ "${UNSIGNED:-0}" = 1 ]; then
        mv $OUT/aligned.apk "${apk%.apk}-unsigned.apk"
        ls -l "${apk%.apk}-unsigned.apk"
    else
        "$BUILD_TOOLS"/apksigner sign --ks "$KEYSTORE" --ks-pass env:KEY_PASS --out $apk $OUT/aligned.apk
        "$BUILD_TOOLS"/apksigner verify $apk
        ls -l $apk
    fi
done
