/* SPDX-License-Identifier: GPL-3.0-only */
/* Keep old content until its replacement arrives; erase only uncovered background. */
typedef struct { uint8_t x, y, right, bottom, clear; } gfx_damage_t;
static gfx_damage_t gfx_damage[128];
static uint16_t gfx_damage_count;
static uint8_t gfx_frame_active;
#ifdef GFX_TEST
static uint8_t gfx_frame_enabled = 1;
static uint16_t gfx_damage_high_water;
#endif

static void gfx_frame_flush(void)
{
    for (uint32_t y = 0; gfx_damage_count && y < 240u;) {
        uint32_t mask[8] = {0}, next = 240u;
        for (uint32_t i = 0; i < gfx_damage_count; i++) {
            const gfx_damage_t *r = &gfx_damage[i];
            if (r->y > y && r->y < next) next = r->y;
            if (r->bottom > y && r->bottom < next) next = r->bottom;
            if (y < r->y || y >= r->bottom) continue;
            for (uint32_t word = r->x / 32u; word <= (r->right - 1u) / 32u; word++) {
                uint32_t left = r->x > word * 32u ? r->x - word * 32u : 0u;
                uint32_t right = r->right < (word + 1u) * 32u ? r->right - word * 32u : 32u;
                uint32_t bits = (0xFFFFFFFFu << left) & (0xFFFFFFFFu >> (32u - right));
                if (r->clear) mask[word] |= bits;
                else mask[word] &= ~bits;
            }
        }
        for (uint32_t x = 0; x < 240u;) {
            if (!(mask[x / 32u] & (1u << (x % 32u)))) { x++; continue; }
            uint32_t start = x++;
            while (x < 240u && (mask[x / 32u] & (1u << (x % 32u)))) x++;
            lcd_fill(start,y,x-start,next-y,C_BLACK);
        }
        y = next;
    }
    gfx_damage_count = 0;
}

static void gfx_frame_record(uint32_t x, uint32_t y, uint32_t w, uint32_t h, int clear)
{
    if (!gfx_frame_active || (!clear && !gfx_damage_count)) return;
#ifdef GFX_TEST
    assert(gfx_damage_count < sizeof gfx_damage / sizeof *gfx_damage);
#endif
    /* shortcut: an unusually large future page flushes early; grow the list if tests reach it. */
    if (gfx_damage_count == sizeof gfx_damage / sizeof *gfx_damage) gfx_frame_flush();
    gfx_damage[gfx_damage_count++] = (gfx_damage_t){x,y,x+w,y+h,clear};
#ifdef GFX_TEST
    if (gfx_damage_count > gfx_damage_high_water) gfx_damage_high_water = gfx_damage_count;
#endif
}

static void gfx_frame_fill(uint32_t x, uint32_t y, uint32_t w, uint32_t h, uint16_t c)
{
    if (!w || !h || x >= 240u || y >= 240u) return;
    if (w > 240u - x) w = 240u - x;
    if (h > 240u - y) h = 240u - y;
    int clear = gfx_frame_active && c == C_BLACK;
    gfx_frame_record(x,y,w,h,clear);
    if (!clear) lcd_fill(x,y,w,h,c);
}

static void gfx_frame_blit(uint32_t x, uint32_t y, uint32_t w, uint32_t h, const uint16_t *px)
{
    if (!w || !h) return;
    gfx_frame_record(x,y,w,h,0);
    lcd_blit(x,y,w,h,px);
}

static void gfx_frame_begin(void)
{
#ifdef GFX_TEST
    if (!gfx_frame_enabled) return;
#endif
    gfx_frame_active = 1;
}

static void gfx_frame_end(void)
{
    gfx_frame_flush();
    gfx_frame_active = 0;
}

#define lcd_fill gfx_frame_fill
#define lcd_blit gfx_frame_blit
