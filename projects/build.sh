#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")"
mkdir -p build
if [[ "${1:-}" != "--ui" ]];then bash engine.sh;fi
bash Reader/build.sh
app="build/Blueberry Projects.app"
dest="$app/Contents"
mkdir -p "$dest"/{Helpers,MacOS,Resources}
cp build/Blueberry{35,36,USB} "$dest/Helpers/"
cp -R build/USB-Credits "$dest/Resources/"
repo=..
cp "$repo/assets/blueberry.png" "$dest/Resources/"
python3 - "$dest/Resources" <<'ICON'
from pathlib import Path
import struct, subprocess, sys
resources = Path(sys.argv[1])
def chunk(code, data):
    return struct.pack(">4sI", code, 8 + len(data)) + data
parts = []
for tag, size in [(b'icp4',16),(b'icp5',32),(b'icp6',64),(b'ic07',128),(b'ic08',256),(b'ic09',512),(b'ic10',1024)]:
    subprocess.run(["sips","-Z",str(size),resources/"blueberry.png","--out","build/icon.png"],check=True,stdout=subprocess.DEVNULL)
    parts.append(chunk(tag, Path("build/icon.png").read_bytes()))
(resources/"Blueberry.icns").write_bytes(chunk(b'icns', b''.join(parts)))
ICON
cp LICENSE "$repo"/{SAMPLES-NOTICE.md,THIRD_PARTY.md} "$dest/Resources/"
cp -R "$repo/licenses" "$dest/Resources/"
cat >"$dest/Info.plist" <<'PLIST'
<?xml version="1.0" encoding="UTF-8"?>
<plist version="1.0"><dict>
<key>CFBundleIconFile</key><string>Blueberry</string>
<key>CFBundleName</key><string>Blueberry Projects</string>
<key>CFBundleExecutable</key><string>Blueberry Projects</string>
<key>CFBundleIdentifier</key><string>com.jonathons.blueberry-projects</string>
<key>CFBundleVersion</key><string>5</string>
<key>CFBundleShortVersionString</key><string>1.4</string>
<key>CFBundlePackageType</key><string>APPL</string>
<key>NSHighResolutionCapable</key><true/>
<key>NSPrincipalClass</key><string>NSApplication</string>
<key>NSRemovableVolumesUsageDescription</key><string>Read the connected FM-1 to back up your Blueberry projects.</string>
<key>LSMinimumSystemVersion</key><string>14.0</string>
</dict></plist>
PLIST
swiftc -target arm64-apple-macos14 -module-cache-path "$PWD/build/cache" -swift-version 5 -O Sources/*.swift -o "$dest/MacOS/Blueberry Projects"
for helper in "$dest"/Helpers/Blueberry*;do codesign -f -s - "$helper";done
codesign -f -s - "$app"
codesign --verify --strict --deep "$app"
ditto -c -k --keepParent "$app" build/Blueberry-Projects-Mac.zip
