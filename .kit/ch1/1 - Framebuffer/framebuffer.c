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
}

void framebuffer_write(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    // TODO : Implement
}

void framebuffer_clear(void) {
    // TODO : Implement
}
