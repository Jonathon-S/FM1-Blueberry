"""Recover authored entries in their original lookup order, independent of layout."""
from hashlib import sha256
from pathlib import Path
import json
import sys

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT/'tools'))
from import_approved_presets import array


def test_compact_bank():
    src = ROOT/'firmware/src'
    presets = (src/'additive_presets.h').read_text()
    home = (src/'wavetable_home_tables.h').read_text()
    catalogue = (src/'wavetable_catalogue.h').read_text()
    counts = array(presets, 'A_PRESET_COUNTS')
    assert counts == array(presets, 'A_RECIPE_COUNTS')
    mapping = array(presets, 'A_RECIPE_MAP')
    profiles = array(home, 'WT_HOME_TABLES')
    waves = array(home, 'WT_CUSTOM_PAIRS')
    pairs = [list(zip(gain, phase)) for gain, phase in waves]
    assert len(pairs) == 75 and all(len(row) == 75 for row in pairs)
    values = array(catalogue, 'WT_CATALOGUE_VALUES')
    ranges = array(catalogue, 'WT_CATALOGUE_RANGES_DATA')
    settings = [array(presets, 'A_PRESET_'+field+'_DATA') for field in ('MOD', 'TRIM', 'GLIDE')]
    assert all(len(t) == sum(counts) == 275 for t in [profiles, ranges, *settings])
    rows = []
    for engine, count in enumerate(counts):
        for recipe in mapping[engine][:count]:
            i = len(rows)
            start, n = ranges[i]
            rows.append([profiles[recipe], values[start:start+n], *[t[i] for t in settings]])
    # Baseline 2f8e4fa, including every indexed pair of custom waves.
    payload = json.dumps([pairs, rows], separators=(',', ':')).encode()
    assert sha256(payload).hexdigest() == '58036e6eea25836adc04d5d8c8813863f88e9ffaeb5d257b7b68691f76d5664c'


if __name__ == '__main__':
    test_compact_bank()
