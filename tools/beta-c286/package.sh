#!/bin/bash
# Package a local release directory containing the three matching kexts.
set -euo pipefail
cd "$(dirname "$0")/../.."
out=${1:?Supply absolute release folder}
[[ $out == /* && -d "$out/Kexts" ]]
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
label=org.unopco.awdl-system-receive
dst="$tmp/root/Library/PrivilegedHelperTools/$label"
mkdir -p "$dst" "$tmp/root/Library/LaunchDaemons" "$tmp/scripts"
src=tools/beta-c286
cp "$src"/{prepare.py,01-Prepare.command} "$out/"
cp "$src"/{preinstall,postinstall} "$tmp/scripts/"
python3 - "$out" <<'PY'
import sys,plistlib,hashlib
from pathlib import Path
out=Path(sys.argv[1])
base=out/'Kexts'
files={str(f.relative_to(base)):hashlib.sha256(f.read_bytes()).hexdigest() for f in base.rglob('*') if f.is_file()}
assert len(files)==6
assert files['AirportItlwm.kext/Contents/MacOS/AirportItlwm']=='6f4b80b70e67467471d60b526af1f187edeb1dba5af9b35b08ff54200313ca4a'
assert files['BlueToolB01.kext/Contents/MacOS/BlueToolFixup']=='bdb060d4ec2cee2f2364849d54ed5df5e3a5b2659ea4f8f818c0159842cf35c2'
assert files['BTLEAdvFixup.kext/Contents/MacOS/BTLEAdvFixup']=='58cca8f7edd36c6b05fef279799873ecf57916855079ded2cdbb20cf734a3527'
(out/'kexts.plist').write_bytes(plistlib.dumps(files))
PY
bash tools/awdl-receive-switch/build-system-receive.sh "$out/Kexts/AirportItlwm.kext"
h=build/system-receive
grep -Fx '14D13CDD-6695-36A8-B804-51B6CAF61D96' "$h/driver-uuid"
cp "$h"/{system-mode-watch,listener-context-trial,native-search-probe,system-receive.py,driver-uuid} "$dst/"
cp "$h/$label.plist" "$tmp/root/Library/LaunchDaemons/"
chmod 755 "$tmp"/root "$tmp"/root/Library "$tmp"/root/Library/* "$dst" "$tmp/scripts/"* "$dst"/{system-mode-watch,listener-context-trial,native-search-probe}
chmod 644 "$dst"/{driver-uuid,system-receive.py} "$tmp"/root/Library/LaunchDaemons/*
pkgbuild --root "$tmp/root" --scripts "$tmp/scripts" --ownership recommended \
  --identifier org.unopco.yammy.c286.receiver --version 2.0.286 --install-location / "$out/02-Receiver.pkg"
