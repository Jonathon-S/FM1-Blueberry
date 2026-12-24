#!/usr/bin/env python3
# Portions Copyright (C) 2026 ChoralRoot FM-1 contributors
# Modifications Copyright (C) 2026 Kerem Kilic (Ellic Studio)
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments
"""Build and check the Blueberry application for local review."""
import hashlib
import os
import platform
import re
import shlex
import struct
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path

SRC = Path(__file__).resolve().parents[1]
FW = SRC / "firmware"
OUT = SRC / "build"
GEN = OUT / "gen"
sys.path.insert(0, str(SRC / "tools"))

STB = OUT / "stub"
STUB_XIP = 0x02000120
STUB_LEN = 0xEE0
APP_XIP = 0x02001000                # validated body entry, reached through the independent stub
APP_SLOT = 0xBCFBC
BODY_MAX = 0xBB000
DOCKER_IMAGE = os.environ.get("JIELI_DOCKER_IMAGE", "debian:bookworm-slim")
CFLAGS = ["-Os", "-ffunction-sections", "-fno-builtin", "-Wall", "-Wno-unused-function", "-DSAMPLE_BLOB=1", "-DADDITIVE_BANK_BLOB=1"]
LINE = re.compile(r"^\s*([0-9a-f]+):\s+((?:[0-9a-f]{2} )+)\s*\t(.*)$")

PRODUCT = "FM-1_25830001"
VERSION = "0.1.10"


def toolchain():
    tc = os.environ.get("JIELI_TOOLCHAIN")
    if not tc or not (Path(tc) / "pi32v2" / "bin" / "clang").exists():
        raise SystemExit("JIELI_TOOLCHAIN must point at the JieLi Linux toolchain "
                         "(the directory with pi32v2/ and common/; see tools/get_toolchain.sh)")
    return Path(tc).resolve()


def use_docker():
    native = platform.system() == "Linux" and platform.machine() in ("x86_64", "AMD64")
    return os.environ.get("JIELI_DOCKER", "0" if native else "1") == "1"


LAST_ERR = ""                       # what the last failed toolchain call said (build_app: XIP overflowed)


def tc(tool, *args):
    """run a toolchain binary (pi32v2/bin/..., common/bin/...) with cwd SRC; paths relative to SRC"""
    rel = [str(Path(a).resolve().relative_to(SRC)) if isinstance(a, Path) else a for a in args]
    if tool == "cc":                # the toolchain's cc wrapper needs python3; call clang directly
        tool, rel = "pi32v2/bin/clang", ["-target", "pi32v2", *rel]
    if use_docker():
        cmd = ["docker", "run", "--rm", "--platform", "linux/amd64", "-v", f"{SRC}:/work",
               "-v", f"{toolchain()}:/opt/jieli:ro", "-w", "/work", DOCKER_IMAGE, f"/opt/jieli/{tool}", *rel]
    else:
        cmd = [*shlex.split(os.environ.get("JIELI_RUNNER", "")), str(toolchain() / tool), *rel]
    r = subprocess.run(cmd, cwd=SRC, capture_output=True, text=True)
    if r.returncode:
        global LAST_ERR
        LAST_ERR = r.stdout + r.stderr
        sys.stderr.write(LAST_ERR)
        raise SystemExit(f"build: {tool} failed")
    if r.stderr.strip():
        sys.stderr.write(r.stderr)
    return r.stdout


def build_pool(jobs):
    return ThreadPoolExecutor(min(jobs, int(os.environ.get("FM1_BUILD_JOBS", jobs))))


def tc_all(*cmds):
    with build_pool(len(cmds)) as ex:
        return list(ex.map(lambda c: tc(*c), cmds))


