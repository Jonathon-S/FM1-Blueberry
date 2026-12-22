"""Check the selected 909 data and attribution without the external source library."""
import hashlib
import json
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def test_rhythm9():
    header = (ROOT / "firmware/src/breaks_data.h").read_text()
    notice = (ROOT / "SAMPLES-NOTICE.md").read_text()
    sounds = json.loads((ROOT / "fmhub.json").read_text())["sounds"]
    rows = re.findall(r"^    \{([\d,]+)\},[^\n]*?Rhythm 9 .*?\((.*?)\)", header, re.M)
    data = bytes(map(int, re.findall(r"\d+", header.split("BRK_ADPCM[")[1].split("{")[1].split("}")[0])))
    sources = "26487 26516 26676 26670 26553 26521 26656 26645 26658 synth 26603".split()
    assert len(rows) == len(sources)
    audio = hashlib.sha256()
    for key, ((fields, credit), src) in enumerate(zip(rows, sources)):
        start, length, _, _, slot, _ = map(int, fields.split(","))
        assert slot == key
        audio.update(data[start:start + (length + 1) // 2])
        if src == "synth":
            assert credit == "synthesized"
        else:
            assert credit == "JGB " + src
            assert f"https://freesound.org/people/altemark/sounds/{src}/" in notice
    # Hash of the eleven encoded hits in the natural-decay Rhythm 9 bank.
    assert audio.hexdigest() == "48016afe5a04e77bd21b62349866dc4a590395f468dd00cf1ec9c3f262f25c89"
    for name in ("Janne G:son Berg", "altemark", "TR-909 JGB"):
        assert name in sounds and name in notice
    assert "CC BY 4.0" in sounds and "creativecommons.org/licenses/by/4.0/" in notice


if __name__ == "__main__":
    test_rhythm9()
