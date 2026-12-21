/* SPDX-License-Identifier: GPL-3.0-only */
/* The spare header bytes are outside every song/header CRC and legacy payload. */
#define MINI_WITNESS_OFF 96u
#define MINI_WITNESS_MAGIC 0x31574E4Du
_Static_assert(MINI_WITNESS_OFF + 28u <= MINI_PAYLOAD, "ownership witness stays in the header page");
static int mini_owner_valid_at(uint32_t off, int current)
{
    uint32_t token[4], magic;
    if (st_read(off, &magic, sizeof magic)) return -1;
    if (magic == 0x504D5346u) return 0;
    if (st_read(off + MINI_OWNER_OFF, token, sizeof token)) return -1;
    (void)current;int owned=mini_store_format(token[1],token[2]);
    return token[0] == MINI_OWNER_MAGIC && owned && token[3] == st_crc32(token, sizeof token - 4u);
}
static const struct { uint32_t off, bytes, current; } mini_witness_sources[] = {
    {MINI_BANK0, MINI_BANK_BYTES, 1}, {MINI_BANK1, MINI_BANK_BYTES, 1},

};
__attribute__((noinline)) static int mini_witness_source(uint32_t i, uint32_t dst, mini_header_t *h)
{
    uint32_t off = mini_witness_sources[i].off, bytes = mini_witness_sources[i].bytes;
    int current = mini_witness_sources[i].current;
    return (off + bytes <= dst || off >= dst + MINI_BANK_BYTES) &&
           mini_owner_valid_at(off, current) > 0 && mini_bank_valid_at(off, bytes, h) > 0 &&
           h->version==MINI_STORE_VERSION;
}
static void mini_witness_record(uint32_t record[7], uint32_t dst, const mini_header_t *h)
{
    record[0] = MINI_WITNESS_MAGIC; record[1] = dst; record[2] = MINI_BANK_BYTES;
    record[3] = h->seq; record[4] = h->hcrc; record[5] = MINI_MAGIC;
    record[6] = st_crc32(record, 24u);
}
__attribute__((noinline)) static int mini_store_has_witness(uint32_t dst)
{
    for (uint32_t i = 0; i < NELEM(mini_witness_sources); i++) {
        mini_header_t h;
        uint32_t expected[7], actual[7];
        if (!mini_witness_source(i, dst, &h)) continue;
        mini_witness_record(expected, dst, &h);
        if (!st_read(mini_witness_sources[i].off + MINI_WITNESS_OFF, actual, sizeof actual) &&
            !memcmp(expected, actual, sizeof actual)) return 1;
    }
    return 0;
}
static int mini_store_available(uint32_t bank)
{
    uint8_t block[256];
    uint32_t off = mini_bank_offset(bank), magic;
    /* A failed boot read can hide a newer, or the only, committed bank. */
    if (mini_store_read_uncertain || st_read(off, &magic, sizeof magic) || magic == 0x504D5346u) return 0;
    int owner = mini_owner_valid_at(off, 1);
    if (owner < 0) return 0;
    if (owner || mini_store_has_witness(off)) return 1;
    for (uint32_t i = 0; i < MINI_BANK_BYTES; i += sizeof block) {
        uint32_t pos = off + i;
        if (st_read(pos, block, sizeof block)) return 0;
        for (uint32_t j = 0; j < sizeof block; j++) if (block[j] != 255u) return 0;
        fm1_wdt_feed();
    }
    return 1;
}
/* Authorize the entire checked destination durably, before its first erase. */
__attribute__((noinline)) static int mini_store_witness(uint32_t bank)
{
    uint32_t dst = mini_bank_offset(bank);
    for (uint32_t i = 0; i < NELEM(mini_witness_sources); i++) {
        mini_header_t h;
        uint32_t expected[7], actual[7], off = mini_witness_sources[i].off + MINI_WITNESS_OFF;
        if (!mini_witness_source(i, dst, &h)) continue;
        mini_witness_record(expected, dst, &h);
        if (st_read(off, actual, sizeof actual)) return -1;
        if (!memcmp(expected, actual, sizeof actual)) return 0;
        /* A torn witness may be completed only inside this independently owned source. */
        for (uint32_t j = 0; j < NELEM(actual); j++)
            if ((actual[j] & expected[j]) != expected[j]) return -1;
        if (st_prog(off, expected, sizeof expected) || st_read(off, actual, sizeof actual) ||
            memcmp(expected, actual, sizeof actual)) return -1;
        return 0;
    }
    /* A loaded legacy song has no current bank, but still requires a trusted witness. */
    return mini_bank == MINI_BANK_EMPTY ? 0 : -1;
}
