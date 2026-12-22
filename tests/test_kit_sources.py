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
    tuning = [[int(v) for v in row.split(",")] for row in
              re.findall(r"\{ ([0-9,-]+)\},", data.split("BRK_KIT_TUNE[")[1].split("};")[0])]
    assert len(tuning) == len(keys) and all(len(row) == 11 for row in tuning)
    assert all(-6 <= v <= 6 for row in tuning for v in row)
    assert tuning[:4] == [[0]*11]*4
    for j in range(11):
        assert len({(k[j], t[j]) for k, t in zip(keys, tuning)}) == 59
    for j in (8, 9):
        assert all(k[j] != keys[i-1][j] for i, k in enumerate(keys))
    pool = ["808"] * 11 + ["909"] * 11
    for index, source, role, shape in re.findall(r"/\* (\d+) (\w+) key (\d+)( \w+)? \*/", data):
        assert int(index) == len(pool) + 1
        assert not (source == "MULDJORD" and role == "9")
        pool.append(source + shape)
    assert len(kits) == len(names) == len(keys) == 59
    assert len(pool) == 135 and {h for row in keys for h in row} == set(range(135))
    for i, (row, name, hits) in enumerate(zip(kits, names, keys), 1):
        assert len(hits) == 11
        assert row == [str(i), name, *(pool[h] for h in hits)]
    assert kits[2][2:] == ["MULDJORD"] * 8 + ["RUSTY", "MULDJORD", "MULDJORD"]
    assert kits[3][2:] == ["FREEPATS"] * 11
    assert pool[127:] == ["MONSTER","PHU","VCSL","PHU","MONSTER","VCSL","MONSTER","VCSL"]
    entries = re.findall(r"^    \{([\d,]+)\},", data, re.M)
    audio = bytes(map(int, re.findall(r"\d+", data.split("BRK_ADPCM[")[1].split("{")[1])))
    # HIT numbers are one based. A loop cannot substitute for the recorded length.
    lengths_ms = {6: 110, 7: 40, 8: 240, 9: 900, 10: 1600,
                  17: 150, 18: 310, 19: 550, 20: 1150, 21: 1000,
                  31: 780, 32: 1080, 42: 520, 43: 690, 53: 590, 63: 415,
                  128: 300, 129: 260, 130: 190, 131: 175, 132: 95, 133: 135}
    import hashlib
    provenance = json.loads((ROOT / 'assets/fischer808/provenance.json').read_text())
    size = int(entries[11].split(',')[0])
    assert size == provenance['adpcm_bytes']
    assert hashlib.sha256(audio[:size]).hexdigest() == provenance['adpcm_sha256']
    fine = list(map(int, data.split("BRK_HIT_TUNE[")[1].split("{")[1].split("}")[0].split(",")))
    assert len(fine) == 135 and sum(bool(delta) for delta in fine) == 8
    samples = set()
    hits = []
    for i, entry in enumerate(entries):
        off, n, _, _, slot, _ = map(int, entry.split(","))
        if i+1 in lengths_ms:
            assert abs(n*1000 - lengths_ms[i+1]*22050) <= 500
        if fine[i]:
            assert slot == 7 and pool[i] in ("MULDJORD", "FREEPATS")
            assert entry == entries[29 if pool[i]=="MULDJORD" else 40]
        if slot == 7 and i >= 22:
            assert n == (20948 if pool[i]=="MULDJORD" else 28886)
        sample = audio[off:off+(n+1)//2]
        assert len(sample) == (n+1)//2
        samples.add(sample)
        hits.append((sample,fine[i]))
        assert all(row[slot] == i for row in keys if i in row)
    assert len(samples) == 127
    assert len(set(hits)) == len(entries) == len(pool)
    assert len({(hits[k[7]][0], fine[k[7]] + 16*t[7]) for k,t in zip(keys,tuning)}) == 59
    assert {row[10] for row in kits} == {"808", "909", "RUSTY", "CLUB", "FREEPATS"}
    assert {row[11] for row in kits} == {"808", "909", "MULDJORD", "RUSTY", "FREEPATS"}
    notice = (ROOT / "SAMPLES-NOTICE.md").read_text().upper()
    for label in pool:
        assert all(word.upper() in notice for word in label.split()), label
    sounds = json.loads((ROOT / "fmhub.json").read_text())["sounds"]
    assert all(word in sounds for word in ("CC BY 4.0", "CC0", "DrumGizmo", "FreePats",
                                          "Karoryfer", "Versilian", "SAMPLES-NOTICE.md"))


if __name__ == "__main__":
    test_kit_sources()
