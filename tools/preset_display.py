"""Apply display names without changing stable preset ordinals or sound data."""
import json
from pathlib import Path
import re

ROOT = Path(__file__).resolve().parents[1]

def metadata():
    data = json.loads((ROOT / 'assets/preset-display.json').read_text())
    rows = data['presets']
    assert len(rows) == 275
    names = set()
    for row in rows:
        name = row['name']
        assert 0 < len(name) <= 8 and all(32 <= ord(c) < 127 for c in name), name
        assert name not in names, name
        names.add(name)
    first = next(p for p in rows if p['id'] == data['first_keys_id'])
    assert first['category'] == 3 and first['selector'] == data['first_keys_selector']
    return data

def apply():
    data = metadata()
    rows = data['presets']
    for filename in ('additive_presets.h', 'percussion_presets.h'):
        path = ROOT / 'firmware/src' / filename
        text = path.read_text()
        for category in range(9) if filename == 'additive_presets.h' else (9, 10):
            group = [r for r in rows if r['category'] == category]
            pattern = r'(static const preset_t A_PRESETS_' + str(category) + r'\[\]=\{)(.*?)(\};)'
            match = re.search(pattern, text, re.S)
            assert match
            index = 0
            def rename(m):
                nonlocal index
                row = group[index]
                assert row['selector'] == index and m[1] == row['original_name']
                index += 1
                return '{' + json.dumps(row['name'])
            body = re.sub(r'\{"([^"]+)"', rename, match[2])
            assert index == len(group)
            text = text[:match.start(2)] + body + text[match.end(2):]
        path.write_text(text)
    (ROOT / 'firmware/src/wavetable_display.h').write_text(
        '/* Generated display order only; saved selectors remain stable. */\n'
        '#define MINI_KEYS_FIRST_PRESET ' + str(data['first_keys_selector']) + 'u\n')
