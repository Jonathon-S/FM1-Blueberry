"""Lossless final layout, after all authoring passes. No runtime unpacking."""
import re
from approved_catalogue import cv
from import_approved_presets import array


def replace_table(text, name, declaration):
    text, n = re.subn(r'static const \w+ '+name+r'\[[^=]*=\{.*?\};',
                      declaration, text, flags=re.S)
    assert n == 1, name
    return text


def rows(text, name, data, counts, kind, dims=''):
    # Keep engine/selector indexing without padding every bank to the largest.
    flat, offsets = [], []
    assert len(data) == len(counts)
    for row, count in zip(data, counts):
        offsets.append(name+'_DATA+'+str(len(flat)))
        flat.extend(row[:count])
    pointer = '(*const '+name+'[])'+dims if dims else '*const '+name+'[]'
    return replace_table(text, name,
        f'static const {kind} {name}_DATA[]{dims}={cv(flat)};\n'
        f'static const {kind} {pointer}={cv(offsets)};')


def compact(src):
    presets = src/'additive_presets.h'
    head = presets.read_text()
    counts = array(head, 'A_PRESET_COUNTS')
    # These legacy oscillator constants are not read by the wavetable engine.
    for field, value in [('drive',32768), ('root',60), ('vcount',1)]:
        head, n = re.subn(r'\.'+field+'='+str(value)+',', '', head)
        assert n == sum(counts), field
    for field in ('noise_decay', 'noise_release'):
        values = re.findall(r'\.'+field+r'=(\d+)', head)
        assert len(values) == sum(counts) and max(map(int, values)) <= 65535
    for name, kind in [('A_PRESET_GLIDE','uint8_t'), ('A_PRESET_TRIM','int8_t'),
                       ('A_PRESET_MOD','uint8_t')]:
        data = array(head, name)
        dims = ''
        if name == 'A_PRESET_MOD':
            assert all(0 <= v <= 255 for row in data for mods in row for v in mods)
            dims = '[MOD_COUNT]'
        head = rows(head, name, data, counts, kind, dims)

    # Every recipe belongs to one engine. Store only its own default endpoints.
    # Custom choices still cover the full Cartesian product of waves.
    home = src/'wavetable_home_tables.h'
    text = home.read_text()
    patches = array((src/'wavetable_patches.h').read_text(), 'WT_PATCHES')
    assert all(0 <= p[0] <= 65535 for p in patches)
    tables = array(text, 'WT_HOME_TABLES')
    profiles = [None]*len(patches)
    for engine, indices in enumerate(array(head, 'A_RECIPE_MAP')):
        for recipe in indices[:array(head, 'A_RECIPE_COUNTS')[engine]]:
            assert profiles[recipe] is None
            profiles[recipe] = tables[engine][patches[recipe][6]]
    assert None not in profiles
    text = replace_table(text, 'WT_HOME_TABLES',
                         'static const wt_home_table_t WT_HOME_TABLES[]='+cv(profiles)+';')
    pairs = array(text, 'WT_CUSTOM_PAIRS')
    assert all(len(row) == len(pairs) for row in pairs)
    text = text.replace('uint16_t gain;uint8_t phase;} wt_custom_pair_t;',
                        'uint16_t gain[WT_BASE_WAVES];uint8_t phase[WT_BASE_WAVES];} wt_custom_row_t;')
    text = replace_table(text, 'WT_CUSTOM_PAIRS',
        'static const wt_custom_row_t WT_CUSTOM_PAIRS[]={'+
        ','.join(cv(list(zip(*row))) for row in pairs)+'};')

    catalogue = src/'wavetable_catalogue.h'
    cat = catalogue.read_text()
    values = array(cat, 'WT_CATALOGUE_VALUES')
    assert all(-128 <= value <= 127 for code, value in values)
    cat = cat.replace('uint8_t code;int16_t value;', 'uint8_t code;int8_t value;')
    ranges = array(cat, 'WT_CATALOGUE_RANGES')
    packed, seen = [], {}
    assert len(ranges) == len(counts)
    for row, count in zip(ranges, counts):
        assert not any(n for _, n in row[count:])
        for i, (start, n) in enumerate(row[:count]):
            seq = tuple(map(tuple, values[start:start+n]))
            if seq not in seen:
                seen[seq] = len(packed)
                packed.extend(seq)
            row[i] = [seen[seq], n]
    cat = replace_table(cat, 'WT_CATALOGUE_VALUES',
                        'static const wt_catalogue_value_t WT_CATALOGUE_VALUES[]='+cv(packed)+';')
    cat = rows(cat, 'WT_CATALOGUE_RANGES', ranges, counts, 'wt_catalogue_range_t')
    presets.write_text(head)
    home.write_text(text)
    catalogue.write_text(cat)
