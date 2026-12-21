"""Explicit pending sound revisions over the immutable approved catalogue.
Only named recipes/selectors change. Old approval data and wave samples stay intact.
"""
import json,re
from pathlib import Path
from import_approved_presets import array,FIELDS
from approved_catalogue import cv
from wavetable_noise_profiles import c_noise_fields
R=Path(__file__).resolve().parents[1]

def parts(body):
    out=[];start=depth=0;quoted=escaped=False
    for i,c in enumerate(body):
        if quoted:
            if escaped:escaped=False
            elif c=='\\':escaped=True
            elif c=='"':quoted=False
        elif c=='"':quoted=True
        elif c=='{':depth+=1
        elif c=='}':depth-=1
        elif c==',' and not depth:
            if body[start:i].strip():out.append(body[start:i].strip())
            start=i+1
    if body[start:].strip():out.append(body[start:].strip())
    assert not depth and not quoted
    return out

def body(text,name):
    m=re.search(r'\b'+name+r'(?:\[[^]]*\])+\s*=\s*\{',text);assert m,name
    start=m.end();depth=1
    for i in range(start,len(text)):
        if text[i]=='{':depth+=1
        elif text[i]=='}':
            depth-=1
            if not depth:return start,i
    raise ValueError(name)

def replace(text,name,value):
    a,b=body(text,name);return text[:a]+value+text[b:]

def apply(source=None):
    s=source or R/'firmware/src';rows=json.loads((R/'assets/preset-revisions.json').read_text())['public_revisions']
    from approved_catalogue import firmware_params
    PARAM = firmware_params()
    assert len(rows)==36 and len({r['id'] for r in rows})==36
    head=(s/'additive_presets.h').read_text();catalogue=(s/'wavetable_catalogue.h').read_text()
    patches=array((s/'wavetable_patches.h').read_text(),'WT_PATCHES');recipes=parts(head[slice(*body(head,'A_RECIPES'))]);glides=array(head,'A_PRESET_GLIDE');mods=array(head,'A_PRESET_MOD')
    values=array(catalogue,'WT_CATALOGUE_VALUES');ranges=array(catalogue,'WT_CATALOGUE_RANGES')
    by={(r['category'],r['selector']):r for r in rows};assert len(by)==36
    new_values=[]
    for cat,group in enumerate(ranges):
        for sel,(first,count) in enumerate(group):
            r=by.get((cat,sel));front={code:value for code,value in values[first:first+count]}
            if r:
                assert array(head,'A_RECIPE_MAP')[cat][sel]==r['recipe']
                if 'patch' in r:front={};patches[r['recipe']]=[r['patch'][f] for f in FIELDS];mods[cat][sel]=r['mods'];recipes[r['recipe']]='{.root=60,.gain=32767,.drive=32768,.vcount=1,.filter=1,.tone='+str(r['tone'])+','+c_noise_fields(r['noise'])+'}'
                front.update({PARAM[k]:v for k,v in r['frontend'].items() if k in PARAM});glides[cat][sel]=r['frontend']['P_GLIDE']
            group[sel]=[len(new_values),len(front)];new_values.extend([k,v] for k,v in sorted(front.items()))
    for cat in sorted({r['category'] for r in rows}):
        name='A_PRESETS_'+str(cat);entries=parts(head[slice(*body(head,name))])
        for sel,entry in enumerate(entries):
            r=by.get((cat,sel))
            if not r:continue
            fields=parts(entry[1:-1]);assert len(fields)>=8
            fields[4]=str(int(r['frontend']['P_VOICE']==2));entries[sel]='{'+','.join(fields)+'}'
        head=replace(head,name,',\n'.join(entries))
    for name,val in [('A_RECIPES',','.join(recipes)),('A_PRESET_GLIDE',cv(glides)[1:-1]),('A_PRESET_MOD',cv(mods)[1:-1])]:head=replace(head,name,val)
    catalogue=replace(catalogue,'WT_CATALOGUE_VALUES',cv(new_values)[1:-1]);catalogue=replace(catalogue,'WT_CATALOGUE_RANGES',cv(ranges)[1:-1])
    (s/'additive_presets.h').write_text(head);(s/'wavetable_catalogue.h').write_text(catalogue)
    (s/'wavetable_patches.h').write_text('/* Factory/approved recipes plus explicit pending review revisions. */\nstatic const wt_patch_t WT_PATCHES[]='+cv(patches)+';\n')
    p=s/'wavetable_home_tables.h';text=p.read_text();gains=array(text,'WT_HOME_GAIN');active=array(text,'WT_HOME_GAIN_ACTIVE');limits=array(text,'WT_HOME_DEPTH_MAX')
    for r in rows:
        if 'patch' in r:gains[r['recipe']]=[16384]*5;active[r['recipe']]=0;limits[r['recipe']]=127
    for name,val in [('WT_HOME_GAIN',gains),('WT_HOME_GAIN_ACTIVE',active),('WT_HOME_DEPTH_MAX',limits)]:text=replace(text,name,cv(val)[1:-1])
    p.write_text(text)
    print('Prepared explicit24 CHIP and12 legato public review revisions; historical approval data unchanged')
