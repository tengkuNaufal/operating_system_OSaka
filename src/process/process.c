#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/process/process.h"
#include "header/memory/paging.h"
#include "header/filesystem/ext2.h"
#include "header/stdlib/string.h"
#include "header/cpu/gdt.h"

// Global process table
struct ProcessControlBlock process_table[MAX_PROCESS_COUNT];
uint32_t current_process_pid = 0;
uint32_t process_count = 0;
static uint32_t next_pid = 1;  // PID counter

void process_init(void) {
    // Clear the entire process table
    memset(process_table, 0, sizeof(process_table));
    
    // Mark all slots as empty
    for (int i = 0; i < MAX_PROCESS_COUNT; i++) {
        process_table[i].state = PROCESS_STATE_EMPTY;
        process_table[i].pid = 0;
    }
    
    current_process_pid = 0;
    process_count = 0;
    next_pid = 1;
}

uint32_t process_generate_pid(void) {
    return next_pid++;
}

void process_set_next_pid(uint32_t pid) {
    next_pid = pid;
}

int process_find_free_slot(void) {
    for (int i = 0; i < MAX_PROCESS_COUNT; i++) {
        if (process_table[i].state == PROCESS_STATE_EMPTY) {
            return i;
        }
    }
    return -1;  // No free slot
}

struct ProcessControlBlock *process_get_current(void) {
    if (current_process_pid == 0) return NULL;
    return process_get(current_process_pid);
}

struct ProcessControlBlock *process_get(uint32_t pid) {
    if (pid == 0) return NULL;
    
    for (int i = 0; i < MAX_PROCESS_COUNT; i++) {
        if (process_table[i].pid == pid && 
            process_table[i].state != PROCESS_STATE_EMPTY) {
            return &process_table[i];
        }
    }
    return NULL;
}

void process_set_state(uint32_t pid, ProcessState new_state) {
    struct ProcessControlBlock *pcb = process_get(pid);
    if (pcb != NULL) {
        pcb->state = new_state;
    }
}

uint32_t process_create(struct EXT2DriverRequest request) {
    // Find a free slot
    int slot = process_find_free_slot();
    if (slot < 0) return 0;  // No free slot
    
    struct ProcessControlBlock *pcb = &process_table[slot];
    
    // Generate new PID
    pcb->pid = process_generate_pid();
    pcb->parent_pid = current_process_pid;
    
    // Copy process name
    memset(pcb->name, 0, PROCESS_NAME_LENGTH);
    size_t name_len = request.name_len;
    if (name_len >= PROCESS_NAME_LENGTH) name_len = PROCESS_NAME_LENGTH - 1;
    memcpy(pcb->name, request.name, name_len);
    
    // Setup memory - use kernel page directory for simplicity
    // In a full implementation, each process would have its own page directory
    extern struct PageDirectory _paging_kernel_page_directory;
    pcb->page_directory = &_paging_kernel_page_directory;
    
    // Calculate user memory addresses based on PID
    // Each process gets a 4MB region starting at (pid * 4MB)
    // Process 1: 0x000000 - 0x3FFFFF
    // Process 2: 0x400000 - 0x7FFFFF, etc.
    uint32_t base_addr = (pcb->pid - 1) * 0x400000;
    pcb->virtual_addr_start = (void *)base_addr;
    pcb->virtual_addr_end = (void *)(base_addr + 0x400000 - 4);
    
    // Allocate user memory pages if not already allocated
    // For the first process (shell), this is already done in kernel_setup
    if (pcb->pid > 1) {
        // Try to allocate user page frame
        if (!paging_allocate_user_page_frame(pcb->page_directory, pcb->virtual_addr_start)) {
            // Failed to allocate memory
            memset(pcb, 0, sizeof(struct ProcessControlBlock));
            return 0;
        }
    }
    
    // Load the executable into memory
    struct EXT2DriverRequest load_req = {
        .buf = pcb->virtual_addr_start,
        .name = request.name,
        .parent_inode = request.parent_inode,
        .buffer_size = 0x100000,  // 1 MiB max
        .name_len = request.name_len,
        .is_directory = false
    };
    
    if (read(load_req) != 0) {
        // Failed to load executable
        if (pcb->pid > 1) {
            paging_free_user_page_frame(pcb->page_directory, pcb->virtual_addr_start);
        }
        memset(pcb, 0, sizeof(struct ProcessControlBlock));
        return 0;
    }
    
    // Setup initial CPU context for user mode execution
    memset(&pcb->context, 0, sizeof(struct ProcessContext));
    
    // Segment registers for user mode (Ring 3)
    pcb->context.gs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.fs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.es = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.ds = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    
    // User stack pointer (top of 4MB region)
    pcb->context.user_esp = (uint32_t)pcb->virtual_addr_end;
    pcb->context.user_ss = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    
    // Entry point (start of loaded code)
    pcb->context.eip = (uint32_t)pcb->virtual_addr_start;
    pcb->context.cs = GDT_USER_CODE_SEGMENT_SELECTOR | 0x3;
    
    // EFLAGS: Enable interrupts (IF flag)
    pcb->context.eflags = 0x202;  // IF set, reserved bit 1 set
    
    // Initialize kernel stack for this process
    memset(pcb->kernel_stack, 0, KERNEL_STACK_SIZE);
    
    // Set initial state
    pcb->state = PROCESS_STATE_READY;
    pcb->time_quantum = 5;  // Default quantum
    pcb->total_cpu_time = 0;
    pcb->current_working_dir = 1;  // Root directory
    
    process_count++;
    
    return pcb->pid;
}

