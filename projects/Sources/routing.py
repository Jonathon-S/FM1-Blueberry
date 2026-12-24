"""Patch only the host renderer, never the firmware tree."""
from pathlib import Path
import sys

path = Path(sys.argv[1])/'firmware/src/fx.c'
src = path.read_text()
def replace(before, after):
    global src
    assert src.count(before) == 1, before
    src = src.replace(before, after)

# All voices keep running. Route a single track to both dry and send buses.
replace('            if (sends) {', '''            if (export_track && (uint32_t)(t-trk)+1u != export_track) {
                b[i]=x;
                continue;
            }
            if (sends && !export_dry) {''')
# Dry takes the instrument before track effects, retaining level and pan.
replace('if(kick_sidechain.running &&', 'if(!export_dry && kick_sidechain.running &&')
replace('        track_dist(t, b, n);','        if(!export_dry){\n        track_dist(t, b, n);')
replace('        int32_t lvl0, dl, gl0, dgl, gr0, dgr;', '''        }
        int32_t lvl0, dl, gl0, dgl, gr0, dgr;''')
# A return is the full set of tracks through one send. Remove the dry
# signal and the other inputs before any processing, including feedback.
anchor='    MINI_FAR(fx_buses)(bus_in.sc, bus_in.sd, bus_in.sr, wet_l, wet_r, n);'
replace(anchor, '''    if(export_bus){
        memset(mix_l,0,n*sizeof *mix_l);
        memset(mix_r,0,n*sizeof *mix_r);
        if(export_bus!=REVERB_ONLY)memset(bus_in.sr,0,sizeof bus_in.sr);
        if(export_bus!=DELAY_ONLY)memset(bus_in.sd,0,sizeof bus_in.sd);
        if(export_bus!=CHORUS_ONLY)memset(bus_in.sc,0,sizeof bus_in.sc);
    }
''' + anchor)
replace('    punch_process(mix_l, mix_r, n);','''    if(!export_bus && !export_dry){
    punch_process(mix_l, mix_r, n);''')
replace('    m1 = (int32_t)song.master_q12;', '''    }
    m1 = (int32_t)song.master_q12;''')
path.write_text(src)
