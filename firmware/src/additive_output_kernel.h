/* SPDX-License-Identifier: GPL-3.0-only */
/* Included twice with a constant clamp policy; the normal kernel stays unchanged. */
/* Exact filter/VCA output stage. Unroll the common non-restarting LP path:
 * meter samples stay at 0,4,8,...; gain and filter state advance every sample. */
static A_OUTPUT_ATTRIBUTES void A_OUTPUT_FUNCTION(a_voice_t *s,voice_t *v,const a_recipe_t *r,const tsvf_t *filter,int32_t *mix,int32_t *out,uint32_t n,uint32_t filtered,int32_t gain0,int32_t gain1)
{
    int32_t gain_step=(gain1-gain0)/(int32_t)CTL,gain=gain0;
    uint32_t peak=0,restart=s->live==2u,i=0;int32_t previous=s->last;
    int32_t ic1=0,ic2=0,last=previous,velocity=s->velocity;
    if(filtered){ic1=s->ic1;ic2=s->ic2;}
    s->live=1;
#define A_OUTPUT_LP(at,meter,narrow) do { \
    int32_t y=A_OUTPUT_CLIP(mix[(at)],65535,0); \
    y=a_filter(filter,0,A_OUTPUT_CLIP(y,30000,1),&ic1,&ic2,1u); \
    y=(int32_t)(((int64_t)y*velocity)>>15); \
    y=A_OUTPUT_CLIP(y,32767,2); \
    if(narrow)y=(y*gain)>>15;else y=(int32_t)(((int64_t)y*gain)>>15); \
    if(meter){uint32_t magnitude=(uint32_t)(y<0?-y:y);if(magnitude>peak)peak=magnitude;} \
    last=y;out[(at)]+=y;gain+=gain_step; \
} while(0)
#define A_OUTPUT_GROUP(narrow) \
    for(;i+7u<n;i+=8u) { \
        A_OUTPUT_LP(i,1,narrow); A_OUTPUT_LP(i+1u,0,narrow); \
        A_OUTPUT_LP(i+2u,0,narrow); A_OUTPUT_LP(i+3u,0,narrow); \
        A_OUTPUT_LP(i+4u,1,narrow); A_OUTPUT_LP(i+5u,0,narrow); \
        A_OUTPUT_LP(i+6u,0,narrow); A_OUTPUT_LP(i+7u,0,narrow); \
    }
    if(!restart && filtered==1u && n<=CTL) {
        /* |y|<=32767 after velocity/clipping. Bounded endpoints and n<=CTL
         * bound every interpolated gain; the narrow product is exact. */
        uint32_t narrow=gain0>=-65536 && gain0<=65536 && gain1>=-65536 && gain1<=65536;
        if(narrow){A_OUTPUT_GROUP(1);}else{A_OUTPUT_GROUP(0);}
    }
    for(;i<n;i++) {
        int32_t y=A_OUTPUT_CLIP(mix[i],65535,0);
        if(filtered) {
            y=a_filter(filter,8192-r->res*7600/127,A_OUTPUT_CLIP(y,30000,1),&ic1,&ic2,filtered);
            y=(int32_t)(((int64_t)y*velocity)>>15);
        } else y=mulq15(y,velocity);
        y=A_OUTPUT_CLIP(y,32767,2);y=(int32_t)(((int64_t)y*gain)>>15);
        if(restart)y=(previous*(int32_t)(n-i)+y*(int32_t)i)/(int32_t)n;
        if(!(i&3u)){uint32_t magnitude=(uint32_t)(y<0?-y:y);if(magnitude>peak)peak=magnitude;}
        last=y;out[i]+=y;gain+=gain_step;
    }
    if(filtered){s->ic1=ic1;s->ic2=ic2;}s->last=last;v->peak=peak;
#undef A_OUTPUT_GROUP
#undef A_OUTPUT_LP
}
