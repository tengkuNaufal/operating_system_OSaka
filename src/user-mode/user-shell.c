#include "header/user/syscall.h"

int main(void) {
    sys_clear();
    
    // Welcome banner
    sys_puts("================================================================================", 0xB, 0x0);
    sys_puts("                         TUGAS BESAR OS - OSAKA SHELL                          ", 0xE, 0x0);
    sys_puts("================================================================================", 0xB, 0x0);
    sys_puts("\n\n", 0xF, 0x0);
    
    sys_puts("[OK] ", 0xA, 0x0);
    sys_puts("User mode initialized successfully!\n", 0xF, 0x0);
    
    sys_puts("[OK] ", 0xA, 0x0);
    sys_puts("Syscall infrastructure working!\n\n", 0xF, 0x0);
    
    // Activate keyboard
    sys_activate_keyboard();
    
    // Input buffer
    char buf[256];
    int buf_idx = 0;
    
    // Shell loop
    while (1) {
        // Print prompt
        sys_puts("osaka", 0xA, 0x0);
        sys_puts(":/$ ", 0x7, 0x0);
        
        // Read input
        buf_idx = 0;
        while (1) {
            char c = sys_getchar();
            if (c == 0) continue;  // No key
            
            if (c == '\n') {
                sys_putchar('\n', 0xF, 0x0);
                break;
            } else if (c == '\b') {
                if (buf_idx > 0) {
                    buf_idx--;
                    sys_putchar('\b', 0xF, 0x0);
                }
            } else if (c >= 32 && c < 127 && buf_idx < 255) {
                buf[buf_idx++] = c;
                sys_putchar(c, 0xF, 0x0);
            }
        }
        buf[buf_idx] = '\0';
        
        // Echo command
        if (buf_idx > 0) {
            sys_puts("Command: ", 0x7, 0x0);
            sys_puts(buf, 0xE, 0x0);
            sys_puts("\n", 0xF, 0x0);
        }
    }
    
    return 0;
}
