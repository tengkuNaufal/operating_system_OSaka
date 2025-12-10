#include "header/user/syscall.h"

// === String utility functions ===

static int str_len(const char *s) {
    int len = 0;
    while (s[len]) len++;
    return len;
}

static void str_cpy(char *dest, const char *src) {
    while (*src) *dest++ = *src++;
    *dest = '\0';
}

static int str_cmp(const char *a, const char *b) {
    while (*a && *b && *a == *b) { a++; b++; }
    return (unsigned char)*a - (unsigned char)*b;
}

static int str_ncmp(const char *a, const char *b, int n) {
    for (int i = 0; i < n && *a && *b; i++) {
        if (*a != *b) return (unsigned char)*a - (unsigned char)*b;
        a++; b++;
    }
    return 0;
}

static void mem_set(void *ptr, int value, int size) {
    char *p = (char *)ptr;
    for (int i = 0; i < size; i++) p[i] = (char)value;
}

static void mem_cpy(void *dest, const void *src, int size) __attribute__((unused));
static void mem_cpy(void *dest, const void *src, int size) {
    char *d = (char *)dest;
    const char *s = (const char *)src;
    for (int i = 0; i < size; i++) d[i] = s[i];
}

// === Simple Heap Allocator ===
// Heap starts at 1MB mark (well after shell binary) and can grow up to ~3MB
// Uses a simple free list with first-fit allocation

#define HEAP_START      0x100000    // 1 MB
#define HEAP_END        0x380000    // ~3.5 MB (leave room for stack)
#define HEAP_BLOCK_MAGIC 0xABCD1234

struct HeapBlock {
    uint32_t magic;         // Magic number to detect corruption
    uint32_t size;          // Size of data area (not including header)
    uint32_t is_free;       // 1 if free, 0 if allocated
    struct HeapBlock *next; // Next block in list
};

static struct HeapBlock *heap_head = (struct HeapBlock *)0;
static uint32_t heap_initialized = 0;

static void heap_init(void) {
    if (heap_initialized) return;
    
    heap_head = (struct HeapBlock *)HEAP_START;
    heap_head->magic = HEAP_BLOCK_MAGIC;
    heap_head->size = HEAP_END - HEAP_START - sizeof(struct HeapBlock);
    heap_head->is_free = 1;
    heap_head->next = (struct HeapBlock *)0;
    heap_initialized = 1;
}

static void *heap_alloc(uint32_t size) {
    if (!heap_initialized) heap_init();
    if (size == 0) return (void *)0;
    
    // Align size to 8 bytes
    size = (size + 7) & ~7;
    
    struct HeapBlock *block = heap_head;
    
    // First-fit search
    while (block != (struct HeapBlock *)0) {
        if (block->magic != HEAP_BLOCK_MAGIC) {
            // Heap corruption detected
            return (void *)0;
        }
        
        if (block->is_free && block->size >= size) {
            // Found a suitable block
            
            // Split block if there's enough space for a new block
            if (block->size >= size + sizeof(struct HeapBlock) + 16) {
                struct HeapBlock *new_block = (struct HeapBlock *)((uint8_t *)block + sizeof(struct HeapBlock) + size);
                new_block->magic = HEAP_BLOCK_MAGIC;
                new_block->size = block->size - size - sizeof(struct HeapBlock);
                new_block->is_free = 1;
                new_block->next = block->next;
                
                block->size = size;
                block->next = new_block;
            }
            
            block->is_free = 0;
            return (void *)((uint8_t *)block + sizeof(struct HeapBlock));
        }
        
        block = block->next;
    }
    
    return (void *)0;  // Out of memory
}

static void heap_free(void *ptr) {
    if (ptr == (void *)0) return;
    
    struct HeapBlock *block = (struct HeapBlock *)((uint8_t *)ptr - sizeof(struct HeapBlock));
    
    if (block->magic != HEAP_BLOCK_MAGIC) {
        // Invalid pointer or heap corruption
        return;
    }
    
    block->is_free = 1;
    
    // Coalesce with next block if it's free
    if (block->next != (struct HeapBlock *)0 && block->next->is_free) {
        block->size += sizeof(struct HeapBlock) + block->next->size;
        block->next = block->next->next;
    }
    
    // Coalesce with previous block (requires traversal)
    struct HeapBlock *prev = (struct HeapBlock *)0;
    struct HeapBlock *curr = heap_head;
    while (curr != (struct HeapBlock *)0 && curr != block) {
        prev = curr;
        curr = curr->next;
    }
    
    if (prev != (struct HeapBlock *)0 && prev->is_free) {
        prev->size += sizeof(struct HeapBlock) + block->size;
        prev->next = block->next;
    }
}

// === Global state ===

static uint32_t current_dir_inode = 1;  // Root directory
static char current_path[256] = "/";

// Directory entry structure (matches kernel)
struct DirEntry {
    uint32_t inode;
    uint16_t rec_len;
    uint16_t name_len;
    uint8_t file_type;
} __attribute__((packed));

#define EXT2_FT_REG_FILE 1
#define EXT2_FT_DIR      2

// === Helper functions ===

static char *get_entry_name(struct DirEntry *e) {
    return (char *)((uint8_t *)e + sizeof(struct DirEntry));
}

static struct DirEntry *get_next_entry(struct DirEntry *e) __attribute__((unused));
static struct DirEntry *get_next_entry(struct DirEntry *e) {
    if (e->rec_len == 0) return (struct DirEntry *)0;
    return (struct DirEntry *)((uint8_t *)e + e->rec_len);
}

// Print a number
static void print_num(uint32_t n, uint8_t fg, uint8_t bg) {
    char buf[16];
    int idx = 0;
    if (n == 0) buf[idx++] = '0';
    else {
        char tmp[16];
        int t = 0;
        while (n > 0) {
            tmp[t++] = '0' + (n % 10);
            n /= 10;
        }
        while (t > 0) buf[idx++] = tmp[--t];
    }
    buf[idx] = '\0';
    sys_puts(buf, fg, bg);
}

// Find an entry in a directory by name, returns inode or 0
static uint32_t find_in_dir(uint32_t dir_inode, const char *name, int name_len, uint8_t *out_type) {
    static char dir_buf[4096];
    mem_set(dir_buf, 0, sizeof(dir_buf));  // Clear buffer
    
    struct EXT2DriverRequest req = {
        .buf = dir_buf,
        .name = (char *)"",
        .name_len = 0,
        .parent_inode = dir_inode,
        .buffer_size = sizeof(dir_buf),
        .is_directory = true
    };
    
    if (sys_read_dir(&req) != 0) return 0;
    
    uint32_t offset = 0;
    while (offset < sizeof(dir_buf)) {
        struct DirEntry *e = (struct DirEntry *)(dir_buf + offset);
        if (e->rec_len == 0) break;  // Only break on invalid rec_len
        
        // Skip deleted entries but continue searching
        if (e->inode != 0) {
            char *ename = get_entry_name(e);
            if ((int)e->name_len == name_len) {
                int match = 1;
                for (int i = 0; i < name_len; i++) {
                    if (ename[i] != name[i]) { match = 0; break; }
                }
                if (match) {
                    if (out_type) *out_type = e->file_type;
                    return e->inode;
                }
            }
        }
        offset += e->rec_len;
    }
    return 0;
}

// Resolve a path to an inode
static uint32_t resolve_path(const char *path, uint8_t *out_type) {
    uint32_t inode = (path[0] == '/') ? 1 : current_dir_inode;
    int i = (path[0] == '/') ? 1 : 0;
    
    // Default type is directory (for root or current dir)
    if (out_type) *out_type = EXT2_FT_DIR;
    
    while (path[i]) {
        // Skip slashes
        while (path[i] == '/') i++;
        if (!path[i]) break;
        
        // Get component name
        int start = i;
        while (path[i] && path[i] != '/') i++;
        int len = i - start;
        
        char component[64];
        if (len >= 64) len = 63;
        for (int j = 0; j < len; j++) component[j] = path[start + j];
        component[len] = '\0';
        
        uint8_t type;
        inode = find_in_dir(inode, component, len, &type);
        if (inode == 0) return 0;
        if (out_type) *out_type = type;
    }
    
    return inode;
}

// === Path normalization helper ===

// Normalize a path by resolving . and .. components
// Takes input path and base path, outputs normalized absolute path
static void normalize_path(const char *input, char *output) {
    static char temp[256];
    static char components[16][64];  // Max 16 path components
    int comp_count = 0;
    
    // Start with current path if input is relative
    if (input[0] != '/') {
        str_cpy(temp, current_path);
        int len = str_len(temp);
        if (len > 1 || temp[0] != '/') {
            if (temp[len-1] != '/') temp[len++] = '/';
        }
        str_cpy(temp + len, input);
    } else {
        str_cpy(temp, input);
    }
    
    // Parse path into components
    int i = 0;
    while (temp[i]) {
        // Skip slashes
        while (temp[i] == '/') i++;
        if (!temp[i]) break;
        
        // Get component
        int start = i;
        while (temp[i] && temp[i] != '/') i++;
        int len = i - start;
        
        if (len == 1 && temp[start] == '.') {
            // Current dir - skip
            continue;
        } else if (len == 2 && temp[start] == '.' && temp[start+1] == '.') {
            // Parent dir - pop one component
            if (comp_count > 0) comp_count--;
        } else {
            // Regular component - push
            if (comp_count < 16 && len < 64) {
                for (int j = 0; j < len; j++) {
                    components[comp_count][j] = temp[start + j];
                }
                components[comp_count][len] = '\0';
                comp_count++;
            }
        }
    }
    
    // Build output path
    if (comp_count == 0) {
        output[0] = '/';
        output[1] = '\0';
    } else {
        int pos = 0;
        for (int c = 0; c < comp_count; c++) {
            output[pos++] = '/';
            for (int j = 0; components[c][j]; j++) {
                output[pos++] = components[c][j];
            }
        }
        output[pos] = '\0';
    }
}

// === Shell commands ===

