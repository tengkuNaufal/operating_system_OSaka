#include <stdint.h>
#include <stdbool.h>
#include "header/cpu/gdt.h"
#include "header/kernel-entrypoint.h"
#include "header/text/framebuffer.h"
#include "header/cpu/portio.h"
#include "header/stdlib/string.h"
#include "header/cpu/idt.h"
#include "header/cpu/interrupt.h"
#include "header/driver/keyboard.h"
#include "header/driver/disk.h"
#include "header/memory/paging.h"
#include "header/filesystem/ext2.h"
#include "header/process/process.h"
#include "header/scheduler/scheduler.h"

#define FB_COLS 80
#define FB_ROWS 25

void kernel_setup(void) {
    // === Stage 1: Core CPU Setup ===
    load_gdt(&_gdt_gdtr);
    pic_remap();
    initialize_idt();
    
    // === Stage 2: Display & Keyboard ===
    framebuffer_clear();
    framebuffer_set_cursor(0, 0);
    activate_keyboard_interrupt();
    
    // === Stage 3: File System ===
    initialize_filesystem_ext2();
    
    // === Stage 4: Memory for first user process ===
    // Allocate first 4 MiB virtual memory (0x0 - 0x3FFFFF) for shell code and data
    paging_allocate_user_page_frame(&_paging_kernel_page_directory, (uint8_t*) 0);
    
    // Note: Don't pre-allocate 0x400000 here - process_create will allocate
    // memory for new processes dynamically when they are created
    
    // === Stage 5: TSS for user mode ===
    gdt_install_tss();
    set_tss_register();
    
    // === Stage 6: Process Management ===
    process_init();
    
    // === Stage 7: Scheduler ===
    scheduler_init();
    
    // === Stage 8: Load and register shell process ===
    // Load shell into memory at 0x0
    struct EXT2DriverRequest request = {
        .buf                   = (uint8_t*) 0,
        .name                  = "shell",
        .parent_inode          = 1,  // Root directory (inode 1)
        .buffer_size           = 0x100000,
        .name_len              = 5,
        .is_directory          = false,
    };
    int8_t read_result = read(request);
    if (read_result != 0) {
        // Read failed - show error and halt
        framebuffer_write(0, 0, 'E', 0xC, 0x0);
        framebuffer_write(0, 1, 'R', 0xC, 0x0);
        framebuffer_write(0, 2, 'R', 0xC, 0x0);
        framebuffer_write(0, 3, ':', 0xC, 0x0);
        framebuffer_write(0, 4, ' ', 0xC, 0x0);
        framebuffer_write(0, 5, 'S', 0xC, 0x0);
        framebuffer_write(0, 6, 'H', 0xC, 0x0);
        framebuffer_write(0, 7, 'E', 0xC, 0x0);
        framebuffer_write(0, 8, 'L', 0xC, 0x0);
        framebuffer_write(0, 9, 'L', 0xC, 0x0);
        while (true);
    }
    
    // Create shell as first process (PID 1)
    // This sets up the process control block but doesn't run it yet
    struct ProcessControlBlock *shell_pcb = &process_table[0];
    shell_pcb->pid = 1;
    shell_pcb->parent_pid = 0;
    memcpy(shell_pcb->name, "shell", 6);
    shell_pcb->state = PROCESS_STATE_RUNNING;
    
    extern struct PageDirectory _paging_kernel_page_directory;
    shell_pcb->page_directory = &_paging_kernel_page_directory;
    shell_pcb->virtual_addr_start = (void *)0;
    shell_pcb->virtual_addr_end = (void *)(0x400000 - 4);
    
    // Setup initial context (will be loaded on iret)
    shell_pcb->context.gs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    shell_pcb->context.fs = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    shell_pcb->context.es = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    shell_pcb->context.ds = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    shell_pcb->context.user_esp = 0x400000 - 4;
    shell_pcb->context.user_ss = GDT_USER_DATA_SEGMENT_SELECTOR | 0x3;
    shell_pcb->context.eip = 0;
    shell_pcb->context.cs = GDT_USER_CODE_SEGMENT_SELECTOR | 0x3;
    shell_pcb->context.eflags = 0x202;
    
    shell_pcb->time_quantum = DEFAULT_TIME_QUANTUM;
    shell_pcb->total_cpu_time = 0;
    shell_pcb->current_working_dir = 1;
    
    // Initialize kernel stack for shell process
    memset(shell_pcb->kernel_stack, 0, KERNEL_STACK_SIZE);
    
    current_process_pid = 1;
    process_count = 1;
    
    // Set next PID to 2 since shell uses PID 1
    process_set_next_pid(2);
    
    // Enable scheduler (preemptive multitasking starts after iret)
    scheduler_enable();
    
    // === Stage 9: Jump to user mode ===
    // Set TSS kernel stack pointer to shell's kernel stack
    _interrupt_tss_entry.esp0 = (uint32_t)&shell_pcb->kernel_stack[KERNEL_STACK_SIZE - 4];
    
    // Execute shell - transfers control to user mode
    kernel_execute_user_program((uint8_t*) 0);

    // Should never reach here
    while (true);
}




