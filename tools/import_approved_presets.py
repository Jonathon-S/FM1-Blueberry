#!/usr/bin/env python3
"""Freeze exactly the four human YES exports and their lossless renderer data.
Run once when adopting a new explicit selection; builds use only the frozen asset.
"""
from pathlib import Path
import collections,copy,csv,hashlib,importlib.util,json,re,shutil,sys
R=Path(__file__).resolve().parents[1];BASE=R.parent
CATEGORIES=('BASS','PADS','LEAD','KEYS','DRUM','ATMO','CHIP','BELL','BASIC','PERC','METAL')
FIELDS=('attack','decay','sustain','release','noise','gain','wave','oneshot','tuning','sweep','texture_mode','texture_rate')
BANKS=(('wavetable-audition330','fm1-330-choices.csv','output/fbd79425b0e2-de7cccee4c23-76cc5e30',102),('wavetable-modern220','modern220-choices.csv','revisions/noise-r2/output',64),('wavetable-cold90','cold90-choices.csv','revisions/noise-r2/output',32),('wavetable-wurlitzer10','wurlitzer10-choices.csv','output',3))
def digest(x):return hashlib.sha256(x).hexdigest()
def canonical(x):return json.dumps(x,sort_keys=True,separators=(',',':'),ensure_ascii=True,allow_nan=False).encode()
def array(text,name):
 m=re.search(r'\b'+name+r'\s*(?:\[[^]]*\])+\s*=\s*(\{.*?\});',text,re.S);assert m,name
 return json.loads(re.sub(r',\s*]',']',m[1].replace('{','[').replace('}',']')))
