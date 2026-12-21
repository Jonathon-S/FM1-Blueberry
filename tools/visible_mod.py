"""No factory preset carries modulation without a knob (user rule, 5 December 2026).
The hidden preset LFO/pitch-envelope parameters leave the sparse catalogue overrides:
 LD_AMP -> LFO page tremolo (same formula and rate table: exact depth and rate),
 LD_FLT -> filter LFO FDEP=min(127,4*depth) at the LFO rate (FDEP sweeps centred on the rest, as LD_FLT did),
 LD_PIT -> vibrato at the LFO rate, depth per the preset's stated intent (at most about +-10 cents),
 LD_SHP, ED_PIT -> removed (no visible control does the same), LRATE/LWAVE/LTRIG -> defaults.
"""
HIDDEN=('P_ED_PIT','P_LRATE','P_LWAVE','P_LTRIG','P_LD_PIT','P_LD_FLT','P_LD_SHP','P_LD_AMP')
TREM_RATE,TREM_DEPTH,VIB_RATE,VIB_DEPTH,FILTER_RATE,FILTER_DEPTH=range(6)
# Stored (linear) vibrato depth: about 0.78 cents a step after the loader's cube-root position.
VIB_INTENT={'FADING':11,'UPLINK':12,'TAPE':8,'CART':7}

def convert(name,front,mods,param,lrate_default=60):
    """front: {code:value} overrides of one preset (modified in place); mods: its 6 mod values.
    Returns (mods, notes)."""
    by={k:front.get(param[k]) for k in HIDDEN};rate=by['P_LRATE'] if by['P_LRATE'] is not None else lrate_default
    mods=list(mods);notes=[]
    if by['P_LD_AMP']:
        assert not mods[TREM_DEPTH];mods[TREM_RATE]=rate;mods[TREM_DEPTH]=by['P_LD_AMP'];notes.append(('LD_AMP',by['P_LD_AMP'],'TREM',rate,by['P_LD_AMP']))
    if by['P_LD_FLT']:
        assert not mods[FILTER_DEPTH];depth=min(127,4*abs(by['P_LD_FLT']));mods[FILTER_RATE]=rate;mods[FILTER_DEPTH]=depth
        notes.append(('LD_FLT',by['P_LD_FLT'],'FDEP',rate,depth))
    if by['P_LD_PIT']:
        assert not mods[VIB_DEPTH] and name in VIB_INTENT,name;mods[VIB_RATE]=rate;mods[VIB_DEPTH]=VIB_INTENT[name];notes.append(('LD_PIT',by['P_LD_PIT'],'VIB',rate,VIB_INTENT[name]))
    if by['P_LD_SHP']:notes.append(('LD_SHP',by['P_LD_SHP'],'removed',None,None))
    if by['P_ED_PIT']:notes.append(('ED_PIT',by['P_ED_PIT'],'removed',None,None))
    for k in HIDDEN:front.pop(param[k],None)
    return mods,notes

def filter_knobs(front,mods,tone,from_lfo,param):
    """ENV 2/2 CUT and AMT (5 December 2026). The former FLT amount (negative: the envelope dips the cutoff by that
    many steps; positive was inaudible when authored: none) and FDEP (a sweep downward from the recipe's rest,
    0..FDEP/2 steps) become CUT, which moves the recipe's filter (rest 110+(tone-64)/2; tone 64: none) by CUT-127,
    and AMT (+-64: +-127 steps), with FDEP now centred on the rest. FDEP from LD_FLT was centred already.
    front: the preset's {code:value} overrides (modified in place); tone: its recipe filter tone."""
    e=front.pop(param['P_ED_FLT'],0);d=mods[FILTER_DEPTH]
    if e<0 or d:
        old=110+int((tone-64)/2);new=old if tone!=64 else 127
        cut=max(0,min(127,round(old-(0 if from_lfo else d/4)-new+127)))
        if cut!=127:front[param['P_FCUT']]=cut
    if e<0:front[param['P_ED_FLT']]=round(e*64/127)

def apply(source=None):
    import json,re
    from pathlib import Path
    from import_approved_presets import array
    from approved_catalogue import cv
    from preset_revisions import body,parts,replace
    from approved_catalogue import firmware_params
    PARAM = firmware_params()
    R=Path(__file__).resolve().parents[1];s=source or R/'firmware/src'
    head=(s/'additive_presets.h').read_text();catalogue=(s/'wavetable_catalogue.h').read_text()
    values=array(catalogue,'WT_CATALOGUE_VALUES');ranges=array(catalogue,'WT_CATALOGUE_RANGES');mods=array(head,'A_PRESET_MOD');rmap=array(head,'A_RECIPE_MAP')
    recipes=parts(head[slice(*body(head,'A_RECIPES'))]);names={}
    for cat in range(11):
        text=head if cat<9 else (s/'percussion_presets.h').read_text()
        names[cat]=re.findall(r'\{"([^"]+)"',text[slice(*body(text,'A_PRESETS_'+str(cat)))])
    new_values=[];report=[]
    for cat,group in enumerate(ranges):
        for sel,(first,count) in enumerate(group):
            front=dict(values[first:first+count])
            from_lfo=bool(front.get(PARAM['P_LD_FLT']))
            if count:
                mods[cat][sel],notes=convert(names[cat][sel] if sel<len(names[cat]) else '',front,mods[cat][sel],PARAM)
                for n in notes:report.append(dict(category=cat,selector=sel,name=names[cat][sel],hidden=n[0],value=n[1],now=n[2],rate=n[3],depth=n[4]))
            if front.get(PARAM['P_ED_FLT']) or mods[cat][sel][FILTER_DEPTH]:
                m=re.search(r'\.tone=(\d+)',recipes[rmap[cat][sel]]);assert m and '.filter=1' in recipes[rmap[cat][sel]]
                filter_knobs(front,mods[cat][sel],int(m[1]),from_lfo,PARAM)
            group[sel]=[len(new_values),len(front)];new_values.extend([k,v] for k,v in sorted(front.items()))
    head=replace(head,'A_PRESET_MOD',cv(mods)[1:-1])
    catalogue=replace(catalogue,'WT_CATALOGUE_VALUES',cv(new_values)[1:-1]);catalogue=replace(catalogue,'WT_CATALOGUE_RANGES',cv(ranges)[1:-1])
    (s/'additive_presets.h').write_text(head);(s/'wavetable_catalogue.h').write_text(catalogue)
    (R/'assets/visible-mod.json').write_text(json.dumps(dict(rule='No factory preset carries modulation without a knob',changes=report),indent=1)+'\n')
    print('Visible modulation:',len(report),'hidden settings moved to knobs or removed')
