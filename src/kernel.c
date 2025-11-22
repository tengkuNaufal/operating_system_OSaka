#include <stdint.h>
#include <stdbool.h>
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/cpu/portio.h"
#include "header/stdlib/string.h"
#include "header/cpu/idt.h"
#include "header/cpu/interrupt.h"
#include "header/driver/keyboard.h"
#include "header/driver/disk.h"
#include "header/memory/paging.h"

#define FB_COLS 80
#define FB_ROWS 25

void kernel_setup(void) {

    load_gdt(&_gdt_gdtr);
    pic_remap();
    activate_keyboard_interrupt();
    initialize_idt();
    framebuffer_clear();
    framebuffer_set_cursor(0, 0);

    int row = 0, col = 0;
    keyboard_state_activate();
    while (true) {
        char c;
        get_keyboard_buffer(&c);
        if (c) {
            if (c == '\b') {
                // Handle backspace: move cursor back and erase character
                if (col > 0) {
                    --col;
                } else if (row > 0) {
                    --row;
                    col = FB_COLS - 1;
                }
                framebuffer_write(row, col, ' ', 0xF, 0);
                framebuffer_set_cursor(row, col);
            } else if (c == '\n') {
                // Handle enter: move to next line
                ++row;
                col = 0;
                if (row >= FB_ROWS) {
                    framebuffer_clear();
                    row = 0;
                }
                framebuffer_set_cursor(row, col);
            } else {
                // Handle normal characters
                framebuffer_write(row, col, c, 0xF, 0);
                if (col >= FB_COLS - 1) {
                    ++row;
                    col = 0;
                    if (row >= FB_ROWS) {
                        framebuffer_clear();
                        row = 0;
                    }
                } else {
                    ++col;
                }
                framebuffer_set_cursor(row, col);
            }
        }
    }
}



// void kernel_setup(void) {
//     load_gdt(&_gdt_gdtr);
//     pic_remap();
//     initialize_idt();
//     activate_keyboard_interrupt();
//     framebuffer_clear();
//     framebuffer_set_cursor(0, 0);

//     int row = 0, col = 0;
//     keyboard_state_activate();
//     while (true) {
//         char c;
//         get_keyboard_buffer(&c);
//         if (c) {
//             framebuffer_write(row, col, c, 0xF, 0);
//             if (col >= 80) {
//                 ++row;
//                 col = 0;
//             } else {
//                 ++col;
//             }
//            framebuffer_set_cursor(row, col);
//         }
//     }
// }

// void kernel_setup(void) {
//     load_gdt(&_gdt_gdtr);
//     pic_remap();
//     initialize_idt();
//     framebuffer_clear();
//     framebuffer_set_cursor(0, 0);
//     __asm__("int $0x4");
//     while (true);
// }

// void kernel_setup(void) {
//     framebuffer_clear();
//     framebuffer_write(3, 8,  'H', 0, 0xF);
//     framebuffer_write(3, 9,  'a', 0, 0xF);
//     framebuffer_write(3, 10, 'i', 0, 0xF);
//     framebuffer_write(3, 11, '!', 0, 0xF);
//     framebuffer_set_cursor(3, 10);
//     while (true);
// }