def generate():
    """generated headers (fonts, icons, tables, samples)"""
    generate_wavetable()
    subprocess.run([sys.executable,str(SRC/"tools/build_reader_words.py")],cwd=SRC,check=True)
    GEN.mkdir(parents=True, exist_ok=True)
    tools = SRC / "tools"
    cmds = [[tools / "gen_font.py", GEN / "felucca_font.h"],
            [tools / "gen_tables.py", GEN / "felucca_tables.h"],
            [tools / "gen_additive_stub.py", GEN / "felucca_samples.h"],
            [tools / "gen_fm6_patches.py", GEN / "felucca_fm6.h"]]
    procs = [subprocess.Popen([sys.executable, *map(str, c)], stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                              text=True) for c in cmds]
    failed = []
    for c, p in zip(cmds, procs):
        sys.stdout.write(p.communicate()[0])
        if p.returncode:
            failed.append(c[0].name)
    if failed:
        raise SystemExit(f"build: {', '.join(failed)} failed")
    # Keep the large immutable audio blob out of the emulated C frontend.
    samples = GEN / "felucca_samples.h"
    header = samples.read_text()
    match = re.search(r"static const uint8_t SMP_DATA\[(\d+)\] = \{(.*?)\n\};", header, re.S)
    if not match:
        raise SystemExit("generated sample data declaration missing")
    blob = bytes(int(v, 0) for v in re.findall(r"0x[0-9a-fA-F]+|\d+", match[2]))
    if len(blob) != int(match[1]):
        raise SystemExit("sample blob length differs from generated declaration")
    (GEN / "samples.bin").write_bytes(blob)
    declaration = f"#ifdef SAMPLE_BLOB\nextern const uint8_t SMP_DATA[{len(blob)}];\n#else\n{match[0]}\n#endif"
    samples.write_text(header[:match.start()] + declaration + header[match.end():])
    (GEN / "samples.S").write_text('.section .rodata.samples,"a",@progbits\n.globl SMP_DATA\n.type SMP_DATA,@object\nSMP_DATA:\n.incbin "build/gen/samples.bin"\n.size SMP_DATA,.-SMP_DATA\n.balign 4\n.globl A_PCM\n.type A_PCM,@object\nA_PCM:\n.incbin "build/gen/additive.pcm"\n.size A_PCM,.-A_PCM\n.balign 4\n')


def generate_wavetable():
    """Generate the original wavetable bank and UI metadata."""
    tools = SRC / "tools"
    GEN.mkdir(parents=True, exist_ok=True)
    (GEN / "additive.pcm").write_bytes(b"\0")
    for script in ("gen_wavetable.py", "gen_master_coefficients.py"):
        subprocess.run([sys.executable, str(tools / script)], cwd=SRC, check=True)



# ---- boot stub

