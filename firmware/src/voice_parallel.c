/* SPDX-License-Identifier: GPL-3.0-only */
/* Economical wavetable voices render inside independent whole-track jobs.
 * Per-track controls/FX stay on their owning worker; mix_recovery.c fences and
 * restores the complete transaction after a held worker. No tiny voice jobs. */
static void voice_render_samples(const engine_t *e,track_t *t,voice_t *v,int32_t *out,uint32_t n,const vmod_t *m)
{
    e->render(t,v,out,n,m);
}
static void voice_render_dispatch(const engine_t *e,track_t *t,voice_t *v,int32_t *out,uint32_t n,const vmod_t *m)
{
    voice_render_samples(e,t,v,out,n,m);
}
