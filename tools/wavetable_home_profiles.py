"""Deterministic, phase/RMS-aware three-anchor source profiles; unchanged bank."""
import math,json
from pathlib import Path
from import_approved_presets import array
from basic_waves import PRESETS

def generate(bank:Path,out:Path):
    text=bank.read_text();offsets=array(text,'WT_OFFSET');bits=array(text,'WT_BITS');samples=array(text,'WT_FLASH')
    waves=[samples[row[0]:row[0]+(1<<bits[i][0])] for i,row in enumerate(offsets)]
    def resample(w):return [w[i*len(w)//128] for i in range(128)]
    waves=list(map(resample,waves));rms=[math.sqrt(sum(x*x for x in w)/128) for w in waves]
    pairs={}
    def pair(a,b):
        if (a,b) not in pairs:
            shift=max(range(128),key=lambda s:sum(waves[a][i]*waves[b][(i+s)%128] for i in range(128)))
            gain=round(32768*min(rms[a]/rms[b],32700/max(map(abs,waves[b]))))
            if a>=24 or b>=24:gain=min(gain,65535) # Bounded Q15 storage; peak/RMS limits are measured.
            pairs[a,b]=(shift<<25,gain)
        return pairs[a,b]
    def distance(a,b):
        phase,_=pair(a,b);shift=phase>>25
        correlation=sum(waves[a][i]*waves[b][(i+shift)%128] for i in range(128))/(128*rms[a]*rms[b])
        return math.sqrt(max(0,2-2*correlation))
    def level_ok(a,b):
        return pair(a,b)[1]*rms[b]/(32768*rms[a])>=10**(-3/20)

    # Contrasts differ by source and family, rather than routing every preset to sine/saw.
    pools=[(2,8,0,5,11,6),(1,2,8,3,7,10),(5,6,9,4,0,3),(2,8,7,1,10,11),
           (0,2,5,6,8,9),(1,3,7,9,10,11),(8,2,5,9,10,6),(1,7,3,10,11,6),
           (2,8,0,5,7,3),(1,2,7,10,9,6),(3,6,10,11,7,9)]
    rows=[]
    for family,pool in enumerate(pools):
        row=[]
        for a in range(len(waves)):
            candidates=[b for b in pool if b!=a]
            # Split contrasting spectra into two disjoint families, varying with source.
            b=candidates[a%3];c=candidates[3+a%(len(candidates)-3)]
            # Keep proven choices. Replace only anchors whose crest factor forces
            # more than3dB loss; never compensate by clipping or changing levels.
            eligible=[x for x in range(24 if a<24 else 64 if a<64 else len(waves)) if x!=a and level_ok(a,x) and distance(a,x)>=.10]
            assert len(eligible)>=2,(family,a)
            def choose(other):
                return max((x for x in eligible if x!=other),key=lambda x:
                    min(distance(a,x),distance(other,x) if other!=a else 2)+.03*(x in pool)+.001*((x+family*7)%24))
            if not level_ok(a,b):b=choose(c if level_ok(a,c) else a)
            if not level_ok(a,c):c=choose(b)
            assert b!=c and level_ok(a,b) and level_ok(a,c)
            p,g=pair(a,b);q,h=pair(a,c)
            row.append('{{%du,%du},{%d,%d},%d,%d}'%(p,q,g,h,b,c))
        rows.append('{'+','.join(row)+'}')
    norms=[]
    for row,geometry in zip(offsets,bits):
        values=[]
        for at,bit in zip(row,geometry):
            cycle=samples[at:at+(1<<bit)];values.append('{%d,%d}'%(round(math.sqrt(sum(x*x for x in cycle)/len(cycle))),max(map(abs,cycle))))
        norms.append('{'+','.join(values)+'}')
    custom=[]
    for a in range(len(waves)):
        row=[]
        for b in range(len(waves)):
            phase,gain=(0,32768) if a==b else pair(a,b)
            assert 0<gain<65536
            row.append('{%d,%d}'%(gain,phase>>25))
        custom.append('{'+','.join(row)+'}')
    root=bank.parents[2];asset=json.loads((root/'assets/approved201/catalogue.json').read_text())
    body=[32768]*23+[max(0,min(49152,p['effective_parameters']['frontend'][74]*256+16384)) for p in asset['entries']]+[32768]*len(PRESETS)
    assert len(body)==224+len(PRESETS)
    calibration=json.loads((root/'assets/wavetable-home-levels.json').read_text());levels=calibration['recipe_gains_q14'];limits=calibration['move_depth_max']
    # BASIC raw waves: neutral MOVE depth limit and unity anchor gains.
    levels=levels+[[16384]*5]*len(PRESETS);limits=limits+[127]*len(PRESETS)
    assert len(limits)==224+len(PRESETS) and all(0<v<=127 for v in limits)
    assert len(levels)==224+len(PRESETS) and all(len(row)==5 and row[2]==16384 and all(0<v<=32768 for v in row) for row in levels)
    active=[int(any(v!=16384 for v in row)) for row in levels]

    out.write_text('/* Generated from existing wave samples and immutable authored gain. */\n#pragma once\n'
        'typedef struct {uint32_t phase[2];uint16_t gain[2];uint8_t soft,bright;} wt_home_table_t;\n'
        'static const wt_home_table_t WT_HOME_TABLES[11]['+str(len(waves))+']={\n'+',\n'.join(rows)+'\n};\n'
        'typedef struct {uint16_t gain;uint8_t phase;} wt_custom_pair_t;\n'
        'static const wt_custom_pair_t WT_CUSTOM_PAIRS['+str(len(waves))+']['+str(len(waves))+']={'+','.join(custom)+'};\n'
        'typedef struct {uint16_t rms,peak;} wt_custom_norm_t;\n'
        'static const wt_custom_norm_t WT_CUSTOM_NORM['+str(len(waves))+'][7]={'+','.join(norms)+'};\n'
        'static const uint16_t WT_BODY_GAIN[]={'+','.join(map(str,body))+'};\n'
        'static const uint8_t WT_HOME_DEPTH_MAX[]={'+','.join(map(str,limits))+'};\n'
        'static const uint8_t WT_HOME_GAIN_ACTIVE[]={'+','.join(map(str,active))+'};\n'
        'static const uint16_t WT_HOME_GAIN[][5]={'+','.join('{'+','.join(map(str,row))+'}' for row in levels)+'};\n')
