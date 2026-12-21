#!/usr/bin/env python3
"""Use canonical words/limits with the protocol's supported empty-URL manual mode."""
from pathlib import Path
import hashlib,json
from gen_words import COMMON,WORDS_MAX,WORD_MAX
R=Path(__file__).resolve().parents[1]
def main():
    own=[]
    for line in (R/'firmware/words.tsv').read_text().splitlines():
        if not line.strip() or line.startswith('#'):continue
        fields=[x.strip() for x in line.split('\t')];assert len(fields)==2 and fields[0]
        assert all(len(x)<=WORD_MAX and all(32<=ord(c)<127 for c in x) for x in fields)
        own.append(fields)
    from preset_display import metadata
    for preset in metadata()['presets']:
        name=preset['name'];spoken=preset['original_name'].title()
        existing=next((row for row in own if row[0]==name),None)
        if existing is None:own.append([name,spoken])
        else:existing[1]=spoken
    assert len(own)+len(COMMON)<=WORDS_MAX
    text=json.dumps({'format':1,'words':own+[list(x) for x in COMMON]},separators=(',',':'),ensure_ascii=True)+'\n'
    wid=hashlib.sha256(text.encode()).hexdigest()[:10];p=R/'web/words'/(wid+'.json');p.parent.mkdir(parents=True,exist_ok=True)
    if p.exists():assert p.read_text()==text
    else:p.write_text(text)
    h=R/'build/gen/ann_words.h';h.parent.mkdir(parents=True,exist_ok=True)
    h.write_text('#define ANN_WORDS_URL ""\n#define ANN_WORDS_ID "'+wid+'"\n')
    print('Manual reader words:',p)
if __name__=='__main__':main()