// // Simple wrapper to print a string on framebuffer, line by line.
// static void fb_puts(const char *str, uint8_t fg, uint8_t bg) {
//     static uint8_t row = 0, col = 0;
//     for (size_t i = 0; str[i] != '\0'; i++) {
//         if (str[i] == '\n') {
//             row++;
//             col = 0;
//             continue;
//         }
//         framebuffer_write(row, col, str[i], fg, bg);
//         col++;
//         if (col >= 80) {
//             col = 0;
//             row++;
//         }
//         if (row >= 25) {
//             framebuffer_clear();
//             row = 0;
//         }
//     }
//     framebuffer_set_cursor(row, col);
// }

// void fs_test_hello_world(void) {
//     fb_puts("Testing: Write 'hello world' to disk...\n", 0xF, 0x0);
    
//     /* Write "hello world" to a file in root directory */
//     char hello_data[] = "hello world";
//     struct EXT2DriverRequest hello_req = {
//         .parent_inode = 1,  /* Root directory */
//         .buf = hello_data,
//         .buffer_size = (uint32_t)strlen(hello_data),
//         .name = "hello.txt",
//         .name_len = 9,  /* "hello.txt" = 9 characters */
//         .is_directory = false
//     };
    
//     if (write(&hello_req) == 0) {
//         fb_puts("Successfully wrote 'hello world' to /hello.txt\n", 0xF, 0x0);
        
//         /* Read it back to verify */
//         char read_buffer[64];
//         memset(read_buffer, 0, sizeof(read_buffer));
//         struct EXT2DriverRequest read_req = {
//             .buf = read_buffer,
//             .name = "hello.txt",
//             .name_len = 9,
//             .parent_inode = 1,
//             .buffer_size = sizeof(read_buffer),
//             .is_directory = false
//         };
        
//         if (read(read_req) == 0) {
//             fb_puts("Read back: ", 0xF, 0x0);
//             fb_puts(read_buffer, 0xF, 0x0);
//             fb_puts("\n", 0xF, 0x0);
//             fb_puts("SUCCESS: File written and read correctly!\n", 0xE, 0x0);
//         } else {
//             fb_puts("ERROR: Failed to read back the file\n", 0xC, 0x0);
//         }
//     } else {
//         fb_puts("ERROR: Failed to write 'hello world' to disk\n", 0xC, 0x0);
//     }
// }

// void fs_test_crud(void) {
//     fb_puts("Running EXT2 CRUD test...\n", 0xF, 0x0);

//     struct EXT2DriverRequest req;

//     req.parent_inode = 1;
//     req.buffer_size = 0;
//     req.buf = NULL;
//     req.name = "test";
//     req.name_len = 4;
//     req.is_directory = true;
//     int8_t write_result = write(&req);
//     if (write_result == 0) {
//         fb_puts("Created dir /test\n", 0xF, 0x0);
//     } else {
//         fb_puts("Create /test failed\n", 0xF, 0x0);
//         return;
//     }

//     /* Find the inode of the created "test" directory */
//     /* Re-read root inode to get the latest version from disk */
//     struct EXT2Inode root_node;
//     read_inode(1, &root_node);
//     uint32_t test_inode = find_entry_in_dir(&root_node, "test", 4, NULL);
//     if (test_inode == 0) {
//         fb_puts("Failed to find /test inode\n", 0xF, 0x0);
//         return;
//     }

//     char filedata[] = "Hello, OS world!";
//     struct EXT2DriverRequest file_req;
//     file_req.parent_inode = test_inode;
//     file_req.buf = filedata;
//     file_req.buffer_size = (uint32_t)strlen(filedata);
//     file_req.name = "hello.txt";
//     file_req.name_len = 9;
//     file_req.is_directory = false;
//     if (write(&file_req) == 0) fb_puts("Created /test/hello.txt\n", 0xF, 0x0);
//     else fb_puts("Create file failed\n", 0xF, 0x0);

