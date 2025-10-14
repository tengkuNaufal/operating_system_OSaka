#include "header/driver/keyboard.h"
#include "header/cpu/portio.h"
#include "header/stdlib/string.h"
#include "header/cpu/interrupt.h"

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

static struct KeyboardDriverState keyboard_state = {
    .read_extended_mode = false,
    .keyboard_input_on = false,
    .keyboard_buffer = 0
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
    if (scancode == 0) return;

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

    // Handle break code
    if (scancode & 0x80) {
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

    // Normal scancode -> ASCII
    char c = keyboard_scancode_1_to_ascii_map[scancode];
    if (c != 0)
        keyboard_state.keyboard_buffer = c;

    pic_ack(IRQ_KEYBOARD);
}