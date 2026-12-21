/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
typedef struct {
    uint32_t fifo;
    uint8_t source[NVOICE],cap,previous,changed,finished;
} voice_limit_plan_t;
static int voice_limit_prepare(const track_t *,uint32_t,voice_limit_plan_t *);
static int voice_limit_plan_valid(const track_t *,const voice_limit_plan_t *);
static void voice_limit_commit(track_t *,const voice_limit_plan_t *);
