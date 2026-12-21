/* SPDX-License-Identifier: GPL-3.0-only */
/* Released overlap uses the existing restart-style last-value de-click.
 * live 3..10 encodes remaining fade blocks; held/pedal-held voices keep 1/2. */
#define A_RELEASE_FADE_BLOCKS 8u
static void a_release_begin(a_voice_t *s)
{
    if(s->live && s->live<3u)s->live=2u+A_RELEASE_FADE_BLOCKS;
}
static void a_release_mix(a_voice_t *s,voice_t *v,int32_t *out,uint32_t n)
{
    int64_t value=(int64_t)s->last*32768,step=value/(int32_t)((s->live-2u)*n);
    uint32_t peak=0;
    for(uint32_t i=0;i<n;i++) {
        value-=step;int32_t y=(int32_t)(value>>15);out[i]+=y;
        uint32_t magnitude=(uint32_t)(y<0?-y:y);if(magnitude>peak)peak=magnitude;
    }
    s->last=(int32_t)(value>>15);s->age+=n;v->peak=peak;
    if(--s->live==2u){s->live=0;s->last=0;}
}
