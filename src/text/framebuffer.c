#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"


void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    // TODO : Implement
    uint16_t pos = r * 80 + c;

    // Kirim byte tinggi ke VGA
    out(CURSOR_PORT_CMD, 0x0E);
    out(CURSOR_PORT_DATA, (uint8_t)((pos >> 8) & 0xFF));

    // Kirim byte rendah ke VGA
    out(CURSOR_PORT_CMD, 0x0F);
    out(CURSOR_PORT_DATA, (uint8_t)(pos & 0xFF));
    
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    // TODO : Implement
    uint16_t index = 2 * (row * 80 + col);
    FRAMEBUFFER_MEMORY_OFFSET[index] = c;               // karakter ASCII
    FRAMEBUFFER_MEMORY_OFFSET[index + 1] = (bg << 4) | (fg);  // warna
}

void framebuffer_clear(void) {
    volatile uint8_t* fb = FRAMEBUFFER_MEMORY_OFFSET;
    uint8_t fg = 15;  // gray character (sesuai komentar)
    uint8_t bg = 0;  // black background
    uint8_t attribute = (bg << 4) | fg;

    for (int i = 0; i < FB_WIDTH * FB_HEIGHT; i++) {
        uint16_t cell_index = i * 2;
        fb[cell_index] = ' ';           // karakter spasi
        fb[cell_index + 1] = attribute; // warna
    }

    framebuffer_set_cursor(0, 0);
}
