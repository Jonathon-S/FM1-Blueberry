/* SPDX-License-Identifier: GPL-3.0-only */
/* Retired custom bytes stay in project payloads; only authored schemes render. */
static void mini_colour_validate(void) {}
static int mini_colour_sync(void)
{
    int changed=mini_colour_index!=ms.colour_scheme-1u;
    mini_colour_index=ms.colour_scheme-1u;
    for(uint32_t i=0;i<8u;i++){
        uint16_t next=MINI_COLOUR_SCHEMES[mini_colour_index][i];
        changed|=mini_palette[i]!=next;mini_palette[i]=next;
    }
    return changed;
}
