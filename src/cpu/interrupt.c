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
#include "header/driver/disk.h"
#include "header/filesystem/ext2.h"
#include "header/process/process.h"
#include "header/scheduler/scheduler.h"

// Syscall numbers
#define SYSCALL_READ        0
#define SYSCALL_WRITE       1
#define SYSCALL_READ_DIR    2
#define SYSCALL_DELETE      3
#define SYSCALL_GETCHAR     4
#define SYSCALL_PUTCHAR     5
#define SYSCALL_PUTS        6
#define SYSCALL_PUTS_AT     7
#define SYSCALL_ACTIVATE_KB 8
#define SYSCALL_CLEAR       9
#define SYSCALL_SET_CURSOR  10
#define SYSCALL_GET_CURSOR  11
#define SYSCALL_TERMINATE   12
#define SYSCALL_EXEC        13
#define SYSCALL_GETPID      14
#define SYSCALL_GET_TICK    15
#define SYSCALL_PS          16
#define SYSCALL_KILL        17
#define SYSCALL_GET_RTC     18
#define SYSCALL_PUTCHAR_AT  19
#define SYSCALL_SPAWN       20  // Create new process without replacing current
#define SYSCALL_WAITPID     21  // Check if process is still running
#define SYSCALL_YIELD       22  // Give up CPU to other processes

// CMOS/RTC ports
#define CMOS_ADDRESS  0x70
#define CMOS_DATA     0x71

// RTC registers
#define RTC_SECONDS   0x00
#define RTC_MINUTES   0x02
#define RTC_HOURS     0x04
#define RTC_DAY       0x07
#define RTC_MONTH     0x08
#define RTC_YEAR      0x09
#define RTC_STATUS_A  0x0A
#define RTC_STATUS_B  0x0B

// Read CMOS register
static uint8_t cmos_read(uint8_t reg) {
    out(CMOS_ADDRESS, reg);
    return in(CMOS_DATA);
}

// Convert BCD to binary
static uint8_t bcd_to_bin(uint8_t bcd) {
    return ((bcd >> 4) * 10) + (bcd & 0x0F);
}

// Define _interrupt_tss_entry in interrupt.c. Hanya satu definisi entry TSS yang diperlukan untuk seluruh sistem.
// Definisi TSS ini diperlukan untuk System Calls.
struct TSSEntry _interrupt_tss_entry = {
    .ss0 = GDT_KERNEL_DATA_SEGMENT_SELECTOR,
};

// Cursor position tracking for syscalls
static uint8_t cursor_row = 0;
static uint8_t cursor_col = 0;

// Helper: put a single character and advance cursor
static void syscall_putchar(char c, uint8_t fg, uint8_t bg) {
    if (c == '\n') {
        cursor_row++;
        cursor_col = 0;
        if (cursor_row >= 25) {
            framebuffer_scroll();
            cursor_row = 24;
        }
    } else if (c == '\b') {
        if (cursor_col > 0) {
            cursor_col--;
        } else if (cursor_row > 0) {
            cursor_row--;
            cursor_col = 79;
        }
        framebuffer_write(cursor_row, cursor_col, ' ', fg, bg);
    } else if (c == '\t') {
        // Tab = 4 spaces
        for (int i = 0; i < 4 && cursor_col < 80; i++) {
            framebuffer_write(cursor_row, cursor_col, ' ', fg, bg);
            cursor_col++;
        }
        if (cursor_col >= 80) {
            cursor_col = 0;
            cursor_row++;
            if (cursor_row >= 25) {
                framebuffer_scroll();
                cursor_row = 24;
            }
        }
    } else {
        framebuffer_write(cursor_row, cursor_col, c, fg, bg);
        cursor_col++;
        if (cursor_col >= 80) {
            cursor_col = 0;
            cursor_row++;
            if (cursor_row >= 25) {
                framebuffer_scroll();
                cursor_row = 24;
            }
        }
    }
    framebuffer_set_cursor(cursor_row, cursor_col);
}

// Helper: put a string
static void syscall_puts(const char *str, uint8_t fg, uint8_t bg) {
    if (!str) return;
    while (*str) {
        syscall_putchar(*str++, fg, bg);
    }
}

