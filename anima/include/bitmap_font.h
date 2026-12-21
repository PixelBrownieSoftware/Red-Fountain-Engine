#ifndef BITMAP_FONT_H
#define BITMAP_FONT_H

/* Embedded 8x8 bitmap font for printable ASCII (32-126).
 * Each character is 8 bytes, one byte per row, MSB = leftmost pixel. */
#define REDEN_FONT_FIRST_CHAR 32
#define REDEN_FONT_LAST_CHAR  126
#define REDEN_FONT_CHAR_COUNT (REDEN_FONT_LAST_CHAR - REDEN_FONT_FIRST_CHAR + 1)
#define REDEN_FONT_W 8
#define REDEN_FONT_H 8

extern const unsigned char reden_font_8x8[REDEN_FONT_CHAR_COUNT][REDEN_FONT_H];

#endif // BITMAP_FONT_H
