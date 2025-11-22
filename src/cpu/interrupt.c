#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/text/framebuffer.h"
#include "header/cpu/portio.h"
#include "header/stdlib/string.h"
#include "header/cpu/idt.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/driver/keyboard.h"

// Define _interrupt_tss_entry in interrupt.c. Hanya satu definisi entry TSS yang diperlukan untuk seluruh sistem.
// Definisi TSS ini diperlukan untuk System Calls.
struct TSSEntry _interrupt_tss_entry = {
    .ss0 = GDT_KERNEL_DATA_SEGMENT_SELECTOR,
};

void io_wait(void) {
    out(0x80, 0);
}

void pic_ack(uint8_t irq) {
    if (irq >= 8) out(PIC2_COMMAND, PIC_ACK);
    out(PIC1_COMMAND, PIC_ACK);
}

void pic_remap(void) {
    // Starts the initialization sequence in cascade mode
    out(PIC1_COMMAND, ICW1_INIT | ICW1_ICW4); 
    io_wait();
    out(PIC2_COMMAND, ICW1_INIT | ICW1_ICW4);
    io_wait();
    out(PIC1_DATA, PIC1_OFFSET); // ICW2: Master PIC vector offset
    io_wait();
    out(PIC2_DATA, PIC2_OFFSET); // ICW2: Slave PIC vector offset
    io_wait();
    out(PIC1_DATA, 0b0100); // ICW3: tell Master PIC, slave PIC at IRQ2 (0000 0100)
    io_wait();
    out(PIC2_DATA, 0b0010); // ICW3: tell Slave PIC its cascade identity (0000 0010)
    io_wait();

    out(PIC1_DATA, ICW4_8086);
    io_wait();
    out(PIC2_DATA, ICW4_8086);
    io_wait();

    // Disable all interrupts
    out(PIC1_DATA, PIC_DISABLE_ALL_MASK);
    out(PIC2_DATA, PIC_DISABLE_ALL_MASK);
}

void activate_keyboard_interrupt(void) {
        out(PIC1_DATA, in(PIC1_DATA) & ~(1 << IRQ_KEYBOARD));
}

