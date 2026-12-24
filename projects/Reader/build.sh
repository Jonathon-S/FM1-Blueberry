#!/bin/bash
set -euo pipefail
cd "$(dirname "$0")/.."
export PATH="$HOME/.cargo/bin:$PATH" CARGO_TARGET_DIR="$PWD/build/cargo" MACOSX_DEPLOYMENT_TARGET=14.0
pin=7cd66e03895f820e2d777df401c1ff22ff4987d9
src=build/reader-source
mkdir -p "$src"
export RUSTFLAGS="${RUSTFLAGS:-} --remap-path-prefix=$HOME=~"
git -C "${M_FLASHER:-build/m-flasher}" archive "$pin" src data LICENSE | tar -xf - -C "$src"
# Keep the stock backup format and loader. Identify the actual client in
# permission prompts, diagnostics and backup metadata.
sed -i '' 's/M-Flasher/Blueberry Projects/g' "$src/src/macos.rs"
sed -i '' 's/run M-Flasher with sudo/allow Blueberry Projects to access USB and reconnect the FM-1/g' "$src/src/usb.rs"
sed -i '' 's/m-flasher {}/Blueberry Projects {}/' "$src/src/ops.rs"
# Extend the already-open USB session with temporary LCD feedback and
# the upstream fixed restart. Fail closed if the pinned read loop changes.
python3 - "$src/src/jl.rs" <<'PYTHON'
import sys
from pathlib import Path
p=Path(sys.argv[1])
s=p.read_text()
for old,new in [
    ("pub struct Connection<S: Scsi> {", "pub struct Connection<S: Scsi> {\n    lcd_active: bool, pub from_fm1_midi: bool,"),
    ("let mut c = Connection { path:", "let mut c = Connection { lcd_active:false, from_fm1_midi:false, path:"),
    ("            done += k;\n            progress(done);", """            done += k;
            if addr == 0 && n == crate::boards::FLASH_SIZE {
                self.transfer_progress(&out[..done],done-k);
            }
            progress(done);""")]:
    assert s.count(old)==1, old
    s=s.replace(old,new)
p.write_text(s+'\ninclude!(concat!(env!("CARGO_MANIFEST_DIR"), "/transfer.rs"));\n')
PYTHON
cargo build --offline --locked --release --manifest-path Reader/Cargo.toml
cp "$CARGO_TARGET_DIR/release/BlueberryUSB" build/BlueberryUSB
# The delivered binary must be portable outside this build machine.
otool -L build/BlueberryUSB | awk 'NR>1 && $1 !~ /^\/(System|usr\/lib)\// {print "Unexpected dependency", $1;exit 1}'
# Include dependency notices from the exact locked sources.
cargo metadata --offline --locked --format-version 1 --filter-platform aarch64-apple-darwin --manifest-path Reader/Cargo.toml >build/reader-meta.json
python3 - <<'PY'
from pathlib import Path
import json, shutil
out = Path("build/USB-Credits")
out.mkdir(exist_ok=True)
shutil.copy("build/reader-source/LICENSE", out/"M-Flasher-LICENSE")
shutil.copy("build/reader-source/data/NOTICE.md",out/"M-Flasher-data.md")
notes = ["BlueberryUSB uses M-Flasher 0.5.1 (MIT, Julius Vitkauskas) with a backup-only entry point.",
         "https://github.com/jvitkauskas/m-flasher/tree/7cd66e03895f820e2d777df401c1ff22ff4987d9",
         "Normal restart uses M-Flasher 0.13.0 (MIT) and pi32v2-isa reset.S (MIT-0).",
         "https://github.com/jvitkauskas/m-flasher/blob/018e3de02f7395f576a5b49f183102e045d09535/src/jl.rs",
         "libusb is compiled from the source in libusb1-sys (LGPL 2.1 or later).", ""]
for pkg in json.load(open('build/reader-meta.json'))['packages']:
    if not pkg['source']: continue
    base = Path(pkg['manifest_path']).parent
    name = pkg['name']+'-'+pkg['version']
    notes.append(f"{name}  {pkg['license']}  https://crates.io/crates/{pkg['name']}/{pkg['version']}")
    for item in [*base.glob('LICENSE*'),*base.glob('COPYING*'),base/'libusb/COPYING',base/'libusb/AUTHORS']:
        if item.is_file(): shutil.copy(item,out/(name+'-'+item.name))
(out/'NOTICE.txt').write_text('\n'.join(notes)+'\n')
PY