// Syscall handler - called from main_interrupt_handler for INT 0x30
static void syscall_handler(struct InterruptFrame *frame) {
    // Syscall number in EAX, arguments in EBX, ECX, EDX, ESI, EDI
    uint32_t syscall_num = frame->cpu.eax;
    uint32_t arg1 = frame->cpu.ebx;
    uint32_t arg2 = frame->cpu.ecx;
    uint32_t arg3 = frame->cpu.edx;
    // uint32_t arg4 = frame->cpu.esi;
    // uint32_t arg5 = frame->cpu.edi;

    int32_t retval = 0;

    switch (syscall_num) {
        case SYSCALL_READ: {
            // Read file: arg1 = pointer to EXT2DriverRequest
            struct EXT2DriverRequest *req = (struct EXT2DriverRequest *)arg1;
            retval = read(*req);
            break;
        }
        case SYSCALL_WRITE: {
            // Write file: arg1 = pointer to EXT2DriverRequest
            struct EXT2DriverRequest *req = (struct EXT2DriverRequest *)arg1;
            retval = write(req);
            break;
        }
        case SYSCALL_READ_DIR: {
            // Read directory: arg1 = pointer to EXT2DriverRequest
            struct EXT2DriverRequest *req = (struct EXT2DriverRequest *)arg1;
            retval = read_directory(req);
            break;
        }
        case SYSCALL_DELETE: {
            // Delete: arg1 = pointer to EXT2DriverRequest
            struct EXT2DriverRequest *req = (struct EXT2DriverRequest *)arg1;
            retval = delete(*req);
            break;
        }
        case SYSCALL_GETCHAR: {
            // Get character from keyboard buffer
            char c = 0;
            get_keyboard_buffer(&c);
            retval = (int32_t)c;
            break;
        }
        case SYSCALL_PUTCHAR: {
            // Put character: arg1 = char, arg2 = fg color, arg3 = bg color
            syscall_putchar((char)arg1, (uint8_t)arg2, (uint8_t)arg3);
            break;
        }
        case SYSCALL_PUTS: {
            // Put string: arg1 = string pointer, arg2 = fg, arg3 = bg
            syscall_puts((const char *)arg1, (uint8_t)arg2, (uint8_t)arg3);
            break;
        }
        case SYSCALL_PUTS_AT: {
            // Put string at position: arg1 = string, arg2 = row, arg3 = col
            // Uses default colors (white on black)
            cursor_row = (uint8_t)arg2;
            cursor_col = (uint8_t)arg3;
            syscall_puts((const char *)arg1, 0xF, 0x0);
            break;
        }
        case SYSCALL_ACTIVATE_KB: {
            // Activate keyboard
            keyboard_state_activate();
            break;
        }
        case SYSCALL_CLEAR: {
            // Clear screen
            framebuffer_clear();
            cursor_row = 0;
            cursor_col = 0;
            break;
        }
        case SYSCALL_SET_CURSOR: {
            // Set cursor: arg1 = row, arg2 = col
            cursor_row = (uint8_t)arg1;
            cursor_col = (uint8_t)arg2;
            framebuffer_set_cursor(cursor_row, cursor_col);
            break;
        }
        case SYSCALL_GET_CURSOR: {
            // Get cursor: returns (row << 8) | col
            retval = ((uint32_t)cursor_row << 8) | cursor_col;
            break;
        }
        case SYSCALL_TERMINATE: {
            process_exit(0);
            break;
            // Terminate current process - reload shell
            // struct ProcessControlBlock *current = process_get_current();
            // if (!current) break;
            
            // // Reload shell at address 0
            // struct EXT2DriverRequest load_req = {
            //     .buf = (void *)0,
            //     .name = "shell",
            //     .parent_inode = 1,  // Root directory
            //     .buffer_size = 0x100000,
            //     .name_len = 5,
            //     .is_directory = false
            // };
            
            // if (read(load_req) == 0) {
            //     // Successfully reloaded shell
            //     memcpy(current->name, "shell", 6);
            //     current->current_working_dir = 1;  // Reset to root
                
            //     // Reset context to start shell fresh
            //     frame->int_stack.eip = 0;
            //     frame->int_stack.user_esp = 0x400000 - 4;
            //     frame->cpu.eax = 0;
            //     frame->cpu.ebx = 0;
            //     frame->cpu.ecx = 0;
            //     frame->cpu.edx = 0;
            //     frame->cpu.esi = 0;
            //     frame->cpu.edi = 0;
            //     frame->cpu.ebp = 0;
            //     current->time_quantum = 5;
            // }
            // // If reload fails, we'll just return and hope for the best
            // break;
        }
        case SYSCALL_EXEC: {
            // Execute a new program: REPLACES current process (like Unix exec)
            // arg1 = pointer to EXT2DriverRequest
            struct EXT2DriverRequest *req = (struct EXT2DriverRequest *)arg1;
            
            // Get current process
            struct ProcessControlBlock *current = process_get_current();
            if (!current) {
                retval = 0;
                break;
            }
            
            // Load new executable at address 0 (replacing current process)
            struct EXT2DriverRequest load_req = {
                .buf = (void *)0,  // Always load at address 0
                .name = req->name,
                .parent_inode = req->parent_inode,
                .buffer_size = 0x100000,  // 1 MiB max
                .name_len = req->name_len,
                .is_directory = false
            };
            
            if (read(load_req) != 0) {
                // Failed to load - return error but don't crash
                retval = 0;
                break;
            }
            
            // Update process name
            memset(current->name, 0, PROCESS_NAME_LENGTH);
            size_t name_len = req->name_len;
            if (name_len >= PROCESS_NAME_LENGTH) name_len = PROCESS_NAME_LENGTH - 1;
            memcpy(current->name, req->name, name_len);
            
            // Reset context to start executing new program at address 0
            frame->int_stack.eip = 0;  // New program entry point
            frame->int_stack.user_esp = 0x400000 - 4;  // Reset stack to top of 4MB
            frame->cpu.eax = 0;
            frame->cpu.ebx = 0;
            frame->cpu.ecx = 0;
            frame->cpu.edx = 0;
            frame->cpu.esi = 0;
            frame->cpu.edi = 0;
            frame->cpu.ebp = 0;
            
            // Reset process state
            current->time_quantum = 5;
            
            retval = current->pid;  // Return current PID (same process, new image)
            break;
        }
        case SYSCALL_GETPID: {
            // Get current process ID
            retval = (int32_t)current_process_pid;
            break;
        }
        case SYSCALL_GET_TICK: {
            // Get system tick count
            retval = (int32_t)scheduler_get_tick_count();
            break;
        }
        case SYSCALL_PS: {
            // List processes: arg1 = buffer, arg2 = buffer_size
            // Returns process info in buffer
            char *buf = (char *)arg1;
            uint32_t buf_size = arg2;
            uint32_t offset = 0;
            
            for (int i = 0; i < MAX_PROCESS_COUNT && offset < buf_size - 64; i++) {
                if (process_table[i].state != PROCESS_STATE_EMPTY) {
                    struct ProcessControlBlock *p = &process_table[i];
                    // Format: PID STATE NAME\n
                    
                    // PID
                    char pid_str[8];
                    int pid = p->pid;
                    int idx = 0;
                    if (pid == 0) pid_str[idx++] = '0';
                    else {
                        char tmp[8];
                        int t = 0;
                        while (pid > 0) {
                            tmp[t++] = '0' + (pid % 10);
                            pid /= 10;
                        }
                        while (t > 0) pid_str[idx++] = tmp[--t];
                    }
                    pid_str[idx] = '\0';
                    
                    // Copy PID
                    for (int j = 0; pid_str[j] && offset < buf_size - 32; j++) {
                        buf[offset++] = pid_str[j];
                    }
                    buf[offset++] = '\t';
                    
                    // State
                    const char *states[] = {"EMPTY", "READY", "RUNNING", "BLOCKED", "TERM"};
                    const char *state_str = states[p->state < 5 ? p->state : 0];
                    for (int j = 0; state_str[j] && offset < buf_size - 16; j++) {
                        buf[offset++] = state_str[j];
                    }
                    buf[offset++] = '\t';
                    
                    // Name
                    for (int j = 0; p->name[j] && j < PROCESS_NAME_LENGTH && offset < buf_size - 2; j++) {
                        buf[offset++] = p->name[j];
                    }
                    buf[offset++] = '\n';
                }
            }
            buf[offset] = '\0';
            retval = (int32_t)offset;
            break;
        }
        case SYSCALL_KILL: {
            // Kill a process: arg1 = pid
            uint32_t target_pid = arg1;
            if (target_pid == 1) {
                retval = -1;  // Can't kill shell
            } else if (process_destroy(target_pid)) {
                retval = 0;
            } else {
                retval = -1;
            }
            break;
        }
        case SYSCALL_GET_RTC: {
            // Get RTC time: returns packed time (hours << 16 | minutes << 8 | seconds)
            // Wait for RTC update to complete
            while (cmos_read(RTC_STATUS_A) & 0x80);
            
            uint8_t seconds = cmos_read(RTC_SECONDS);
            uint8_t minutes = cmos_read(RTC_MINUTES);
            uint8_t hours = cmos_read(RTC_HOURS);
            
            // Check if BCD mode (bit 2 of status B = 0 means BCD)
            uint8_t status_b = cmos_read(RTC_STATUS_B);
            if (!(status_b & 0x04)) {
                seconds = bcd_to_bin(seconds);
                minutes = bcd_to_bin(minutes);
                hours = bcd_to_bin(hours & 0x7F);  // Mask bit 7 for 12h format
            }
            
            // Handle 12-hour format if needed
            if (!(status_b & 0x02) && (hours & 0x80)) {
                hours = ((hours & 0x7F) + 12) % 24;
            }
            
            // Adjust for timezone (UTC+7 for WIB)
            hours = (hours + 7) % 24;
            
            retval = ((uint32_t)hours << 16) | ((uint32_t)minutes << 8) | seconds;
            break;
        }
        case 19: {
            // SYSCALL_PUTCHAR_AT: Write character at position without cursor movement
            // arg1 = (row << 24) | (col << 16) | (fg << 8) | bg
            // arg2 = character
            uint8_t row = (arg1 >> 24) & 0xFF;
            uint8_t col = (arg1 >> 16) & 0xFF;
            uint8_t fg = (arg1 >> 8) & 0xFF;
            uint8_t bg = arg1 & 0xFF;
            char c = (char)arg2;

            // Write directly to framebuffer without changing cursor
            framebuffer_write(row, col, c, fg, bg);
            break;
        }
        case SYSCALL_SPAWN: {
            // Spawn a new process WITHOUT replacing current process
            // arg1 = pointer to EXT2DriverRequest
            // Returns: new PID on success, 0 on failure
            struct EXT2DriverRequest *req = (struct EXT2DriverRequest *)arg1;

            // Use process_create to make a NEW process
            // This allocates new memory and loads the executable there
            retval = (int32_t)process_create(*req);
            break;
        }
        case SYSCALL_WAITPID: {
            // Check if a process is still running: arg1 = pid
            // Returns: 1 if running, 0 if terminated/not found
            uint32_t target_pid = arg1;
            struct ProcessControlBlock *target = process_get(target_pid);
            if (target == NULL || target->state == PROCESS_STATE_EMPTY ||
                target->state == PROCESS_STATE_TERMINATED) {
                retval = 0;  // Process finished or not found
            } else {
                retval = 1;  // Process still running
            }
            break;
        }
        case SYSCALL_YIELD: {
            // Voluntarily give up CPU to allow other processes to run
            struct ProcessControlBlock *current = process_get_current();
            if (current != NULL) {
                current->time_quantum = 0;  // Force reschedule
            }
            // Trigger scheduler immediately
            scheduler_tick(frame);
            retval = 0;
            break;
        }
        default:
            // Unknown syscall
            retval = -1;
            break;
    }

    // Return value goes in EAX
    frame->cpu.eax = (uint32_t)retval;
}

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

