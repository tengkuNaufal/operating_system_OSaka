#ifndef _PROCESS_H
#define _PROCESS_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/cpu/interrupt.h"
#include "header/memory/paging.h"
#include "header/filesystem/ext2.h"

#define MAX_PROCESS_COUNT  16
#define KERNEL_STACK_SIZE  4096
#define USER_STACK_SIZE    0x400000  // 4 MiB

// Process states
typedef enum {
    PROCESS_STATE_EMPTY = 0,     // Slot is empty/free
    PROCESS_STATE_READY,         // Ready to run
    PROCESS_STATE_RUNNING,       // Currently running
    PROCESS_STATE_BLOCKED,       // Waiting for I/O or event
    PROCESS_STATE_TERMINATED     // Finished, waiting for cleanup
} ProcessState;

/**
 * Process metadata - stored at the end of process name
 */
#define PROCESS_NAME_LENGTH 32

/**
 * ProcessContext - CPU state saved during context switch
 * Layout must match what's pushed/popped in assembly
 */
struct ProcessContext {
    // Segment registers
    uint32_t gs, fs, es, ds;
    // General purpose (pushad order: edi, esi, ebp, esp, ebx, edx, ecx, eax)
    uint32_t edi, esi, ebp, kernel_esp, ebx, edx, ecx, eax;
    // Interrupt info
    uint32_t int_number;
    uint32_t error_code;
    // CPU pushed on interrupt (eip, cs, eflags, user_esp, user_ss for inter-privilege)
    uint32_t eip;
    uint32_t cs;
    uint32_t eflags;
    uint32_t user_esp;
    uint32_t user_ss;
} __attribute__((packed));

/**
 * ProcessControlBlock - Contains all information about a process
 */
struct ProcessControlBlock {
    // Process identification
    uint32_t pid;                       // Process ID
    uint32_t parent_pid;                // Parent process ID
    char name[PROCESS_NAME_LENGTH];     // Process name
    
    // Process state
    ProcessState state;                 // Current state
    
    // Memory management
    struct PageDirectory *page_directory;  // Virtual address space
    void *virtual_addr_start;           // Start of user memory
    void *virtual_addr_end;             // End of user memory (stack top)
    
    // CPU context (saved during context switch)
    struct ProcessContext context;
    
    // Kernel stack for this process (used during syscalls/interrupts)
    uint8_t kernel_stack[KERNEL_STACK_SIZE] __attribute__((aligned(16)));
    
    // Metadata
    uint32_t time_quantum;              // Remaining time slice
    uint32_t total_cpu_time;            // Total CPU time used (ticks)
    uint32_t current_working_dir;       // Current working directory inode
} __attribute__((packed));

// Global process management state
extern struct ProcessControlBlock process_table[MAX_PROCESS_COUNT];
extern uint32_t current_process_pid;
extern uint32_t process_count;

/* === Process Management Functions === */

/**
 * Initialize the process management subsystem
 * Should be called once during kernel initialization
 */
void process_init(void);

/**
 * Create a new process from an executable file
 * 
 * @param request File request specifying the executable
 * @return PID of the new process, or 0 on failure
 */
uint32_t process_create(struct EXT2DriverRequest request);

/**
 * Create a new process with a custom entry point and parent
 * Used internally for process creation
 * 
 * @param entry_point Virtual address of entry point
 * @param name Process name
 * @param parent_pid Parent process ID
 * @return PID of the new process, or 0 on failure
 */
uint32_t process_create_user_process(void *entry_point, const char *name, uint32_t parent_pid);

/**
 * Terminate a process
 * Frees all resources associated with the process
 * 
 * @param pid Process ID to terminate
 * @return true if successful, false otherwise
 */
bool process_destroy(uint32_t pid);

/**
 * Get the current running process
 * 
 * @return Pointer to current process PCB, or NULL if none
 */
struct ProcessControlBlock *process_get_current(void);

/**
 * Get a process by PID
 * 
 * @param pid Process ID to look up
 * @return Pointer to process PCB, or NULL if not found
 */
struct ProcessControlBlock *process_get(uint32_t pid);

/**
 * Change process state
 * 
 * @param pid Process ID
 * @param new_state New state to set
 */
void process_set_state(uint32_t pid, ProcessState new_state);

/**
 * Generate a new unique PID
 * 
 * @return New PID
 */
uint32_t process_generate_pid(void);

/**
 * Set the next PID to be generated
 * Used after manually creating shell process in kernel
 * 
 * @param pid The next PID value
 */
void process_set_next_pid(uint32_t pid);

/**
 * Find a free slot in the process table
 * 
 * @return Index of free slot, or -1 if table is full
 */
int process_find_free_slot(void);

/**
 * Exit the current process
 * Called by user programs through syscall
 * 
 * @param exit_code Exit status code
 */
void process_exit(int exit_code);

#endif


