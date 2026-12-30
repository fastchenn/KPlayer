#!/bin/bash
set -euo pipefail
# Original 24dp vectors from google/material-design-icons, Apache 2.0.
# Revision 10ecc14790612ca8fd164e3f4ffe9c16fc50d5b7. Use the original
# transparent silhouettes as template images, with tint applied by UIKit.
out=$1
manifest=ios/Portable/material.json
for icon in $(jq -r 'keys[]' "$manifest"); do
    jq -r --arg name "$icon" '.[$name]' "$manifest" | rsvg-convert -w 96 -h 96 -o "$out/md_$icon.png"
done
cp ios/Portable/MaterialIcons-LICENSE.txt "$out/"
cp ios/Portable/frameworks.lock "$out/"
cp LICENSE "$out/KPlayer-LICENSE.txt"
