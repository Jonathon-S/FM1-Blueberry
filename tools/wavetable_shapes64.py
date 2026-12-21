"""Forty authored harmonic structures, compiled offline into seven pitch bands.
No runtime oscillator is added; IDs0..23 and all of their samples stay immutable.
"""
import math,json,hashlib
from pathlib import Path
import numpy as np
from import_approved_presets import array
R=Path(__file__).resolve().parents[1]

def spectrum(peaks=(),bands=(),comb=None,tilt=.45):
    h=np.arange(1,65,dtype=float);a=np.zeros(64)
    for n,v in peaks:a[int(n)-1]+=v
    for center,width,level in bands:a+=level*np.exp(-.5*((h-center)/width)**2)
    if comb:
        modulus,residues,level=comb;a+=np.array([level/n**tilt if int(n)%modulus in residues else 0 for n in h])
    a[0]=max(a[0],.38*np.linalg.norm(a[1:]));return a

def designs():
    # Magnitude structures, not rotations/inversions/level/phase variants.
    rows=[
 ('QUINT',[(1,1),(3,.85),(5,.3),(9,.35)],[],None),
 ('EVENARCH',[(1,.6),(2,1),(4,.8),(8,.5),(16,.25)],[],None),
 ('ODDCOMB',[(1,.7)],[],(4,(1,),2.7)),
 ('TRIAD',[(1,.65),(4,.9),(5,.8),(8,.5),(10,.35),(13,.22)],[],None),
 ('NASAL',[(1,.5)],[(6,.8,1.2),(13,1,.5)],None),
 ('AEIO',[(1,.45)],[(3,.5,.9),(10,1,1),(21,2,.4)],None),
 ('OOVOICE',[(1,.6)],[(2,.55,1.2),(8,.65,.85),(17,1,.4)],None),
 ('FIFTHORN',[(1,.8),(3,.7),(6,.9),(12,.5),(24,.25)],[],None),
 ('WOODY',[(1,.7),(2,.38),(5,1),(11,.55),(23,.2)],[],None),
 ('GLASSPIN',[(1,.65),(7,.8),(16,1),(29,.6),(47,.3)],[],None),
 ('HARPWIRE',[(1,.7),(2,.3),(3,.2),(9,.75),(18,.8),(36,.3)],[],None),
 ('HARDPIPE',[(1,.8),(2,.12)],[],(6,(1,5),3.2)),
 ('DARKBRAS',[(1,.7)],[(4,1.4,1),(18,1.5,.6)],None),
 ('SPLITRED',[(1,.55)],[(3,.4,.8),(12,.6,1),(25,.8,.45)],None),
 ('BRUSHPIP',[(1,.9)],[],(5,(2,3),2.6)),
 ('REZON',[(1,.55)],[(9,.55,1.2),(27,1,.65)],None),
 ('DOUBLEV',[(1,.6)],[(5,1.1,1),(15,1.7,.9),(31,2,.35)],None),
 ('THROAT',[(1,.5),(2,.7)],[(7,.7,1.1),(14,.9,.35)],None),
 ('SILKRING',[(1,.8),(6,.4),(14,.8),(22,.7),(38,.3)],[],None),
 ('CHIMETOP',[(1,.8),(11,.75),(19,.9),(37,.65),(53,.3)],[],None),
 ('BONE',[(1,.7),(2,1),(7,.6),(15,.25)],[],None),
 ('CAVITY',[(1,.65)],[(4,.6,.65),(11,1.1,1.2),(33,1.5,.4)],None),
 ('TONGUE',[(1,.7),(4,.6),(12,1),(20,.55),(28,.25)],[],None),
 ('BRIDGE',[(1,.8),(2,.18),(3,.9),(8,.3),(13,.8),(21,.45)],[],None),
 ('HONEY',[(1,.65)],[(2,.45,1),(5,.45,1),(10,.45,.5)],None),
 ('COMET',[(1,.55)],[(17,2.5,1),(41,3,.35)],None),
 ('SERRATE',[(1,.7)],[],(3,(0,2),3.5)),
 ('PRONGS',[(1,.6),(8,1),(9,.7),(24,.8),(25,.55)],[],None),
 ('ORGANUM',[(1,.75),(2,.6),(4,.45),(7,.8),(14,.6),(28,.2)],[],None),
 ('PRISM2',[(1,.65),(5,.75),(17,.9),(31,.7),(59,.25)],[],None),
 ('PAPERY',[(1,.55)],[(3,1.5,.45),(23,4,.85)],None),
 ('HIVE',[(1,.65)],[],(7,(2,4,6),4.8)),
 ('AIRKEY',[(1,.6)],[(13,3,.75),(35,1,.65)],None),
 ('BRAID',[(1,.65),(2,.8),(6,.7),(7,.4),(18,.8),(19,.5)],[],None),
 ('SPARK',[(1,.7),(10,1),(23,.7),(46,.45),(63,.2)],[],None),
 ('RIPPLE',[(1,.6),(3,.4)],[],(8,(0,3,7),4.4)),
 ('GONGH',[(1,.65),(3,.35),(10,.8),(18,1),(41,.6)],[],None),
 ('FARFORM',[(1,.55)],[(6,.5,.65),(28,1.5,1),(51,2,.4)],None),
 ('TUBEFAN',[(1,.7),(2,.3)],[],(9,(1,4,8),4.5)),
 ('SEASHELL',[(1,.65)],[(4,.6,.7),(16,2,.8),(48,4,.4)],None)]
    result=[]
    for i,(name,peaks,bands,comb) in enumerate(rows):
        mag=spectrum(peaks,bands,comb)
        # Chosen phase dispersions tame crests; each design already has unique magnitudes.
        phase=np.zeros(64) if i%3==0 else (-math.pi*np.arange(64)*(np.arange(64)+1)/64 if i%3==1 else .31*np.arange(64)**1.35)
        phase[0]=0
        x=np.arange(1024)/1024;harmonics=np.arange(1,65)[:,None]
        rng=np.random.default_rng(6400+i)
        options=[phase]+[rng.uniform(-math.pi,math.pi,64) for _ in range(32)]
        phase=min(options,key=lambda ph:float(np.max(abs(np.sum(mag[:,None]*np.sin(2*math.pi*harmonics*x+ph[:,None]),axis=0)))))
        result.append(dict(id=f'W{i+25:02}',selector=i+25,wave=i+24,name=name,magnitude=mag.tolist(),phase_radians=phase.tolist(),approval='NO',kind='original periodic harmonic spectrum',design=dict(peaks=peaks,bands=bands,comb=comb)))
    assert len(result)==40 and len({p['name'] for p in result})==40
    return result

