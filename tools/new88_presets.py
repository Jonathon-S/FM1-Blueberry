"""The 47 adopted new88 presets and the 8 waves they play (assets/new88-presets.json, exported from the new88
audition bank). gen_wavetable.py calls append_presets() right after the approved catalogue (so display names,
sends, CRUSH knobs and visible_mod convert them like every shipped preset) and append_waves() last.
Every existing preset, recipe, table row and wave sample stays as generated; new ones follow them."""
import json,re
from pathlib import Path
from import_approved_presets import array
from approved_catalogue import cv,replace_array
R=Path(__file__).resolve().parents[1];S=R/'firmware/src'
def data():return json.loads((R/'assets/new88-presets.json').read_text())
def _append(text,name,rows):
    m=re.search(r'(static const [\w ]+ '+name+r'(?:\[[^]]*\])+\s*=\s*\{)(.*?)(\};)',text,re.S);assert m,name
    body=m[2].rstrip();body+='' if body.endswith(',') else ','
    return text[:m.start(2)]+body+'\n'+',\n'.join(rows)+text[m.end(2):]
def append_presets():
    from approved_catalogue import firmware_params
    PARAM = firmware_params()
    rows=data()['presets'];head=(S/'additive_presets.h').read_text()
    counts=array(head,'A_PRESET_COUNTS');assert counts==[29,44,46,18,4,25,24,12,6,15,5],counts
    total=sum(counts);n=len(rows)
    trim=lambda name:[r[:c] for r,c in zip(array(head,name),counts)]
    maps,glide,trims,mods=trim('A_RECIPE_MAP'),trim('A_PRESET_GLIDE'),trim('A_PRESET_TRIM'),trim('A_PRESET_MOD')
    cat_text=(S/'wavetable_catalogue.h').read_text();values=array(cat_text,'WT_CATALOGUE_VALUES')
    ranges=[r[:c] for r,c in zip(array(cat_text,'WT_CATALOGUE_RANGES'),counts)]
    patches=array((S/'wavetable_patches.h').read_text(),'WT_PATCHES');assert len(patches)==total
    recipes=[]
    for r in rows:
        e=r['category'];sel=counts[e];rid=total+len(recipes)
        entry='{'+json.dumps(r['original_name'])+','+cv(r['macros']+[sel])+','+cv(r['env_knobs'])+',0,'+str(r['mono'])+',FX(%d,%d,%d,%d)'%(r['drive'],r['sends']['CHO'],r['sends']['DLY'],r['sends']['REV'])+',ARP(0,2,1,70)}'
        head=_append(head,'A_PRESETS_'+str(e),[entry])
        counts[e]+=1;maps[e].append(rid);glide[e].append(r['glide']);trims[e].append(r['trim']);mods[e].append(r['mods'])
        front=sorted([PARAM[k],v] for k,v in r['frontend'].items());ranges[e].append([len(values),len(front)]);values+=front
        patches.append(r['patch']);recipes.append('{.root=60,.gain=32767,.drive=32768,.vcount=1,.filter=1,.tone='+str(r['tone'])+','+r['noise']+'}')
    width=max(counts);new_total=total+n;assert width<=127
    for e in range(11):
        head=re.sub(r'(#define A_PRESET_COUNT_%d) \d+u'%e,r'\g<1> %du'%counts[e],head)
        head=re.sub(r'(#define A_RECIPE_COUNT_%d) \d+u'%e,r'\g<1> %du'%counts[e],head)
    assert '#define A_PRESET_COUNT %du'%total in head;head=head.replace('#define A_PRESET_COUNT %du'%total,'#define A_PRESET_COUNT %du'%new_total)
    for name in ('A_PRESET_COUNTS','A_RECIPE_COUNTS'):head=replace_array(head,name,'uint8_t',counts)
    pad=lambda rows_,fill:[x+[fill]*(width-len(x)) for x in rows_]
    for name,ty,vals,fill in (('A_RECIPE_MAP','uint16_t',maps,0),('A_PRESET_GLIDE','uint8_t',glide,0),('A_PRESET_TRIM','int8_t',trims,0),('A_PRESET_MOD','int16_t',mods,[0]*6)):
        head,k=re.subn(r'static const \w+ '+name+r'(?:\[[^]]*\])+\s*=\s*\{.*?\};',lambda _:'static const '+ty+' '+name+'[11]['+str(width)+']'+('[MOD_COUNT]' if name=='A_PRESET_MOD' else '')+'='+cv(pad(vals,fill))+';',head,flags=re.S);assert k==1,name
    for name in ('A_PWM_RECIPE','A_VA_BODY','A_NEW_QUALITY','A_BUDGET_PARTIALS','A_BUDGET_ATTACK','A_RECIPES'):
        assert name+'[%d]'%total in head,name;head=head.replace(name+'[%d]'%total,name+'[%d]'%new_total)
    head=replace_array(head,'A_BUDGET_VOICE','uint32_t',array(head,'A_BUDGET_VOICE')+[3600]*n)
    head=_append(head,'A_RECIPES',recipes)
    head=replace_array(head,'A_PERC_PITCH_ROOT','uint8_t',array(head,'A_PERC_PITCH_ROOT')+[60]*n)
    def desc(m):   # VOICE selector range follows the category count
        e=desc.e;desc.e+=1
        return m[0] if e>3 else re.sub(r'\{"VOICE",F_PCT,0,\d+,','{"VOICE",F_PCT,0,%d,'%(counts[e]-1),m[0])
    desc.e=0
    md=re.search(r'static const param_desc_t A_MACRO_DESC\[11\]\[8\]=\{(.*?)\};',head,re.S)
    body=re.sub(r'\{\{"TONE".*?\{"VOICE",F_PCT,0,\d+,0,0,0\}\}',desc,md[1]);assert desc.e>=4
    head=head[:md.start(1)]+body+head[md.end(1):]
    (S/'additive_presets.h').write_text(head)
    p=S/'wavetable_patches.h';t=p.read_text();m=re.search(r'(WT_PATCHES\[\]=)\{.*\};',t,re.S);p.write_text(t[:m.start()]+m[1]+cv(patches)+';\n')
    cat_text=re.sub(r'(WT_CATALOGUE_VALUES\[\]=)\{.*?\};',lambda m:m[1]+cv(values)+';',cat_text,flags=re.S)
    cat_text=re.sub(r'static const wt_catalogue_range_t WT_CATALOGUE_RANGES(?:\[[^]]*\])+\s*=\s*\{.*?\};',lambda m:'static const wt_catalogue_range_t WT_CATALOGUE_RANGES[11]['+str(width)+']='+cv(pad(ranges,[0,0]))+';',cat_text,flags=re.S)
    (S/'wavetable_catalogue.h').write_text(cat_text)
