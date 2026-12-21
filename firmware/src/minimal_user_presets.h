/* SPDX-License-Identifier: GPL-3.0-only */
#pragma once
/* Three independent 16-slot banks (A/B sector pairs); bank 0 is the original pair. */
#define MINI_USER_BANK_SLOTS 16u
#define MINI_USER_BANKS 3u
#define MINI_USER_SLOTS (MINI_USER_BANKS*MINI_USER_BANK_SLOTS)
#define MINI_USER_TYPE (NENGINES+3u) /* the USER instrument type, after the categories (MINI_CATEGORIES) */
#define MINI_USER_NAME 13u
#define MINI_USER_VERSION 4u
typedef struct {
    char name[MINI_USER_NAME];
    uint8_t engine,preset,reserved;
    int16_t param[P_COUNT],mod[MOD_COUNT];
} mini_user_sound_t;
typedef struct { char name[MINI_USER_NAME];uint8_t engine; } mini_user_label_t;
static mini_user_label_t mini_user_labels[MINI_USER_SLOTS] __attribute__((section(".pool")));
/* Saved sounds live only under the USER type, in slot order, whatever their engine. */
static uint32_t mini_user_count(void)
{
    uint32_t n=0;
    for(uint32_t i=0;i<MINI_USER_SLOTS;i++)n+=mini_user_labels[i].name[0]!=0;
    return n;
}
static int mini_user_slot(uint32_t position)
{
    for(uint32_t i=0;i<MINI_USER_SLOTS;i++)if(mini_user_labels[i].name[0]&&!position--)return (int)i;
    return -1;
}
static int mini_user_track_slot(const track_t *t)
{
    uint32_t i=t->user-1u;
    return i<MINI_USER_SLOTS&&mini_user_labels[i].name[0]&&mini_user_labels[i].engine==t->eng_req?(int)i:-1;
}
static uint32_t mini_category_of(uint32_t engine,uint32_t preset);
/* The type the ALGORITHM knob shows: USER, or the category the track's preset browses under. */
static uint32_t mini_track_type(const track_t *t) { return mini_user_track_slot(t)>=0?MINI_USER_TYPE:mini_category_of(t->eng_req,t->preset); }
#ifdef FELUCCA_PROJECTS
static int mini_user_refresh(void);
static int mini_user_save(uint32_t slot,const char *name,int overwrite);
static int mini_user_recall(track_t *t,uint32_t slot);
#else
static int mini_user_refresh(void) { return -2; }
static int mini_user_save(uint32_t slot,const char *name,int overwrite) { (void)slot;(void)name;(void)overwrite;return -2; }
static int mini_user_recall(track_t *t,uint32_t slot) { (void)t;(void)slot;return -2; }
#endif