def build_stub():
    """firmware/stub -> app.bin's first STUB_LEN bytes (0xFF padded). Code and constants only, built from its own
    sources alone, so it is the same bytes in every build: the loader rewrites sector 0x4000 only when it changes
    (README.md#installation-safety-and-recovery). firmware/stub/stub.lock records the version and hash of the stub that is meant to ship."""
    STB.mkdir(parents=True, exist_ok=True)
    src = FW / "stub"
    tc_all(("cc", "-Ifirmware/stub", "-c", src / "crt0_stub.S", "-o", STB / "crt0_stub.o"),
           ("cc", *CFLAGS, "-Ifirmware/stub", "-c", src / "stub.c", "-o", STB / "stub.o"))
    elf = STB / "stub.elf"
    tc("pi32v2/bin/ld", "--gc-sections", "-e", "_start", "-T", src / "stub.ld",
       STB / "crt0_stub.o", STB / "stub.o", "-o", elf)
    (STB / "stub.bin").unlink(missing_ok=True)
    _, dis, hdr, syms = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, STB / "stub.bin"),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-h", elf),
                               ("common/bin/objdump", "-t", elf))
    (STB / "stub.dis").write_text(dis)
    img = (STB / "stub.bin").read_bytes()
    for ln in hdr.splitlines():     # no .data, no .bss: nothing but .text may have a size
        p = ln.split()
        if len(p) > 3 and p[0].isdigit() and p[1].startswith(".") and int(p[2], 16) and \
                p[1] not in (".text", ".shstrtab", ".symtab", ".strtab"):
            raise SystemExit(f"stub: section {p[1]} holds {int(p[2], 16)} B; the stub is code and constants only")
    m = re.search(r"^([0-9a-f]+) .*\s_start$", syms, re.M)
    if not m or int(m.group(1), 16) != STUB_XIP:
        raise SystemExit(f"stub: _start is not at {STUB_XIP:#x}")
    if img[:4] != bytes.fromhex("04818000"):
        raise SystemExit(f"stub: starts with {img[:4].hex()}, not the entry the SPL expects (goto +4; rts)")
    if img[8:14] != b"CRSTUB":
        raise SystemExit("stub: no CRSTUB signature at offset 8")
    if not img or len(img) > STUB_LEN - 256:     # keep a margin: a stub that grows to the brim cannot be fixed
        raise SystemExit(f"stub: {len(img)} B does not fit {STUB_LEN} B with 256 B to spare")
    for ln in dis.splitlines():     # nothing may call or load an address in the chip ROM (as the app's check)
        mm = LINE.match(ln)
        for v in (re.findall(r"= (-?\d+) <|call -?\d+ <[^:>]*: ([0-9a-f]+) >", mm.group(3)) if mm else ()):
            val = (int(v[0]) & 0xFFFFFFFF) if v[0] else int(v[1], 16) & 0xFFFFFFFF
            if 0xFFC00000 <= val < 0xFFD00000:
                raise SystemExit(f"stub: reference to ROM address {val:#010x}")
    used = len(img)
    img += b"\xff" * (STUB_LEN - len(img))
    ver, sha = struct.unpack_from("<H", img, 14)[0], hashlib.sha256(img).hexdigest()
    print(f"stub: {used} B of {STUB_LEN} ({100 * used / STUB_LEN:.1f}%), version {ver}, sha256 {sha[:16]}")
    lock = src / "stub.lock"
    want = lock.read_text().split() if lock.exists() else []
    if want != [str(ver), sha]:
        if os.environ.get("FM1_STUB_LOCK") == "update":
            lock.write_text(f"{ver} {sha}\n")
            print(f"stub: {lock.relative_to(SRC)} updated")
        else:
            msg = (f"the boot stub differs from {lock.relative_to(SRC)} ({' '.join(want)[:20] or 'none'}..): installing "
                   "this build rewrites sector 0x4000, the one window an interruption is not rescued in. If the "
                   "change is meant: bump STUB_VERSION (firmware/stub/stub_core.h), rebuild with "
                   "FM1_STUB_LOCK=update, and say so in the release notes")
            if VERSION:
                raise SystemExit("build: " + msg)
            print("WARNING: " + msg)
    return img


# ---- app

def build_app(stub):
    if len(stub) != STUB_LEN:
        raise ValueError("build_app requires the padded, verified boot stub")
    from pack_tables import prepare
    packed = prepare(FW, OUT)
    # Spend available XIP space on audio speed; loader/stub retain their size build.
    flags = [*CFLAGS, "-mcpu=r3", "-mfprev1", "-ffp-contract=off", "-O2", "-Ibuild/packed/hal", "-Ibuild/packed/src", "-Ibuild/packed/gen"]
    for flag in ("FELUCCA_FLASH", "FELUCCA_OTA", "FELUCCA_OTA_DRYRUN", "FELUCCA_CDC", "FELUCCA_UART",
                 "FELUCCA_ICONS", "FELUCCA_SLICE", "FELUCCA_CPU1", "FELUCCA_LOGO_TEXT", "FM1_READER"):
        v = os.environ.get(flag)    # unset: the default in firmware/src/felucca.c
        if v in ("0", "1"):
            flags.append(f"-D{flag}={v}")
    bank = os.environ.get("FM1_NOTE_VELOCITY_MAP_BANK")
    if bank:
        bank = Path(bank).resolve()
        if not bank.is_file() or any(c in str(bank) for c in '\n\r"'):
            raise ValueError("invalid note/velocity map header path")
        flags.append(f'-DFM1_NOTE_VELOCITY_MAP_BANK="{bank}"')
    flags.append(f'-DFELUCCA_ID="{PRODUCT}"')
    if VERSION:
        flags.append(f'-DFELUCCA_VERSION="{VERSION}"')
    tc_all(("cc", "-c", FW / "crt0.S", "-o", OUT / "crt0.o"),
           ("cc", "-c", FW / "hal" / "fm1_vec.S", "-o", OUT / "fm1_vec.o"),
           ("cc", "-c", FW / "hal" / "fm1_isr.S", "-o", OUT / "fm1_isr.o"),
           ("cc", "-c", FW / "hal" / "fm1_checkpoint_copy.S", "-o", OUT / "fm1_checkpoint_copy.o"),
           ("cc", "-c", FW / "hal" / "fm1_cpu1.S", "-o", OUT / "fm1_cpu1.o"),
           ("cc", "-c", GEN / "samples.S", "-o", OUT / "samples.o"),
           ("cc", *flags, "-c", packed / "src" / "felucca.c", "-o", OUT / "felucca.o"))
    elf = OUT / "felucca.elf"
    tc("pi32v2/bin/ld", "-T", packed / "app.ld", OUT / "crt0.o", OUT / "fm1_vec.o", OUT / "fm1_isr.o", OUT / "fm1_checkpoint_copy.o",
       OUT / "fm1_cpu1.o", OUT / "felucca.o", OUT / "samples.o", "-o", elf)
    return assemble_app(stub, elf)


