/* SPDX-License-Identifier: GPL-3.0-only */
/* Shared scalar helpers, white-key layout and metronome. */
static int32_t mix_glide(int32_t from,int32_t to) {int32_t d=to-from;return from+(d>>2)+(d>0);}
static int32_t ds_onepole(uint32_t cut) { return (int32_t)(CUTOFF_HZ[cut&127u]*32768u/(FS+CUTOFF_HZ[cut&127u])); }
static uint32_t key_of_lane(uint32_t l)
{
    static const uint8_t K[7] = {0, 2, 4, 6, 7, 9, 11};      /* F G A B C D E */
    return (l / 7u) * 12u + K[l % 7u];
}

/* GLOBAL metronome: a soft, band-limited noise tick with a quiet tonal centre.
 * Its own voice and level keep it independent of instrument selection, track mutes and solos. */
/* Count state: 0 idle, 1 first click pending, 2..5 last beat + 2; REC intent waits until beat 4. */
static uint8_t mini_count_in, mini_count_rec;
static struct { uint32_t ph, inc, noise; int32_t env, gain, attack, lp, hp, level; } click;
static uint32_t click_n;                         /* clicks so far, and the last one's accent (the host tests count them) */
static uint8_t click_acc;
static void click_on(int accent)
{
    click.ph = 0;
    click.inc = accent ? (uint32_t)(((uint64_t)1760u << 32) / FS) : (uint32_t)(((uint64_t)1320u << 32) / FS);
    click.gain = accent ? 9000 : 5500;
    click.env = 1 << 30;
    click.attack = click.lp = click.hp = 0;
    click.noise = 0x31415926u;
    click_acc = (uint8_t)(accent != 0);
    click_n++;
}
static void click_render(int32_t *ml, int32_t *mr, uint32_t n)
{
    uint32_t i;
    int32_t level = control_global(G_DRLVL);
    if (mini_count_in && !level) level = 64;
    int32_t boost = level > 64 ? level - 64 : 0, target = level * 258;
    if (!song.playing || (!mini_count_in && !control_global(G_CLOCK)) || !target) { click.env = 0; return; }
    if (!click.env)
        return;
    for (i = 0; i < n; i++) {
        click.noise ^= click.noise << 13;
        click.noise ^= click.noise >> 17;
        click.noise ^= click.noise << 5;
        click.lp += (((int32_t)(click.noise >> 16) - 32768) - click.lp) / 4;
        click.hp += (click.lp - click.hp) / 16;
        click.attack += (32768 - click.attack) / 16;   /* Rounded onset, about 1 ms. */
        click.level += (target - click.level) / 32;
        int32_t v = (sine_i(click.ph) / 4 + click.lp - click.hp);
        v = mulq15(mulq15(v, click.env >> 15), click.attack);
        v = mulq15(mulq15(v, click.gain), click.level);
        v += (int32_t)(((int64_t)v * boost) / 21);
        ml[i] += v;
        mr[i] += v;
        click.ph += click.inc;
        click.env -= click.env >> 8;                 /* About 6 ms to 1/e: a short, gentle hat. */
    }
    if (click.env < (1 << 18))
        click.env = 0;
}