def append(bank):
    text=bank.read_text();offsets=array(text,'WT_OFFSET');bits=array(text,'WT_BITS');first=array(text,'WT_MIP_FIRST');samples=array(text,'WT_FLASH');assert len(offsets)==24
    rows=designs();checks=[]
    for d in rows:
        row=[];norms=[];mag=np.array(d['magnitude']);phase=np.array(d['phase_radians'])
        for n,limit in zip([256,128,64,32,16,8,8],[64,32,16,8,4,2,1]):
            x=np.arange(n)/n;y=sum(mag[h-1]*np.sin(2*math.pi*h*x+phase[h-1]) for h in range(1,limit+1));y-=y.mean()
            y*=min(10000/np.sqrt(np.mean(y*y)),27000/max(abs(y)))
            v=np.rint(y).astype(np.int32);v-=round(float(v.mean()));assert max(abs(v))<=27001 and abs(float(v.mean()))<=.5
            row.append(len(samples));samples.extend(v.tolist()+[int(v[0])]);norms.append(dict(length=n,harmonics=limit,peak=int(max(abs(v))),rms=float(np.sqrt(np.mean(v.astype(float)**2))),dc=float(v.mean())))
        offsets.append(row);bits.append([8,7,6,5,4,3,3]);first.append(33554432);checks.append(dict(id=d['id'],levels=norms))
    assert len(samples)<65536 and len(offsets)==64
    def cv(v):return '{'+','.join(cv(x) for x in v)+'}' if isinstance(v,list) else str(v)
    bank.write_text('/* Original24 chains preserved;40 authored harmonic structures appended. */\nstatic const uint16_t WT_OFFSET[][7]='+cv(offsets)+';\nstatic const uint8_t WT_BITS[][7]='+cv(bits)+';\nstatic const uint32_t WT_MIP_FIRST[]='+cv(first)+';\nstatic const int16_t WT_FLASH[]={\n'+'\n'.join(','.join(map(str,samples[i:i+24]))+',' for i in range(0,len(samples),24))+'\n};\n')
    return rows,checks
if __name__=='__main__':
    dest=R/'assets/wave64';dest.mkdir(exist_ok=True);(dest/'shapes.json').write_text(json.dumps(dict(schema=1,original_shapes=24,new_shapes=designs()),indent=2)+'\n');print('Prepared40 original harmonic designs')