def main():
 dest=R/'assets/approved201';assert not dest.exists(),'Never overwrite approval lineage; make an explicit successor import'
 sys.path.insert(0,str(BASE/'wavetable-audition330/tools'))
 import prepare_noise_revision as noise
 profiles=noise.profiles
 waves=[];wave_ids={};entries=[];inputs=[];textures=set()
 for bank,csv_name,out,expected in BANKS:
  root=BASE/bank;out=root/out;manifest=json.loads((out/'manifest.json').read_text());by={p['id']:p for p in manifest['presets']};csv_path=root/'choices'/csv_name;rows=list(csv.DictReader(csv_path.open()));yes=[p for p in rows if p['decision']=='YES'];assert len(yes)==expected
  assert len({p['id'] for p in rows})==len(rows) and all(p['decision'] in ('YES','NO') for p in rows)
  inputs.append(dict(bank=bank,csv=csv_name,csv_sha256=digest(csv_path.read_bytes()),rows=len(rows),yes=len(yes),manifest_sha256=digest((out/'manifest.json').read_bytes()),source_binding=manifest['source_binding']))
  pad_root=root/'revisions/pad-attack-r1';pad_by={p['id']:p for p in json.loads((pad_root/'output/manifest.json').read_text())['presets']} if pad_root.exists() else {}
  for vote in yes:
   original=by[vote['id']];assert vote['name']==original['name'] and vote['category']==original['category']
   for key in ('source_sha256','renderer_sha256','shared_baseline_sha256','parameter_sha256','audio_sha256'):assert vote[key]==original.get(key,manifest['source_binding'].get(key)),(vote['id'],key)
   assert digest(canonical(original['parameters']))==vote['parameter_sha256']
   assert vote['review_revision']==original.get('review_revision',manifest.get('review_revision','r1'))
   assert digest((out/original['audio']).read_bytes())==vote['audio_sha256']
   for name,key in [('audio_source_sha256','source_sha256'),('audio_renderer_sha256','renderer_sha256')]:
    if vote.get(name):assert vote[name]==original['audio_source_binding'][key]
   effective=copy.deepcopy(pad_by[original['id']] if original['category']=='PADS' else original)
   source=pad_root/'build/native-source' if original['category']=='PADS' else root/('revisions/noise-r2/build/native-source' if 'noise-r2' in str(out) else 'build/native-source')
   if bank=='wavetable-audition330' and original['category']!='PADS':source=pad_root/'build/native-source'
   src=source/'firmware/src';backend=array((src/'wavetable_patches.h').read_text(),'WT_PATCHES');assert len(effective['parameters']['recipes'])==1,'No selected drum kits'
   rid=effective['recipe_ids'][0];patch=copy.deepcopy(effective['parameters']['recipes'][0]);assert backend[rid]==[patch[k] for k in FIELDS]
   wave_text=(src/'wavetable_bank.h').read_text();offsets=array(wave_text,'WT_OFFSET');bits=array(wave_text,'WT_BITS');samples=array(wave_text,'WT_FLASH');first=array(wave_text,'WT_MIP_FIRST');wid=patch['wave'];chain=dict(bits=bits[wid],first=first[wid],samples=[samples[a:a+(1<<bit)+1] for a,bit in zip(offsets[wid],bits[wid])]);key=digest(canonical(chain))
   if key not in wave_ids:wave_ids[key]=len(waves);waves.append(chain)
   texture=(src/'wavetable_texture.h').read_bytes();textures.add(digest(texture))
   controls=effective['parameters'].get('noise_controls',[{}])[0];authorized=[]
   if original['category']=='PADS':authorized.append(dict(kind='global-soft-PAD-default',revision='pad-attack-r1',parameter_sha256=effective['parameter_sha256']))
   if bank=='wavetable-audition330':
    design=json.loads((root/'designs'/f"{original['category_id']:02}-{original['category'].lower()}.json").read_text())[original['selector']]
    authored=design['recipes'][0];level,profile,reason=noise.noise_profile(original['category'],original['name'],authored,effective['parameters']['recipe_roles'][0],original['selector'])
    patch['noise']=round(level*32767);controls=profiles.encode_noise(profile) if profile else {}
    authorized.append(dict(kind='global-source-noise-correction',policy_sha256=digest(Path(noise.__file__).read_bytes()),reason=reason))
   category=original['category'];remaps={'M220-BASIC02':'LEAD','M220-BASIC03':'BASS','M220-BASIC04':'BASS'}
   if original['id'] in remaps:category=remaps[original['id']];authorized.append(dict(kind='plain-BASIC-category-rule',old='BASIC',new=category,sound_changed=False))
   entry=dict(id=original['id'],bank=bank,name=original['name'],category=category,category_id=CATEGORIES.index(category),original_category=original['category'],approval=vote,approval_parameters=original['parameters'],effective_parameters=effective['parameters'],authorized_edits=authorized,patch=patch,noise=controls,wave_chain=wave_ids[key],recipe_role=effective['parameters']['recipe_roles'][0],level_revision=effective.get('level_revision'),source_wave_sha256=key,source_patch_sha256=digest(canonical(effective['parameters']['recipes'][0])))
   entries.append(entry)
 assert len(entries)==201 and len({(p['bank'],p['id']) for p in entries})==201 and len(textures)==1
 dest.mkdir();choices=dest/'choices';choices.mkdir()
 for bank,name,_,_ in BANKS:shutil.copy2(BASE/bank/'choices'/name,choices/name)
 asset=dict(schema=1,authorization='Explicit human request: add all201 selected YES presets; carry forward approved global PAD/noise/gain changes; no NO entries',inputs=inputs,entries=entries,wave_chains=waves,texture_sha256=textures.pop(),category_counts=dict(collections.Counter(p['category'] for p in entries)))
 (dest/'catalogue.json').write_text(json.dumps(asset,indent=2)+'\n')
 shutil.copy2(source/'firmware/src/wavetable_texture.h',R/'firmware/src/wavetable_texture.h')
 print('PASS exact201 YES approval/audio/parameter bindings; lossless wave chains',len(waves),'categories',asset['category_counts'])
if __name__=='__main__':main()
