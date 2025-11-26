#include "header/driver/keyboard.h"
#include "header/cpu/portio.h"
#include "header/stdlib/string.h"
#include "header/cpu/interrupt.h"
#include "header/text/framebuffer.h"

#define FB_COLS 80
#define FB_ROWS 25

const char keyboard_scancode_1_to_ascii_map[256] = {
      0, 0x1B, '1', '2', '3', '4', '5', '6',  '7', '8', '9',  '0',  '-', '=', '\b', '\t',
    'q',  'w', 'e', 'r', 't', 'y', 'u', 'i',  'o', 'p', '[',  ']', '\n',   0,  'a',  's',
    'd',  'f', 'g', 'h', 'j', 'k', 'l', ';', '\'', '`',   0, '\\',  'z', 'x',  'c',  'v',
    'b',  'n', 'm', ',', '.', '/',   0, '*',    0, ' ',   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0, '-',    0,    0,   0,  '+',    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,

      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
};

// Keyboard scancode to ASCII map with Shift key pressed
const char keyboard_scancode_shift_to_ascii_map[256] = {
      0, 0x1B, '!', '@', '#', '$', '%', '^',  '&', '*', '(',  ')',  '_', '+', '\b', '\t',
    'Q',  'W', 'E', 'R', 'T', 'Y', 'U', 'I',  'O', 'P', '{',  '}', '\n',   0,  'A',  'S',
    'D',  'F', 'G', 'H', 'J', 'K', 'L', ':',  '"', '~',   0,  '|',  'Z', 'X',  'C',  'V',
    'B',  'N', 'M', '<', '>', '?',   0, '*',    0, ' ',   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0, '-',    0,    0,   0,  '+',    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,

      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
      0,    0,   0,   0,   0,   0,   0,   0,    0,   0,   0,    0,    0,   0,    0,    0,
};

static struct KeyboardDriverState keyboard_state = {
    .read_extended_mode = false,
    .keyboard_input_on = false,
    .keyboard_buffer = 0,
    .left_shift = false,
    .right_shift = false
};

void keyboard_state_activate(void) {
    keyboard_state.keyboard_input_on = true;
    keyboard_state.keyboard_buffer = 0;
}

// Nonaktifkan keyboard ISR (abaikan semua input)
void keyboard_state_deactivate(void) {
    keyboard_state.keyboard_input_on = false;
}

// Ambil isi buffer dan kosongkan
void get_keyboard_buffer(char *buf) {
    if (buf == NULL)
        return;

    *buf = keyboard_state.keyboard_buffer;
    keyboard_state.keyboard_buffer = 0;
}

void keyboard_isr(void) {
    uint8_t scancode = in(KEYBOARD_DATA_PORT);
    if (scancode == 0) {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Ignore input if keyboard not active
    if (!keyboard_state.keyboard_input_on) {
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Handle extended prefix
    if (scancode == EXTENDED_SCANCODE_BYTE) {
        keyboard_state.read_extended_mode = true;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Handle break code (key release)
    if (scancode & 0x80) {
        // Check for shift key releases
        uint8_t key_code = scancode & 0x7F; // Remove break bit
        if (key_code == 0x2A) {  // Left Shift release
            keyboard_state.left_shift = false;
        } else if (key_code == 0x36) {  // Right Shift release
            keyboard_state.right_shift = false;
        }
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Handle extended keys
    if (keyboard_state.read_extended_mode) {
        switch (scancode) {
            case EXT_SCANCODE_UP:    keyboard_state.keyboard_buffer = '^'; break;
            case EXT_SCANCODE_DOWN:  keyboard_state.keyboard_buffer = 'v'; break;
            case EXT_SCANCODE_LEFT:  keyboard_state.keyboard_buffer = '<'; break;
            case EXT_SCANCODE_RIGHT: keyboard_state.keyboard_buffer = '>'; break;
            default: break;
        }
        keyboard_state.read_extended_mode = false;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Handle shift key presses
    if (scancode == 0x2A) {  // Left Shift press
        keyboard_state.left_shift = true;
        pic_ack(IRQ_KEYBOARD);
        return;
    } else if (scancode == 0x36) {  // Right Shift press
        keyboard_state.right_shift = true;
        pic_ack(IRQ_KEYBOARD);
        return;
    }

    // Normal scancode -> ASCII (with shift support)
    bool shift_pressed = keyboard_state.left_shift || keyboard_state.right_shift;
    char c = shift_pressed ? keyboard_scancode_shift_to_ascii_map[scancode]
                           : keyboard_scancode_1_to_ascii_map[scancode];
    if (c != 0)
        keyboard_state.keyboard_buffer = c;

    pic_ack(IRQ_KEYBOARD);
}

// Helper function to handle keyboard input with backspace, enter, and shift support
void handle_keyboard_input(int *row, int *col) {
    char c;
    get_keyboard_buffer(&c);
    
    if (!c) return;  // No input available
    
    if (c == '\b') {
        // Handle backspace: move cursor back and erase character
        if (*col > 0) {
            (*col)--;
        } else if (*row > 0) {
            (*row)--;
            *col = FB_COLS - 1;
        }
        framebuffer_write(*row, *col, ' ', 0xF, 0);
        framebuffer_set_cursor(*row, *col);
    } else if (c == '\n') {
        // Handle enter: move to next line
        (*row)++;
        *col = 0;
        if (*row >= FB_ROWS) {
            framebuffer_clear();
            *row = 0;
        }
        framebuffer_set_cursor(*row, *col);
    } else {
        // Handle normal characters (including uppercase from shift)
        framebuffer_write(*row, *col, c, 0xF, 0);
        (*col)++;
        if (*col >= FB_COLS) {
            (*row)++;
            *col = 0;
            if (*row >= FB_ROWS) {
                framebuffer_clear();
                *row = 0;
            }
        }
        framebuffer_set_cursor(*row, *col);
    }
}