def assemble_app(stub, elf):
    """Package every linked load section, including late foreground code."""
    if len(stub) != STUB_LEN:
        raise ValueError("assemble_app requires the verified padded boot stub")
    for sect in ("text.bin", "masterui.bin", "data.bin", "ramtext.bin", "c1text.bin"):
        (OUT / sect).unlink(missing_ok=True)
    *_, syms, dis, rt = tc_all(("common/bin/objcopy", "-O", "binary", "-j", ".text", elf, OUT / "text.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".master_ui", elf, OUT / "masterui.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".data", elf, OUT / "data.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".ram_text", elf, OUT / "ramtext.bin"),
                               ("common/bin/objcopy", "-O", "binary", "-j", ".c1_text", elf, OUT / "c1text.bin"),
                               ("common/bin/objdump", "-t", elf),
                               ("common/bin/objdump", "-d", elf),
                               ("common/bin/objdump", "-d", "-j", ".ram_text", elf))
    (OUT / "felucca.dis").write_text(dis)
    (OUT / "felucca.sym").write_text(syms)

    def symv(name):
        return int(re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M).group(1), 16)
    img = bytearray((OUT / "text.bin").read_bytes())
    # Late XIP code and the RAM initializers follow at their linker load addresses.
    for sect, lname in (("masterui.bin", "_master_ui_load"), ("ramtext.bin", "_rt_load"), ("c1text.bin", "_c1_load"), ("data.bin", "_data_load")):
        load = symv(lname)
        if load % 4:
            raise SystemExit(f"{lname} {load:#x} is not word aligned")
        blob = (OUT / sect).read_bytes() if (OUT / sect).exists() else b""
        if blob:
            if load - APP_XIP < len(img):
                raise SystemExit(f"{lname} overlaps the image")
            img += b"\xff" * (load - APP_XIP - len(img))
            img += blob
    img += b"\xff" * (-len(img) % 4)
    img = bytearray(stub) + img
    (OUT / "felucca.bin").write_bytes(img)
    return bytes(img), syms, dis, rt


def xip_instruction_errors(img, dis):
    """A linked executable section must never silently become an FF image hole."""
    errors = []
    for line in dis.splitlines():
        match = LINE.match(line)
        if not match:
            continue
        address = int(match[1], 16)
        if not APP_XIP <= address < APP_XIP + APP_SLOT:
            continue
        code = bytes.fromhex(match[2])
        offset = address - STUB_XIP
        if img[offset:offset + len(code)] != code:
            errors.append(f"linked XIP code missing/different at {address:#x}")
            if len(errors) == 3:
                break
    return errors


