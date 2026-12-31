#!/bin/bash
set -euo pipefail
sdk="$PWD/sdk/iPhoneOS16.5.sdk"
if ! command -v lld-18 || ! command -v convert || ! command -v rsvg-convert; then
    sudo apt-get update -qq
    sudo apt-get install -y --no-install-recommends lld-18 imagemagick librsvg2-bin
fi
python3 ios/Portable/frameworks.py
app=ios/build/Payload/KPlayer.app
mkdir -p "$app"
clang -target arm64-apple-ios16.0 -isysroot "$sdk" -fobjc-arc -fblocks -Os -Wall -Iios/build/native/include -Iios/build/native/include/libmpv \
    -Werror=objc-method-access -Werror=incompatible-pointer-types -c ios/Portable/main.m -o ios/build/main.o
lld-18 -flavor darwin -arch arm64 -platform_version ios 16.0 16.5 -syslibroot "$sdk" -no_adhoc_codesign \
    -o "$app/KPlayer" ios/build/main.o -u _mpv_create -dead_strip @ios/build/native/link.rsp -lSystem -lobjc -framework Foundation -framework UIKit \
    -framework AVKit -framework AVFoundation -framework CoreMedia -framework Security \
    -framework UniformTypeIdentifiers -framework CoreFoundation -framework CoreGraphics -framework AudioToolbox -framework CoreVideo -framework Metal \
    -framework VideoToolbox -framework QuartzCore -framework CoreAudio -framework CoreText -framework CoreImage \
    -framework Accelerate -framework IOSurface -framework OpenGLES -framework CoreServices \
    -lbz2 -liconv -lexpat -lresolv -lxml2 -lz -lc++ -lc++abi -lsqlite3
icon=ios/Portable/AppIcon.jpg
# Use a full-bleed opaque RGB image. iOS applies the corner mask.
for spec in 20:20 40:20@2x 60:20@3x 29:29 58:29@2x 87:29@3x 40:40 80:40@2x 120:40@3x 120:60@2x 180:60@3x 76:76 152:76@2x 167:83.5@2x; do
    convert "$icon" -colorspace sRGB -filter Lanczos -resize "${spec%:*}x${spec%:*}" -strip -alpha off "PNG24:$app/Icon${spec#*:}.png"
done
bash ios/Portable/icons.sh "$app"
file "$app/KPlayer"
cd ios/build
python3 ../Portable/verify.py
shasum -a 256 KPlayer-iOS-1.0.0.ipa | tee SHA256SUMS.txt
