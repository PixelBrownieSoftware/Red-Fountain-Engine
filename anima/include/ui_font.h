#ifndef UI_FONT_H
#define UI_FONT_H

#include <stdint.h>

/* Antialiased 16px DejaVu Sans bitmap font derived from fonts/DejaVuSans.ttf
 * (see fonts/DejaVu-LICENSE.txt). Used by the CPU/software renderer so text
 * stays readable without SDL3_ttf or FreeType at runtime. */
#define REDEN_UI_FONT_FIRST_CHAR 32
#define REDEN_UI_FONT_LAST_CHAR 255
#define REDEN_UI_FONT_COUNT (REDEN_UI_FONT_LAST_CHAR - REDEN_UI_FONT_FIRST_CHAR + 1)
#define REDEN_UI_FONT_LINE_HEIGHT 19
#define REDEN_UI_FONT_SPECIAL_COUNT 10

typedef struct {
    uint32_t offset;
    int16_t x_offset;
    uint8_t width;
    uint8_t advance;
} RedenUiFontGlyph;

typedef struct {
    uint32_t codepoint;
    RedenUiFontGlyph glyph;
} RedenUiFontSpecialGlyph;

extern const RedenUiFontGlyph reden_ui_font_glyphs[REDEN_UI_FONT_COUNT];
extern const RedenUiFontSpecialGlyph reden_ui_font_specials[REDEN_UI_FONT_SPECIAL_COUNT];
extern const uint8_t reden_ui_font_bitmap[];

#endif // UI_FONT_H
