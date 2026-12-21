"""Append the immutable human-approved catalogue to the current compact factory prefix.
All authored tables/recipes/controls are read-only XIP; no per-voice allocation.
"""
import copy,json,re
from pathlib import Path
from import_approved_presets import array,FIELDS
from wavetable_noise_profiles import c_noise_fields
R=Path(__file__).resolve().parents[1];S=R/'firmware/src'
FACTORY_COUNTS=(1,4,4,1,4,1,4,1,1,1,1)
def cv(v):return '{'+','.join(cv(x) for x in v)+'}' if isinstance(v,(list,tuple)) else str(v)
def firmware_params():
 """The firmware's per-track parameter ids by name (core.h, comments stripped)."""
 body=re.search(r'enum\s*\{\s*/\* per-track parameters \*/(.*?)\};',(S/'core.h').read_text(),re.S)[1]
 return {n:i for i,n in enumerate(re.findall(r'\bP_[A-Z_0-9]+\b',re.sub(r'/\*.*?\*/','',body,flags=re.S)))}
def schema_firmware_names(schema):
 """The approval schema indexes the frozen 81-parameter layout, whose DBASE/DENV slots the firmware read as MOVE RATE/DEPTH."""
 return [{'P_DBASE':'P_MOVE_RATE','P_DENV':'P_MOVE_DEPTH'}.get(n,n) for n in schema['params']]
def replace_array(text,name,type_,values):
 pattern=r'static const \w+ '+name+r'\s*(?:\[[^]]*\])+\s*=\s*\{.*?\};'
 out,n=re.subn(pattern,'static const '+type_+' '+name+'[]='+cv(values)+';',text,flags=re.S);assert n==1,name;return out

