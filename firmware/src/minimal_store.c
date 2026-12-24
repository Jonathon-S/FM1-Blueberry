/* SPDX-License-Identifier: GPL-3.0-only */
/* Two song banks at the start of the save area (hal/fm1_flash.h), 14 sectors each: even 8000 notes plus all 88 patches fit.
 * Existing data is protected; only erased or owned space is writable. */
#define MINI_BANK0 0xC2000u
#define MINI_BANK1 0xD0000u
#define MINI_BANK_BYTES (56u * 1024u)
#define MINI_PAYLOAD 256u
#define MINI_STORE_VERSION 36u
#define MINI_STORE_PREFIX ((uint32_t)__builtin_offsetof(mini_store_t, event))
#define MINI_STORE_SUFFIX ((uint32_t)(sizeof(mini_store_t) - __builtin_offsetof(mini_store_t,quantise)))
#define MINI_STORE_FULL (MINI_STORE_PREFIX + MINI_STORE_SUFFIX)
#define MINI_STORE_BASE (MINI_STORE_PREFIX + (uint32_t)(__builtin_offsetof(mini_store_t,instrument) - __builtin_offsetof(mini_store_t,quantise)))
#define MINI_STORE_META_BYTES (ms.instrument_map ? MINI_STORE_FULL : MINI_STORE_BASE)
#define MINI_STORE_MAX_BYTES (MINI_BANK_BYTES - MINI_PAYLOAD)
_Static_assert(MINI_STORE_BASE + 2u + (MINI_EVENTS * 53u + 7u) / 8u + MINI_PAYLOAD <= MINI_BANK_BYTES,
               "all 8000 notes fit without per-role extensions");
_Static_assert(MINI_BANK_BYTES % 4096u == 0u && MINI_STORE_FULL + 2u + (MINI_EVENTS * 49u + 7u) / 8u + MINI_PAYLOAD <= MINI_BANK_BYTES,
               "all 8000 notes fit with all 88 instruments");
typedef struct { uint32_t magic, version, size, seq, crc, reserved[2], hcrc; } mini_header_t;
enum { MINI_BANK_EMPTY = -1 };
static int8_t mini_bank = MINI_BANK_EMPTY;
static uint32_t mini_generation;
static uint8_t mini_store_read_uncertain;
#define MINI_OWNER_OFF 64u
#define MINI_OWNER_MAGIC 0x314F4E4Du
static uint32_t mini_store_meta(uint32_t version){(void)version;return MINI_STORE_META_BYTES;}
static int mini_store_format(uint32_t version,uint32_t size)
{return version==MINI_STORE_VERSION && size>=MINI_STORE_BASE+2u && size<=MINI_STORE_MAX_BYTES;}
static uint32_t mini_bank_offset(uint32_t bank) { return bank ? MINI_BANK1 : MINI_BANK0; }
/* Positive for a valid record, zero for invalid data, negative for unreadable data. */
static int mini_bank_valid_at(uint32_t off, uint32_t bytes, mini_header_t *h)
{
    uint8_t block[256];
    uint32_t i, crc = 0xFFFFFFFFu;
    if (st_read(off, h, sizeof *h)) return -1;
    if (h->magic != MINI_MAGIC || h->size > bytes - MINI_PAYLOAD || !mini_store_format(h->version, h->size) || h->hcrc != st_crc32(h, sizeof *h - 4u)) return 0;
    for (i = 0; i < h->size; i += sizeof block) {
        uint32_t n = h->size - i;
        if (n > sizeof block) n = sizeof block;
        if (st_read(off + MINI_PAYLOAD + i, block, n)) return -1;
        crc = st_crc_update(crc, block, n);
        fm1_wdt_feed();
    }
    return ~crc == h->crc;
}
static int mini_bank_valid(uint32_t bank, mini_header_t *h)
{
    return mini_bank_valid_at(mini_bank_offset(bank), MINI_BANK_BYTES, h) > 0;
}
#include "minimal_store_owner.c"
#include "minimal_store_codec.c"
/* Adjacent saves are less than half a uint32 cycle apart; ties/half-range keep the first bank. */
static int mini_generation_after(uint32_t a, uint32_t b)
{
    uint32_t distance = a - b;
    return distance != 0u && distance < 0x80000000u;
}
static int mini_store_load_pair(uint32_t first_off, uint32_t second_off, uint32_t bytes)
{
    mini_header_t h[2];
    uint32_t off[2] = {first_off, second_off};
    int valid[2] = {mini_bank_valid_at(off[0], bytes, &h[0]), mini_bank_valid_at(off[1], bytes, &h[1])};
    mini_store_read_uncertain = valid[0] < 0 || valid[1] < 0;
    uint32_t first = valid[1] > 0 && (valid[0] <= 0 || mini_generation_after(h[1].seq, h[0].seq)) ? 1u : 0u;
    for (uint32_t i = 0; i < 2u; i++) {
        uint32_t bank = first ^ i;
        if (valid[bank] <= 0) continue;
        if (!mini_store_decode(off[bank] + MINI_PAYLOAD, h[bank].size, h[bank].version)) {
            mini_bank = (int8_t)bank; mini_generation = h[bank].seq;
            mini_project_id = h[bank].reserved[0];
            mini_manual_dirty = h[bank].reserved[1] != 0;
            return 0;
        }
        if (mini_decode_io_failed) mini_store_read_uncertain = 1;
    }
    return -1;
}
/* The next save's bank (the other one holds the current song) and whether it is already erased. A pre-erased bank
 * makes the save a program-only job: no erase, so the audio is never silenced and it can run soon after STOP, or
 * while playing (REC off with the sequence still running). mini_store_prepare erases it while the unit is quiet. */