def check(img, syms, dis, rt):
    errors, notes = [], []
    errors += xip_instruction_errors(img, dis)
    m = re.search(r"^([0-9a-f]+) .*\s_start$", syms, re.M)
    if not m or int(m.group(1), 16) != APP_XIP:
        errors.append(f"_start is not at {APP_XIP:#x}")
    if img[:4] != bytes.fromhex("04818000"):
        errors.append(f"image starts with {img[:4].hex()}, not the entry stub")
    # RAM code runs with the flash off: no calls into XIP. The one RAM-to-RAM call allowed: the LED step the flash
    # driver's busy wait makes (fl_led_step_ram and fl_led_show_ram, both in .ram_text).
    rt_calls = [ln for ln in rt.splitlines() if re.search(r"\bcall\b", ln) and not re.search(r"<fl_led_(step|show)_ram\b", ln)]
    if rt_calls:
        errors.append(f".ram_text contains calls: {rt_calls[:3]}")
    else:
        notes.append(f".ram_text: {len([ln for ln in rt.splitlines() if LINE.match(ln)])} insns, no calls")
    mc1 = [re.search(r"^([0-9a-f]+) .*\s" + n + r"$", syms, re.M) for n in ("_c1_start", "_c1_end")]
    if all(mc1):                    # RAM code reaches flash only through pointers: a direct call links only by luck of distance
        lo, hi = (int(m.group(1), 16) for m in mc1)
        near = [ln.strip() for ln in dis.splitlines() if (mm := LINE.match(ln)) and lo <= int(mm.group(1), 16) < hi
                and re.search(r"\b(call|goto)\b", mm.group(3))
                and any(APP_XIP <= int(t, 16) < APP_XIP + APP_SLOT for t in re.findall(r": ([0-9a-f]+) >", ln))]
        if near:
            errors.append(f".c1_text jumps straight into flash (use MINI_FAR): {near[:3]}")
        notes.append(f".c1_text: {int(mc1[1].group(1), 16) - int(mc1[0].group(1), 16)} B, the second core's loop and the hot audio code in RAM")
    for ln in dis.splitlines():     # nothing may call or load an address in the chip ROM
        mm = LINE.match(ln)
        if not mm:
            continue
        for v in re.findall(r"= (-?\d+) <|call -?\d+ <[^:>]*: ([0-9a-f]+) >", mm.group(3)):
            val = (int(v[0]) & 0xFFFFFFFF) if v[0] else int(v[1], 16) & 0xFFFFFFFF
            if 0xFFC00000 <= val < 0xFFD00000:
                errors.append(f"reference to ROM address {val:#010x}")
    if len(img) - STUB_LEN > BODY_MAX:
        errors.append("app body overlaps the commit-marker sector")
    if len(img) > APP_SLOT:
        errors.append(f"image {len(img)} B exceeds the app slot")

    def sym(name):
        mm = re.search(r"^([0-9a-f]+) .*\s" + name + r"$", syms, re.M)
        return int(mm.group(1), 16) if mm else 0
    bss = sym("_bss_end") - 0x01C08000
    pool = sym("_pool_end") - sym("_pool_start")
    ram_capacity, pool_capacity = sym("_ram_capacity"), sym("_pool_capacity")
    lowram = sym("_lr_end") - sym("_lr_start")    # the SRAM below the RAM region (app.ld .lowram), up to 0x01C07F00
    notes.append(f"image {len(img)} B; RAM .data+.bss {bss} B of {ram_capacity}; lowram {lowram} B of "
                 f"{0x01C07F00 - sym('_lr_start')}; pool {pool} B of {pool_capacity}")
    if bss > ram_capacity:
        errors.append("RAM region overflow")
    if pool_capacity - pool < 8192:                     # keep >= 8 KiB of the pool spare
        errors.append(f"pool headroom {pool_capacity - pool} B < 8192 B")
    return errors, notes


