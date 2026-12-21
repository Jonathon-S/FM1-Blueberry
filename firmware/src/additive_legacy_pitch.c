/* SPDX-License-Identifier: GPL-3.0-only */
/* Temporary carried pitch keeps the authored legacy bus and reconstruction. */
/* The half-rate lane samples the same increment ramp at even full-rate times. */
static void a_pitch_mix_sine(int32_t *mix,uint32_t phase,uint32_t increment,int32_t delta,
                             int32_t amp,int32_t step,uint32_t stride)
{
    uint32_t advance=stride==2u?increment*2u+(uint32_t)delta:increment;
    uint32_t slope=(uint32_t)delta*stride*stride;
    for(uint32_t i=0;i<CTL/stride;i++) {
        mix[i]+=mulq15(a_sine(phase+0x40000000u),amp>>5);
        phase+=advance;advance+=slope;amp+=step;
        CPU1_CHECKPOINT(48,i);
    }
}
static void a_pitch_mix_procedural(a_voice_t *s,uint32_t k,int32_t *mix,int32_t *low_bank,
    uint32_t phase,uint32_t increment,int32_t delta,uint32_t peak,int32_t amp,int32_t step)
{
    uint32_t weight=a_bank_weight(peak),old=s->compact_level[k];
    s->compact_level[k]=(uint16_t)weight;if(!amp)old=weight;
    int32_t before=amp>>5,target=before+step;
    uint32_t gain0=old==15u?32768u:old*2185u,gain1=weight==15u?32768u:weight*2185u;
    int32_t low0=(before*(int32_t)gain0)>>15,low1=(target*(int32_t)gain1)>>15;
    if(low0 || low1)a_pitch_mix_sine(low_bank,phase,increment,delta,low0*32,(low1-low0)*2,2);
    before-=low0;target-=low1;
    if(before || target)a_pitch_mix_sine(mix,phase,increment,delta,before*32,target-before,1);
}

/* Keep ordinary synthesis out of the modal/compact renderer's register set. */
static uint32_t __attribute__((noinline)) a_procedural_pitch_mix(a_voice_t *s,const a_recipe_t *r,const track_t *t,
    int32_t *mix,int32_t *low_bank,int32_t *modulator,uint32_t base,int32_t motion,int gate,
    const a_expression_t *pitch,int pitch_gate)
{
    a_procedural_prepare(s,r,t);uint32_t alive=0,modulated=s->procedural.ready&2u;
    for(uint32_t k=0;k<r->count && k<A_MAX_PARTIALS;k++) {
        const a_proc_t *p=&A_PARTIALS[r->first+k];uint32_t ratio=s->compact_ratio[k],mode=a_map_mode(s,p,k),depth=mode?a_map_depth(s,p,k):0u,slot=a_map_slot(s,p,k);
        uint32_t env=a_map_envelope(s,p,k,s->procedural_params[k].decay,gate);
        alive|=env || s->stage[k]==1u;
        int32_t target=(int32_t)(((uint64_t)env*s->procedural_params[k].level)>>15);
        if(t->p[P_E2])target=(int32_t)(((int64_t)target*clamp(32768+((motion*t->p[P_E2]*(int32_t)((slot%3u)+1u))>>10),0,60000))>>15);
        target=clamp(target,0,65535);
        uint64_t frequency=((uint64_t)base*ratio)>>20;uint32_t increment=(uint32_t)frequency,peak=increment;
        int32_t delta=0;
        if(pitch && (pitch->pitch_mask&(1u<<k)) && (s->offset[k]&~32768u)) {
            const a_partial_pitch_t *p=a_pitch_descriptor_v1(pitch,k);
            increment=a_partial_pitch_increment(frequency,a_partial_pitch_value(s->offset[k],p));
            uint32_t end=a_partial_pitch_increment(frequency,a_partial_pitch_tick(&s->offset[k],p,pitch_gate));
            delta=(int32_t)(((int64_t)end-increment)/CTL);peak=increment>end?increment:end;
            frequency=peak;
            CPU1_CHECKPOINT(47,k);
        }
        if(frequency>=0x7d000000u)target=0;
        else if(frequency>0x73000000u)target=mulq15(target,(int32_t)((0x7d000000u-frequency)*32767u/0xa000000u));
        int32_t amp=(int32_t)s->lastamp[k]*32,step=target-s->lastamp[k];s->lastamp[k]=(uint16_t)target;
        uint32_t phase=s->phase[k];s->phase[k]+=increment*CTL+(uint32_t)delta*(CTL*(CTL-1u)/2u);
        if(!amp && !target)continue;
        if(!mode) {
            if(k || !modulated) {
                if(delta)a_pitch_mix_procedural(s,k,mix,low_bank,phase,increment,delta,peak,amp,step);
                else a_mix_procedural(s,k,mix,low_bank,phase,increment,amp,step);
            }
            else {
                if(delta)a_pitch_mix_sine(modulator,phase,increment,delta,amp,step,1);
                else a_mix_sine(modulator,A_SINE,phase,increment,amp,step,CTL);
                for(uint32_t i=0;i<CTL;i++)mix[i]+=modulator[i];
            }
        } else for(uint32_t i=0;i<CTL;i++) {
            uint32_t pm=mode==1u?(uint32_t)((int64_t)modulator[i]*depth*2):0;
            int32_t y=mulq15(a_sine(phase+pm+0x40000000u),amp>>5);mix[i]+=y;if(!k)modulator[i]=y;
            phase+=increment+(mode==2u?(uint32_t)(((int64_t)increment*modulator[i]*depth)>>30):0);amp+=step;
            increment+=(uint32_t)delta;
            if(pitch)CPU1_CHECKPOINT(48,i);
        }
        alive|=(uint32_t)target;a_rendered_partials[s->slot/NVOICE]+=CTL;
    }
    return alive;
}
