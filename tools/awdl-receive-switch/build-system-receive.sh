#!/bin/bash
# Build the C286 helper locally. Never write to EFI, /Library or launchd.
set -euo pipefail
cd "$(dirname "$0")/../.."
src=tools/awdl-receive-switch
out=build/system-receive
driver=${1:-build/wifi/Release/Sequoia/AirportItlwm.kext}
binary="$driver/Contents/MacOS/AirportItlwm"
test -f "$binary" || { echo "Missing $binary" >&2; exit 1; }
uuid=$(xcrun dwarfdump --uuid "$binary" | awk '$3=="(x86_64)" {print $2}')
[[ $uuid =~ ^[0-9A-Fa-f]{8}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{4}-[0-9A-Fa-f]{12}$ ]] || exit 1
mkdir -p "$out"
rm -f "$out/driver-uuid"
bash tools/listener-context-trial/build.sh
cp build/listener-context-trial/listener-context-trial "$out/"
xcrun clang -fobjc-arc -framework Foundation -framework IOKit \
  "$src/native-search-probe.m" -o "$out/native-search-probe"
"$out/native-search-probe" --self-test
sdk=$(xcrun --sdk macosx --show-sdk-path)
xcrun clang -fobjc-arc -framework Foundation -F "$sdk/System/Library/PrivateFrameworks" \
  -framework Sharing "$src/system-mode-watch.m" -o "$out/system-mode-watch"
codesign --force --sign - --entitlements "$src/airdrop-mode-probe.entitlements" "$out/system-mode-watch"
codesign --verify "$out/system-mode-watch"
cp "$src/system-receive.py" "$src/org.unopco.awdl-system-receive.plist" "$out/"
plutil -lint "$out/org.unopco.awdl-system-receive.plist"
/usr/bin/python3 -I -B -c 'import runpy; runpy.run_path("build/system-receive/system-receive.py")'
printf '%s\n' "$uuid" > "$out/driver-uuid"
echo "Built $out for $uuid"