# Every hardware register access lives in hal/. In src/ and loader/ (comments stripped):
#  - no volatile pointer cast, except of a C object's address (`*(volatile T *)&x`: a read-once
#    of a RAM flag shared with an ISR, e.g. usb.c ota_wire_send);
#  - no literal in a register or reserved window (core SFRs 0x10000-0x13FFF, SFC 0x40000-0x43FFF,
#    GPIO/IOMAP 0x50000-0x51FFF, CPU 0x1EE0000-0x1EEFFFF, RAM top 0x01C7F000- (boot info,
#    mailbox, vectors), XIP 0x02000000-0x020FFFFF);
#  - no inline asm, except the empty compiler barrier RING_PUBLISH() (emits no instruction);
#  - no HAL register macro (a hal/ #define that is, or expands to, a volatile access).
# Linker symbols (_bss_start[], _rt_load[], ...) are plain C objects and pass.
MMIO_LIT = re.compile(r"\b0x0*(1[0-3][0-9a-f]{3}|4[0-3][0-9a-f]{3}|5[01][0-9a-f]{3}|1ee[0-9a-f]{4}|"
                      r"1c7f[0-9a-f]{3}|20[0-9a-f]{5})u?l?\b", re.I)
MMIO_CAST = re.compile(r"\(\s*(?:const\s+)?volatile\b[^()]*\*\s*\)(?!\s*&)")
MMIO_ASM = re.compile(r"\b(?:__asm__|asm)\b(?!\s+volatile\s*\(\s*\"\"\s*:::\s*\"memory\"\s*\))")


def mmio_check():
    def strip(s):
        s = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), s, flags=re.S)
        return re.sub(r"//[^\n]*", "", s)
    defs = {}
    for h in sorted((FW / "hal").glob("*.h")):
        for m in re.finditer(r"^#define\s+(\w+)(?:\([^)]*\))?\s+(.*)$", strip(h.read_text()), re.M):
            defs[m.group(1)] = m.group(2)
    regs = {n for n, b in defs.items() if re.search(r"\bvolatile\b", b)}
    while True:                                   # macros built on register macros (FM1_WR_LIMIT_H -> FM1_X2)
        more = {n for n, b in defs.items() if n not in regs and set(re.findall(r"\w+", b)) & regs}
        if not more:
            break
        regs |= more
    errors = []
    for f in sorted((FW / "src").glob("*.[ch]")):
        for no, ln in enumerate(strip(f.read_text()).splitlines(), 1):
            where = f"{f.relative_to(FW)}:{no}"
            for rx, what in ((MMIO_LIT, "register/window address"), (MMIO_CAST, "volatile pointer cast"),
                             (MMIO_ASM, "inline asm")):
                m = rx.search(ln)
                if m:
                    errors.append(f"{where}: {what} outside hal/ ({m.group(0).strip()}); add a hal/ helper")
            used = set(re.findall(r"\b[A-Z_][A-Z0-9_]*\b", ln)) & regs
            if used:
                errors.append(f"{where}: HAL register macro {sorted(used)[0]} outside hal/; use a hal/ helper")
    return errors


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    subprocess.run([sys.executable, str(SRC / "tools/gen_drive_coefficients.py")], check=True)
    generate()
    stub = build_stub()
    try:
        img, syms, dis, rt = build_app(stub)
    except SystemExit:
        # (2.7) the flash is full: the boot logo as text ("S" and "LOOP" in the tracks' colours, splash.c) gives 4.6 KB
        if "overflow" not in LAST_ERR or os.environ.get("FELUCCA_LOGO_TEXT") == "1":
            raise
        print("build: the flash is full: building again with the boot logo as text (FELUCCA_LOGO_TEXT=1, 4.6 KB less)")
        os.environ["FELUCCA_LOGO_TEXT"] = "1"
        img, syms, dis, rt = build_app(stub)
    errors, notes = check(img, syms, dis, rt)
    hal_err = mmio_check()
    errors += hal_err
    if not hal_err:
        notes.append("register access: hal/ only (src/ clean)")
    for n in notes:
        print("  ok   ", n)
    for e in errors:
        print("  FAIL ", e)
    if errors:
        raise SystemExit("build: checks failed")
    print(f"app      {OUT / 'felucca.bin'}  {len(img)} B")
    return 0


if __name__ == "__main__":
    sys.exit(main())
