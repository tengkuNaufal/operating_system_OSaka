#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/stdlib/string.h"
#include "header/cpu/portio.h"
#define FRAMEBUFFER_MEMORY_OFFSET ((volatile uint8_t*) 0xB8000)
#define FB_WIDTH 80
#define FB_COMMAND_PORT 0x3D4
#define FB_DATA_PORT    0x3D5

void framebuffer_set_cursor(uint8_t r, uint8_t c) {
    // TODO : Implement
    uint16_t pos = r * 80 + c;

    // Kirim byte tinggi ke VGA
    out(FB_COMMAND_PORT, 0x0E);
    out(FB_DATA_PORT, (uint8_t)((pos >> 8) & 0xFF));

    // Kirim byte rendah ke VGA
    out(FB_COMMAND_PORT, 0x0F);
    out(FB_DATA_PORT, (uint8_t)(pos & 0xFF));
    
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    // TODO : Implement
    uint16_t index = 2 * (row * FB_WIDTH + col);
    FRAMEBUFFER_MEMORY_OFFSET[index] = c;               // karakter ASCII
    FRAMEBUFFER_MEMORY_OFFSET[index + 1] = (bg << 4) | (fg & 0x0F);  // warna
}

void framebuffer_clear(void) {
    // TODO : Implement
    volatile uint16_t *fb = (uint16_t *) FB_ADDR;
    uint8_t attribute = (bg << 4) | (fg & 0x0F);
    uint16_t blank = ((uint16_t) attribute << 8) | ' ';

    for (int i = 0; i < FB_WIDTH * FB_HEIGHT; i++) {
        fb[i] = blank;
    }

    // Setelah clear, kursor dikembalikan ke (0,0)
    framebuffer_set_cursor(0, 0);
}
