#ifndef _USER_SYSCALL_H
#define _USER_SYSCALL_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

// Syscall numbers - must match kernel definitions in interrupt.c
#define SYSCALL_GETCHAR     4
#define SYSCALL_PUTCHAR     5
#define SYSCALL_PUTS        6
#define SYSCALL_ACTIVATE_KB 8
#define SYSCALL_CLEAR       9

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

#endif