//     char out[64]; memset(out, 0, sizeof(out));
//     struct EXT2DriverRequest r = {
//         .buf = out,
//         .name = "hello.txt",
//         .name_len = 9,
//         .parent_inode = file_req.parent_inode,
//         .buffer_size = sizeof(out),
//         .is_directory = false
//     };
//     if (read(r) == 0) {
//         fb_puts("Read: ", 0xF, 0x0);
//         fb_puts(out, 0xF, 0x0);
//         fb_puts("\n", 0xF, 0x0);
//     } else fb_puts("Read failed\n", 0xF, 0x0);

//     struct EXT2DriverRequest delf = {
//         .name = "hello.txt", .name_len = 9, .parent_inode = file_req.parent_inode, .is_directory = false
//     };
//     if (delete(delf) == 0) fb_puts("Deleted file\n", 0xF, 0x0);
//     else fb_puts("Delete file failed\n", 0xF, 0x0);

//     struct EXT2DriverRequest deldir = {
//         .name = "test", .name_len = 4, .parent_inode = 1, .is_directory = true
//     };
//     if (delete(deldir) == 0) fb_puts("Deleted dir /test\n", 0xF, 0x0);
//     else fb_puts("Delete dir failed\n", 0xF, 0x0);

//     fb_puts("CRUD test finished\n", 0xF, 0x0);
// }

// void kernel_setup(void) {

//     load_gdt(&_gdt_gdtr);
//     pic_remap();
//     activate_keyboard_interrupt();
//     initialize_idt();
//     framebuffer_clear();
//     framebuffer_set_cursor(0, 0);

//     struct BlockBuffer b;
//     for (int i = 0; i < 512; i++) b.buf[i] = i % 16;
//     write_blocks(&b, 17, 1);
//     initialize_filesystem_ext2();
    
//     /* Test writing "hello world" to disk */
//     fs_test_hello_world();
    
//     /* Run full CRUD test */
//     fs_test_crud();

//     int row = 0, col = 0;
//     keyboard_state_activate();
//     while (true) {
//         char c;
//         get_keyboard_buffer(&c);
//         if (c) {
//             if (c == '\b') {
//                 // Handle backspace: move cursor back and erase character
//                 if (col > 0) {
//                     --col;
//                 } else if (row > 0) {
//                     --row;
//                     col = FB_COLS - 1;
//                 }
//                 framebuffer_write(row, col, ' ', 0xF, 0);
//                 framebuffer_set_cursor(row, col);
//             } else if (c == '\n') {
//                 // Handle enter: move to next line
//                 ++row;
//                 col = 0;
//                 if (row >= FB_ROWS) {
//                     framebuffer_clear();
//                     row = 0;
//                 }
//                 framebuffer_set_cursor(row, col);
//             } else {
//                 // Handle normal characters
//                 framebuffer_write(row, col, c, 0xF, 0);
//                 if (col >= FB_COLS - 1) {
//                     ++row;
//                     col = 0;
//                     if (row >= FB_ROWS) {
//                         framebuffer_clear();
//                         row = 0;
//                     }
//                 } else {
//                     ++col;
//                 }
//                 framebuffer_set_cursor(row, col);
//             }
//         }
//     }

// }



// void kernel_setup(void) {
//     load_gdt(&_gdt_gdtr);
//     pic_remap();
//     initialize_idt();
//     framebuffer_clear();
//     framebuffer_set_cursor(0, 0);
//     __asm__("int $0x4");
//     while (true);
// }

// void kernel_setup(void) {
//     framebuffer_clear();
//     framebuffer_write(3, 8,  'H', 0, 0xF);
//     framebuffer_write(3, 9,  'a', 0, 0xF);
//     framebuffer_write(3, 10, 'i', 0, 0xF);
//     framebuffer_write(3, 11, '!', 0, 0xF);
//     framebuffer_set_cursor(3, 10);
//     while (true);
// }

// ===== PAGING TEST =====
// void display_text(const char *s, int *row, int *col) {
//     if (!s || !row || !col) return;
//     int r = *row;
//     int c = *col;
//     for (const char *p = s; *p; ++p) {
//         char ch = *p;
//         if (ch == '\n') {
//             r++;
//             c = 0;
//             if (r >= FB_ROWS) {
//                 framebuffer_clear();
//                 r = 0;
//             }
//             continue;
//         }
//         framebuffer_write(r, c, ch, 0xF, 0x0);
//         c++;
//         if (c >= FB_COLS) {
//             c = 0;
//             r++;
//             if (r >= FB_ROWS) {
//                 framebuffer_clear();
//                 r = 0;
//             }
//         }
//     }
//     framebuffer_set_cursor(r, c);
//     *row = r;
//     *col = c;
// }

