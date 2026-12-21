/* SPDX-License-Identifier: GPL-3.0-only */
static const felucca_font_t *mini_text_font(const char *text, uint32_t width)
{
    return text_w(&FONT_M,text)<=(int32_t)width?&FONT_M:text_w(&FONT_C,text)<=(int32_t)width?&FONT_C:&FONT_S;
}
static void mini_text(uint32_t x, uint32_t y, uint32_t width, const char *text, uint16_t colour)
{
    const felucca_font_t *font = mini_text_font(text, width);
    draw_text_box(x, y+MINI_FONT_M_INK_BOTTOM-mini_font_ink_bottom(font), width, font, text, colour, 0);
}
static void mini_seq_text(uint32_t x, uint32_t y, uint32_t width, const char *text, uint16_t colour)
{
    mini_text(x, y, width, text, colour);
}
/* '\n' forces a line break. Fixed rows also clear a previous, longer value without blanking the whole page. */
static const char *mini_text_wrap(uint32_t x, uint32_t y, uint32_t width, const felucca_font_t *font,
                           const char *text, uint16_t colour, uint32_t rows)
{
    uint32_t limit = width / font->adv[0];
    for (uint32_t row = 0; row < rows; row++) {
        char line[32];
        uint32_t n = 0, space = 0;
        if (limit >= sizeof line) limit = sizeof line - 1u;
        while (text[n] && text[n] != '\n' && n < limit) { if (text[n] == ' ') space = n; n++; }
        if (text[n] && text[n] != ' ' && text[n] != '\n' && space) n = space;
        memcpy(line, text, n); line[n] = 0;
        draw_text_box(x, y + row * font->h, width, font, line, colour, 0);
        text += n;
        while (*text == ' ') text++;
        if (*text == '\n') text++;
    }
    return text;
}
