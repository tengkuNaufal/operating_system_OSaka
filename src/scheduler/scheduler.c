#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/scheduler/scheduler.h"
#include "header/process/process.h"
#include "header/cpu/portio.h"
#include "header/cpu/interrupt.h"
#include "header/cpu/gdt.h"
#include "header/stdlib/string.h"

// Scheduler state
bool scheduler_enabled = false;
uint32_t system_tick_count = 0;
static uint32_t last_scheduled_index = 0;

// External TSS entry for kernel stack switching
extern struct TSSEntry _interrupt_tss_entry;

void pit_init(void) {
    // Set PIT to rate generator mode (mode 2) for channel 0
    // Command: 0x34 = 00 11 010 0
    //   00 = Channel 0
    //   11 = Access mode: lobyte/hibyte
    //   010 = Mode 2 (rate generator)
    //   0 = Binary mode
    out(PIT_COMMAND_PORT, 0x34);
    
    // Set the divisor (low byte then high byte)
    out(PIT_CHANNEL0_PORT, (uint8_t)(PIT_DIVISOR & 0xFF));
    out(PIT_CHANNEL0_PORT, (uint8_t)((PIT_DIVISOR >> 8) & 0xFF));
}

void activate_timer_interrupt(void) {
    // Enable IRQ0 (timer) in PIC1
    // Read current mask, clear bit 0, write back
    uint8_t mask = in(PIC1_DATA);
    mask &= ~(1 << IRQ_TIMER);
    out(PIC1_DATA, mask);
}

void scheduler_init(void) {
    // Initialize PIT for periodic interrupts
    pit_init();
    
    // Enable timer interrupt
    activate_timer_interrupt();
    
    // Reset scheduler state
    scheduler_enabled = false;
    system_tick_count = 0;
    last_scheduled_index = 0;
}

void scheduler_enable(void) {
    scheduler_enabled = true;
}

void scheduler_disable(void) {
    scheduler_enabled = false;
}

uint32_t scheduler_get_tick_count(void) {
    return system_tick_count;
}

uint32_t scheduler_get_uptime_seconds(void) {
    return system_tick_count / SCHEDULER_FREQUENCY;
}

void scheduler_save_context(struct InterruptFrame *frame) {
    struct ProcessControlBlock *pcb = process_get_current();
    if (pcb == NULL) return;
    
    // Save segment registers
    pcb->context.gs = frame->cpu.segment.gs;
    pcb->context.fs = frame->cpu.segment.fs;
    pcb->context.es = frame->cpu.segment.es;
    pcb->context.ds = frame->cpu.segment.ds;
    
    // Save general purpose registers
    pcb->context.edi = frame->cpu.index.edi;
    pcb->context.esi = frame->cpu.index.esi;
    pcb->context.ebp = frame->cpu.stack.ebp;
    pcb->context.kernel_esp = frame->cpu.stack.esp;
    pcb->context.ebx = frame->cpu.general.ebx;
    pcb->context.edx = frame->cpu.general.edx;
    pcb->context.ecx = frame->cpu.general.ecx;
    pcb->context.eax = frame->cpu.general.eax;
    
    // Save interrupt stack
    pcb->context.eip = frame->int_stack.eip;
    pcb->context.cs = frame->int_stack.cs;
    pcb->context.eflags = frame->int_stack.eflags;
    
    // For inter-privilege interrupts, save user stack
    // Check if we came from user mode (RPL in CS is 3)
    if ((frame->int_stack.cs & 0x3) == 3) {
        // User mode - access extended interrupt stack
        // The interrupt frame for inter-privilege has user ESP and SS after eflags
        // We need to compute the offset manually to avoid packed member warning
        uintptr_t base = (uintptr_t)frame;
        uintptr_t int_stack_offset = offsetof(struct InterruptFrame, int_stack);
        uintptr_t user_esp_offset = int_stack_offset + 4 * sizeof(uint32_t);  // After error_code, eip, cs, eflags
        uintptr_t user_ss_offset = user_esp_offset + sizeof(uint32_t);
        pcb->context.user_esp = *(uint32_t *)(base + user_esp_offset);
        pcb->context.user_ss = *(uint32_t *)(base + user_ss_offset);
    }
}