BASE=[29,44,46,18]   # each category's presets before the new88 ones
def final_front(r,PARAM):
    """The catalogue overrides as the generator's conversions leave a shipped preset (crush_knobs, visible_mod), except
    that a positive FLT, which no shipped preset uses audibly, becomes AMT with the same reach (+63: 127 steps)."""
    f=dict(r['frontend'])
    if f.get('P_ITYPE')==5:
        if 'P_IA' in f:f['P_IA']=min(127,max(0,((f['P_IA']>>3)-2)*14))
        if 'P_IB' in f:f['P_IB']=(0,9,14,21,30,36,42,51,57,64,72,78,85,93,106,127)[f['P_IB']>>3]
    code={PARAM[k]:v for k,v in f.items()};e=code.pop(PARAM['P_ED_FLT'],0);d=r['mods'][5];tone=r['tone']
    if e or d:
        old=110+int((tone-64)/2);new=old if tone!=64 else 127
        cut=max(0,min(127,round(old-d/4-new+127)))
        if cut!=127:code[PARAM['P_FCUT']]=cut
    if e:code[PARAM['P_ED_FLT']]=round(e*(63 if e>0 else 64)/127)
    return sorted([k,v] for k,v in code.items())
def finish_catalogue():
    from approved_catalogue import firmware_params
    PARAM = firmware_params()
    rows=data()['presets'];p=S/'wavetable_catalogue.h';t=p.read_text();values=array(t,'WT_CATALOGUE_VALUES');ranges=array(t,'WT_CATALOGUE_RANGES')
    final={};count=list(BASE)
    for r in rows:e=r['category'];final[e,count[e]]=final_front(r,PARAM);count[e]+=1
    out=[]
    for e,group in enumerate(ranges):
        for s,(a,n) in enumerate(group):
            v=final.get((e,s),values[a:a+n]);group[s]=[len(out),len(v)];out+=v
    t=re.sub(r'(WT_CATALOGUE_VALUES\[\]=)\{.*?\};',lambda m:m[1]+cv(out)+';',t,flags=re.S)
    t=re.sub(r'(static const wt_catalogue_range_t WT_CATALOGUE_RANGES(?:\[[^]]*\])+\s*=)\s*\{.*?\};',lambda m:m[1]+cv(ranges)+';',t,flags=re.S)
    p.write_text(t)
