"""Check the release credit sheet against every kit key and its stored hit."""
import csv
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_kit_sources():
    data = (ROOT / "firmware/src/breaks_data.h").read_text()
    with (ROOT / "assets/kit-sources.csv").open(newline="") as f:
        fields, *kits = csv.reader(f)
    assert len(fields) == 13
    names = re.findall(r'X\(\d+,"([^"]+)"\)', data.split("#define BRK_KITS_X")[1].splitlines()[0])
    keys = json.loads(data.split("BRK_KIT_HIT[")[1].split("=")[1].split(";")[0]
                      .replace("{", "[").replace("}", "]"))
    pool = ["808"] * 11 + ["909"] * 11
    for index, source, role, shape in re.findall(r"/\* (\d+) (\w+) key (\d+)( \w+)? \*/", data):
        assert int(index) == len(pool) + 1
        assert not (source == "MULDJORD" and role == "9")
        pool.append(source + shape)
    assert len(kits) == len(names) == len(keys) == 59
    assert len(pool) == 127 and {h for row in keys for h in row} == set(range(127))
    for i, (row, name, hits) in enumerate(zip(kits, names, keys), 1):
        assert len(hits) == 11
        assert row == [str(i), name.removesuffix(" KIT"), *(pool[h] for h in hits)]
    assert kits[2][2:] == ["MULDJORD"] * 8 + ["RUSTY", "MULDJORD", "MULDJORD"]
    assert kits[3][2:] == ["FREEPATS"] * 11
    assert pool[52] == "MULDJORD Dry" and pool[62] == "RUSTY Dry"
    assert {row[10] for row in kits} == {"808", "909", "RUSTY", "RUSTY Dry", "FREEPATS"}
    assert {row[11] for row in kits} == {"808", "909", "MULDJORD", "MULDJORD Dry", "FREEPATS"}
    notice = (ROOT / "SAMPLES-NOTICE.md").read_text().upper()
    for label in pool:
        assert all(word.upper() in notice for word in label.split()), label
    sounds = json.loads((ROOT / "fmhub.json").read_text())["sounds"]
    assert all(word in sounds for word in ("CC BY 4.0", "CC0", "DrumGizmo", "FreePats",
                                          "Karoryfer", "Versilian", "SAMPLES-NOTICE.md"))


if __name__ == "__main__":
    test_kit_sources()