// cd - change directory
static void cmd_cd(char *args) {
    if (!args || !args[0]) {
        // cd with no args -> go to root
        current_dir_inode = 1;
        str_cpy(current_path, "/");
        return;
    }
    
    // Normalize the path first
    static char normalized[256];
    normalize_path(args, normalized);
    
    // Resolve the normalized path
    uint8_t type;
    uint32_t inode = resolve_path(normalized, &type);
    
    if (inode == 0) {
        sys_puts("cd: ", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts(": No such directory\n", 0xC, 0x0);
        return;
    }
    
    if (type != EXT2_FT_DIR) {
        sys_puts("cd: ", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts(": Not a directory\n", 0xC, 0x0);
        return;
    }
    
    current_dir_inode = inode;
    str_cpy(current_path, normalized);
}

// ls - list directory
static void cmd_ls(char *args) {
    uint32_t dir_inode = current_dir_inode;
    
    if (args && args[0]) {
        uint8_t type;
        dir_inode = resolve_path(args, &type);
        if (dir_inode == 0 || type != EXT2_FT_DIR) {
            sys_puts("ls: cannot access '", 0xC, 0x0);
            sys_puts(args, 0xC, 0x0);
            sys_puts("'\n", 0xC, 0x0);
            return;
        }
    }
    
    static char dir_buf[4096];
    mem_set(dir_buf, 0, sizeof(dir_buf));  // Clear buffer before use
    
    struct EXT2DriverRequest req = {
        .buf = dir_buf,
        .name = (char *)"",
        .name_len = 0,
        .parent_inode = dir_inode,
        .buffer_size = sizeof(dir_buf),
        .is_directory = true
    };
    
    if (sys_read_dir(&req) != 0) {
        sys_puts("ls: failed to read directory\n", 0xC, 0x0);
        return;
    }
    
    uint32_t offset = 0;
    int count = 0;
    while (offset < sizeof(dir_buf)) {
        struct DirEntry *e = (struct DirEntry *)(dir_buf + offset);
        if (e->rec_len == 0) break;  // Only break on invalid rec_len
        
        // Skip deleted entries (inode == 0) but continue iterating
        if (e->inode != 0) {
            char *name = get_entry_name(e);
            char name_buf[64];
            int nlen = (e->name_len < 63) ? e->name_len : 63;
            for (int i = 0; i < nlen; i++) name_buf[i] = name[i];
            name_buf[nlen] = '\0';
            
            // Color based on type
            uint8_t color = 0xF;  // White for files
            if (e->file_type == EXT2_FT_DIR) color = 0xB;  // Cyan for directories
            
            sys_puts(name_buf, color, 0x0);
            
            // Add / suffix for directories
            if (e->file_type == EXT2_FT_DIR) {
                sys_puts("/", color, 0x0);
            }
            
            sys_puts("  ", 0xF, 0x0);
            count++;
            
            // Newline every 4 items
            if (count % 4 == 0) sys_puts("\n", 0xF, 0x0);
        }
        
        offset += e->rec_len;
    }
    
    if (count % 4 != 0) sys_puts("\n", 0xF, 0x0);
}

// mkdir - make directory (supports paths like mkdir a/b/c)
static void cmd_mkdir(char *args) {
    if (!args || !args[0]) {
        sys_puts("mkdir: missing operand\n", 0xC, 0x0);
        return;
    }
    
    // Check for -p flag (create parents - always enabled for path mode)
    if (args[0] == '-' && args[1] == 'p') {
        args += 2;
        while (*args == ' ') args++;
    }
    
    // Check if path contains slashes - if so, need to create parent directories
    bool has_path = false;
    for (int i = 0; args[i]; i++) {
        if (args[i] == '/') {
            has_path = true;
            break;
        }
    }
    
    if (!has_path) {
        // Simple case: just create in current directory
        if (find_in_dir(current_dir_inode, args, str_len(args), (uint8_t *)0) != 0) {
            sys_puts("mkdir: cannot create directory '", 0xC, 0x0);
            sys_puts(args, 0xC, 0x0);
            sys_puts("': File exists\n", 0xC, 0x0);
            return;
        }
        
        struct EXT2DriverRequest req = {
            .buf = (void *)0,
            .name = args,
            .name_len = (uint8_t)str_len(args),
            .parent_inode = current_dir_inode,
            .buffer_size = 0,
            .is_directory = true
        };
        
        int8_t result = sys_write(&req);
        if (result != 0) {
            sys_puts("mkdir: failed to create directory\n", 0xC, 0x0);
        }
        return;
    }
    
    // Path mode: create each directory along the path
    static char path_copy[256];
    str_cpy(path_copy, args);
    
    uint32_t parent_inode;
    int start_idx = 0;
    
    // Check if absolute or relative path
    if (path_copy[0] == '/') {
        parent_inode = 1;  // Root
        start_idx = 1;
    } else {
        parent_inode = current_dir_inode;
    }
    
    int i = start_idx;
    while (path_copy[i]) {
        // Find end of current component
        int comp_start = i;
        while (path_copy[i] && path_copy[i] != '/') i++;
        
        if (comp_start == i) {
            // Empty component (double slash)
            i++;
            continue;
        }
        
        // Temporarily null-terminate this component
        char saved = path_copy[i];
        path_copy[i] = '\0';
        char *comp_name = path_copy + comp_start;
        
        // Skip . and ..
        if (str_cmp(comp_name, ".") == 0) {
            path_copy[i] = saved;
            if (saved) i++;
            continue;
        } else if (str_cmp(comp_name, "..") == 0) {
            // Go up - need to find parent inode
            // For simplicity, just error out for now
            path_copy[i] = saved;
            if (saved) i++;
            continue;
        }
        
        // Check if this directory exists
        uint8_t type;
        uint32_t existing = find_in_dir(parent_inode, comp_name, str_len(comp_name), &type);
        
        if (existing != 0) {
            // Already exists
            if (type != EXT2_FT_DIR) {
                sys_puts("mkdir: cannot create '", 0xC, 0x0);
                sys_puts(args, 0xC, 0x0);
                sys_puts("': Not a directory\n", 0xC, 0x0);
                return;
            }
            parent_inode = existing;
        } else {
            // Need to create this directory
            struct EXT2DriverRequest req = {
                .buf = (void *)0,
                .name = comp_name,
                .name_len = (uint8_t)str_len(comp_name),
                .parent_inode = parent_inode,
                .buffer_size = 0,
                .is_directory = true
            };
            
            int8_t result = sys_write(&req);
            if (result != 0) {
                sys_puts("mkdir: cannot create directory '", 0xC, 0x0);
                sys_puts(comp_name, 0xC, 0x0);
                sys_puts("'\n", 0xC, 0x0);
                return;
            }
            
            // Get the new directory's inode
            parent_inode = find_in_dir(parent_inode, comp_name, str_len(comp_name), &type);
            if (parent_inode == 0) {
                sys_puts("mkdir: internal error\n", 0xC, 0x0);
                return;
            }
        }
        
        path_copy[i] = saved;
        if (saved) i++;
    }
}

// cat - display file contents
static void cmd_cat(char *args) {
    if (!args || !args[0]) {
        sys_puts("cat: missing file operand\n", 0xC, 0x0);
        return;
    }
    
    // Parse filename and parent directory
    uint32_t parent = current_dir_inode;
    char *filename = args;
    
    // Handle paths
    int last_slash = -1;
    for (int i = 0; args[i]; i++) {
        if (args[i] == '/') last_slash = i;
    }
    
    static char path_buf[256];
    if (last_slash >= 0) {
        // Has path component
        for (int i = 0; i < last_slash; i++) path_buf[i] = args[i];
        path_buf[last_slash] = '\0';
        uint8_t type;
        parent = resolve_path(path_buf, &type);
        if (parent == 0 || type != EXT2_FT_DIR) {
            sys_puts("cat: ", 0xC, 0x0);
            sys_puts(args, 0xC, 0x0);
            sys_puts(": No such file\n", 0xC, 0x0);
            return;
        }
        filename = args + last_slash + 1;
    }
    
    // Check if it's a directory
    uint8_t type;
    if (find_in_dir(parent, filename, str_len(filename), &type) != 0) {
        if (type == EXT2_FT_DIR) {
            sys_puts("cat: ", 0xC, 0x0);
            sys_puts(args, 0xC, 0x0);
            sys_puts(": Is a directory\n", 0xC, 0x0);
            return;
        }
    }
    
    static char file_buf[4096];
    mem_set(file_buf, 0, sizeof(file_buf));
    
    struct EXT2DriverRequest req = {
        .buf = file_buf,
        .name = filename,
        .name_len = (uint8_t)str_len(filename),
        .parent_inode = parent,
        .buffer_size = sizeof(file_buf) - 1,
        .is_directory = false
    };
    
    int8_t result = sys_read(&req);
    if (result != 0) {
        sys_puts("cat: ", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts(": No such file\n", 0xC, 0x0);
        return;
    }
    
    sys_puts(file_buf, 0xF, 0x0);
    sys_puts("\n", 0xF, 0x0);
}

// Helper to get Y/N confirmation from user
static bool get_confirmation(void) {
    char c;
    while (1) {
        c = sys_getchar();
        if (c == 'y' || c == 'Y') {
            sys_puts("y\n", 0xF, 0x0);
            return true;
        }
        if (c == 'n' || c == 'N' || c == '\n') {
            sys_puts("n\n", 0xF, 0x0);
            return false;
        }
    }
}

// Helper function to copy a single file (with optional overwrite check)
static int copy_single_file_ex(uint32_t src_parent, const char *src_name, 
                              uint32_t dst_parent, const char *dst_name,
                              bool check_overwrite) {
    // Check if destination exists
    uint8_t dst_type;
    if (check_overwrite && find_in_dir(dst_parent, dst_name, str_len(dst_name), &dst_type) != 0) {
        sys_puts("cp: overwrite '", 0xE, 0x0);
        sys_puts(dst_name, 0xE, 0x0);
        sys_puts("'? (y/n) ", 0xE, 0x0);
        
        if (!get_confirmation()) {
            return 1;  // Skipped
        }
        
        // Delete existing file first
        struct EXT2DriverRequest del_req = {
            .buf = (void *)0,
            .name = (char *)dst_name,
            .name_len = (uint8_t)str_len(dst_name),
            .parent_inode = dst_parent,
            .buffer_size = 0,
            .is_directory = (dst_type == EXT2_FT_DIR)
        };
        sys_delete(&del_req);
    }
    
    static char file_buf[4096];
    mem_set(file_buf, 0, sizeof(file_buf));
    
    struct EXT2DriverRequest read_req = {
        .buf = file_buf,
        .name = (char *)src_name,
        .name_len = (uint8_t)str_len(src_name),
        .parent_inode = src_parent,
        .buffer_size = sizeof(file_buf),
        .is_directory = false
    };
    
    if (sys_read(&read_req) != 0) return -1;
    
    // Find file size (minimum 1 to avoid creating a directory)
    uint32_t file_size = 1;  // At least 1 byte for empty files
    for (uint32_t i = 0; i < sizeof(file_buf); i++) {
        if (file_buf[i] == '\0') break;
        file_size = i + 1;
    }
    
    struct EXT2DriverRequest write_req = {
        .buf = file_buf,
        .name = (char *)dst_name,
        .name_len = (uint8_t)str_len(dst_name),
        .parent_inode = dst_parent,
        .buffer_size = file_size,
        .is_directory = false
    };
    
    return sys_write(&write_req);
}

// Helper function to copy a single file (legacy - no overwrite check)
static int copy_single_file(uint32_t src_parent, const char *src_name, 
                           uint32_t dst_parent, const char *dst_name) {
    return copy_single_file_ex(src_parent, src_name, dst_parent, dst_name, false);
}

// Recursive directory copy helper
static void copy_directory_recursive(uint32_t src_inode, uint32_t dst_parent, const char *dst_name) {
    static char dir_buf[4096];
    mem_set(dir_buf, 0, sizeof(dir_buf));  // Clear buffer
    
    // Create destination directory
    struct EXT2DriverRequest mkdir_req = {
        .buf = (void *)0,
        .name = (char *)dst_name,
        .name_len = (uint8_t)str_len(dst_name),
        .parent_inode = dst_parent,
        .buffer_size = 0,
        .is_directory = true
    };
    
    if (sys_write(&mkdir_req) != 0) {
        sys_puts("cp: cannot create directory '", 0xC, 0x0);
        sys_puts(dst_name, 0xC, 0x0);
        sys_puts("'\n", 0xC, 0x0);
        return;
    }
    
    // Get the new directory's inode
    uint8_t type;
    uint32_t new_dir_inode = find_in_dir(dst_parent, dst_name, str_len(dst_name), &type);
    if (new_dir_inode == 0) return;
    
    // Read source directory contents
    struct EXT2DriverRequest read_req = {
        .buf = dir_buf,
        .name = (char *)"",
        .name_len = 0,
        .parent_inode = src_inode,
        .buffer_size = sizeof(dir_buf),
        .is_directory = true
    };
    
    if (sys_read_dir(&read_req) != 0) return;
    
    // Iterate through entries
    uint32_t offset = 0;
    while (offset < sizeof(dir_buf)) {
        struct DirEntry *e = (struct DirEntry *)(dir_buf + offset);
        if (e->rec_len == 0) break;
        
        // Skip deleted entries
        if (e->inode != 0) {
            char *name = get_entry_name(e);
            char name_buf[64];
            int nlen = (e->name_len < 63) ? e->name_len : 63;
            for (int i = 0; i < nlen; i++) name_buf[i] = name[i];
            name_buf[nlen] = '\0';
            
            // Skip . and ..
            if (str_cmp(name_buf, ".") != 0 && str_cmp(name_buf, "..") != 0) {
                if (e->file_type == EXT2_FT_DIR) {
                    // Recursively copy subdirectory
                    copy_directory_recursive(e->inode, new_dir_inode, name_buf);
                } else {
                    // Copy file
                    copy_single_file(src_inode, name_buf, new_dir_inode, name_buf);
                }
            }
        }
        
        offset += e->rec_len;
    }
}

// cp - copy file or directory
static void cmd_cp(char *args) {
    if (!args || !args[0]) {
        sys_puts("cp: missing file operand\n", 0xC, 0x0);
        return;
    }
    
    // Check for flags: -r (recursive), -i (interactive/confirm overwrite)
    bool recursive = false;
    bool interactive = true;  // Default to ask for confirmation
    
    while (args[0] == '-') {
        if (args[1] == 'r') {
            recursive = true;
            args += 2;
        } else if (args[1] == 'i') {
            interactive = true;
            args += 2;
        } else if (args[1] == 'f') {
            interactive = false;  // Force - no confirmation
            args += 2;
        } else {
            break;
        }
        while (*args == ' ') args++;
    }
    
    // Parse source and destination
    char *src = args;
    char *dst = (char *)0;
    
    // Find space separator
    for (int i = 0; args[i]; i++) {
        if (args[i] == ' ') {
            args[i] = '\0';
            dst = args + i + 1;
            while (*dst == ' ') dst++;
            break;
        }
    }
    
    if (!dst || !dst[0]) {
        sys_puts("cp: missing destination operand\n", 0xC, 0x0);
        return;
    }
    
    // Resolve source
    uint32_t src_parent = current_dir_inode;
    char *src_name = src;
    
    int last_slash = -1;
    for (int i = 0; src[i]; i++) {
        if (src[i] == '/') last_slash = i;
    }
    
    static char path_buf[256];
    if (last_slash >= 0) {
        for (int i = 0; i < last_slash; i++) path_buf[i] = src[i];
        path_buf[last_slash] = '\0';
        uint8_t type;
        src_parent = resolve_path(path_buf, &type);
        if (src_parent == 0) {
            sys_puts("cp: cannot stat '", 0xC, 0x0);
            sys_puts(src, 0xC, 0x0);
            sys_puts("'\n", 0xC, 0x0);
            return;
        }
        src_name = src + last_slash + 1;
    }
    
    // Check source type
    uint8_t src_type;
    uint32_t src_inode = find_in_dir(src_parent, src_name, str_len(src_name), &src_type);
    if (src_inode == 0) {
        sys_puts("cp: cannot stat '", 0xC, 0x0);
        sys_puts(src, 0xC, 0x0);
        sys_puts("': No such file or directory\n", 0xC, 0x0);
        return;
    }
    
    // If source is directory, need -r flag
    if (src_type == EXT2_FT_DIR && !recursive) {
        sys_puts("cp: -r not specified; omitting directory '", 0xC, 0x0);
        sys_puts(src, 0xC, 0x0);
        sys_puts("'\n", 0xC, 0x0);
        return;
    }
    
    // Resolve destination
    uint32_t dst_parent = current_dir_inode;
    char *dst_name = dst;
    
    // Remove trailing slash if present (e.g., "helo/" -> "helo")
    int dst_len = str_len(dst);
    if (dst_len > 1 && dst[dst_len - 1] == '/') {
        dst[dst_len - 1] = '\0';
        dst_len--;
    }
    
    last_slash = -1;
    for (int i = 0; dst[i]; i++) {
        if (dst[i] == '/') last_slash = i;
    }
    
    if (last_slash >= 0) {
        for (int i = 0; i < last_slash; i++) path_buf[i] = dst[i];
        path_buf[last_slash] = '\0';
        uint8_t type;
        dst_parent = resolve_path(path_buf, &type);
        if (dst_parent == 0) {
            sys_puts("cp: cannot create '", 0xC, 0x0);
            sys_puts(dst, 0xC, 0x0);
            sys_puts("'\n", 0xC, 0x0);
            return;
        }
        dst_name = dst + last_slash + 1;
    }
    
    // Check if destination is an existing directory - if so, copy INTO it
    uint8_t dst_check_type;
    uint32_t dst_check_inode = find_in_dir(dst_parent, dst_name, str_len(dst_name), &dst_check_type);
    if (dst_check_inode != 0 && dst_check_type == EXT2_FT_DIR) {
        // Destination is an existing directory - copy into it with source name
        dst_parent = dst_check_inode;
        dst_name = src_name;  // Use original source filename
    }
    
    if (src_type == EXT2_FT_DIR) {
        // Check if destination directory already exists
        uint8_t dst_type;
        if (interactive && find_in_dir(dst_parent, dst_name, str_len(dst_name), &dst_type) != 0) {
            sys_puts("cp: directory '", 0xE, 0x0);
            sys_puts(dst_name, 0xE, 0x0);
            sys_puts("' already exists. Overwrite? (y/n) ", 0xE, 0x0);
            
            if (!get_confirmation()) {
                sys_puts("cp: skipped\n", 0x7, 0x0);
                return;
            }
        }
        // Recursive directory copy
        copy_directory_recursive(src_inode, dst_parent, dst_name);
    } else {
        // Copy single file with overwrite check
        int result = copy_single_file_ex(src_parent, src_name, dst_parent, dst_name, interactive);
        if (result == -1) {
            sys_puts("cp: cannot create '", 0xC, 0x0);
            sys_puts(dst, 0xC, 0x0);
            sys_puts("'\n", 0xC, 0x0);
        }
    }
}

// Work item for recursive rm
struct RmWorkItem {
    uint32_t parent_inode;
    uint32_t inode;
    char name[64];
    uint8_t file_type;
    struct RmWorkItem *next;
};

// Helper to delete directory contents recursively using heap
static bool rm_recursive(uint32_t dir_inode, uint32_t parent_inode, const char *dir_name) {
    // Build a list of all items to delete (depth-first, so we can delete in reverse)
    struct RmWorkItem *delete_list = (struct RmWorkItem *)0;
    struct RmWorkItem *queue = (struct RmWorkItem *)heap_alloc(sizeof(struct RmWorkItem));
    
    if (!queue) {
        sys_puts("rm: out of memory\n", 0xC, 0x0);
        return false;
    }
    
    queue->parent_inode = parent_inode;
    queue->inode = dir_inode;
    str_cpy(queue->name, dir_name);
    queue->file_type = EXT2_FT_DIR;
    queue->next = (struct RmWorkItem *)0;
    
    // Allocate directory buffer
    char *dir_buf = (char *)heap_alloc(4096);
    if (!dir_buf) {
        heap_free(queue);
        sys_puts("rm: out of memory\n", 0xC, 0x0);
        return false;
    }
    
    // BFS to collect all items
    while (queue != (struct RmWorkItem *)0) {
        struct RmWorkItem *current = queue;
        queue = queue->next;
        
        // Add current to delete list (prepend so directories come after their contents)
        current->next = delete_list;
        delete_list = current;
        
        // If it's a directory, read its contents
        if (current->file_type == EXT2_FT_DIR) {
            struct EXT2DriverRequest req = {
                .buf = dir_buf,
                .name = (char *)"",
                .name_len = 0,
                .parent_inode = current->inode,
                .buffer_size = 4096,
                .is_directory = true
            };
            
            if (sys_read_dir(&req) == 0) {
                uint32_t offset = 0;
                while (offset < 4096) {
                    struct DirEntry *e = (struct DirEntry *)(dir_buf + offset);
                    if (e->rec_len == 0) break;
                    
                    // Skip deleted entries
                    if (e->inode != 0) {
                        char *name = get_entry_name(e);
                        char name_buf[64];
                        int nlen = (e->name_len < 63) ? e->name_len : 63;
                        for (int i = 0; i < nlen; i++) name_buf[i] = name[i];
                        name_buf[nlen] = '\0';
                        
                        // Skip . and ..
                        if (str_cmp(name_buf, ".") != 0 && str_cmp(name_buf, "..") != 0) {
                            // Add to queue
                            struct RmWorkItem *item = (struct RmWorkItem *)heap_alloc(sizeof(struct RmWorkItem));
                            if (item) {
                                item->parent_inode = current->inode;
                                item->inode = e->inode;
                                str_cpy(item->name, name_buf);
                                item->file_type = e->file_type;
                                item->next = queue;
                                queue = item;
                            }
                        }
                    }
                    
                    offset += e->rec_len;
                }
            }
        }
    }
    
    heap_free(dir_buf);
    
    // Now delete all items (files first, then directories since list is reversed)
    bool success = true;
    while (delete_list != (struct RmWorkItem *)0) {
        struct RmWorkItem *item = delete_list;
        delete_list = delete_list->next;
        
        struct EXT2DriverRequest del_req = {
            .buf = (void *)0,
            .name = item->name,
            .name_len = (uint8_t)str_len(item->name),
            .parent_inode = item->parent_inode,
            .buffer_size = 0,
            .is_directory = (item->file_type == EXT2_FT_DIR)
        };
        
        if (sys_delete(&del_req) != 0) {
            success = false;
        }
        
        heap_free(item);
    }
    
    return success;
}

// rm - remove file or directory
static void cmd_rm(char *args) {
    if (!args || !args[0]) {
        sys_puts("rm: missing operand\n", 0xC, 0x0);
        return;
    }
    
    // Check for flags: -r (recursive), -f (force, no confirmation)
    bool recursive = false;
    bool force = false;
    
    while (args[0] == '-') {
        if (args[1] == 'r') {
            recursive = true;
            args += 2;
        } else if (args[1] == 'f') {
            force = true;
            args += 2;
        } else {
            break;
        }
        while (*args == ' ') args++;
    }
    
    uint32_t parent = current_dir_inode;
    char *name = args;
    
    int last_slash = -1;
    for (int i = 0; args[i]; i++) {
        if (args[i] == '/') last_slash = i;
    }
    
    static char path_buf[256];
    if (last_slash >= 0) {
        for (int i = 0; i < last_slash; i++) path_buf[i] = args[i];
        path_buf[last_slash] = '\0';
        uint8_t type;
        parent = resolve_path(path_buf, &type);
        if (parent == 0) {
            sys_puts("rm: cannot remove '", 0xC, 0x0);
            sys_puts(args, 0xC, 0x0);
            sys_puts("': No such file\n", 0xC, 0x0);
            return;
        }
        name = args + last_slash + 1;
    }
    
    // Check type and get inode
    uint8_t type;
    uint32_t target_inode = find_in_dir(parent, name, str_len(name), &type);
    if (target_inode == 0) {
        sys_puts("rm: cannot remove '", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts("': No such file\n", 0xC, 0x0);
        return;
    }
    
    if (type == EXT2_FT_DIR && !recursive) {
        sys_puts("rm: cannot remove '", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts("': Is a directory (use -r)\n", 0xC, 0x0);
        return;
    }
    
    // For directories, check if non-empty and ask for confirmation
    if (type == EXT2_FT_DIR && !force) {
        // Check if directory has contents
        char *check_buf = (char *)heap_alloc(4096);
        if (check_buf) {
            struct EXT2DriverRequest req = {
                .buf = check_buf,
                .name = (char *)"",
                .name_len = 0,
                .parent_inode = target_inode,
                .buffer_size = 4096,
                .is_directory = true
            };
            
            bool has_contents = false;
            if (sys_read_dir(&req) == 0) {
                uint32_t offset = 0;
                while (offset < 4096) {
                    struct DirEntry *e = (struct DirEntry *)(check_buf + offset);
                    if (e->rec_len == 0) break;
                    
                    // Skip deleted entries
                    if (e->inode != 0) {
                        char *ename = get_entry_name(e);
                        // Skip . and ..
                        bool is_dot = (e->name_len == 1 && ename[0] == '.');
                        bool is_dotdot = (e->name_len == 2 && ename[0] == '.' && ename[1] == '.');
                        if (!is_dot && !is_dotdot) {
                            has_contents = true;
                            break;
                        }
                    }
                    offset += e->rec_len;
                }
            }
            heap_free(check_buf);
            
            if (has_contents) {
                sys_puts("rm: directory '", 0xE, 0x0);
                sys_puts(name, 0xE, 0x0);
                sys_puts("' is not empty. Remove anyway? (y/n) ", 0xE, 0x0);
                
                if (!get_confirmation()) {
                    sys_puts("rm: skipped\n", 0x7, 0x0);
                    return;
                }
            }
        }
        
        // Use recursive delete
        if (!rm_recursive(target_inode, parent, name)) {
            sys_puts("rm: some files could not be removed\n", 0xC, 0x0);
        }
        return;
    }
    
    // For files or forced/empty directories, just delete directly
    if (type == EXT2_FT_DIR && recursive) {
        // Use recursive delete for directories
        if (!rm_recursive(target_inode, parent, name)) {
            sys_puts("rm: some files could not be removed\n", 0xC, 0x0);
        }
    } else {
        // Simple file delete
        struct EXT2DriverRequest req = {
            .buf = (void *)0,
            .name = name,
            .name_len = (uint8_t)str_len(name),
            .parent_inode = parent,
            .buffer_size = 0,
            .is_directory = false
        };
        
        int8_t result = sys_delete(&req);
        if (result != 0) {
            sys_puts("rm: failed to remove\n", 0xC, 0x0);
        }
    }
}

// mv - move/rename file or directory (rewritten from scratch)
static void cmd_mv(char *args) {
    if (!args || !args[0]) {
        sys_puts("mv: missing file operand\n", 0xC, 0x0);
        return;
    }
    
    // Allocate buffers on heap to avoid any static buffer issues
    char *src_path = (char *)heap_alloc(128);
    char *dst_path = (char *)heap_alloc(128);
    char *file_buf = (char *)heap_alloc(4096);
    
    if (!src_path || !dst_path || !file_buf) {
        if (src_path) heap_free(src_path);
        if (dst_path) heap_free(dst_path);
        if (file_buf) heap_free(file_buf);
        sys_puts("mv: out of memory\n", 0xC, 0x0);
        return;
    }
    
    // Clear buffers
    mem_set(src_path, 0, 128);
    mem_set(dst_path, 0, 128);
    mem_set(file_buf, 0, 4096);
    
    // Parse source and destination
    int i = 0, j = 0;
    
    // Copy source path
    while (args[i] && args[i] != ' ' && j < 127) {
        src_path[j++] = args[i++];
    }
    src_path[j] = '\0';
    
    // Skip spaces
    while (args[i] == ' ') i++;
    
    // Copy destination path
    j = 0;
    while (args[i] && args[i] != ' ' && j < 127) {
        dst_path[j++] = args[i++];
    }
    dst_path[j] = '\0';
    
    if (dst_path[0] == '\0') {
        sys_puts("mv: missing destination operand\n", 0xC, 0x0);
        heap_free(src_path);
        heap_free(dst_path);
        heap_free(file_buf);
        return;
    }
    
    // Find source parent and name
    uint32_t src_parent = current_dir_inode;
    char *src_name = src_path;
    int last_slash = -1;
    for (int k = 0; src_path[k]; k++) {
        if (src_path[k] == '/') last_slash = k;
    }
    if (last_slash >= 0) {
        src_path[last_slash] = '\0';
        uint8_t t;
        if (last_slash == 0) {
            src_parent = 1;  // Root
        } else {
            src_parent = resolve_path(src_path, &t);
        }
        src_name = src_path + last_slash + 1;
        if (src_parent == 0) {
            sys_puts("mv: cannot stat source\n", 0xC, 0x0);
            heap_free(src_path);
            heap_free(dst_path);
            heap_free(file_buf);
            return;
        }
    }
    
    // Check source exists
    uint8_t src_type;
    uint32_t src_inode = find_in_dir(src_parent, src_name, str_len(src_name), &src_type);
    if (src_inode == 0) {
        sys_puts("mv: cannot stat '", 0xC, 0x0);
        sys_puts(src_name, 0xC, 0x0);
        sys_puts("': No such file\n", 0xC, 0x0);
        heap_free(src_path);
        heap_free(dst_path);
        heap_free(file_buf);
        return;
    }
    
    // Find destination parent and name
    uint32_t dst_parent = current_dir_inode;
    char *dst_name = dst_path;
    
    // Remove trailing slash if present (e.g., "helo/" -> "helo")
    int dst_len = str_len(dst_path);
    if (dst_len > 1 && dst_path[dst_len - 1] == '/') {
        dst_path[dst_len - 1] = '\0';
        dst_len--;
    }
    
    last_slash = -1;
    for (int k = 0; dst_path[k]; k++) {
        if (dst_path[k] == '/') last_slash = k;
    }
    if (last_slash >= 0) {
        dst_path[last_slash] = '\0';
        uint8_t t;
        if (last_slash == 0) {
            dst_parent = 1;  // Root
        } else {
            dst_parent = resolve_path(dst_path, &t);
        }
        dst_name = dst_path + last_slash + 1;
        if (dst_parent == 0) {
            sys_puts("mv: invalid destination path\n", 0xC, 0x0);
            heap_free(src_path);
            heap_free(dst_path);
            heap_free(file_buf);
            return;
        }
    }
    
    // Save names before any operations (copy to heap buffer)
    char *saved_src_name = (char *)heap_alloc(64);
    char *saved_dst_name = (char *)heap_alloc(64);
    if (!saved_src_name || !saved_dst_name) {
        if (saved_src_name) heap_free(saved_src_name);
        if (saved_dst_name) heap_free(saved_dst_name);
        heap_free(src_path);
        heap_free(dst_path);
        heap_free(file_buf);
        sys_puts("mv: out of memory\n", 0xC, 0x0);
        return;
    }
    str_cpy(saved_src_name, src_name);
    str_cpy(saved_dst_name, dst_name);
    
    // Check if destination is an existing directory - if so, move INTO it
    uint8_t dst_check_type;
    uint32_t dst_check_inode = find_in_dir(dst_parent, saved_dst_name, str_len(saved_dst_name), &dst_check_type);
    if (dst_check_inode != 0 && dst_check_type == EXT2_FT_DIR) {
        // Destination is an existing directory - move into it with source name
        dst_parent = dst_check_inode;
        str_cpy(saved_dst_name, saved_src_name);  // Use original source filename
    }
    
    // Check if destination exists (after possible redirection into directory)
    uint8_t dst_type;
    if (find_in_dir(dst_parent, saved_dst_name, str_len(saved_dst_name), &dst_type) != 0) {
        sys_puts("mv: '", 0xE, 0x0);
        sys_puts(saved_dst_name, 0xE, 0x0);
        sys_puts("' exists. Overwrite? (y/n) ", 0xE, 0x0);
        if (!get_confirmation()) {
            heap_free(src_path);
            heap_free(dst_path);
            heap_free(file_buf);
            heap_free(saved_src_name);
            heap_free(saved_dst_name);
            return;
        }
        // Delete existing
        struct EXT2DriverRequest del_req = {
            .buf = (void *)0,
            .name = saved_dst_name,
            .name_len = (uint8_t)str_len(saved_dst_name),
            .parent_inode = dst_parent,
            .buffer_size = 0,
            .is_directory = (dst_type == EXT2_FT_DIR)
        };
        sys_delete(&del_req);
    }
    
    // Handle directories vs files
    if (src_type == EXT2_FT_DIR) {
        // For directories, use recursive copy then delete
        copy_directory_recursive(src_inode, dst_parent, saved_dst_name);
        
        // Verify and delete source
        if (find_in_dir(dst_parent, saved_dst_name, str_len(saved_dst_name), &dst_type) != 0) {
            rm_recursive(src_inode, src_parent, saved_src_name);
        }
    } else {
        // For files: read, write, delete
        struct EXT2DriverRequest read_req = {
            .buf = file_buf,
            .name = saved_src_name,
            .name_len = (uint8_t)str_len(saved_src_name),
            .parent_inode = src_parent,
            .buffer_size = 4096,
            .is_directory = false
        };
        
        if (sys_read(&read_req) != 0) {
            sys_puts("mv: cannot read source file\n", 0xC, 0x0);
            heap_free(src_path);
            heap_free(dst_path);
            heap_free(file_buf);
            heap_free(saved_src_name);
            heap_free(saved_dst_name);
            return;
        }
        
        // Find actual file size (minimum 1 to avoid creating a directory)
        uint32_t file_size = 1;  // At least 1 byte for empty files
        for (uint32_t k = 0; k < 4096; k++) {
            if (file_buf[k] == '\0') break;
            file_size = k + 1;
        }
        
        // Write to destination
        struct EXT2DriverRequest write_req = {
            .buf = file_buf,
            .name = saved_dst_name,
            .name_len = (uint8_t)str_len(saved_dst_name),
            .parent_inode = dst_parent,
            .buffer_size = file_size,
            .is_directory = false
        };
        
        if (sys_write(&write_req) != 0) {
            sys_puts("mv: cannot write destination\n", 0xC, 0x0);
            heap_free(src_path);
            heap_free(dst_path);
            heap_free(file_buf);
            heap_free(saved_src_name);
            heap_free(saved_dst_name);
            return;
        }
        
        // Verify destination was created before deleting source
        if (find_in_dir(dst_parent, saved_dst_name, str_len(saved_dst_name), &dst_type) != 0) {
            // Delete source
            struct EXT2DriverRequest del_req = {
                .buf = (void *)0,
                .name = saved_src_name,
                .name_len = (uint8_t)str_len(saved_src_name),
                .parent_inode = src_parent,
                .buffer_size = 0,
                .is_directory = false
            };
            sys_delete(&del_req);
        } else {
            sys_puts("mv: write succeeded but file not found\n", 0xC, 0x0);
        }
    }
    
    // Clean up
    heap_free(src_path);
    heap_free(dst_path);
    heap_free(file_buf);
    heap_free(saved_src_name);
    heap_free(saved_dst_name);
}

// find - recursive search for files using heap allocation
// Work item for iterative traversal
struct FindWorkItem {
    uint32_t inode;
    char path[128];
    struct FindWorkItem *next;
};

static void cmd_find(char *args) {
    char *search_dir = (char *)".";
    char *search_name = (char *)0;
    char type_filter = 0;  // 0 = all, 'd' = directories, 'f' = files
    
    if (args && args[0]) {
        search_dir = args;
        // Look for flags
        for (int i = 0; args[i]; i++) {
            if (args[i] == ' ' && args[i+1] == '-') {
                if (args[i+2] == 'n' && args[i+3] == 'a') {
                    // -name flag
                    args[i] = '\0';
                    int j = i + 1;
                    while (args[j] && args[j] != ' ') j++;
                    while (args[j] == ' ') j++;
                    search_name = args + j;
                    // Check if there's another flag after
                    for (int k = 0; search_name[k]; k++) {
                        if (search_name[k] == ' ' && search_name[k+1] == '-') {
                            search_name[k] = '\0';
                            break;
                        }
                    }
                } else if (args[i+2] == 't' && args[i+3] == 'y') {
                    // -type flag
                    args[i] = '\0';
                    int j = i + 1;
                    while (args[j] && args[j] != ' ') j++;
                    while (args[j] == ' ') j++;
                    if (args[j] == 'd') type_filter = 'd';
                    else if (args[j] == 'f') type_filter = 'f';
                }
            }
        }
    }
    
    // Resolve starting directory
    uint8_t type;
    uint32_t start_inode = resolve_path(search_dir, &type);
    if (start_inode == 0 || type != EXT2_FT_DIR) {
        sys_puts("find: '", 0xC, 0x0);
        sys_puts(search_dir, 0xC, 0x0);
        sys_puts("': No such directory\n", 0xC, 0x0);
        return;
    }
    
    // Print starting directory (only if matching type filter)
    if (type_filter == 0 || type_filter == 'd') {
        sys_puts(search_dir, 0xB, 0x0);
        sys_puts("/\n", 0xB, 0x0);
    }
    
    // Create work queue using heap
    struct FindWorkItem *queue = (struct FindWorkItem *)heap_alloc(sizeof(struct FindWorkItem));
    if (!queue) {
        sys_puts("find: out of memory\n", 0xC, 0x0);
        return;
    }
    queue->inode = start_inode;
    str_cpy(queue->path, search_dir);
    queue->next = (struct FindWorkItem *)0;
    
    // Allocate directory buffer on heap
    char *dir_buf = (char *)heap_alloc(4096);
    if (!dir_buf) {
        heap_free(queue);
        sys_puts("find: out of memory\n", 0xC, 0x0);
        return;
    }
    
    // Process queue iteratively (BFS)
    while (queue != (struct FindWorkItem *)0) {
        // Pop from queue
        struct FindWorkItem *current = queue;
        queue = queue->next;
        
        // Read directory
        struct EXT2DriverRequest req = {
            .buf = dir_buf,
            .name = (char *)"",
            .name_len = 0,
            .parent_inode = current->inode,
            .buffer_size = 4096,
            .is_directory = true
        };
        
        if (sys_read_dir(&req) == 0) {
            uint32_t offset = 0;
            while (offset < 4096) {
                struct DirEntry *e = (struct DirEntry *)(dir_buf + offset);
                if (e->rec_len == 0) break;
                
                // Skip deleted entries
                if (e->inode != 0) {
                    char *name = get_entry_name(e);
                    char name_buf[64];
                    int nlen = (e->name_len < 63) ? e->name_len : 63;
                    for (int i = 0; i < nlen; i++) name_buf[i] = name[i];
                    name_buf[nlen] = '\0';
                    
                    // Skip . and ..
                    if (str_cmp(name_buf, ".") != 0 && str_cmp(name_buf, "..") != 0) {
                        // Build full path
                        char full_path[128];
                        int plen = str_len(current->path);
                        if (plen > 100) plen = 100;
                        for (int i = 0; i < plen; i++) full_path[i] = current->path[i];
                        int pos = plen;
                        if (pos > 0 && full_path[pos-1] != '/') full_path[pos++] = '/';
                        for (int i = 0; name_buf[i] && pos < 126; i++) full_path[pos++] = name_buf[i];
                        full_path[pos] = '\0';
                        
                        // Check type filter
                        bool type_match = true;
                        if (type_filter == 'd' && e->file_type != EXT2_FT_DIR) type_match = false;
                        if (type_filter == 'f' && e->file_type == EXT2_FT_DIR) type_match = false;
                        
                        // Check pattern match
                        bool name_match = true;
                        if (search_name && search_name[0]) {
                            name_match = false;
                            int name_len = str_len(name_buf);
                            int pattern_len = str_len(search_name);
                            for (int i = 0; i <= name_len - pattern_len; i++) {
                                if (str_ncmp(name_buf + i, search_name, pattern_len) == 0) {
                                    name_match = true;
                                    break;
                                }
                            }
                        }
                        
                        if (type_match && name_match) {
                            sys_puts(full_path, 0xF, 0x0);
                            if (e->file_type == EXT2_FT_DIR) sys_puts("/", 0xB, 0x0);
                            sys_puts("\n", 0xF, 0x0);
                        }
                        
                        // Add subdirectories to queue (always, regardless of filter)
                        if (e->file_type == EXT2_FT_DIR) {
                            struct FindWorkItem *new_item = (struct FindWorkItem *)heap_alloc(sizeof(struct FindWorkItem));
                            if (new_item) {
                                new_item->inode = e->inode;
                                str_cpy(new_item->path, full_path);
                                new_item->next = queue;
                                queue = new_item;
                            }
                        }
                    }
                }
                
                offset += e->rec_len;
            }
        }
        
        heap_free(current);
    }
    
    heap_free(dir_buf);
}

// grep - search for pattern in file(s)
static void cmd_grep(char *args) {
    if (!args || !args[0]) {
        sys_puts("grep: missing pattern\n", 0xC, 0x0);
        sys_puts("Usage: grep PATTERN [FILE]\n", 0x7, 0x0);
        return;
    }
    
    // Check for -i flag (case insensitive)
    bool case_insensitive = false;
    bool show_line_numbers = false;
    
    while (args[0] == '-') {
        if (args[1] == 'i') {
            case_insensitive = true;
            args += 2;
            while (*args == ' ') args++;
        } else if (args[1] == 'n') {
            show_line_numbers = true;
            args += 2;
            while (*args == ' ') args++;
        } else {
            break;
        }
    }
    
    // Parse pattern and filename
    char *pattern = args;
    char *filename = (char *)0;
    
    // Handle quoted pattern
    if (pattern[0] == '"') {
        pattern++;
        for (int i = 0; args[i]; i++) {
            if (args[i] == '"' && i > 0) {
                args[i] = '\0';
                filename = args + i + 1;
                while (*filename == ' ') filename++;
                break;
            }
        }
    } else {
        // Find space separator
        for (int i = 0; args[i]; i++) {
            if (args[i] == ' ') {
                args[i] = '\0';
                filename = args + i + 1;
                while (*filename == ' ') filename++;
                break;
            }
        }
    }
    
    if (!filename || !filename[0]) {
        sys_puts("grep: missing file operand\n", 0xC, 0x0);
        return;
    }
    
    // Resolve file path
    uint32_t parent = current_dir_inode;
    char *name = filename;
    
    int last_slash = -1;
    for (int i = 0; filename[i]; i++) {
        if (filename[i] == '/') last_slash = i;
    }
    
    static char path_buf[256];
    if (last_slash >= 0) {
        for (int i = 0; i < last_slash; i++) path_buf[i] = filename[i];
        path_buf[last_slash] = '\0';
        uint8_t type;
        parent = resolve_path(path_buf, &type);
        if (parent == 0) {
            sys_puts("grep: ", 0xC, 0x0);
            sys_puts(filename, 0xC, 0x0);
            sys_puts(": No such file\n", 0xC, 0x0);
            return;
        }
        name = filename + last_slash + 1;
    }
    
    // Check if it's a directory
    uint8_t type;
    if (find_in_dir(parent, name, str_len(name), &type) == 0) {
        sys_puts("grep: ", 0xC, 0x0);
        sys_puts(filename, 0xC, 0x0);
        sys_puts(": No such file\n", 0xC, 0x0);
        return;
    }
    
    if (type == EXT2_FT_DIR) {
        sys_puts("grep: ", 0xC, 0x0);
        sys_puts(filename, 0xC, 0x0);
        sys_puts(": Is a directory\n", 0xC, 0x0);
        return;
    }
    
    // Read file
    static char file_buf[4096];
    mem_set(file_buf, 0, sizeof(file_buf));
    
    struct EXT2DriverRequest req = {
        .buf = file_buf,
        .name = name,
        .name_len = (uint8_t)str_len(name),
        .parent_inode = parent,
        .buffer_size = sizeof(file_buf) - 1,
        .is_directory = false
    };
    
    if (sys_read(&req) != 0) {
        sys_puts("grep: ", 0xC, 0x0);
        sys_puts(filename, 0xC, 0x0);
        sys_puts(": Cannot read file\n", 0xC, 0x0);
        return;
    }
    
    int pattern_len = str_len(pattern);
    int line_num = 1;
    char *line_start = file_buf;
    
    // Process file line by line
    for (int i = 0; file_buf[i]; i++) {
        if (file_buf[i] == '\n' || file_buf[i + 1] == '\0') {
            // End of line
            int line_len = (file_buf[i] == '\n') ? (int)(&file_buf[i] - line_start) : (int)(&file_buf[i] - line_start + 1);
            
            // Search for pattern in this line
            bool found = false;
            for (int j = 0; j <= line_len - pattern_len; j++) {
                bool match = true;
                for (int k = 0; k < pattern_len; k++) {
                    char c1 = line_start[j + k];
                    char c2 = pattern[k];
                    if (case_insensitive) {
                        if (c1 >= 'A' && c1 <= 'Z') c1 += 32;
                        if (c2 >= 'A' && c2 <= 'Z') c2 += 32;
                    }
                    if (c1 != c2) {
                        match = false;
                        break;
                    }
                }
                if (match) {
                    found = true;
                    break;
                }
            }
            
            if (found) {
                // Print line number if requested
                if (show_line_numbers) {
                    print_num(line_num, 0xE, 0x0);
                    sys_puts(":", 0x7, 0x0);
                }
                
                // Print line with highlighted pattern
                for (int j = 0; j < line_len; j++) {
                    // Check if pattern starts here
                    bool at_pattern = false;
                    if (j <= line_len - pattern_len) {
                        at_pattern = true;
                        for (int k = 0; k < pattern_len; k++) {
                            char c1 = line_start[j + k];
                            char c2 = pattern[k];
                            if (case_insensitive) {
                                if (c1 >= 'A' && c1 <= 'Z') c1 += 32;
                                if (c2 >= 'A' && c2 <= 'Z') c2 += 32;
                            }
                            if (c1 != c2) {
                                at_pattern = false;
                                break;
                            }
                        }
                    }
                    
                    if (at_pattern) {
                        // Print pattern in red/highlight
                        for (int k = 0; k < pattern_len; k++) {
                            char ch = line_start[j + k];
                            sys_putchar(ch, 0xC, 0x0);  // Red for match
                        }
                        j += pattern_len - 1;
                    } else {
                        sys_putchar(line_start[j], 0xF, 0x0);
                    }
                }
                sys_puts("\n", 0xF, 0x0);
            }
            
            line_num++;
            line_start = &file_buf[i + 1];
        }
    }
}

// whereis - recursively locate a file using heap allocation
struct WhereisWorkItem {
    uint32_t inode;
    char path[64];
    struct WhereisWorkItem *next;
};

static void cmd_whereis(char *args) {
    if (!args || !args[0]) {
        sys_puts("whereis: missing argument\n", 0xC, 0x0);
        return;
    }
    
    sys_puts(args, 0xE, 0x0);
    sys_puts(":\n", 0xE, 0x0);
    
    int found = 0;
    int target_len = str_len(args);
    
    // Create work queue starting from root
    struct WhereisWorkItem *queue = (struct WhereisWorkItem *)heap_alloc(sizeof(struct WhereisWorkItem));
    if (!queue) {
        sys_puts("  out of memory\n", 0xC, 0x0);
        return;
    }
    queue->inode = 1;  // Start from root
    queue->path[0] = '\0';
    queue->next = (struct WhereisWorkItem *)0;
    
    // Allocate directory buffer
    char *dir_buf = (char *)heap_alloc(4096);
    if (!dir_buf) {
        heap_free(queue);
        sys_puts("  out of memory\n", 0xC, 0x0);
        return;
    }
    
    // Process queue iteratively
    while (queue != (struct WhereisWorkItem *)0) {
        struct WhereisWorkItem *current = queue;
        queue = queue->next;
        
        struct EXT2DriverRequest req = {
            .buf = dir_buf,
            .name = (char *)"",
            .name_len = 0,
            .parent_inode = current->inode,
            .buffer_size = 4096,
            .is_directory = true
        };
        
        if (sys_read_dir(&req) == 0) {
            uint32_t offset = 0;
            while (offset < 4096) {
                struct DirEntry *e = (struct DirEntry *)(dir_buf + offset);
                if (e->rec_len == 0) break;
                
                // Skip deleted entries
                if (e->inode != 0) {
                    char *name = get_entry_name(e);
                    char name_buf[64];
                    int nlen = (e->name_len < 63) ? e->name_len : 63;
                    for (int i = 0; i < nlen; i++) name_buf[i] = name[i];
                    name_buf[nlen] = '\0';
                    
                    // Skip . and ..
                    if (str_cmp(name_buf, ".") != 0 && str_cmp(name_buf, "..") != 0) {
                        // Build path
                        char full_path[64];
                        int plen = str_len(current->path);
                        if (plen > 40) plen = 40;
                        for (int i = 0; i < plen; i++) full_path[i] = current->path[i];
                        int pos = plen;
                        full_path[pos++] = '/';
                        for (int i = 0; name_buf[i] && pos < 62; i++) full_path[pos++] = name_buf[i];
                        full_path[pos] = '\0';
                        
                        // Check for match (exact or substring)
                        bool match = false;
                        if (str_cmp(name_buf, args) == 0) {
                            match = true;
                        } else {
                            int name_len = str_len(name_buf);
                            for (int i = 0; i <= name_len - target_len; i++) {
                                if (str_ncmp(name_buf + i, args, target_len) == 0) {
                                    match = true;
                                    break;
                                }
                            }
                        }
                        
                        if (match) {
                            sys_puts("  ", 0xF, 0x0);
                            sys_puts(full_path, 0xF, 0x0);
                            if (e->file_type == EXT2_FT_DIR) sys_puts("/", 0xB, 0x0);
                            sys_puts("\n", 0xF, 0x0);
                            found++;
                        }
                        
                        // Add subdirectories to queue
                        if (e->file_type == EXT2_FT_DIR) {
                            struct WhereisWorkItem *new_item = (struct WhereisWorkItem *)heap_alloc(sizeof(struct WhereisWorkItem));
                            if (new_item) {
                                new_item->inode = e->inode;
                                str_cpy(new_item->path, full_path);
                                new_item->next = queue;
                                queue = new_item;
                            }
                        }
                    }
                }
                
                offset += e->rec_len;
            }
        }
        
        heap_free(current);
    }
    
    heap_free(dir_buf);
    
    if (found == 0) {
        sys_puts("  (not found)\n", 0xC, 0x0);
    } else {
        sys_puts("  ", 0x7, 0x0);
        print_num(found, 0x7, 0x0);
        sys_puts(" match(es) found\n", 0x7, 0x0);
    }
}

// ps - list processes
static void cmd_ps(void) {
    static char ps_buf[1024];
    mem_set(ps_buf, 0, sizeof(ps_buf));
    
    sys_puts("PID\tSTATE\t\tNAME\n", 0xE, 0x0);
    sys_puts("---\t-----\t\t----\n", 0x7, 0x0);
    
    int32_t len = sys_ps(ps_buf, sizeof(ps_buf));
    if (len > 0) {
        sys_puts(ps_buf, 0xF, 0x0);
    }
}

// kill - terminate a process
static void cmd_kill(char *args) {
    if (!args || !args[0]) {
        sys_puts("kill: missing PID\n", 0xC, 0x0);
        return;
    }
    
    // Parse PID
    uint32_t pid = 0;
    for (int i = 0; args[i] >= '0' && args[i] <= '9'; i++) {
        pid = pid * 10 + (args[i] - '0');
    }
    
    if (pid == 0) {
        sys_puts("kill: invalid PID\n", 0xC, 0x0);
        return;
    }
    
    if (pid == 1) {
        sys_puts("kill: cannot kill shell (PID 1)\n", 0xC, 0x0);
        return;
    }
    
    int32_t result = sys_kill(pid);
    if (result != 0) {
        sys_puts("kill: failed to kill process ", 0xC, 0x0);
        print_num(pid, 0xC, 0x0);
        sys_puts("\n", 0xC, 0x0);
    }
}

// exec - execute a program
static void cmd_exec(char *args) {
    if (!args || !args[0]) {
        sys_puts("exec: missing program name\n", 0xC, 0x0);
        return;
    }
    
    // Check if file exists
    uint8_t type;
    uint32_t inode = find_in_dir(current_dir_inode, args, str_len(args), &type);
    
    if (inode == 0) {
        // Try root directory
        inode = find_in_dir(1, args, str_len(args), &type);
    }
    
    if (inode == 0) {
        sys_puts("exec: '", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts("': not found\n", 0xC, 0x0);
        return;
    }
    
    if (type == EXT2_FT_DIR) {
        sys_puts("exec: '", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts("': is a directory\n", 0xC, 0x0);
        return;
    }
    
    // Create new process
    struct EXT2DriverRequest req = {
        .buf = (void *)0,
        .name = args,
        .name_len = (uint8_t)str_len(args),
        .parent_inode = (inode == find_in_dir(current_dir_inode, args, str_len(args), &type)) ? current_dir_inode : 1,
        .buffer_size = 0,
        .is_directory = false
    };
    
    uint32_t new_pid = sys_exec(&req);
    if (new_pid != 0) {
        sys_puts("[Process started: PID ", 0xA, 0x0);
        print_num(new_pid, 0xA, 0x0);
        sys_puts("]\n", 0xA, 0x0);
    } else {
        sys_puts("exec: failed to start process\n", 0xC, 0x0);
    }
}

// clock - show system uptime
static void cmd_clock(void) {
    uint32_t ticks = sys_get_tick();
    uint32_t seconds = ticks / 100;  // 100 Hz timer
    uint32_t minutes = seconds / 60;
    seconds = seconds % 60;
    uint32_t hours = minutes / 60;
    minutes = minutes % 60;
    
    sys_puts("System uptime: ", 0xF, 0x0);
    print_num(hours, 0xE, 0x0);
    sys_puts(":", 0xF, 0x0);
    if (minutes < 10) sys_puts("0", 0xE, 0x0);
    print_num(minutes, 0xE, 0x0);
    sys_puts(":", 0xF, 0x0);
    if (seconds < 10) sys_puts("0", 0xE, 0x0);
    print_num(seconds, 0xE, 0x0);
    sys_puts(" (", 0xF, 0x0);
    print_num(ticks, 0x7, 0x0);
    sys_puts(" ticks)\n", 0x7, 0x0);
}

// pwd - print working directory
static void cmd_pwd(void) {
    sys_puts(current_path, 0xF, 0x0);
    sys_puts("\n", 0xF, 0x0);
}

// touch - create empty file or update timestamp
static void cmd_touch(char *args) {
    if (!args || !args[0]) {
        sys_puts("touch: missing file operand\n", 0xC, 0x0);
        return;
    }
    
    // Check if already exists
    if (find_in_dir(current_dir_inode, args, str_len(args), (uint8_t *)0) != 0) {
        // File exists - in a real system we'd update timestamp
        // For now, just silently succeed
        return;
    }
    
    // Create empty file
    static char empty_content[1] = {'\0'};
    struct EXT2DriverRequest req = {
        .buf = empty_content,
        .name = args,
        .name_len = (uint8_t)str_len(args),
        .parent_inode = current_dir_inode,
        .buffer_size = 1,
        .is_directory = false
    };
    
    if (sys_write(&req) != 0) {
        sys_puts("touch: cannot create '", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts("'\n", 0xC, 0x0);
    }
}

// echo - display text or write to file
static void cmd_echo(char *args) {
    if (!args || !args[0]) {
        sys_puts("\n", 0xF, 0x0);
        return;
    }
    
    // Check for redirection (echo "text" > file)
    char *text = args;
    char *filename = (char *)0;
    bool append = false;
    
    // Find > or >> operator
    for (int i = 0; args[i]; i++) {
        if (args[i] == '>') {
            args[i] = '\0';  // Terminate text
            
            // Check for >> (append mode)
            if (args[i+1] == '>') {
                append = true;
                filename = args + i + 2;
            } else {
                filename = args + i + 1;
            }
            
            // Skip whitespace
            while (*filename == ' ') filename++;
            
            // Trim trailing whitespace from text
            int len = str_len(text);
            while (len > 0 && text[len-1] == ' ') {
                text[--len] = '\0';
            }
            break;
        }
    }
    
    // Handle quoted strings - remove quotes
    if (text[0] == '"') {
        text++;
        int len = str_len(text);
        if (len > 0 && text[len-1] == '"') {
            text[len-1] = '\0';
        }
    }
    
    if (filename && filename[0]) {
        // Write to file
        static char file_buf[4096];
        int content_len = str_len(text);
        int offset = 0;
        
        // If appending, read existing content first
        if (append) {
            mem_set(file_buf, 0, sizeof(file_buf));
            struct EXT2DriverRequest read_req = {
                .buf = file_buf,
                .name = filename,
                .name_len = (uint8_t)str_len(filename),
                .parent_inode = current_dir_inode,
                .buffer_size = sizeof(file_buf) - content_len - 2,
                .is_directory = false
            };
            if (sys_read(&read_req) == 0) {
                offset = str_len(file_buf);
            }
        } else {
            mem_set(file_buf, 0, sizeof(file_buf));
        }
        
        // Copy new content
        for (int i = 0; text[i] && (offset + i) < (int)sizeof(file_buf) - 2; i++) {
            file_buf[offset + i] = text[i];
        }
        int total_len = offset + content_len;
        
        // Add newline
        file_buf[total_len++] = '\n';
        file_buf[total_len] = '\0';
        
        // Delete existing file if not appending (to overwrite)
        if (!append) {
            uint8_t type;
            if (find_in_dir(current_dir_inode, filename, str_len(filename), &type) != 0) {
                struct EXT2DriverRequest del_req = {
                    .buf = (void *)0,
                    .name = filename,
                    .name_len = (uint8_t)str_len(filename),
                    .parent_inode = current_dir_inode,
                    .buffer_size = 0,
                    .is_directory = false
                };
                sys_delete(&del_req);
            }
        } else {
            // For append, also delete and rewrite
            uint8_t type;
            if (find_in_dir(current_dir_inode, filename, str_len(filename), &type) != 0) {
                struct EXT2DriverRequest del_req = {
                    .buf = (void *)0,
                    .name = filename,
                    .name_len = (uint8_t)str_len(filename),
                    .parent_inode = current_dir_inode,
                    .buffer_size = 0,
                    .is_directory = false
                };
                sys_delete(&del_req);
            }
        }
        
        // Write new file
        struct EXT2DriverRequest write_req = {
            .buf = file_buf,
            .name = filename,
            .name_len = (uint8_t)str_len(filename),
            .parent_inode = current_dir_inode,
            .buffer_size = (uint32_t)total_len,
            .is_directory = false
        };
        
        if (sys_write(&write_req) != 0) {
            sys_puts("echo: cannot write to '", 0xC, 0x0);
            sys_puts(filename, 0xC, 0x0);
            sys_puts("'\n", 0xC, 0x0);
        }
    } else {
        // Just print to screen
        sys_puts(text, 0xF, 0x0);
        sys_puts("\n", 0xF, 0x0);
    }
}

// man - display manual pages
static void cmd_man(char *args) {
    if (!args || !args[0]) {
        sys_puts("What manual page do you want?\n", 0xE, 0x0);
        sys_puts("Usage: man <command>\n", 0x7, 0x0);
        return;
    }
    
    sys_puts("\n", 0xF, 0x0);
    
    if (str_cmp(args, "cd") == 0) {
        sys_puts("CD(1)", 0xE, 0x0);
        sys_puts("                       Osaka Shell Manual                       ", 0x7, 0x0);
        sys_puts("CD(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       cd - change the working directory\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       cd [DIRECTORY]\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Change the current working directory to DIRECTORY.\n", 0xF, 0x0);
        sys_puts("       If no DIRECTORY is given, changes to root (/).\n\n", 0xF, 0x0);
        sys_puts("       The path may be absolute (starting with /) or relative.\n", 0xF, 0x0);
        sys_puts("       Use '..' to go to parent directory.\n", 0xF, 0x0);
        sys_puts("       Use '.' to refer to current directory.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       cd           # Go to root directory\n", 0x7, 0x0);
        sys_puts("       cd /home     # Go to /home\n", 0x7, 0x0);
        sys_puts("       cd ..        # Go to parent directory\n", 0x7, 0x0);
        sys_puts("       cd ../..     # Go up two levels\n", 0x7, 0x0);
        sys_puts("       cd foo/bar   # Go to foo/bar relative to current dir\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "ls") == 0) {
        sys_puts("LS(1)", 0xE, 0x0);
        sys_puts("                       Osaka Shell Manual                       ", 0x7, 0x0);
        sys_puts("LS(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       ls - list directory contents\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       ls [DIRECTORY]\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       List information about files in DIRECTORY.\n", 0xF, 0x0);
        sys_puts("       If no DIRECTORY is given, lists current directory.\n\n", 0xF, 0x0);
        sys_puts("       Directories are shown in ", 0xF, 0x0);
        sys_puts("cyan", 0xB, 0x0);
        sys_puts(" with a trailing /\n", 0xF, 0x0);
        sys_puts("       Regular files are shown in white.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       ls           # List current directory\n", 0x7, 0x0);
        sys_puts("       ls /         # List root directory\n", 0x7, 0x0);
        sys_puts("       ls subdir    # List contents of subdir\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "mkdir") == 0) {
        sys_puts("MKDIR(1)", 0xE, 0x0);
        sys_puts("                    Osaka Shell Manual                    ", 0x7, 0x0);
        sys_puts("MKDIR(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       mkdir - make directories\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       mkdir [-p] DIRECTORY\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Create the DIRECTORY if it does not already exist.\n", 0xF, 0x0);
        sys_puts("       Supports creating nested directories with paths.\n\n", 0xF, 0x0);
        sys_puts("OPTIONS\n", 0xB, 0x0);
        sys_puts("       -p     Create parent directories as needed\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       mkdir test       # Create 'test' in current dir\n", 0x7, 0x0);
        sys_puts("       mkdir a/b/c      # Create nested directories\n", 0x7, 0x0);
        sys_puts("       mkdir /foo/bar   # Create with absolute path\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "cat") == 0) {
        sys_puts("CAT(1)", 0xE, 0x0);
        sys_puts("                      Osaka Shell Manual                      ", 0x7, 0x0);
        sys_puts("CAT(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       cat - concatenate and display files\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       cat FILE\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Display the contents of FILE to standard output.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       cat readme.txt    # Display contents of readme.txt\n", 0x7, 0x0);
        sys_puts("       cat /etc/config   # Display file with absolute path\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "cp") == 0) {
        sys_puts("CP(1)", 0xE, 0x0);
        sys_puts("                       Osaka Shell Manual                       ", 0x7, 0x0);
        sys_puts("CP(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       cp - copy files and directories\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       cp [-r] [-i] [-f] SOURCE DEST\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Copy SOURCE file or directory to DEST.\n", 0xF, 0x0);
        sys_puts("       Prompts for confirmation if DEST already exists.\n\n", 0xF, 0x0);
        sys_puts("OPTIONS\n", 0xB, 0x0);
        sys_puts("       -r     Copy directories recursively\n", 0xF, 0x0);
        sys_puts("       -i     Interactive: prompt before overwrite (default)\n", 0xF, 0x0);
        sys_puts("       -f     Force: overwrite without prompting\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       cp file1 file2         # Copy (prompts if exists)\n", 0x7, 0x0);
        sys_puts("       cp -f file1 file2      # Force overwrite\n", 0x7, 0x0);
        sys_puts("       cp -r dir1 dir2        # Copy directory recursively\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "mv") == 0) {
        sys_puts("MV(1)", 0xE, 0x0);
        sys_puts("                       Osaka Shell Manual                       ", 0x7, 0x0);
        sys_puts("MV(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       mv - move or rename files and directories\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       mv SOURCE DEST\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Move SOURCE to DEST, or rename SOURCE to DEST.\n", 0xF, 0x0);
        sys_puts("       Works with both files and directories.\n", 0xF, 0x0);
        sys_puts("       Prompts for confirmation if DEST exists.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       mv old.txt new.txt    # Rename file\n", 0x7, 0x0);
        sys_puts("       mv file /dir/file     # Move to different directory\n", 0x7, 0x0);
        sys_puts("       mv mydir newdir       # Rename directory\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "rm") == 0) {
        sys_puts("RM(1)", 0xE, 0x0);
        sys_puts("                       Osaka Shell Manual                       ", 0x7, 0x0);
        sys_puts("RM(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       rm - remove files or directories\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       rm [-r] [-f] FILE\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Remove (delete) FILE or DIRECTORY.\n", 0xF, 0x0);
        sys_puts("       Prompts before removing non-empty directories.\n\n", 0xF, 0x0);
        sys_puts("OPTIONS\n", 0xB, 0x0);
        sys_puts("       -r     Remove directories and their contents recursively\n", 0xF, 0x0);
        sys_puts("       -f     Force: don't prompt for confirmation\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       rm file.txt     # Remove a file\n", 0x7, 0x0);
        sys_puts("       rm -r mydir     # Remove directory (prompts if not empty)\n", 0x7, 0x0);
        sys_puts("       rm -rf mydir    # Force remove without confirmation\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "find") == 0) {
        sys_puts("FIND(1)", 0xE, 0x0);
        sys_puts("                     Osaka Shell Manual                     ", 0x7, 0x0);
        sys_puts("FIND(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       find - search for files/directories recursively\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       find DIR [-name PAT] [-type d|f]\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Search recursively in DIR for files/directories.\n\n", 0xF, 0x0);
        sys_puts("OPTIONS\n", 0xB, 0x0);
        sys_puts("       -name PAT   Match names containing PAT\n", 0xF, 0x0);
        sys_puts("       -type d     Find only directories\n", 0xF, 0x0);
        sys_puts("       -type f     Find only files\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       find .              # List all recursively\n", 0x7, 0x0);
        sys_puts("       find / -type d      # Find all directories\n", 0x7, 0x0);
        sys_puts("       find . -name txt    # Find names containing 'txt'\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "grep") == 0) {
        sys_puts("GREP(1)", 0xE, 0x0);
        sys_puts("                     Osaka Shell Manual                     ", 0x7, 0x0);
        sys_puts("GREP(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       grep - search for patterns in files\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       grep [-i] [-n] PATTERN FILE\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Search for PATTERN in FILE and print matching lines.\n", 0xF, 0x0);
        sys_puts("       Matching text is highlighted in red.\n\n", 0xF, 0x0);
        sys_puts("OPTIONS\n", 0xB, 0x0);
        sys_puts("       -i     Case insensitive search\n", 0xF, 0x0);
        sys_puts("       -n     Show line numbers\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       grep hello file.txt      # Find 'hello' in file.txt\n", 0x7, 0x0);
        sys_puts("       grep -i HELLO file.txt   # Case insensitive search\n", 0x7, 0x0);
        sys_puts("       grep -n error log.txt    # Show line numbers\n", 0x7, 0x0);
        sys_puts("       grep \"two words\" file    # Search for phrase\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "whereis") == 0) {
        sys_puts("WHEREIS(1)", 0xE, 0x0);
        sys_puts("                  Osaka Shell Manual                  ", 0x7, 0x0);
        sys_puts("WHEREIS(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       whereis - locate a file\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       whereis NAME\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Locate NAME in root and current directory.\n", 0xF, 0x0);
        sys_puts("       Prints the full path if found.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       whereis shell    # Find 'shell' file\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "pwd") == 0) {
        sys_puts("PWD(1)", 0xE, 0x0);
        sys_puts("                      Osaka Shell Manual                      ", 0x7, 0x0);
        sys_puts("PWD(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       pwd - print working directory\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       pwd\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Print the absolute path of the current working directory.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       pwd    # Output: /home/user (for example)\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "ps") == 0) {
        sys_puts("PS(1)", 0xE, 0x0);
        sys_puts("                       Osaka Shell Manual                       ", 0x7, 0x0);
        sys_puts("PS(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       ps - report process status\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       ps\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Display information about active processes.\n", 0xF, 0x0);
        sys_puts("       Shows PID, STATE, and NAME for each process.\n\n", 0xF, 0x0);
        sys_puts("       Process states:\n", 0xF, 0x0);
        sys_puts("       READY    - Ready to run, waiting for CPU\n", 0x7, 0x0);
        sys_puts("       RUNNING  - Currently executing\n", 0x7, 0x0);
        sys_puts("       BLOCKED  - Waiting for I/O or event\n", 0x7, 0x0);
        sys_puts("       TERM     - Terminated, pending cleanup\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "kill") == 0) {
        sys_puts("KILL(1)", 0xE, 0x0);
        sys_puts("                     Osaka Shell Manual                     ", 0x7, 0x0);
        sys_puts("KILL(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       kill - terminate a process\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       kill PID\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Terminate the process with the specified PID.\n", 0xF, 0x0);
        sys_puts("       Cannot kill the shell process (PID 1).\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       kill 2    # Terminate process with PID 2\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "exec") == 0) {
        sys_puts("EXEC(1)", 0xE, 0x0);
        sys_puts("                     Osaka Shell Manual                     ", 0x7, 0x0);
        sys_puts("EXEC(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       exec - execute a program\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       exec PROGRAM\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Execute PROGRAM as a new process.\n", 0xF, 0x0);
        sys_puts("       The program must be a valid executable file.\n", 0xF, 0x0);
        sys_puts("       Returns the PID of the new process.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       exec myprogram    # Run 'myprogram'\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "clock") == 0) {
        sys_puts("CLOCK(1)", 0xE, 0x0);
        sys_puts("                    Osaka Shell Manual                    ", 0x7, 0x0);
        sys_puts("CLOCK(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       clock - display system uptime\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       clock\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Display the system uptime in HH:MM:SS format.\n", 0xF, 0x0);
        sys_puts("       Also shows total tick count (100 ticks = 1 second).\n\n", 0xF, 0x0);
    }
    else if (str_cmp(args, "clear") == 0) {
        sys_puts("CLEAR(1)", 0xE, 0x0);
        sys_puts("                    Osaka Shell Manual                    ", 0x7, 0x0);
        sys_puts("CLEAR(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       clear - clear the terminal screen\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       clear\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Clear all text from the terminal screen.\n", 0xF, 0x0);
        sys_puts("       Cursor is reset to top-left corner.\n\n", 0xF, 0x0);
    }
    else if (str_cmp(args, "help") == 0) {
        sys_puts("HELP(1)", 0xE, 0x0);
        sys_puts("                     Osaka Shell Manual                     ", 0x7, 0x0);
        sys_puts("HELP(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       help - display list of available commands\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       help\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Show a brief summary of all available shell commands.\n", 0xF, 0x0);
        sys_puts("       Use 'man <command>' for detailed information.\n\n", 0xF, 0x0);
    }
    else if (str_cmp(args, "touch") == 0) {
        sys_puts("TOUCH(1)", 0xE, 0x0);
        sys_puts("                    Osaka Shell Manual                    ", 0x7, 0x0);
        sys_puts("TOUCH(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       touch - create an empty file\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       touch FILE\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Create an empty FILE if it does not exist.\n", 0xF, 0x0);
        sys_puts("       If FILE already exists, do nothing.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       touch newfile.txt    # Create empty file\n", 0x7, 0x0);
        sys_puts("       touch test           # Create file named 'test'\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "echo") == 0) {
        sys_puts("ECHO(1)", 0xE, 0x0);
        sys_puts("                     Osaka Shell Manual                     ", 0x7, 0x0);
        sys_puts("ECHO(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       echo - display text or write to file\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       echo [TEXT]\n", 0xF, 0x0);
        sys_puts("       echo TEXT > FILE\n", 0xF, 0x0);
        sys_puts("       echo TEXT >> FILE\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Display TEXT to screen, or write to FILE.\n\n", 0xF, 0x0);
        sys_puts("       >   Write to file (overwrites existing content)\n", 0xF, 0x0);
        sys_puts("       >>  Append to file (adds to existing content)\n\n", 0xF, 0x0);
        sys_puts("       Text can be quoted with double quotes.\n\n", 0xF, 0x0);
        sys_puts("EXAMPLES\n", 0xB, 0x0);
        sys_puts("       echo hello           # Print 'hello' to screen\n", 0x7, 0x0);
        sys_puts("       echo hello > f.txt   # Write 'hello' to f.txt\n", 0x7, 0x0);
        sys_puts("       echo world >> f.txt  # Append 'world' to f.txt\n", 0x7, 0x0);
        sys_puts("       echo \"hi there\"      # Print with spaces\n\n", 0x7, 0x0);
    }
    else if (str_cmp(args, "man") == 0) {
        sys_puts("MAN(1)", 0xE, 0x0);
        sys_puts("                      Osaka Shell Manual                      ", 0x7, 0x0);
        sys_puts("MAN(1)\n\n", 0xE, 0x0);
        sys_puts("NAME\n", 0xB, 0x0);
        sys_puts("       man - display manual pages\n\n", 0xF, 0x0);
        sys_puts("SYNOPSIS\n", 0xB, 0x0);
        sys_puts("       man COMMAND\n\n", 0xF, 0x0);
        sys_puts("DESCRIPTION\n", 0xB, 0x0);
        sys_puts("       Display the manual page for COMMAND.\n", 0xF, 0x0);
        sys_puts("       Manual pages include name, synopsis, description,\n", 0xF, 0x0);
        sys_puts("       options (if any), and usage examples.\n\n", 0xF, 0x0);
        sys_puts("AVAILABLE PAGES\n", 0xB, 0x0);
        sys_puts("       cd, ls, mkdir, cat, cp, mv, rm, find, whereis, pwd,\n", 0x7, 0x0);
        sys_puts("       touch, echo, ps, kill, exec, clock, clear, help, man\n\n", 0x7, 0x0);
    }
    else {
        sys_puts("No manual entry for ", 0xC, 0x0);
        sys_puts(args, 0xC, 0x0);
        sys_puts("\n", 0xC, 0x0);
    }
}

// help - show available commands
static void cmd_help(void) {
    sys_puts("\n", 0xF, 0x0);
    sys_puts("Available commands:\n", 0xE, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("cd [dir]", 0xB, 0x0);
    sys_puts("       - Change directory\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("ls [dir]", 0xB, 0x0);
    sys_puts("       - List directory contents\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("mkdir <path>", 0xB, 0x0);
    sys_puts("   - Create directory (supports paths)\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("cat <file>", 0xB, 0x0);
    sys_puts("     - Display file contents\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("cp [-rif] <src> <dst>", 0xB, 0x0);
    sys_puts(" - Copy (prompts on overwrite)\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("mv <src> <dst>", 0xB, 0x0);
    sys_puts(" - Move/rename file\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("rm [-rf] <name>", 0xB, 0x0);
    sys_puts(" - Remove (recursive with -r)\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("find <dir> -name <pattern>", 0xB, 0x0);
    sys_puts(" - Search files\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("grep [-in] <pat> <file>", 0xB, 0x0);
    sys_puts(" - Search in files\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("whereis <name>", 0xB, 0x0);
    sys_puts(" - Locate file\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("pwd", 0xB, 0x0);
    sys_puts("            - Print working directory\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("touch <file>", 0xB, 0x0);
    sys_puts("   - Create empty file\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("echo [text] [>file]", 0xB, 0x0);
    sys_puts(" - Print text or write to file\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("ps", 0xB, 0x0);
    sys_puts("             - List processes\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("kill <pid>", 0xB, 0x0);
    sys_puts("     - Terminate process\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("exec <prog>", 0xB, 0x0);
    sys_puts("    - Execute program\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("clock", 0xB, 0x0);
    sys_puts("          - Show system uptime\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("clear", 0xB, 0x0);
    sys_puts("          - Clear screen\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("man <cmd>", 0xB, 0x0);
    sys_puts("      - Show manual for command\n", 0x7, 0x0);
    sys_puts("  ", 0xF, 0x0);
    sys_puts("help", 0xB, 0x0);
    sys_puts("           - Show this help\n", 0x7, 0x0);
    sys_puts("\n", 0xF, 0x0);
}

// === Command parser ===

static void execute_command(char *cmd) {
    // Skip leading whitespace
    while (*cmd == ' ') cmd++;
    if (!*cmd) return;
    
    // Get command name
    char *args = (char *)0;
    for (int i = 0; cmd[i]; i++) {
        if (cmd[i] == ' ') {
            cmd[i] = '\0';
            args = cmd + i + 1;
            while (*args == ' ') args++;
            break;
        }
    }
    
    // Dispatch command
    if (str_cmp(cmd, "cd") == 0) cmd_cd(args);
    else if (str_cmp(cmd, "ls") == 0) cmd_ls(args);
    else if (str_cmp(cmd, "mkdir") == 0) cmd_mkdir(args);
    else if (str_cmp(cmd, "cat") == 0) cmd_cat(args);
    else if (str_cmp(cmd, "cp") == 0) cmd_cp(args);
    else if (str_cmp(cmd, "mv") == 0) cmd_mv(args);
    else if (str_cmp(cmd, "rm") == 0) cmd_rm(args);
    else if (str_cmp(cmd, "find") == 0) cmd_find(args);
    else if (str_cmp(cmd, "grep") == 0) cmd_grep(args);
    else if (str_cmp(cmd, "whereis") == 0) cmd_whereis(args);
    else if (str_cmp(cmd, "pwd") == 0) cmd_pwd();
    else if (str_cmp(cmd, "touch") == 0) cmd_touch(args);
    else if (str_cmp(cmd, "echo") == 0) cmd_echo(args);
    else if (str_cmp(cmd, "ps") == 0) cmd_ps();
    else if (str_cmp(cmd, "kill") == 0) cmd_kill(args);
    else if (str_cmp(cmd, "exec") == 0) cmd_exec(args);
    else if (str_cmp(cmd, "clock") == 0) cmd_clock();
    else if (str_cmp(cmd, "clear") == 0) sys_clear();
    else if (str_cmp(cmd, "help") == 0) cmd_help();
    else if (str_cmp(cmd, "man") == 0) cmd_man(args);
    else if (str_cmp(cmd, "exit") == 0) {
        sys_puts("Cannot exit shell.\n", 0xE, 0x0);
    }
    else {
        sys_puts("Unknown command: ", 0xC, 0x0);
        sys_puts(cmd, 0xC, 0x0);
        sys_puts("\nType 'help' for available commands.\n", 0x7, 0x0);
    }
}

// === Main entry point ===

int main(void) {
    sys_clear();
    
    // Welcome banner
    sys_puts("================================================================================", 0xB, 0x0);
    sys_puts("                          TUGAS BESAR OS - OSAKA SHELL                         ", 0xE, 0x0);
    sys_puts("================================================================================", 0xB, 0x0);
    sys_puts("\n", 0xF, 0x0);
    
    sys_puts("[OK] ", 0xA, 0x0);
    sys_puts("User mode initialized successfully!\n", 0xF, 0x0);
    
    sys_puts("[OK] ", 0xA, 0x0);
    sys_puts("File system ready!\n", 0xF, 0x0);
    
    sys_puts("[OK] ", 0xA, 0x0);
    sys_puts("Process scheduler active!\n\n", 0xF, 0x0);
    
    sys_puts("Type 'help' for available commands.\n\n", 0x7, 0x0);
    
    // Activate keyboard
    sys_activate_keyboard();
    
    // Input buffer
    char buf[256];
    int buf_idx = 0;
    
    // Shell loop
    while (1) {
        // Print prompt with current directory
        sys_puts("osaka", 0xA, 0x0);
        sys_puts(":", 0x7, 0x0);
        sys_puts(current_path, 0xB, 0x0);
        sys_puts("$ ", 0x7, 0x0);
        
        // Read input
        buf_idx = 0;
        mem_set(buf, 0, sizeof(buf));
        
        while (1) {
            char c = sys_getchar();
            if (c == 0) continue;
            
            if (c == '\n') {
                sys_putchar('\n', 0xF, 0x0);
                break;
            } else if (c == '\b') {
                if (buf_idx > 0) {
                    buf_idx--;
                    buf[buf_idx] = '\0';
                    sys_putchar('\b', 0xF, 0x0);
                }
            } else if (c >= 32 && c < 127 && buf_idx < 255) {
                buf[buf_idx++] = c;
                sys_putchar(c, 0xF, 0x0);
            }
        }
        buf[buf_idx] = '\0';
        
        // Execute command
        if (buf_idx > 0) {
            execute_command(buf);
        }
    }
    
    return 0;
}
