"""Place read-only tables in gaps between pinned functions without moving the anchors."""
from pathlib import Path
import re
import shutil

# Keys are the preceding input sections in hot_layout.ld. A section absent
# from this build still has a reserved slot. ld rejects a backwards move.
SLOTS = {
    'crt0': ['MINI_MASTER_POLE'],
    'mix_block': ['A_PRESET_TRIM_DATA', 'WT_BITS'],
    'additive_render': ['A_PRESETS_1', 'A_PRESETS_8', 'A_PRESETS_3'],
    'mini_play_onsets': ['A_PRESETS_2', 'WT_BODY_GAIN'],
    'mix_units': ['FONT_M_DATA', 'BRK_KIT_HIT'],
    'mini_midi': ['A_RECIPE_MAP'],
    'fm1_alnk0_irq': ['A_PRESET_GLIDE_DATA', 'A_PRESETS_7', 'WT_HOME_GAIN_ACTIVE'],
    'mini_locks_step': ['MINI_EXP2_NEG'],
    'mini_param_at_base': ['WT_MIP_FIRST'],
    'mini_record_next_bar': ['A_PRESETS_4'],
    'mini_vel_note': ['FONT_S_BW'],
    'mini_keys': ['A_PRESET_MOD_DATA', 'A_PRESETS_10', 'WT_HOME_TABLES', 'WT_HOME_GAIN', 'WT_HOME_DEPTH_MAX'],
}


def prepare(firmware: Path, out: Path):
    # Keep generated declarations and host sources pristine. Only the target
    # translation unit needs named input sections for these constants.
    mirror = out/'packed'
    if mirror.exists():
        shutil.rmtree(mirror)
    shutil.copytree(firmware/'src', mirror/'src')
    shutil.copytree(firmware/'hal', mirror/'hal')
    shutil.copytree(out/'gen', mirror/'gen')
    names = [name for group in SLOTS.values() for name in group]
    pattern = re.compile(r'^static const \w+ ('+'|'.join(names)+r')\[', re.M)
    seen = []
    def section(m):
        seen.append(m[1])
        return f'__attribute__((section(".fill.{m[1]}"))) '+m[0]
    for path in mirror.rglob('*.h'):
        text = path.read_text()
        updated = pattern.sub(section, text)
        if updated != text:
            path.write_text(updated)
    assert sorted(seen) == sorted(names)
    anchors = set()
    lines = []
    def place(anchor):
        anchors.add(anchor)
        lines.extend('KEEP(*(.fill.'+name+'))' for name in SLOTS[anchor])
    place('crt0')
    for line in (firmware/'hot_layout.ld').read_text().splitlines():
        lines.append(line)
        m = re.search(r'\*\(\.text\.([^)]+)\)', line)
        if m and m[1] in SLOTS:
            place(m[1])
    assert anchors == set(SLOTS)
    template = (firmware/'app.ld').read_text()
    include = 'INCLUDE firmware/hot_layout.ld'
    assert template.count(include) == 1
    (mirror/'app.ld').write_text(template.replace(include, '\n'.join(lines)))
    return mirror
