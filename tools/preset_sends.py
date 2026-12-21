"""Apply explicit authored sends; never alter DRIVE or shared FX parameters."""
import json,re
from pathlib import Path
R=Path(__file__).resolve().parents[1]
def apply():
 rows=json.loads((R/'assets/preset-sends.json').read_text())['presets'];by={(p['category'],p['selector']):p for p in rows};seen=set()
 assert len(by)==len(rows)==275
 for name in ('additive_presets.h','percussion_presets.h'):
  path=R/'firmware/src'/name;text=path.read_text()
  def group(match):
   category=int(match[1]);selector=0
   def preset(m):
    nonlocal selector
    p=by[category,selector];seen.add((category,selector));selector+=1
    sends=p['sends'];assert set(sends)=={'CHO','DLY','REV'} and all(type(v)==int and 0<=v<=127 for v in sends.values())
    return 'FX('+m[1]+','+','.join(str(sends[k]) for k in ('CHO','DLY','REV'))+')'
   body=re.sub(r'FX\(([^,]+),[^,]+,[^,]+,[^)]+\)',preset,match[2]);return match[0].replace(match[2],body,1)
  text=re.sub(r'static const preset_t A_PRESETS_(\d+)\[\]=\{(.*?)\};',group,text,flags=re.S);path.write_text(text)
 assert seen==set(by),'Every future preset needs an explicit send definition'
 out=R/'build/gen/preset_send_cases.h';out.parent.mkdir(parents=True,exist_ok=True)
 out.write_text('static const struct {unsigned category,selector;int sends[3];} PRESET_SEND_CASES[]={'+','.join('{'+str(p['category'])+','+str(p['selector'])+',{'+','.join(str(p['sends'][k]) for k in ('CHO','DLY','REV'))+'}}' for p in rows)+'};\n')
if __name__=='__main__':apply()
