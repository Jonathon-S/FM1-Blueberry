/* SPDX-License-Identifier: GPL-3.0-only */
#define MINI_SCOPE_SAMPLES 256u
#define MINI_SCOPE_STRIDE 16u
#define MINI_SCOPE_MASTER NTRK
#define MINI_SCOPE_CHANNELS (NTRK + 1u)
/* Each track has one audio writer, on either core; the UI snapshots after the ISR. */
/* Spare retained SRAM holds display buffers; mini_init clears capture state on every boot. */
static int16_t mini_scope_samples[MINI_SCOPE_CHANNELS][MINI_SCOPE_SAMPLES] __attribute__((section(".noinit.scope")));
static volatile uint32_t mini_scope_head[MINI_SCOPE_CHANNELS] __attribute__((section(".pool")));
static void mini_scope_sample(uint32_t track, int32_t value)
{
    uint32_t head = mini_scope_head[track];
    mini_scope_samples[track][head & (MINI_SCOPE_SAMPLES - 1u)] = (int16_t)clamp(value, -32768, 32767);
    mini_scope_head[track] = head + 1u;
}
/* Two-stage CIC decimation smooths display samples before discarding audio samples.
 * Unsigned integrators may wrap; the comb differences cancel that wrap exactly. */
typedef struct { uint32_t first, second, delay_first, delay_second; } mini_scope_filter_t;
static mini_scope_filter_t mini_scope_filter[NTRK] __attribute__((section(".pool")));
static uint8_t mini_scope_count[NTRK];
/* A call per sample exhausts the audio interrupt's headroom on dense attacks. */
static inline __attribute__((always_inline)) void mini_scope_audio(uint32_t track, int32_t value)
{
    mini_scope_filter[track].first += (uint32_t)clamp(value, -32768, 32767);
    mini_scope_filter[track].second += mini_scope_filter[track].first;
    if (++mini_scope_count[track] == MINI_SCOPE_STRIDE) {
        uint32_t first = mini_scope_filter[track].second - mini_scope_filter[track].delay_first;
        uint32_t second = first - mini_scope_filter[track].delay_second;
        mini_scope_filter[track].delay_first = mini_scope_filter[track].second;
        mini_scope_filter[track].delay_second = first;
        mini_scope_sample(track, (int32_t)second / (int32_t)(MINI_SCOPE_STRIDE * MINI_SCOPE_STRIDE));
        mini_scope_count[track] = 0;
    }
}
/* Keep display integrators out of the panning/send loop's live registers.
 * The UI snapshots after the ISR; the worker's transaction backs up both ring
 * writes and these fields before entering either loop. */
static void __attribute__((noinline)) mini_scope_audio_block(uint32_t track,const int32_t *values,uint32_t n)
{
    mini_scope_filter_t f=mini_scope_filter[track];uint32_t count=mini_scope_count[track];
    while(n) {
        /* A run up to the next display sample: the integrators alone, two samples a turn. */
        uint32_t run=MINI_SCOPE_STRIDE-count,first=f.first,second=f.second,m;
        if(run>n)run=n;
        n-=run;count+=run;m=(run+1u)>>1;
        if(run&1u)goto odd;
        do {
            first+=(uint32_t)clamp(*values++,-32768,32767);second+=first;
        odd:
            first+=(uint32_t)clamp(*values++,-32768,32767);second+=first;
        } while(--m);
        f.first=first;f.second=second;
        if(count==MINI_SCOPE_STRIDE) {
            first=f.second-f.delay_first,second=first-f.delay_second;
            f.delay_first=f.second;f.delay_second=first;
            mini_scope_sample(track,(int32_t)second/(int32_t)(MINI_SCOPE_STRIDE*MINI_SCOPE_STRIDE));count=0;
        }
    }
    mini_scope_filter[track]=f;mini_scope_count[track]=(uint8_t)count;
}
static void mini_scope_silence(uint32_t track, uint32_t n)
{
#ifdef CPU1_CHECKPOINT
    for (uint32_t i = 0; i < n; i++) {
        mini_scope_audio(track, 0);
        CPU1_CHECKPOINT(51, i);
    }
#else
    uint32_t count = mini_scope_count[track];
    uint32_t first = mini_scope_filter[track].first;
    uint32_t second = mini_scope_filter[track].second;
    if (n) {
        uint32_t to_boundary = MINI_SCOPE_STRIDE - count;
        uint32_t advance = n < to_boundary ? n : to_boundary;
        second += first * advance;
        count += advance;
        n -= advance;
        if (count == MINI_SCOPE_STRIDE) {
            uint32_t f = second - mini_scope_filter[track].delay_first;
            uint32_t s = f - mini_scope_filter[track].delay_second;
            mini_scope_filter[track].delay_first = second;
            mini_scope_filter[track].delay_second = f;
            mini_scope_sample(track, (int32_t)s / (int32_t)(MINI_SCOPE_STRIDE * MINI_SCOPE_STRIDE));
            count = 0;
        }
        /* With zero input, later first differences are constant and second
         * differences are exactly zero. Keep every ring write but skip the
         * per-sample two-integrator recurrence. */
        while (n >= MINI_SCOPE_STRIDE) {
            second += first * MINI_SCOPE_STRIDE;
            uint32_t f = second - mini_scope_filter[track].delay_first;
            uint32_t s = f - mini_scope_filter[track].delay_second;
            mini_scope_filter[track].delay_first = second;
            mini_scope_filter[track].delay_second = f;
            mini_scope_sample(track, (int32_t)s / (int32_t)(MINI_SCOPE_STRIDE * MINI_SCOPE_STRIDE));
            n -= MINI_SCOPE_STRIDE;
        }
        second += first * n;
        count += n;
        mini_scope_count[track] = (uint8_t)count;
        mini_scope_filter[track].second = second;
    }
#endif
}

/* The master display alone needs this tap; keep its cost out of other pages. */
static volatile uint8_t mini_master_scope_open;
static struct { int32_t sum, previous; uint8_t count; } mini_master_scope;
static void __attribute__((noinline)) mini_scope_master_audio(const int32_t *out, uint32_t n)
{
    if (!mini_master_scope_open) return;
    int32_t sum = mini_master_scope.sum, previous = mini_master_scope.previous;
    uint32_t count = mini_master_scope.count;
    for (uint32_t i = 0; i < n; i++) {
        sum += out[2u * i] + out[2u * i + 1u];
        if (++count == MINI_SCOPE_STRIDE) {
            mini_scope_sample(MINI_SCOPE_MASTER, (sum + previous) / (4 * (int32_t)MINI_SCOPE_STRIDE));
            previous = sum; sum = 0; count = 0;
        }
    }
    mini_master_scope.sum = sum; mini_master_scope.previous = previous;
    mini_master_scope.count = (uint8_t)count;
}
