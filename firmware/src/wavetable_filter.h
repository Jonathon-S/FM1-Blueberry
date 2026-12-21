/* SPDX-License-Identifier: GPL-3.0-only */
/* Two exact coefficient keys per worker retain a static tone beside a moving
 * envelope/LFO cutoff. No filter state is shared or quantized. */
typedef struct {
    volatile int32_t cut,res;
    volatile tsvf_t coef;
    volatile uint8_t valid;
    uint8_t pad[3];
} wt_filter_entry_t;
typedef struct __attribute__((aligned(64))) {
    wt_filter_entry_t entry[2];
    volatile uint8_t next;
    uint8_t pad[15];
} wt_filter_cache_t;
_Static_assert(sizeof(wt_filter_cache_t)==64,"private coefficient cache line");
static wt_filter_cache_t wt_filter_cache[2] __attribute__((section(".pool")));
static void wt_filter_coefficients(tsvf_t *out,uint32_t worker,int32_t cut,int32_t res)
{
    wt_filter_cache_t *c=&wt_filter_cache[worker&1u];wt_filter_entry_t *e=0;
    for(uint32_t i=0;i<2;i++)if(c->entry[i].valid && c->entry[i].cut==cut && c->entry[i].res==res){e=&c->entry[i];break;}
    if(!e) {
        uint32_t slot=c->next&1u;c->next=(uint8_t)(slot?0:1);e=&c->entry[slot];
        e->valid=0;cpu1_sync();CPU1_CHECKPOINT(81,0);
        tsvf_t calculated;tsvf_coef(&calculated,cut,res);
        e->coef.a1=calculated.a1;CPU1_CHECKPOINT(81,1);
        e->coef.a2=calculated.a2;CPU1_CHECKPOINT(81,2);
        e->coef.a3=calculated.a3;CPU1_CHECKPOINT(81,3);
        e->cut=cut;CPU1_CHECKPOINT(81,4);e->res=res;CPU1_CHECKPOINT(81,5);
        cpu1_sync();e->valid=1;cpu1_sync();CPU1_CHECKPOINT(82,0);
    }
    /* Volatile word reads retain the emulator-supported scalar load form. */
    out->a1=e->coef.a1;out->a2=e->coef.a2;out->a3=e->coef.a3;

}
