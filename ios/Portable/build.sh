#!/bin/bash
set -euo pipefail
sdk="$PWD/sdk/iPhoneOS16.5.sdk"
if ! command -v lld-18 || ! command -v convert; then
    sudo apt-get update -qq
    sudo apt-get install -y --no-install-recommends lld-18 imagemagick
fi
app=ios/build/Payload/KPlayer.app
mkdir -p "$app"
clang -target arm64-apple-ios16.0 -isysroot "$sdk" -fobjc-arc -fblocks -Os -Wall \
    -Werror=objc-method-access -Werror=incompatible-pointer-types -c ios/Portable/main.m -o ios/build/main.o
lld-18 -flavor darwin -arch arm64 -platform_version ios 16.0 16.5 -syslibroot "$sdk" -no_adhoc_codesign \
    -o "$app/KPlayer" ios/build/main.o -lSystem -lobjc -framework Foundation -framework UIKit \
    -framework AVKit -framework AVFoundation -framework CoreMedia -framework Security \
    -framework UniformTypeIdentifiers -framework CoreFoundation -framework CoreGraphics
icon="$(find app/src/main/res -iname 'launcher_portrait.*' -print -quit)"
for spec in 120:60@2x 180:60@3x 76:76 152:76@2x 167:83.5@2x; do
    convert "$icon" -resize "${spec%:*}x${spec%:*}^" -gravity center -extent "${spec%:*}x${spec%:*}" -background '#101715' -alpha remove -alpha off "$app/Icon${spec#*:}.png"
done
file "$app/KPlayer"
cd ios/build
python3 ../Portable/verify.py
shasum -a 256 KPlayer-iOS-0.1.0-preview.ipa | tee SHA256SUMS.txt
