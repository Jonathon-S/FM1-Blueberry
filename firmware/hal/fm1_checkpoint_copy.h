/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
#include <stdint.h>
/* Private checkpoint ranges: non-overlapping, word aligned, size a multiple of 4. */
#ifdef __PI32V2__
void fm1_checkpoint_copy(void *restrict dst, const void *restrict src, uint32_t bytes);
#else
static void fm1_checkpoint_copy(void *restrict dst, const void *restrict src, uint32_t bytes)
{
    typedef uint32_t checkpoint_word_t __attribute__((may_alias));
    checkpoint_word_t *d=dst;const checkpoint_word_t *s=src;
    for(uint32_t i=0;i<bytes/4u;i++)d[i]=s[i];
}
#endif