void scheduler_load_context(struct InterruptFrame *frame, struct ProcessControlBlock *pcb) {
    if (pcb == NULL) return;
    
    // Load segment registers
    frame->cpu.segment.gs = pcb->context.gs;
    frame->cpu.segment.fs = pcb->context.fs;
    frame->cpu.segment.es = pcb->context.es;
    frame->cpu.segment.ds = pcb->context.ds;
    
    // Load general purpose registers
    frame->cpu.index.edi = pcb->context.edi;
    frame->cpu.index.esi = pcb->context.esi;
    frame->cpu.stack.ebp = pcb->context.ebp;
    frame->cpu.stack.esp = pcb->context.kernel_esp;
    frame->cpu.general.ebx = pcb->context.ebx;
    frame->cpu.general.edx = pcb->context.edx;
    frame->cpu.general.ecx = pcb->context.ecx;
    frame->cpu.general.eax = pcb->context.eax;
    
    // Load interrupt stack
    frame->int_stack.eip = pcb->context.eip;
    frame->int_stack.cs = pcb->context.cs;
    frame->int_stack.eflags = pcb->context.eflags;
    
    // For returning to user mode
    if ((pcb->context.cs & 0x3) == 3) {
        // Set user ESP and SS in the extended interrupt stack
        uintptr_t base = (uintptr_t)frame;
        uintptr_t int_stack_offset = offsetof(struct InterruptFrame, int_stack);
        uintptr_t user_esp_offset = int_stack_offset + 4 * sizeof(uint32_t);
        uintptr_t user_ss_offset = user_esp_offset + sizeof(uint32_t);
        *(uint32_t *)(base + user_esp_offset) = pcb->context.user_esp;
        *(uint32_t *)(base + user_ss_offset) = pcb->context.user_ss;
    }
    
    // Update TSS for kernel stack (for next interrupt from this process)
    _interrupt_tss_entry.esp0 = (uint32_t)&pcb->kernel_stack[KERNEL_STACK_SIZE - 4];
}

uint32_t scheduler_select_next(void) {
    // Round-Robin: find next READY process starting from last scheduled
    uint32_t start = last_scheduled_index;
    uint32_t i = (start + 1) % MAX_PROCESS_COUNT;
    
    // First pass: look for a READY process
    do {
        if (process_table[i].state == PROCESS_STATE_READY) {
            last_scheduled_index = i;
            return process_table[i].pid;
        }
        i = (i + 1) % MAX_PROCESS_COUNT;
    } while (i != ((start + 1) % MAX_PROCESS_COUNT));
    
    // If current process is still runnable, continue with it
    struct ProcessControlBlock *current = process_get_current();
    if (current != NULL && 
        (current->state == PROCESS_STATE_RUNNING || 
         current->state == PROCESS_STATE_READY)) {
        return current->pid;
    }
    
    return 0;  // No runnable process
}

void scheduler_context_switch(struct InterruptFrame *frame, uint32_t next_pid) {
    struct ProcessControlBlock *current = process_get_current();
    struct ProcessControlBlock *next = process_get(next_pid);
    
    if (next == NULL) return;
    
    // Save current process state
    if (current != NULL && current->state == PROCESS_STATE_RUNNING) {
        scheduler_save_context(frame);
        current->state = PROCESS_STATE_READY;
    }
    
    // Load next process state
    scheduler_load_context(frame, next);
    next->state = PROCESS_STATE_RUNNING;
    next->time_quantum = DEFAULT_TIME_QUANTUM;  // Reset quantum
    current_process_pid = next_pid;
    
    // Update page directory (if different)
    if (next->page_directory != NULL) {
        // In a full implementation, we'd load the new page directory into CR3
        // For now, all processes share the kernel page directory
    }
}

void scheduler_tick(struct InterruptFrame *frame) {
    // Always increment tick count
    system_tick_count++;
    
    // Don't schedule if disabled
    if (!scheduler_enabled) return;
    
    // Get current process
    struct ProcessControlBlock *current = process_get_current();
    
    // Handle terminated processes
    if (current != NULL && current->state == PROCESS_STATE_TERMINATED) {
        // Clean up terminated process
        uint32_t old_pid = current->pid;
        process_destroy(old_pid);
        current_process_pid = 0;
        
        // Find next process
        uint32_t next_pid = scheduler_select_next();
        if (next_pid != 0) {
            scheduler_context_switch(frame, next_pid);
        }
        return;
    }
    
    // Update CPU time for current process
    if (current != NULL) {
        current->total_cpu_time++;
        
        // Decrement time quantum
        if (current->time_quantum > 0) {
            current->time_quantum--;
        }
        
        // If quantum expired, schedule next process
        if (current->time_quantum == 0) {
            uint32_t next_pid = scheduler_select_next();
            if (next_pid != 0 && next_pid != current->pid) {
                scheduler_context_switch(frame, next_pid);
            } else {
                // No other process, reset quantum and continue
                current->time_quantum = DEFAULT_TIME_QUANTUM;
            }
        }
    } else {
        // No current process, try to schedule one
        uint32_t next_pid = scheduler_select_next();
        if (next_pid != 0) {
            struct ProcessControlBlock *next = process_get(next_pid);
            if (next != NULL) {
                scheduler_load_context(frame, next);
                next->state = PROCESS_STATE_RUNNING;
                current_process_pid = next_pid;
            }
        }
    }
}

void scheduler_yield(void) {
    // Trigger a timer interrupt to perform context switch
    // This is a voluntary yield
    struct ProcessControlBlock *current = process_get_current();
    if (current != NULL) {
        current->time_quantum = 0;  // Force reschedule on next tick
    }
}

void scheduler_block_current(void) {
    struct ProcessControlBlock *current = process_get_current();
    if (current != NULL) {
        current->state = PROCESS_STATE_BLOCKED;
    }
}

void scheduler_unblock(uint32_t pid) {
    struct ProcessControlBlock *pcb = process_get(pid);
    if (pcb != NULL && pcb->state == PROCESS_STATE_BLOCKED) {
        pcb->state = PROCESS_STATE_READY;
    }
}