// Exception names for better error messages
static const char *exception_names[] = {
    "DIVIDE BY ZERO",           // 0
    "DEBUG",                    // 1
    "NMI INTERRUPT",            // 2
    "BREAKPOINT",               // 3
    "OVERFLOW",                 // 4
    "BOUND RANGE EXCEEDED",     // 5
    "INVALID OPCODE",           // 6
    "DEVICE NOT AVAILABLE",     // 7
    "DOUBLE FAULT",             // 8
    "COPROCESSOR OVERRUN",      // 9
    "INVALID TSS",              // 10
    "SEGMENT NOT PRESENT",      // 11
    "STACK-SEGMENT FAULT",      // 12
    "GENERAL PROTECTION FAULT", // 13
    "PAGE FAULT",               // 14
    "RESERVED",                 // 15
    "x87 FPU EXCEPTION",        // 16
    "ALIGNMENT CHECK",          // 17
    "MACHINE CHECK",            // 18
    "SIMD FPU EXCEPTION",       // 19
};

// Helper to display exception screen
static void display_exception(struct InterruptFrame *frame, const char *extra_info, uint32_t extra_val) {
    framebuffer_clear();
    
    // Get exception name
    const char *name = (frame->int_number < 20) ? exception_names[frame->int_number] : "EXCEPTION";
    
    // Title bar with exception name (red background)
    for (int i = 0; i < 80; i++) {
        framebuffer_write(0, i, ' ', 0xF, 0x4);
    }
    int col = 2;
    for (int i = 0; name[i] && col < 78; i++) {
        framebuffer_write(0, col++, name[i], 0xF, 0x4);
    }
    
    // Exception number
    framebuffer_write(2, 0, 'E', 0xF, 0x0);
    framebuffer_write(2, 1, 'x', 0xF, 0x0);
    framebuffer_write(2, 2, 'c', 0xF, 0x0);
    framebuffer_write(2, 3, 'e', 0xF, 0x0);
    framebuffer_write(2, 4, 'p', 0xF, 0x0);
    framebuffer_write(2, 5, 't', 0xF, 0x0);
    framebuffer_write(2, 6, 'i', 0xF, 0x0);
    framebuffer_write(2, 7, 'o', 0xF, 0x0);
    framebuffer_write(2, 8, 'n', 0xF, 0x0);
    framebuffer_write(2, 9, ':', 0xF, 0x0);
    framebuffer_write(2, 11, '0', 0xE, 0x0);
    framebuffer_write(2, 12, 'x', 0xE, 0x0);
    {
        uint8_t hi = (frame->int_number >> 4) & 0xF;
        uint8_t lo = frame->int_number & 0xF;
        framebuffer_write(2, 13, (hi < 10) ? ('0' + hi) : ('A' + hi - 10), 0xE, 0x0);
        framebuffer_write(2, 14, (lo < 10) ? ('0' + lo) : ('A' + lo - 10), 0xE, 0x0);
    }
    
    // EIP
    {
        const char *label = "EIP:";
        for (int i = 0; label[i]; i++) framebuffer_write(4, i, label[i], 0xF, 0x0);
        framebuffer_write(4, 5, '0', 0xB, 0x0);
        framebuffer_write(4, 6, 'x', 0xB, 0x0);
        for (int i = 0; i < 8; i++) {
            uint8_t nibble = (frame->int_stack.eip >> ((7 - i) * 4)) & 0xF;
            framebuffer_write(4, 7 + i, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0xB, 0x0);
        }
    }
    
    // CS
    {
        const char *label = "CS:";
        for (int i = 0; label[i]; i++) framebuffer_write(5, i, label[i], 0xF, 0x0);
        framebuffer_write(5, 4, '0', 0xB, 0x0);
        framebuffer_write(5, 5, 'x', 0xB, 0x0);
        for (int i = 0; i < 4; i++) {
            uint8_t nibble = (frame->int_stack.cs >> ((3 - i) * 4)) & 0xF;
            framebuffer_write(5, 6 + i, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0xB, 0x0);
        }
    }
    
    // Mode indicator
    if ((frame->int_stack.cs & 0x3) == 3) {
        const char *mode = "Mode: USER (Ring 3)";
        for (int i = 0; mode[i]; i++) framebuffer_write(6, i, mode[i], 0xA, 0x0);
    } else {
        const char *mode = "Mode: KERNEL (Ring 0)";
        for (int i = 0; mode[i]; i++) framebuffer_write(6, i, mode[i], 0xC, 0x0);
    }
    
    // Extra info if provided
    if (extra_info) {
        col = 0;
        for (int i = 0; extra_info[i] && col < 70; i++) {
            framebuffer_write(8, col++, extra_info[i], 0xF, 0x0);
        }
        framebuffer_write(8, col++, '0', 0xE, 0x0);
        framebuffer_write(8, col++, 'x', 0xE, 0x0);
        for (int i = 0; i < 8; i++) {
            uint8_t nibble = (extra_val >> ((7 - i) * 4)) & 0xF;
            framebuffer_write(8, col++, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0xE, 0x0);
        }
    }
    
    // Error code
    {
        const char *label = "Error Code: ";
        col = 0;
        for (int i = 0; label[i]; i++) framebuffer_write(10, col++, label[i], 0x7, 0x0);
        framebuffer_write(10, col++, '0', 0x7, 0x0);
        framebuffer_write(10, col++, 'x', 0x7, 0x0);
        for (int i = 0; i < 8; i++) {
            uint8_t nibble = (frame->int_stack.error_code >> ((7 - i) * 4)) & 0xF;
            framebuffer_write(10, col++, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0x7, 0x0);
        }
    }
    
    // Segment registers for debugging
    {
        const char *label = "DS:";
        col = 0;
        for (int i = 0; label[i]; i++) framebuffer_write(12, col++, label[i], 0x7, 0x0);
        for (int i = 0; i < 4; i++) {
            uint8_t nibble = (frame->cpu.ds >> ((3 - i) * 4)) & 0xF;
            framebuffer_write(12, col++, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0x7, 0x0);
        }
        col += 2;
        label = "ES:";
        for (int i = 0; label[i]; i++) framebuffer_write(12, col++, label[i], 0x7, 0x0);
        for (int i = 0; i < 4; i++) {
            uint8_t nibble = (frame->cpu.es >> ((3 - i) * 4)) & 0xF;
            framebuffer_write(12, col++, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0x7, 0x0);
        }
        col += 2;
        label = "SS:";
        for (int i = 0; label[i]; i++) framebuffer_write(12, col++, label[i], 0x7, 0x0);
        for (int i = 0; i < 4; i++) {
            uint8_t nibble = (frame->int_stack.user_ss >> ((3 - i) * 4)) & 0xF;
            framebuffer_write(12, col++, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0x7, 0x0);
        }
    }
    
    // User ESP for debugging
    {
        const char *label = "User ESP: ";
        col = 0;
        for (int i = 0; label[i]; i++) framebuffer_write(13, col++, label[i], 0x7, 0x0);
        for (int i = 0; i < 8; i++) {
            uint8_t nibble = (frame->int_stack.user_esp >> ((7 - i) * 4)) & 0xF;
            framebuffer_write(13, col++, (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10), 0x7, 0x0);
        }
    }
    
    // Footer
    {
        const char *footer = "System halted. Please restart.";
        for (int i = 0; footer[i]; i++) framebuffer_write(24, i, footer[i], 0x8, 0x0);
    }
}