def append_waves():
    finish_catalogue()
    """After BASIC and the HOME tables: the waves (flash-resident tail), their HOME/custom-pair rows and columns
    from the generator (existing entries verbatim) and neutral recipe HOME entries for the new recipes."""
    d=data();bank=S/'wavetable_bank.h';text=bank.read_text()
    offsets,bits,first,samples=(array(text,n) for n in ('WT_OFFSET','WT_BITS','WT_MIP_FIRST','WT_FLASH'))
    o=len(offsets);assert o==67,o
    for w in d['waves']:
        row=[]
        for c in w['samples']:row.append(len(samples));samples.extend(c)
        offsets.append(row);bits.append(w['bits']);first.append(w['first'])
    assert len(samples)<65536;n=len(offsets)
    tail=int(re.search(r'#define WT_BASIC_SAMPLES (\d+)u',text)[1])+sum(len(c) for w in d['waves'] for c in w['samples'])
    bank.write_text(text[:text.index('static const uint16_t WT_OFFSET')]+'static const uint16_t WT_OFFSET[][7]='+cv(offsets)+';\nstatic const uint8_t WT_BITS[][7]='+cv(bits)+';\nstatic const uint32_t WT_MIP_FIRST[]='+cv(first)
                    +';\nstatic const int16_t WT_FLASH[]={\n'+'\n'.join(','.join(map(str,samples[i:i+24]))+',' for i in range(0,len(samples),24))+'\n};\n'
                    +'#define WT_BASIC_SAMPLES '+str(tail)+'u   /* flash-resident (XIP) tail after the RAM-copied 40-shape block: BASIC and new88 waves */\n')
    from wavetable_home_profiles import generate
    home=S/'wavetable_home_tables.h';old=home.read_text();tmp=S/'home.generated.tmp';generate(bank,tmp);gen=tmp.read_text();tmp.unlink()
    P=lambda t,name:array(re.sub(r'(?<=\d)u\b','',t),name)
    tables=[x+y[o:] for x,y in zip(P(old,'WT_HOME_TABLES'),P(gen,'WT_HOME_TABLES'))]
    pairs=[x+y[o:] for x,y in zip(P(old,'WT_CUSTOM_PAIRS'),P(gen,'WT_CUSTOM_PAIRS'))]+P(gen,'WT_CUSTOM_PAIRS')[o:]
    norms=P(old,'WT_CUSTOM_NORM')+P(gen,'WT_CUSTOM_NORM')[o:]
    assert len(tables)==11 and all(len(r)==n for r in tables) and len(pairs)==n and all(len(r)==n for r in pairs) and len(norms)==n
    for name,dims,val in (('WT_HOME_TABLES','[11][%d]'%n,tables),('WT_CUSTOM_PAIRS','[%d][%d]'%(n,n),pairs),('WT_CUSTOM_NORM','[%d][7]'%n,norms)):
        old,k=re.subn(r'(static const \w+ '+name+r')\[[^=]*=\{.*?\};',lambda m:m[1]+dims+'='+cv(val)+';',old,count=1,flags=re.S);assert k==1,name
    k=len(d['presets'])
    for name,ty,new in (('WT_BODY_GAIN','uint16_t',[32768]*k),('WT_HOME_DEPTH_MAX','uint8_t',[127]*k),('WT_HOME_GAIN_ACTIVE','uint8_t',[0]*k)):
        old=replace_array(old,name,ty,array(old,name)+new)
    old=re.sub(r'static const uint16_t WT_HOME_GAIN\[\]\[5\]=\{.*?\};',lambda m:'static const uint16_t WT_HOME_GAIN[][5]='+cv(array(old,'WT_HOME_GAIN')+[[16384]*5]*k)+';',old,flags=re.S)
    home.write_text(old)
    print('new88:',k,'presets,',len(d['waves']),'waves')