// /* TESTING PAGING ------------------------------------------------------
//  * Small, non-invasive paging self-test. Attempts to allocate and free a
//  * user page using the paging API and prints simple pass/fail messages.
//  * It does not touch the mapped memory so it won't crash if paging is not
//  * enabled yet; it only verifies the allocator + page-directory updates.
//  */
// void paging_self_test(void) {
//     int row = 2, col = 0;
//     display_text("TESTING PAGING\n", &row, &col);

//     void *test_vaddr = (void*)0x40000000; /* 1GB mark, example user area */

//     bool ok = paging_allocate_user_page_frame(&_paging_kernel_page_directory, test_vaddr);
//     if (ok) {
//         display_text("paging_allocate_user_page_frame: OK\n", &row, &col);
//         bool freed = paging_free_user_page_frame(&_paging_kernel_page_directory, test_vaddr);
//         if (freed) {
//             display_text("paging_free_user_page_frame: OK\n", &row, &col);
//         } else {
//             display_text("paging_free_user_page_frame: FAIL\n", &row, &col);
//         }
//     } else {
//         display_text("paging_allocate_user_page_frame: FAIL\n", &row, &col);
//     }

//     /* Step 1: Read/write through mapping (guarded) */
//     uint32_t cr0;
//     asm volatile("mov %%cr0, %0" : "=r"(cr0));
//     if (cr0 & 0x80000000) { /* PG bit set -> paging enabled */
//         display_text("Paging enabled - performing RW test\n", &row, &col);

//         /* allocate again for RW test */
//         if (!paging_allocate_user_page_frame(&_paging_kernel_page_directory, test_vaddr)) {
//             display_text("RW test alloc: FAIL\n", &row, &col);
//         } else {
//             volatile uint32_t *p = (volatile uint32_t *)test_vaddr;
//             *p = 0xDEADBEEF;
//             if (*p == 0xDEADBEEF) {
//                 display_text("RW test: OK\n", &row, &col);
//             } else {
//                 display_text("RW test: FAIL (value mismatch)\n", &row, &col);
//             }
//             /* cleanup */
//             paging_free_user_page_frame(&_paging_kernel_page_directory, test_vaddr);
//         }
//     } else {
//         display_text("Paging not enabled - skipping RW test\n", &row, &col);
//     }

//     /* Remap + TLB check */
//     display_text("Remap + TLB check\n", &row, &col);
//     void *V = test_vaddr;
//     void *T = (void*)0x41000000; /* temp vaddr for getting frame B */

//     /* Allocate V -> A */
//     if (!paging_allocate_user_page_frame(&_paging_kernel_page_directory, V)) {
//         display_text("Remap: alloc V failed\n", &row, &col);
//     } else if (!paging_allocate_user_page_frame(&_paging_kernel_page_directory, T)) {
//         display_text("Remap: alloc T failed\n", &row, &col);
//         /* cleanup V */
//         paging_free_user_page_frame(&_paging_kernel_page_directory, V);
//     } else {
//         /* write distinct values */
//         volatile uint32_t *pv = (volatile uint32_t *)V;
//         volatile uint32_t *pt = (volatile uint32_t *)T;
//         *pv = 0xAAAAAAAA; /* A marker */
//         *pt = 0xBBBBBBBB; /* B marker */

//         /* Now remap V to frame of T (frame B) */
//         /* get physical base for T */
//         uint32_t pd_index_t = ((uint32_t)T >> 22) & 0x3FF;
//         volatile struct PageDirectoryEntry *pde_t =
//             &_paging_kernel_page_directory.table[pd_index_t];
//         uint32_t frame_index_b = (uint32_t)pde_t->lower_address;

//         uintptr_t phys_b_addr = (uintptr_t)frame_index_b * (uintptr_t)PAGE_FRAME_SIZE;
//         void *phys_b = (void*)(uintptr_t)phys_b_addr;

//         /* Prepare flag for 4MB mapping (user RW) */
//         struct PageDirectoryEntryFlag flag = {0};
//         flag.present_bit = 1;
//         flag.write_bit = 1;
//         flag.user_bit = 1;
//         flag.use_pagesize_4_mb = 1;

//         update_page_directory_entry(&_paging_kernel_page_directory, phys_b, V, flag);

//         /* After remap, read V - should see B marker if invlpg worked */
//         if (*pv == 0xBBBBBBBB) {
//             display_text("Remap+TLB: OK\n", &row, &col);
//         } else {
//             display_text("Remap+TLB: FAIL\n", &row, &col);
//         }