void main_interrupt_handler(struct InterruptFrame *frame) {
    switch (frame->int_number) {
        /* === CPU EXCEPTIONS (0–31) === */
        case 0:  // Divide by Zero
        case 1:  // Debug
        case 2:  // Non-maskable interrupt
        case 3:  // Breakpoint
        case 4:  // Overflow
        case 5:  // Bound Range Exceeded
        case 6:  // Invalid Opcode
        case 7:  // Device Not Available
        case 8:  // Double Fault
        case 9:  // Coprocessor Segment Overrun
        case 10: // Invalid TSS
        case 11: // Segment Not Present
        case 12: // Stack-Segment Fault
        case 13: // General Protection Fault
            display_exception(frame, NULL, 0);
            while (1) { __asm__("hlt"); }
            break;
            
        case 14: { // Page Fault
            uint32_t faulting_address;
            __asm__ volatile("mov %%cr2, %0" : "=r"(faulting_address));
            display_exception(frame, "Faulting Address: ", faulting_address);
            while (1) { __asm__("hlt"); }
            break;
        }
        
        case 16: // x87 Floating-Point Exception
        case 17: // Alignment Check
        case 18: // Machine Check
        case 19: // SIMD Floating-Point Exception
        case 20: // Virtualization Exception
        case 30: // Security Exception
            display_exception(frame, NULL, 0);
            while (1) { __asm__("hlt"); }
            break;

        /* === IRQ: Timer === */
        case PIC1_OFFSET + IRQ_TIMER:
            // Call scheduler tick for preemptive multitasking
            scheduler_tick(frame);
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
            pic_ack(frame->int_number - PIC1_OFFSET);
            break;

        /* === System Call (INT 0x3F) === */
        case 0x3F:
            syscall_handler(frame);
            break;

        /* === Default === */
        default:
            // Interrupt tidak dikenal - show exception number and EIP
            framebuffer_clear();
            // Title: "UNKNOWN INTERRUPT"
            {
                const char *title = "UNKNOWN INTERRUPT";
                for (int i = 0; title[i]; i++) {
                    framebuffer_write(0, i, title[i], 0xF, 0x4);
                }
            }
            // Show interrupt number
            framebuffer_write(2, 0, 'I', 0xF, 0x0);
            framebuffer_write(2, 1, 'N', 0xF, 0x0);
            framebuffer_write(2, 2, 'T', 0xF, 0x0);
            framebuffer_write(2, 3, ':', 0xF, 0x0);
            framebuffer_write(2, 5, '0', 0xE, 0x0);
            framebuffer_write(2, 6, 'x', 0xE, 0x0);
            {
                uint8_t hi = (frame->int_number >> 4) & 0xF;
                uint8_t lo = frame->int_number & 0xF;
                framebuffer_write(2, 7, (hi < 10) ? ('0' + hi) : ('A' + hi - 10), 0xE, 0x0);
                framebuffer_write(2, 8, (lo < 10) ? ('0' + lo) : ('A' + lo - 10), 0xE, 0x0);
            }
            // Show EIP (where exception occurred)
            framebuffer_write(3, 0, 'E', 0xF, 0x0);
            framebuffer_write(3, 1, 'I', 0xF, 0x0);
            framebuffer_write(3, 2, 'P', 0xF, 0x0);
            framebuffer_write(3, 3, ':', 0xF, 0x0);
            framebuffer_write(3, 5, '0', 0xE, 0x0);
            framebuffer_write(3, 6, 'x', 0xE, 0x0);
            for (int i = 0; i < 8; i++) {
                uint8_t nibble = (frame->int_stack.eip >> ((7 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(3, 7 + i, hex_char, 0xE, 0x0);
            }
            // Show CS to check if we're in user mode (0x1B = user code segment)
            framebuffer_write(4, 0, 'C', 0xF, 0x0);
            framebuffer_write(4, 1, 'S', 0xF, 0x0);
            framebuffer_write(4, 2, ':', 0xF, 0x0);
            framebuffer_write(4, 4, '0', 0xE, 0x0);
            framebuffer_write(4, 5, 'x', 0xE, 0x0);
            for (int i = 0; i < 4; i++) {
                uint8_t nibble = (frame->int_stack.cs >> ((3 - i) * 4)) & 0xF;
                char hex_char = (nibble < 10) ? ('0' + nibble) : ('A' + nibble - 10);
                framebuffer_write(4, 6 + i, hex_char, 0xE, 0x0);
            }
            // Mode indicator
            if ((frame->int_stack.cs & 0x3) == 3) {
                const char *mode = "Mode: USER";
                for (int i = 0; mode[i]; i++) {
                    framebuffer_write(5, i, mode[i], 0xA, 0x0);
                }
            } else {
                const char *mode = "Mode: KERNEL";
                for (int i = 0; mode[i]; i++) {
                    framebuffer_write(5, i, mode[i], 0xC, 0x0);
                }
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