uint32_t process_create_user_process(void *entry_point, const char *name, uint32_t parent_pid) {
    int slot = process_find_free_slot();
    if (slot < 0) return 0;
    
    struct ProcessControlBlock *pcb = &process_table[slot];
    
    pcb->pid = process_generate_pid();
    pcb->parent_pid = parent_pid;
    
    // Copy name
    memset(pcb->name, 0, PROCESS_NAME_LENGTH);
    size_t len = strlen(name);
    if (len >= PROCESS_NAME_LENGTH) len = PROCESS_NAME_LENGTH - 1;
    memcpy(pcb->name, name, len);
    
    // Setup page directory
    extern struct PageDirectory _paging_kernel_page_directory;
    pcb->page_directory = &_paging_kernel_page_directory;
    
    // Memory addresses
    uint32_t base_addr = (pcb->pid - 1) * 0x400000;
    pcb->virtual_addr_start = (void *)base_addr;
    pcb->virtual_addr_end = (void *)(base_addr + 0x400000 - 4);
    
    // Setup context
    memset(&pcb->context, 0, sizeof(struct ProcessContext));
    pcb->context.gs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.fs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.es = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.ds = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.user_esp = (uint32_t)pcb->virtual_addr_end;
    pcb->context.user_ss = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    pcb->context.eip = (uint32_t)entry_point;
    pcb->context.cs = GDT_USER_CODE_SEGMENT_SELECTOR | 0x3;
    pcb->context.eflags = 0x202;
    
    // Initialize kernel stack for this process
    memset(pcb->kernel_stack, 0, KERNEL_STACK_SIZE);
    
    pcb->state = PROCESS_STATE_READY;
    pcb->time_quantum = 5;
    pcb->total_cpu_time = 0;
    pcb->current_working_dir = 1;
    
    process_count++;
    
    return pcb->pid;
}

bool process_destroy(uint32_t pid) {
    struct ProcessControlBlock *pcb = process_get(pid);
    if (pcb == NULL) return false;
    
    // Don't allow destroying the shell (PID 1) - it's essential
    if (pid == 1) return false;
    
    // Free user memory pages
    if (pcb->virtual_addr_start != NULL) {
        paging_free_user_page_frame(pcb->page_directory, pcb->virtual_addr_start);
    }
    
    // Clear the PCB
    memset(pcb, 0, sizeof(struct ProcessControlBlock));
    pcb->state = PROCESS_STATE_EMPTY;
    
    if (process_count > 0) process_count--;
    
    return true;
}

void process_exit(int exit_code) {
    (void)exit_code;  // Could be used for parent to retrieve
    
    struct ProcessControlBlock *pcb = process_get_current();
    if (pcb == NULL) return;
    
    // Mark as terminated
    pcb->state = PROCESS_STATE_TERMINATED;
    
    // The scheduler will clean up and switch to another process
}


