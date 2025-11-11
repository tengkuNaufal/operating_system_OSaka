#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"


void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    // TODO : Implement
    uint16_t pos = r * 80 + c;
	out(CURSOR_PORT_CMD, 0x0F);
	out(CURSOR_PORT_DATA, (uint8_t) (pos & 0xFF));
	out(CURSOR_PORT_CMD, 0x0E);
	out(CURSOR_PORT_DATA, (uint8_t) ((pos >> 8) & 0xFF));
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    // TODO : Implement
    uint16_t attrib = (bg << 4) | (fg & 0x0F);
    volatile uint16_t * where;
    where = (volatile uint16_t *)FRAMEBUFFER_MEMORY_OFFSET + (row * 80 + col) ;
    *where = c | (attrib << 8);
}

void framebuffer_clear(void) {
    volatile uint8_t *fb = FRAMEBUFFER_MEMORY_OFFSET;
    uint8_t fg = 7;  // abu-abu
    uint8_t bg = 0;  // hitam
    uint8_t attribute = (bg << 4) | fg;

    // Set seluruh framebuffer jadi nol dulu
    memset((void *)fb, 0, FB_WIDTH * FB_HEIGHT * 2);

    // Isi seluruh karakter dengan spasi dan warna default
    for (size_t i = 0; i < FB_WIDTH * FB_HEIGHT; i++) {
        fb[i * 2] = ' ';           // karakter spasi
        fb[i * 2 + 1] = attribute; // warna
    }

    // Reset posisi kursor ke pojok kiri atas
    framebuffer_set_cursor(0, 0);
}
