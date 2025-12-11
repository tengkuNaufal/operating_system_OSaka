#ifndef _USER_SYSCALL_H
#define _USER_SYSCALL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Syscall numbers - must match kernel definitions in interrupt.c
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
#define SYSCALL_PUTCHAR_AT  19  // Write char at position without cursor movement
#define SYSCALL_SPAWN       20  // Create new process without replacing current
#define SYSCALL_WAITPID     21  // Check if process is still running
#define SYSCALL_YIELD       22  // Give up CPU to other processes

// EXT2 driver request structure (matches kernel definition)
struct EXT2DriverRequest {
    void *buf;
    char *name;
    uint8_t name_len;
    uint32_t parent_inode;
    uint32_t buffer_size;
    bool is_directory;
} __attribute__((packed));

// Generic syscall with up to 3 arguments
// Uses INT 0x3F to call kernel
static inline int32_t syscall(uint32_t num, uint32_t arg1, uint32_t arg2, uint32_t arg3) {
    int32_t ret;
    __asm__ volatile (
        "int $0x3F"
        : "=a"(ret)
        : "a"(num), "b"(arg1), "c"(arg2), "d"(arg3)
        : "memory"
    );
    return ret;
}

// === Console I/O ===

// Get a character from keyboard (non-blocking, returns 0 if no key)
static inline char sys_getchar(void) {
    return (char)syscall(SYSCALL_GETCHAR, 0, 0, 0);
}

// Put a character to screen with colors
static inline void sys_putchar(char c, uint8_t fg, uint8_t bg) {
    syscall(SYSCALL_PUTCHAR, (uint32_t)c, fg, bg);
}

// Put a string to screen with colors
static inline void sys_puts(const char *str, uint8_t fg, uint8_t bg) {
    syscall(SYSCALL_PUTS, (uint32_t)str, fg, bg);
}

// Activate keyboard input
static inline void sys_activate_keyboard(void) {
    syscall(SYSCALL_ACTIVATE_KB, 0, 0, 0);
}

// Clear screen
static inline void sys_clear(void) {
    syscall(SYSCALL_CLEAR, 0, 0, 0);
}

// Set cursor position
static inline void sys_set_cursor(uint8_t row, uint8_t col) {
    syscall(SYSCALL_SET_CURSOR, row, col, 0);
}

// Get cursor position (returns (row << 8) | col)
static inline uint16_t sys_get_cursor(void) {
    return (uint16_t)syscall(SYSCALL_GET_CURSOR, 0, 0, 0);
}

// === Filesystem Operations ===

// Read a file into buffer
static inline int8_t sys_read(struct EXT2DriverRequest *request) {
    return (int8_t)syscall(SYSCALL_READ, (uint32_t)request, 0, 0);
}

// Write a file or create directory
static inline int8_t sys_write(struct EXT2DriverRequest *request) {
    return (int8_t)syscall(SYSCALL_WRITE, (uint32_t)request, 0, 0);
}

// Read directory contents
static inline int8_t sys_read_dir(struct EXT2DriverRequest *request) {
    return (int8_t)syscall(SYSCALL_READ_DIR, (uint32_t)request, 0, 0);
}

// Delete a file or directory
static inline int8_t sys_delete(struct EXT2DriverRequest *request) {
    return (int8_t)syscall(SYSCALL_DELETE, (uint32_t)request, 0, 0);
}

// === Process Management ===

// Terminate current process
static inline void sys_exit(void) {
    syscall(SYSCALL_TERMINATE, 0, 0, 0);
}

// Execute a new program (returns PID or 0 on failure)
static inline uint32_t sys_exec(struct EXT2DriverRequest *request) {
    return (uint32_t)syscall(SYSCALL_EXEC, (uint32_t)request, 0, 0);
}

// Get current process ID
static inline uint32_t sys_getpid(void) {
    return (uint32_t)syscall(SYSCALL_GETPID, 0, 0, 0);
}

// Get system tick count
static inline uint32_t sys_get_tick(void) {
    return (uint32_t)syscall(SYSCALL_GET_TICK, 0, 0, 0);
}

// List processes (writes process info to buffer, returns bytes written)
static inline int32_t sys_ps(char *buffer, uint32_t buffer_size) {
    return syscall(SYSCALL_PS, (uint32_t)buffer, buffer_size, 0);
}

// Kill a process by PID (returns 0 on success, -1 on failure)
static inline int32_t sys_kill(uint32_t pid) {
    return syscall(SYSCALL_KILL, pid, 0, 0);
}

// Get RTC time (returns hours << 16 | minutes << 8 | seconds)
static inline uint32_t sys_get_rtc(void) {
    return (uint32_t)syscall(SYSCALL_GET_RTC, 0, 0, 0);
}

// Put character at specific position without moving cursor
// arg1 = (row << 24) | (col << 16) | (fg << 8) | bg
// arg2 = character
static inline void sys_putchar_at(uint8_t row, uint8_t col, char c, uint8_t fg, uint8_t bg) {
    uint32_t pos_color = ((uint32_t)row << 24) | ((uint32_t)col << 16) | ((uint32_t)fg << 8) | bg;
    syscall(SYSCALL_PUTCHAR_AT, pos_color, (uint32_t)c, 0);
}

// Spawn a new process (returns new PID or 0 on failure)
// Unlike exec, this creates a NEW process without replacing the current one
static inline uint32_t sys_spawn(struct EXT2DriverRequest *request) {
    return (uint32_t)syscall(SYSCALL_SPAWN, (uint32_t)request, 0, 0);
}

// Wait for process to terminate (non-blocking check)
// Returns: 1 if process is still running, 0 if terminated/not found
static inline int32_t sys_waitpid(uint32_t pid) {
    return syscall(SYSCALL_WAITPID, pid, 0, 0);
}

// Yield CPU to allow other processes to run
static inline void sys_yield(void) {
    syscall(SYSCALL_YIELD, 0, 0, 0);
}

#endif
