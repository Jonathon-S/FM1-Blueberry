// SPDX-License-Identifier: GPL-3.0-only
// The host runs deferred DSP work synchronously at the same join point as CORES=1.
static cpu1_job_t pending_fn;
static uint32_t pending_arg;
static int cpu1_run(cpu1_job_t fn,uint32_t arg){
    if(pending_fn)abort();
    pending_fn=fn;pending_arg=arg;return 1;
}
static int cpu1_wait(void){
    cpu1_job_t fn=pending_fn;
    pending_fn=NULL;
    if(fn)fn(pending_arg);
    return 0;
}
static void cpu1_sync(void){}
static int cpu1_on(void){return 1;}
static uint32_t cpu1_ticks(void){return 0;}
static uint32_t cpu1_host_timeouts(void){return 0;}