void main_interrupt_handler(struct InterruptFrame frame) {
    switch (frame.int_number) {
        /* === CPU EXCEPTIONS (0–31) === */
        case 0: // Divide by Zero
        case 1: // Debug
        case 2: // Non-maskable interrupt
        case 3: // Breakpoint
        case 4: // Overflow
        case 5: // Bound Range Exceeded
        case 6: // Invalid Opcode
        case 7: // Device Not Available
        case 8: // Double Fault
        case 9: // Coprocessor Segment Overrun
        case 10: // Invalid TSS
        case 11: // Segment Not Present
        case 12: // Stack-Segment Fault
        case 13: // General Protection Fault
        case 14: { // Page Fault
            uint32_t faulting_address;
            __asm__ volatile("mov %%cr2, %0" : "=r"(faulting_address));
            framebuffer_clear();
            framebuffer_write(0, 1, 'E', 0, 0x4);
            framebuffer_write(0, 2, 'x', 0, 0x4);
            framebuffer_write(0, 3, 'c', 0, 0x4);
            framebuffer_write(0, 4, 'p', 0, 0x4);
            framebuffer_write(0, 5, ':', 0, 0x4);
            framebuffer_write(0, 7, (frame.int_number / 10) + '0', 0, 0x4);
            framebuffer_write(0, 8, (frame.int_number % 10) + '0', 0, 0x4);
            framebuffer_write(0, 10, ' ', 0, 0x4);
            framebuffer_write(0, 11, 'P', 0, 0x4);
            framebuffer_write(0, 12, ' ', 0, 0x4);
            // Display faulting address in hex
            for (int i = 0; i < 8; i++) {
                uint8_t nibble = (faulting_address >> ((7 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(0, 13 + i, hex_char, 0, 0x4);
            }
            // Show EIP (where fault occurred)
            framebuffer_write(1, 0, 'E', 0, 0xE);
            framebuffer_write(1, 1, 'I', 0, 0xE);
            framebuffer_write(1, 2, 'P', 0, 0xE);
            framebuffer_write(1, 3, ':', 0, 0xE);
            framebuffer_write(1, 4, ' ', 0, 0xE);
            for (int i = 0; i < 8; i++) {
                uint8_t nibble = (frame.int_stack.eip >> ((7 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(1, 5 + i, hex_char, 0, 0xE);
            }
            // Show ESP (stack pointer)
            framebuffer_write(2, 0, 'E', 0, 0xE);
            framebuffer_write(2, 1, 'S', 0, 0xE);
            framebuffer_write(2, 2, 'P', 0, 0xE);
            framebuffer_write(2, 3, ':', 0, 0xE);
            framebuffer_write(2, 4, ' ', 0, 0xE);
            for (int i = 0; i < 8; i++) {
                uint8_t nibble = (frame.cpu.stack.esp >> ((7 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(2, 5 + i, hex_char, 0, 0xE);
            }
            // Show CS (code segment - tells us user/kernel mode)
            framebuffer_write(3, 0, 'C', 0, 0xE);
            framebuffer_write(3, 1, 'S', 0, 0xE);
            framebuffer_write(3, 2, ':', 0, 0xE);
            framebuffer_write(3, 3, ' ', 0, 0xE);
            for (int i = 0; i < 4; i++) {
                uint8_t nibble = (frame.int_stack.cs >> ((3 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(3, 4 + i, hex_char, 0, 0xE);
            }
            while (1) { __asm__("hlt"); }
            break;
        }
        case 16: // x87 Floating-Point Exception
        case 17: // Alignment Check
        case 18: // Machine Check
        case 19: // SIMD Floating-Point Exception
        case 20: // Virtualization Exception
        case 30: // Security Exception
            framebuffer_clear();
            framebuffer_write(0, 1, 'E', 0, 0x4);
            framebuffer_write(0, 2, 'x', 0, 0x4);
            framebuffer_write(0, 3, 'c', 0, 0x4);
            framebuffer_write(0, 4, 'p', 0, 0x4);
            framebuffer_write(0, 5, ':', 0, 0x4);
            framebuffer_write(0, 7, (frame.int_number / 10) + '0', 0, 0x4);
            framebuffer_write(0, 8, (frame.int_number % 10) + '0', 0, 0x4);

            while (1) { __asm__("hlt"); }
            break;

        /* === IRQ: Timer === */
        case PIC1_OFFSET + IRQ_TIMER:
            // TODO: tambahkan handler timer (misal: scheduler tick)
    
            pic_ack(IRQ_TIMER);
            break;

        /* === IRQ: Keyboard === */
        case PIC1_OFFSET + IRQ_KEYBOARD: {
            // TODO: tambahkan handler keyboard (misal: buffer input)
            keyboard_isr(); 
            pic_ack(IRQ_KEYBOARD);
            break;
        }

        /* === IRQ: lainnya dari PIC === */
        case PIC1_OFFSET + IRQ_COM1:
        case PIC1_OFFSET + IRQ_COM2:
        case PIC1_OFFSET + IRQ_LPT2:
        case PIC1_OFFSET + IRQ_FLOPPY_DISK:
        case PIC1_OFFSET + IRQ_LPT1_SPUR:
        case PIC2_OFFSET + IRQ_CMOS:
        case PIC2_OFFSET + IRQ_PERIPHERAL_1:
        case PIC2_OFFSET + IRQ_PERIPHERAL_2:
        case PIC2_OFFSET + IRQ_PERIPHERAL_3:
        case PIC2_OFFSET + IRQ_MOUSE:
        case PIC2_OFFSET + IRQ_FPU:
        case PIC2_OFFSET + IRQ_PRIMARY_ATA:
        case PIC2_OFFSET + IRQ_SECOND_ATA:
            // IRQ lain belum diimplementasi
            pic_ack(frame.int_number - PIC1_OFFSET);
            break;

        /* === Default === */
        default:
            // Interrupt tidak dikenal - show exception number and EIP
            framebuffer_clear();
            framebuffer_write(0, 0, 'E', 0, 0x4);
            framebuffer_write(0, 1, 'x', 0, 0x4);
            framebuffer_write(0, 2, 'c', 0, 0x4);
            framebuffer_write(0, 3, 'p', 0, 0x4);
            framebuffer_write(0, 4, ':', 0, 0x4);
            framebuffer_write(0, 6, (frame.int_number / 10) + '0', 0, 0x4);
            framebuffer_write(0, 7, (frame.int_number % 10) + '0', 0, 0x4);
            // Show EIP (where exception occurred)
            framebuffer_write(1, 0, 'E', 0, 0xE);
            framebuffer_write(1, 1, 'I', 0, 0xE);
            framebuffer_write(1, 2, 'P', 0, 0xE);
            framebuffer_write(1, 3, ':', 0, 0xE);
            framebuffer_write(1, 4, ' ', 0, 0xE);
            for (int i = 0; i < 8; i++) {
                uint8_t nibble = (frame.int_stack.eip >> ((7 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(1, 5 + i, hex_char, 0, 0xE);
            }
            // Show CS to check if we're in user mode (0x1B = user code segment)
            framebuffer_write(2, 0, 'C', 0, 0xE);
            framebuffer_write(2, 1, 'S', 0, 0xE);
            framebuffer_write(2, 2, ':', 0, 0xE);
            framebuffer_write(2, 3, ' ', 0, 0xE);
            for (int i = 0; i < 4; i++) {
                uint8_t nibble = (frame.int_stack.cs >> ((3 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(2, 4 + i, hex_char, 0, 0xE);
            }
            while (1) { __asm__("hlt"); }
            break;
    }

    

}

// Set kernel stack in TSS
void set_tss_kernel_current_stack(void) {
    uint32_t stack_ptr;
    // Reading base stack frame instead esp
    __asm__ volatile ("mov %%ebp, %0": "=r" (stack_ptr): /* <Empty> */);
    // Add 8 because 4 for ret address and other 4 is for stack_ptr variable
    _interrupt_tss_entry.esp0 = stack_ptr + 8;
}