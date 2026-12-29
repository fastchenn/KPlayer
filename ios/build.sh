#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
xcodebuild -version
xcrun --sdk macosx swiftc -swift-version 5 -parse-as-library Sources/DAV.swift Tests/DAVTests.swift -o build/dav-tests
build/dav-tests

build_app() {
    local sdk="$1" target="$2" app="$3"
    mkdir -p "$app"
    xcrun --sdk "$sdk" swiftc -swift-version 5 -parse-as-library -O \
        -target "$target" -sdk "$(xcrun --sdk "$sdk" --show-sdk-path)" \
        -module-name KPlayer Sources/*.swift -o "$app/KPlayer"
    cp Info.plist "$app/Info.plist"
    local icon
    icon="$(find ../app/src/main/res -iname 'launcher_portrait.*' | head -1)"
    if [[ -n "$icon" ]]; then
        for spec in 120:60@2x 180:60@3x 76:76 152:76@2x 167:83.5@2x; do
            sips -s format png -z "${spec%:*}" "${spec%:*}" "$icon" --out "$app/Icon${spec#*:}.png" >/dev/null
        done
    fi
    plutil -lint "$app/Info.plist"
}
app=build/Payload/KPlayer.app
rm -rf build/Payload
build_app iphoneos arm64-apple-ios16.0 "$app"
plutil -insert CFBundleSupportedPlatforms -json '["iPhoneOS"]' "$app/Info.plist"
plutil -insert DTPlatformName -string iphoneos "$app/Info.plist"
if codesign -d "$app/KPlayer" 2>/dev/null; then
    codesign --remove-signature "$app/KPlayer"
fi
if codesign -d "$app/KPlayer" 2>/dev/null; then exit 1; fi
xcrun lipo -verify_arch arm64 "$app/KPlayer"
xcrun vtool -show-build "$app/KPlayer" | tee build/platform.txt
grep -E 'platform +IOS[[:space:]]*$' build/platform.txt
(
    cd build
    ipa=KPlayer-iOS-0.1.0-unsigned.ipa
    rm -f "$ipa"
    zip -q -r "$ipa" Payload
    unzip -t "$ipa"
    shasum -a 256 "$ipa" | tee SHA256SUMS.txt
)

# Exercise the real AVAssetResourceLoader against a disposable WebDAV server.
xcrun --sdk macosx swiftc -swift-version 5 -parse-as-library \
    Sources/DAV.swift Sources/Stream.swift Tests/StreamTests.swift -o build/stream-tests
rm -f build/port
python3 Tests/server.py build/port &
fixture=$!
trap 'kill "$fixture" 2>/dev/null || true' EXIT
for i in {1..60}; do
    if [[ -s build/port ]]; then break; fi
    sleep 0.1
done
python3 -c 'import subprocess, sys; subprocess.run(["build/stream-tests", sys.argv[1]], check=True, timeout=45)' "$(cat build/port)"
