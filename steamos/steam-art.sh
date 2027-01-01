#!/bin/bash
# Generate Steam variants from the games' own Android artwork and gameplay.
set -eu
out="$1/steam-art"
mkdir -p "$out"
font=/usr/share/fonts/truetype/dejavu/DejaVuSansCondensed-Bold.ttf
for name in Boostline Driftline; do
    src="$2/${name,,}"
    art="$src/android/res/drawable-xhdpi"
    base="$out/$name"
    if [[ $name == Boostline ]]; then
        scene=gameplay; title=BOOST; color='#61eaff'; crop=1060x342+115+172
    else
        scene=race; title=DRIFT; color='#ff739b'; crop=750x242+302+202
    fi
    convert "$src/docs/$scene.png" -crop "$crop" +repage -resize '1920x620^' -gravity center -extent 1920x620 -strip PNG24:"$base-hero.png"
    convert "$art/icon.png" -resize 256x256 "$base-icon.png"
    convert -background none -font "$font" -pointsize 130 -stroke '#090c24' -strokewidth 6 -fill white "label:$title" -fill "$color" label:LINE +append -shear -10x0 -trim +repage -bordercolor none -border 12 "$base-logo.png"
    convert "$art/icon.png" -resize 920x920 -gravity center -extent 920x430 -blur 0x25 -brightness-contrast -30x0 \
        \( "$art/banner.png" -resize x430 -alpha set -channel A -virtual-pixel transparent -blur 0x14 +channel \) -gravity center -composite -strip PNG24:"$base-landscape.png"
    convert "$art/icon.png" -resize '600x900^' -gravity center -extent 600x900 -blur 0x30 \
        \( "$art/icon.png" -resize 600x600 \) -gravity south -composite \
        \( -size 600x520 -define gradient:vector=0,240,0,520 gradient:'#090e27-#090e2700' \) -gravity north -composite \
        \( "$base-logo.png" -resize 540x \) -gravity north -geometry +0+78 -composite -strip PNG24:"$base-portrait.png"
done