def extend():
 asset=json.loads((R/'assets/approved201/catalogue.json').read_text());entries=asset['entries'];assert len(entries)==201
 head=(S/'additive_presets.h').read_text();perc=(S/'percussion_presets.h').read_text();patches=[r+[0,0] for r in array((S/'wavetable_patches.h').read_text(),'WT_PATCHES')];assert len(patches)==23
 base_recipes=re.search(r'(static const a_recipe_t A_RECIPES\[23\]=\{)(.*?)(\};)',head,re.S)[2]
 bank=(S/'wavetable_bank.h').read_text();old_bits=array(bank,'WT_BITS');old_offsets=array(bank,'WT_OFFSET');samples=array(bank,'WT_FLASH');offsets=copy.deepcopy(old_offsets);bits=[old_bits.copy() for _ in old_offsets];first=[33554432]*len(offsets)
 chains=[dict(bits=b,first=f,samples=[samples[o:o+(1<<n)+1] for o,n in zip(row,b)]) for row,b,f in zip(offsets,bits,first)];wave_map=[]
 for w in asset['wave_chains']:
  if w in chains:wave_map.append(chains.index(w));continue
  wave_map.append(len(chains));chains.append(w);row=[]
  for mip in w['samples']:row.append(len(samples));samples+=mip
  offsets.append(row);bits.append(w['bits']);first.append(w['first'])
 assert len(samples)<65536 and len(chains)<256 and samples[:12456//2]==array(bank,'WT_FLASH')
 (S/'wavetable_bank.h').write_text('/* Lossless mixed-geometry chains; original12 and RAM prefix unchanged. */\nstatic const uint16_t WT_OFFSET[][7]='+cv(offsets)+';\nstatic const uint8_t WT_BITS[][7]='+cv(bits)+';\nstatic const uint32_t WT_MIP_FIRST[]='+cv(first)+';\nstatic const int16_t WT_FLASH[]={\n'+'\n'.join(','.join(map(str,samples[i:i+24]))+',' for i in range(0,len(samples),24))+'\n};\n')
 counts=list(FACTORY_COUNTS);maps=array(head,'A_RECIPE_MAP')+[[17],[18]];roots=[60]*23;roots[17]=70;roots[18]=76
 mods=[[ [0]*6 for _ in range(c)] for c in counts];glide=[[0]*c for c in counts];trim=[[0]*c for c in counts];new_rows=[[] for _ in counts];overrides=[];ranges=[[[0,0] for _ in range(c)] for c in counts];mapping=[]
 # Frozen ABI names, checked by the import and host catalogue tests.
 schema=json.loads((R/'assets/approved201/schema.json').read_text());ids={n:i for i,n in enumerate(schema['params'])};defaults=schema['defaults'];extras=[]
 # Values of parameters the firmware no longer has (retired, no effect) are dropped; the rest take current ids.
 param=firmware_params();code=[param.get(n) for n in schema_firmware_names(schema)]
 for p in entries:
  e=p['category_id'];selector=counts[e];counts[e]+=1;rid=len(patches);maps[e].append(rid);roots.append([36,55,90,83,70,45,76,92][p['recipe_role']] if e in (9,10) else 60);patch=copy.deepcopy(p['patch']);patch['wave']=wave_map[p['wave_chain']];patches.append([patch[k] for k in FIELDS]);f=p['effective_parameters']['frontend'];m=p['effective_parameters']['mods'];assert len(f)==78 and len(m)==6
  vals=[f[ids['P_E'+str(i)]] for i in range(7)]+[selector];env=[f[ids[k]] for k in ('P_ATK','P_DEC','P_SUS','P_REL')];arp=[f[ids[k]] for k in ('P_AMODE','P_ARATE','P_AOCT','P_AGATE')]
  new_rows[e].append('{'+json.dumps(p['name'])+','+cv(vals)+','+cv(env)+',0,0,FX(0,0,0,0),ARP('+','.join(map(str,arp))+')},')
  mods[e].append(m);glide[e].append(f[ids['P_GLIDE']]);trim[e].append(f[ids['P_ED_FX']])
  base=[defaults.get(k,0) for k in schema['params']]
  for i,v in enumerate(vals):base[ids['P_E0']+i]=v
  for i,v in enumerate(env):base[ids['P_ATK']+i]=v
  base[ids['P_AON']]=int(e not in (4,9,10));base[ids['P_VOICE']]=0;base[ids['P_DEC']]=0 if e in (4,9,10) else env[1]
  base[ids['P_DIST']]=0;base[ids['P_ED_FX']]=trim[e][-1];base[ids['P_GLIDE']]=glide[e][-1];base[ids['P_GLMODE']]=int(glide[e][-1]!=0)
  for k,v in zip(('P_AMODE','P_ARATE','P_AOCT','P_AGATE'),arp):base[ids[k]]=v
  retained={ids[k] for k in ('P_LEVEL','P_PAN','P_MUTE','P_CHOR','P_DLY','P_REV','P_E7')}
  changes=[[code[i],v] for i,v in enumerate(f) if code[i] is not None and i not in retained and (v!=base[i] or i==ids['P_TFLT'])]
  ranges[e].append([len(overrides),len(changes)]);overrides+=changes
  extras.append('{.root=60,.gain=32767,.drive=32768,.vcount=1,.filter=1,.tone='+str(f[ids['P_E0']])+','+c_noise_fields(p['noise'])+'}')
  mapping.append(dict(id=p['id'],bank=p['bank'],name=p['name'],category=e,selector=selector,recipe=rid,wave=patch['wave'],approval_parameter_sha256=p['approval']['parameter_sha256'],authored_tone=f[ids['P_E0']],dj_tone_default=64))
 assert max(counts)<=64 and len(patches)==224
 # BASIC raw waveforms follow the approved catalogue (basic_waves.py); dry, static, no overrides.
 from basic_waves import PRESETS,CATEGORY,patch as basic_patch
 for name,wave,gain in PRESETS:
  e=CATEGORY;selector=counts[e];counts[e]+=1;rid=len(patches);maps[e].append(rid);roots.append(60);patches.append(basic_patch(wave,gain))
  new_rows[e].append('{'+json.dumps(name)+',{64,64,0,64,64,64,0,'+str(selector)+'},{0,127,127,64},0,0,FX(0,0,0,0),ARP(0,2,1,70)},')
  mods[e].append([0]*6);glide[e].append(0);trim[e].append(0);ranges[e].append([len(overrides),0])
  extras.append('{.root=60,.gain=32767,.drive=32768,.vcount=1,'+c_noise_fields({})+'}')
 total=len(patches);assert max(counts)<=64 and total==224+len(PRESETS)
 # The original factory initializers remain byte-for-byte C expressions.
 for e in range(11):
  text=head if e<9 else perc;pattern=r'(static const preset_t A_PRESETS_'+str(e)+r'\[\]=\{)(.*?)(\};)';match=re.search(pattern,text,re.S);assert match
  body=match[2];body=body.rstrip()+'\n' if body.rstrip().endswith(',') else body.rstrip()+',\n'
  text=text[:match.start(2)]+body+'\n'.join(new_rows[e])+'\n'+text[match.end(2):]
  for key in ('A_PRESET_COUNT_','A_RECIPE_COUNT_'):text=re.sub(r'(#define '+key+str(e)+r') \d+u',r'\g<1> '+str(counts[e])+'u',text)
  if e<9:head=text
  else:perc=text
 head=re.sub(r'#define A_PRESET_COUNT \d+u','#define A_PRESET_COUNT '+str(total)+'u',head)
 for name,type_,value in [('A_RECIPE_COUNTS','uint8_t',counts),('A_PRESET_COUNTS','uint8_t',counts)]:head=replace_array(head,name,type_,value)
 width=max(counts);padded=lambda values:[row+[[0]*6]*(width-len(row)) if values is mods else row+[0]*(width-len(row)) for row in values]
 for name,type_,values in [('A_RECIPE_MAP','uint16_t',maps),('A_PRESET_GLIDE','uint8_t',glide),('A_PRESET_TRIM','int8_t',trim)]:
  values=padded(values);head,n=re.subn(r'static const \w+ '+name+r'(?:\[[^]]*\])+\s*=\s*\{.*?\};','static const '+type_+' '+name+'[11]['+str(width)+']='+cv(values)+';',head,flags=re.S);assert n==1
 head,n=re.subn(r'static const int16_t A_PRESET_MOD(?:\[[^]]*\])+\s*=\s*\{.*?\};','static const int16_t A_PRESET_MOD[11]['+str(width)+'][MOD_COUNT]='+cv(padded(mods))+';',head,flags=re.S);assert n==1
 for name in ('A_PWM_RECIPE','A_VA_BODY','A_NEW_QUALITY','A_BUDGET_PARTIALS','A_BUDGET_VOICE','A_BUDGET_ATTACK'):head=re.sub(r'(\b'+name+r')\[23\]',r'\g<1>['+str(total)+']',head)
 # Scheduling weights are hints; every appended voice keeps the existing renderer weight.
 head=replace_array(head,'A_BUDGET_VOICE','uint32_t',[3600]*total)
 head=re.sub(r'static const a_recipe_t A_RECIPES\[23\]=\{.*?\};','static const a_recipe_t A_RECIPES['+str(total)+']={'+base_recipes.rstrip()+',\n'+',\n'.join(extras)+'};',head,flags=re.S)
 labels=('TONE','COLR','MOTION','SHAPE','BODY','DRIFT','AIR','VOICE')
 descriptors=['{'+','.join('{'+json.dumps(label)+',F_PCT,0,'+str(c-1 if i==7 else 127)+','+str(0 if i in (6,7) else 64)+',0,0}' for i,label in enumerate(labels))+'}' for c in counts]
 head=re.sub(r'static const param_desc_t A_MACRO_DESC\[9\]\[8\]=\{.*?\};','static const param_desc_t A_MACRO_DESC[11][8]={'+','.join(descriptors)+'};',head,flags=re.S)
 head+='\nstatic const uint8_t A_PERC_PITCH_ROOT[]='+cv(roots)+';\n'
 (S/'additive_presets.h').write_text(head);(S/'percussion_presets.h').write_text(perc)
 (S/'wavetable_patches.h').write_text('/* Compact23 prefix plus201 approved authored recipes. */\nstatic const wt_patch_t WT_PATCHES[]={\n'+',\n'.join(cv(p) for p in patches)+'\n};\n')
 ranges=[row+[[0,0]]*(width-len(row)) for row in ranges]
 front='/* Sparse authored local defaults. No global, sends, level, pan or mute edits. */\ntypedef struct {uint8_t code;int16_t value;} wt_catalogue_value_t;\ntypedef struct {uint16_t first;uint8_t count;} wt_catalogue_range_t;\nstatic const wt_catalogue_value_t WT_CATALOGUE_VALUES[]='+cv(overrides)+';\nstatic const wt_catalogue_range_t WT_CATALOGUE_RANGES[11]['+str(width)+']='+cv(ranges)+';\nstatic void wt_catalogue_apply(track_t *t,uint32_t engine,uint32_t selector)\n{\n const wt_catalogue_range_t *r=&WT_CATALOGUE_RANGES[engine][selector];\n for(uint32_t i=0;i<r->count;i++){const wt_catalogue_value_t *v=&WT_CATALOGUE_VALUES[r->first+i];t->p[v->code]=v->value;}\n if(r->count)t->p[P_E0]=64; /* Authored brightness stays in the recipe; DJ starts neutral. */\n}\n'
 (S/'wavetable_catalogue.h').write_text(front)
 mapping_data=dict(total_selected=201,total_visible=total,counts=counts,mapping=mapping,wave_families=len(chains),table_bytes=2*len(samples),recipes=len(patches),max_selector=max(counts)-1)
 (R/'assets/approved201/mapping.json').write_text(json.dumps(mapping_data,indent=2)+'\n');print('Approved catalogue:',json.dumps({k:v for k,v in mapping_data.items() if k!='mapping'}))