//         /* cleanup */
//         paging_free_user_page_frame(&_paging_kernel_page_directory, V);
//         paging_free_user_page_frame(&_paging_kernel_page_directory, T);
//     }

//     /* Page-fault validation (guarded by macro) */
// #ifdef PAGING_SELFTEST_PAGEFAULT
//     display_text("Page-fault validation (will trigger PF)\n", &row, &col);
//     /* allocate and free, then access to trigger PF */
//     if (paging_allocate_user_page_frame(&_paging_kernel_page_directory, V)) {
//         paging_free_user_page_frame(&_paging_kernel_page_directory, V);
//         volatile uint32_t val = *((volatile uint32_t*)V); /* expected to PF when accessed */
//         (void)val; /* silence unused */
//     } else {
//         display_text("PF test alloc failed\n", &row, &col);
//     }
// #else
//     display_text("Page-fault validation: SKIPPED (macro disabled)\n", &row, &col);
// #endif

//     /* CR3 / PDE inspection */
//     display_text("CR3 / PDE inspection\n", &row, &col);
//     uint32_t cr3;
//     asm volatile("mov %%cr3, %0" : "=r"(cr3));
//     char hexbuf[12];
//     /* sprint hex */
//     static const char hexchars[] = "0123456789ABCDEF";
//     hexbuf[0] = '0'; hexbuf[1] = 'x';
//     for (int i = 0; i < 8; i++) {
//         hexbuf[2 + i] = hexchars[(cr3 >> ((7 - i) * 4)) & 0xF];
//     }
//     hexbuf[10] = '\0';
//     display_text(hexbuf, &row, &col);
//     display_text("\n", &row, &col);

//     /* Dump PDE bits for test_vaddr */
//     uint32_t pd_index = ((uint32_t)test_vaddr >> 22) & 0x3FF;
//     uint32_t rawval = *((uint32_t *)&_paging_kernel_page_directory.table[pd_index]);
//     /* format rawval hex */
//     for (int i = 0; i < 8; i++) {
//         hexbuf[2 + i] = hexchars[(rawval >> ((7 - i) * 4)) & 0xF];
//     }
//     display_text("PDE raw: ", &row, &col);
//     display_text(hexbuf, &row, &col);
//     display_text("\n", &row, &col);

//     /* Edge cases */
//     display_text("Edge cases\n", &row, &col);
//     /* double-alloc same vaddr should fail */
//     bool first = paging_allocate_user_page_frame(&_paging_kernel_page_directory, V);
//     bool second = paging_allocate_user_page_frame(&_paging_kernel_page_directory, V);
//     if (first && !second) display_text("double-alloc: OK\n", &row, &col);
//     else display_text("double-alloc: FAIL\n", &row, &col);
//     if (first) paging_free_user_page_frame(&_paging_kernel_page_directory, V);

//     /* freeing unmapped vaddr should fail */
//     bool free_unmapped = paging_free_user_page_frame(&_paging_kernel_page_directory, (void*)0x42000000);
//     if (!free_unmapped) display_text("free-unmapped: OK\n", &row, &col);
//     else display_text("free-unmapped: FAIL\n", &row, &col);

//     /* allocate until frames exhausted (limited) */
//     display_text("allocate-until-exhaust: starting\n", &row, &col);
//     #define MAX_TEST_ALLOCS 64
//     void *allocs[MAX_TEST_ALLOCS];
//     int alloc_count = 0;
//     for (int i = 0; i < MAX_TEST_ALLOCS; i++) {
//         void *va = (void*)(0x43000000 + i * 0x400000);
//         if (paging_allocate_user_page_frame(&_paging_kernel_page_directory, va)) {
//             allocs[alloc_count++] = va;
//         } else {
//             break;
//         }
//     }
//     if (alloc_count > 0) {
//         display_text("allocate-until-exhaust: stopped after ", &row, &col);
//         /* print count number roughly */
//         char buf[8];
//         int n = alloc_count;
//         int pos = 0;
//         if (n == 0) buf[pos++] = '0';
//         else {
//             char rev[8]; int rp = 0;
//             while (n > 0 && rp < 7) { rev[rp++] = '0' + (n % 10); n /= 10; }
//             while (rp--) buf[pos++] = rev[rp];
//         }
//         buf[pos] = '\0';
//         display_text(buf, &row, &col);
//         display_text("\n", &row, &col);
//     } else {
//         display_text("allocate-until-exhaust: none allocated\n", &row, &col);
//     }
//     /* cleanup allocations */
//     for (int i = 0; i < alloc_count; i++) {
//         paging_free_user_page_frame(&_paging_kernel_page_directory, allocs[i]);
//     }
// }
