"""BASIC raw waveforms: plain static sine/triangle/saw/square factory presets.
SINE reuses the exact existing chain 23. TRI, SQUARE and CLEANSAW are new chains (waves 64..66): the
shapes64 harmonic limits per mip, but every mip stored at 256 samples, so linear-interpolation images
stay below -60 dB at C6 (the existing 1/n saw, wave 4, uses 64-sample mips there: about -45 dB). One voice, no motion, noise,
drive, filter or sends; gate envelope (2 ms attack, full sustain, 50 ms release).
"""
import math

WAVE_SINE,WAVE_TRI,WAVE_SQUARE,WAVE_SAW=23,64,65,66
NEW_WAVES=(('TRI',lambda h:(-1)**((h-1)//2)/h**2 if h%2 else 0),('SQUARE',lambda h:1/h if h%2 else 0),('CLEANSAW',lambda h:1/h))
# name, wave, patch gain (Q15): RMS-matched to PURE at C4 by host render.
PRESETS=(('SINE',WAVE_SINE,13972),('TRIANGLE',WAVE_TRI,17025),('SAW',WAVE_SAW,20056),('SQUARE',WAVE_SQUARE,11718))
CATEGORY=8

def patch(wave,gain):
    attack,decay,release=.002,.1,.05
    return [max(1,round(32767*32/(44100*attack))),round(math.exp(-32/(44100*decay))*32768),32767,
            round(math.exp(-32/(44100*release))*32768),0,gain,wave,0,0,0,0,0]

def append_bank(bank):
    """Append TRI, SQUARE and CLEANSAW after the 64 existing chains; earlier samples stay byte-identical."""
    from import_approved_presets import array
    from approved_catalogue import cv
    text=bank.read_text();offsets=array(text,'WT_OFFSET');bits=array(text,'WT_BITS');first=array(text,'WT_MIP_FIRST');samples=array(text,'WT_FLASH')
    assert len(offsets)==64
    for _,amp in NEW_WAVES:
        # One scale for the whole chain (as the original saw) so mip changes never step the level.
        full=[sum(amp(h)*math.sin(2*math.pi*h*i/1024) for h in range(1,65)) for i in range(1024)];scale=26000/max(map(abs,full))
        row=[]
        for n,limit in zip([256]*7,[64,32,16,8,4,2,1]):
            v=[round(scale*sum(amp(h)*math.sin(2*math.pi*h*i/n) for h in range(1,limit+1))) for i in range(n)]
            row.append(len(samples));samples+=v+[v[0]]
        offsets.append(row);bits.append([8]*7);first.append(33554432)
    assert len(samples)<65536 and len(offsets)==67
    tail=len(NEW_WAVES)*7*257  # flash-resident (XIP) after the RAM-copied 40-shape block
    bank.write_text('/* Original24 chains preserved;40 authored harmonic structures and BASIC TRI/SQUARE/CLEANSAW appended. */\nstatic const uint16_t WT_OFFSET[][7]='+cv(offsets)+';\nstatic const uint8_t WT_BITS[][7]='+cv(bits)+';\nstatic const uint32_t WT_MIP_FIRST[]='+cv(first)+';\nstatic const int16_t WT_FLASH[]={\n'+'\n'.join(','.join(map(str,samples[i:i+24]))+',' for i in range(0,len(samples),24))+'\n};\n'+'#define WT_BASIC_SAMPLES '+str(tail)+'u\n')