static int8_t mini_spare_blank = -1;   /* -1 not checked yet, 0 holds data, 1 blank */
static uint32_t mini_store_target(void) { return mini_bank == 0 ? 1u : 0u; }
static int mini_sector_blank(uint32_t off)
{
    uint8_t b[256];
    for (uint32_t i = 0; i < ST_SECTOR; i += sizeof b) {
        if (st_read(off + i, b, sizeof b)) return -1;
        for (uint32_t j = 0; j < sizeof b; j++) if (b[j] != 255u) return 0;
    }
    return 1;
}
/* erase 0: only find out whether the next bank is blank. erase 1: erase one non-blank sector of it, the last first, so
 * its owner token in sector 0 goes last. Returns 1 when the bank is blank, 0 when there is more to do, <0 on an error. */
static int mini_store_prepare(int erase)
{
    if (mini_spare_blank == 1) return 1;
    uint32_t bank = mini_store_target(), off = mini_bank_offset(bank);
    for (uint32_t i = MINI_BANK_BYTES; i; i -= ST_SECTOR) {
        int blank = mini_sector_blank(off + i - ST_SECTOR);
        if (blank < 0) return -1;
        if (blank) continue;
        mini_spare_blank = 0;
        if (!erase) return 0;
        if (!mini_store_available(bank) || mini_store_witness(bank)) return -1;   /* the save's own checks */
        fm1_wdt_feed();
        return st_erase(off + i - ST_SECTOR) ? -1 : 0;
    }
    mini_spare_blank = 1;
    return 1;
}
static int mini_store_load(void)
{
    mini_spare_blank = -1;
    if(!mini_store_load_pair(MINI_BANK0,MINI_BANK1,MINI_BANK_BYTES))return 0;
    memset(&ms, 0, sizeof ms); memset(mini_timing, 0, sizeof mini_timing);
    mini_bank = MINI_BANK_EMPTY; mini_generation = 0;
    mini_project_id = 0; mini_manual_dirty = 1;
    return -1;
}
static int mini_store_save(void)
{
    uint32_t i, bank = mini_store_target(), off = mini_bank_offset(bank);
    mini_header_t h;
    uint32_t count, size = mini_store_size(&count);
    mini_store_encoder_t encoder = { .count = count };
    uint32_t owner[4] = {MINI_OWNER_MAGIC, MINI_STORE_VERSION, size, 0};
    if (!size) return -1;
    if (!mini_store_available(bank)) return -2;
    if (mini_store_witness(bank)) return -1;
    owner[3] = st_crc32(owner, sizeof owner - 4u);
    mini_spare_blank = 0;
    memset(&h, 0, sizeof h);
    h.magic = MINI_MAGIC; h.version = MINI_STORE_VERSION; h.size = size;
    h.seq = mini_generation + 1u;
    h.reserved[0] = mini_project_id; h.reserved[1] = mini_manual_dirty;
    uint8_t block[256];
    uint32_t crc = 0xFFFFFFFFu;
    for (i = 0; i < MINI_PAYLOAD + size; i += ST_SECTOR) {
        fm1_wdt_feed();
        int blank = mini_sector_blank(off + i);   /* pre-erased (mini_store_prepare): nothing to erase */
        if (blank < 0 || (!blank && st_erase(off + i))) return -1;
        if (!i) {
            uint32_t actual[4];
            if (st_prog(off + MINI_OWNER_OFF, owner, sizeof owner) ||
                st_read(off + MINI_OWNER_OFF, actual, sizeof actual) || memcmp(actual, owner, sizeof owner)) return -1;
        }
    }
    for (i = 0; i < size; i += 256u) {
        uint32_t n = size - i;
        if (n > 256u) n = 256u;
        fm1_wdt_feed();
        mini_store_block(block, i, n, &encoder);
        crc = st_crc_update(crc, block, n);
        if (st_prog(off + MINI_PAYLOAD + i, block, n)) return -1;
    }
    /* Read back the payload before publishing its commit header. */
    {
        uint8_t actual[256];
        for (i = 0; i < size; i += sizeof block) {
            uint32_t n = size - i;
            if (n > sizeof block) n = sizeof block;
            mini_store_block(block, i, n, &encoder);
            if (st_read(off + MINI_PAYLOAD + i, actual, n) || memcmp(actual, block, n)) return -1;
            fm1_wdt_feed();
        }
    }
    h.crc = ~crc;
    h.hcrc = st_crc32(&h, sizeof h - 4u);
    if (st_prog(off, &h, sizeof h)) return -1;
    if (!mini_bank_valid(bank, &h)) return -1;
    mini_bank = (int8_t)bank;
    mini_generation = h.seq;
    return 0;
}
