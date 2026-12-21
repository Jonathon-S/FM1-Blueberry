/* SPDX-License-Identifier: GPL-3.0-only
 * Copyright (C) 2026 Leo Kuroshita (@kurogedelic), Hügelton Instruments */
/* The few libc routines the compiler may call implicitly (struct copies,
 * zeroing). Freestanding: no other libc. */
#include <stdint.h>
typedef uint32_t fm1_copy_word_t __attribute__((may_alias));
void *memset(void *d, int c, unsigned n)
{
    unsigned char *p = d;
#ifndef FELUCCA_LOADER
    while(n && ((uintptr_t)p&3u)){*p++=(unsigned char)c;n--;}
    uint32_t value=(uint32_t)(unsigned char)c*0x01010101u;
    while(n>=16u) {
        fm1_copy_word_t *words=(fm1_copy_word_t *)p;
        words[0]=words[1]=words[2]=words[3]=value;p+=16;n-=16;
    }
    while(n>=4u){*(fm1_copy_word_t *)p=value;p+=4;n-=4;}
#endif
    while (n--)
        *p++ = (unsigned char)c;
    return d;
}

void *memcpy(void *d, const void *s, unsigned n)
{
    unsigned char *p = d;
    const unsigned char *q = s;
#ifndef FELUCCA_LOADER
    /* Differently aligned sources keep the byte path; never read past n. */
    if(!(((uintptr_t)p^(uintptr_t)q)&3u)) {
        while(n && ((uintptr_t)p&3u)){*p++=*q++;n--;}
        while(n>=16u) {
            fm1_copy_word_t *to=(fm1_copy_word_t *)p;
            const fm1_copy_word_t *from=(const fm1_copy_word_t *)q;
            to[0]=from[0];to[1]=from[1];to[2]=from[2];to[3]=from[3];
            p+=16;q+=16;n-=16;
        }
        while(n>=4u){*(fm1_copy_word_t *)p=*(const fm1_copy_word_t *)q;p+=4;q+=4;n-=4;}
    }
#endif
    while (n--)
        *p++ = *q++;
    return d;
}

int memcmp(const void *a, const void *b, unsigned n)
{
    const unsigned char *p = a, *q = b;
    for (; n; n--, p++, q++)
        if (*p != *q)
            return *p - *q;
    return 0;
}

static int str_eq(const char *a, const char *b)
{
    while (*a && *a == *b) {
        a++;
        b++;
    }
    return *a == *b;
}

static unsigned str_len(const char *s)
{
    unsigned n = 0;
    while (s[n])
        n++;
    return n;
}

static void str_cpy(char *d, const char *s, unsigned max)
{
    unsigned i = 0;
    while (s[i] && i + 1 < max) {
        d[i] = s[i];
        i++;
    }
    d[i] = 0;
}

/* decimal with an optional fixed point: fmt_fix(buf, -63, 1) -> "-6.3" */
static void fmt_fix(char *b, int32_t v, int decimals)
{
    char t[12];
    int n = 0, neg = v < 0, i;
    uint32_t u = (uint32_t)(neg ? -v : v);
    do {
        t[n++] = (char)('0' + u % 10u);
        u /= 10u;
        if (n == decimals)
            t[n++] = '.';
    } while (u || n <= decimals);
    if (neg)
        t[n++] = '-';
    for (i = 0; i < n; i++)
        b[i] = t[n - 1 - i];
    b[n] = 0;
}

static void fmt_int(char *b, int32_t v) { fmt_fix(b, v, 0); }

static uint32_t rng_state = 0x1234567u;
static uint32_t rng(void)
{
    rng_state ^= rng_state << 13;
    rng_state ^= rng_state >> 17;
    rng_state ^= rng_state << 5;
    return rng_state;
}
