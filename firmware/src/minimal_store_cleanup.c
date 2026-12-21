/* SPDX-License-Identifier: GPL-3.0-only */
/* Boot cleanup of foreign data in the areas this firmware saves to.
 *
 * Installing firmware replaces only the program area, so another firmware's
 * leftovers (or this firmware's own data in an older save format) can remain in
 * the song banks, named-project sectors and user-preset pairs.
 * Such bytes block saving. At boot each area keeps what this firmware can use
 * (a valid current-format record, or blank flash) and erases the rest:
 *   - song banks A/B: each bank independently (the other holds the song);
 *   - named projects: blocks the trusted directory does not own, or every
 *     non-blank sector when no trusted directory exists;
 *   - user presets: each bank pair that holds unrecognised data.
 * The retired touch-calibration pair (0xF2000/0xF3000) is no longer a save area.
 * A read error leaves that area untouched. The bootloader, the program area and
 * flash outside these areas are never touched. */
static int MINI_LATE_CODE mini_cleanup_blank(uint32_t off, uint32_t bytes)
{
    uint8_t b[256];
    for (uint32_t i = 0; i < bytes; i += sizeof b) {
        if (st_read(off + i, b, sizeof b)) return -1;
        for (uint32_t j = 0; j < sizeof b; j++) if (b[j] != 255u) return 0;
        fm1_wdt_feed();
    }
    return 1;
}
/* Erase [off, off + bytes) sector by sector when it holds anything; returns sectors erased. */
static uint32_t MINI_LATE_CODE mini_cleanup_erase(uint32_t off, uint32_t bytes)
{
    uint32_t erased = 0;
    for (uint32_t i = 0; i < bytes; i += ST_SECTOR) {
        if (mini_cleanup_blank(off + i, ST_SECTOR) != 0) continue;   /* blank or unreadable */
        if (!st_erase(off + i)) erased++;
        fm1_wdt_feed();
    }
    return erased;
}
static uint32_t MINI_LATE_CODE mini_cleanup_banks(void)
{
    uint32_t erased = 0;
    for (uint32_t bank = 0; bank < 2u; bank++) {
        uint32_t off = mini_bank_offset(bank), magic;
        mini_header_t h;
        if (st_read(off, &magic, sizeof magic)) continue;
        int ours = magic != 0x504D5346u && mini_owner_valid_at(off, 1) &&
                   mini_bank_valid_at(off, MINI_BANK_BYTES, &h) && h.version == MINI_STORE_VERSION;
        if (!ours) erased += mini_cleanup_erase(off, MINI_BANK_BYTES);
    }
    return erased;
}
static uint32_t MINI_LATE_CODE mini_cleanup_projects(void)
{
    uint32_t erased = 0;
    int rc = project_open();
    if (rc == -2) {                     /* no trusted directory, leftover bytes: none of it is ours */
        for (uint32_t i = 0; i < PROJECT_SECTORS; i++) erased += mini_cleanup_erase(project_sector(i), ST_SECTOR);
        project_copy = -1;
        return erased;
    }
    if (rc) return 0;
    if (project_copy >= 0) {            /* the other directory copy: only a torn or foreign write */
        mini_header_t h;
        uint32_t other = project_copy == 0 ? 1u : 0u;
        if (project_directory_valid(other, &h) == 0) erased += mini_cleanup_erase(project_sector(other), ST_SECTOR);
    }
    for (uint32_t i = 0; i < PROJECT_BLOCKS; i++)
        if (!(project_dir.owned[i / 32u] & (1u << (i % 32u))))
            erased += mini_cleanup_erase(project_sector(i + 2u), ST_SECTOR);
    return erased;
}
static uint32_t MINI_LATE_CODE mini_cleanup_user_presets(void)
{
    uint32_t erased = 0;
    for (uint32_t bank = 0; bank < MINI_USER_BANKS; bank++) {
        int current;
        mini_header_t header;
        if (mini_user_open(bank, &current, &header) == -2) erased += mini_cleanup_erase(mini_user_pair(bank), 2u * ST_SECTOR);
    }
    return erased;
}
/* Returns the number of 4 KiB sectors erased (0 on a device holding only this firmware's data). */
static uint32_t MINI_LATE_CODE mini_store_cleanup(void)
{
    if (!flash_ok) return 0;
    return mini_cleanup_banks() + mini_cleanup_projects() + mini_cleanup_user_presets();
}
