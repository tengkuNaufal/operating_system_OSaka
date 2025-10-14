// src/idt.c
#include <stdint.h>
#include <stddef.h>
#include "header/cpu/gdt.h"      // optional: biasanya mendefinisikan GDT_KERNEL_CODE_SEGMENT_SELECTOR
#include "header/text/framebuffer.h"
#include "header/cpu/portio.h"
#include "header/cpu/idt.h"
#include "header/cpu/gdt.h"  // untuk GDT_KERNEL_CODE_SEGMENT_SELECTOR

struct InterruptDescriptorTable interrupt_descriptor_table;

struct IDTR _idt_idtr = {
    .size = sizeof(interrupt_descriptor_table) - 1,
    .address = &interrupt_descriptor_table
};

void set_interrupt_gate(
    uint8_t  int_vector,
    void     *handler_address,
    uint16_t gdt_seg_selector,
    uint8_t  privilege
) {
    struct IDTGate *gate = &interrupt_descriptor_table.table[int_vector];
    uint32_t handler_addr = (uint32_t)handler_address;

    gate->offset_low  = (uint16_t)(handler_addr & 0xFFFF);
    gate->segment     = gdt_seg_selector;
    gate->_reserved   = 0;

    gate->_r_bit_1    = INTERRUPT_GATE_R_BIT_1;
    gate->_r_bit_2    = INTERRUPT_GATE_R_BIT_2;
    gate->gate_32     = 1;
    gate->_r_bit_3    = INTERRUPT_GATE_R_BIT_3;

    gate->privilege   = privilege & 0x3;
    gate->valid_bit   = 1;

    gate->offset_high = (uint16_t)((handler_addr >> 16) & 0xFFFF);
}


void initialize_idt(void) {
    // Isi seluruh entri IDT untuk semua ISR stub yang tersedia
    for (uint16_t i = 0; i < ISR_STUB_TABLE_LIMIT; i++) {
        set_interrupt_gate(
            i,
            isr_stub_table[i],
            GDT_KERNEL_CODE_SEGMENT_SELECTOR,
            0 // privilege 0 (kernel mode)
        );
    }

    // Load IDT ke CPU register dan enable interrupt global
    __asm__ volatile("lidt %0" : : "m"(_idt_idtr));
    __asm__ volatile("sti");
}
