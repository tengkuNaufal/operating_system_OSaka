#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>

#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"

/* --- FS signature & globals --- */
const uint8_t fs_signature[BLOCK_SIZE] = {
    'C','o','u','r','s','e',' ',' ',' ',' ',' ',' ',' ',' ',' ',' ',
    'D','e','s','i','g','n','e','d',' ','b','y',' ',' ',' ',' ',' ',
    'L','a','b',' ','S','i','s','t','e','r',' ','I','T','B',' ',' ',
    'M','a','d','e',' ','w','i','t','h',' ','<','3',' ',' ',' ',' ',
    '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '2', '0', '2', '5', '\n',
    [BLOCK_SIZE-2] = 'O',
    [BLOCK_SIZE-1] = 'k'
};

struct EXT2Superblock superblock;
struct EXT2BlockGroupDescriptorTable bgd_table;
struct BlockBuffer block_buf;

/* Block bitmap for tracking allocated blocks (in-memory) */
/* Each bit represents one block: 1 = used, 0 = free */
/* For 4MB disk with 512-byte blocks = 8192 blocks = 1024 bytes = 256 uint32_t */
#define BLOCK_BITMAP_SIZE ((DISK_SPACE / BLOCK_SIZE + 31) / 32)
static uint32_t block_bitmap[BLOCK_BITMAP_SIZE];

/* Helper functions for block bitmap */
static inline void set_block_used(uint32_t block) {
    if (block < DISK_SPACE / BLOCK_SIZE) {
        block_bitmap[block / 32] |= (1u << (block % 32));
    }
}

static inline void set_block_free(uint32_t block) {
    if (block < DISK_SPACE / BLOCK_SIZE) {
        block_bitmap[block / 32] &= ~(1u << (block % 32));
    }
}

static inline bool is_block_used(uint32_t block) {
    if (block >= DISK_SPACE / BLOCK_SIZE) return true;  // Out of range = used
    return (block_bitmap[block / 32] & (1u << (block % 32))) != 0;
}

/* Initialize block bitmap - mark metadata blocks as used */
static void init_block_bitmap(void) {
    memset(block_bitmap, 0, sizeof(block_bitmap));
    
    // Mark all metadata blocks as used (0 to FIRST_DATA_BLOCK-1)
    for (uint32_t i = 0; i < FIRST_DATA_BLOCK; i++) {
        set_block_used(i);
    }
}

/* Forward declaration for find_free_block (used by create_ext2 and init_directory_table) */
static uint32_t find_free_block(uint32_t start_from);

/* ----------------- small helpers (matching ext2.h expectations) ----------------- */

/* get entry name pointer (immediately after directory entry metadata) */
char *get_entry_name(void *entry) {
    return (char *)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry));
}

/* get directory entry at buffer offset */
struct EXT2DirectoryEntry *get_directory_entry(void *ptr, uint32_t offset) {
    return (struct EXT2DirectoryEntry *)((uint8_t *)ptr + offset);
}

/* next directory entry from current */
struct EXT2DirectoryEntry *get_next_directory_entry(struct EXT2DirectoryEntry *entry) {
    if (!entry) return NULL;
    uint16_t rec_len = entry->rec_len;
    if (rec_len == 0) return NULL;
    return (struct EXT2DirectoryEntry *)((uint8_t *)entry + rec_len);
}

/* compute rec_len (aligned to 4) */
uint16_t get_entry_record_len(uint8_t name_len) {
    uint16_t base = sizeof(struct EXT2DirectoryEntry);
    uint16_t total = base + (uint16_t)name_len;
    uint16_t rem = total & 3u;
    if (rem) total += (4u - rem);
    return total;
}

/* offset of first child (size of first entry rec_len) */
uint32_t get_dir_first_child_offset(void *ptr) {
    struct EXT2DirectoryEntry *first = (struct EXT2DirectoryEntry *)ptr;
    if (first->inode == 0) return UINT32_MAX;
    uint16_t rec = first->rec_len;
    if (rec == 0) return UINT32_MAX;
    return (uint32_t)rec;
}

/* inode index helpers:
   - inode_index_from_number: 1-based inode number -> 0-based index relative to first_ino
   - inode_to_bgd / inode_to_local returns group and local index
*/
static inline uint32_t inode_index_from_number(uint32_t ino) {
    return (ino - superblock.s_first_ino);
}

uint32_t inode_to_bgd(uint32_t inode) {
    if (inode == 0) return 0;
    uint32_t idx = inode_index_from_number(inode);
    return idx / INODES_PER_GROUP;
}

uint32_t inode_to_local(uint32_t inode) {
    uint32_t idx = inode_index_from_number(inode);
    return idx % INODES_PER_GROUP;
}

/* ----------------- filesystem init / create ----------------- */

bool is_empty_storage(void) {
    read_blocks(&block_buf, BOOT_SECTOR, 1);  // read sector 0
    return memcmp(block_buf.buf, fs_signature, sizeof(fs_signature)) != 0;
}

void create_ext2(void) {
    /* Initialize block bitmap first */
    init_block_bitmap();
    
    /* write signature to boot sector */
    memset(block_buf.buf, 0, sizeof(block_buf.buf));
    memcpy(block_buf.buf, fs_signature, sizeof(fs_signature));
    write_blocks(&block_buf, BOOT_SECTOR, 1);

    /* initialize superblock (in memory) */
    memset(&superblock, 0, sizeof(superblock));
    superblock.s_inodes_count       = INODES_PER_GROUP * GROUPS_COUNT;
    superblock.s_blocks_count       = (DISK_SPACE / BLOCK_SIZE);
    superblock.s_free_blocks_count  = (superblock.s_blocks_count - FIRST_DATA_BLOCK - 1); // reserve metadata + root dir
    superblock.s_free_inodes_count  = (superblock.s_inodes_count - 1); // root used
    superblock.s_first_data_block   = 1; // block 1 as superblock
    superblock.s_first_ino          = 1;
    superblock.s_blocks_per_group   = BLOCKS_PER_GROUP;
    superblock.s_inodes_per_group   = INODES_PER_GROUP;
    superblock.s_magic              = EXT2_SUPER_MAGIC;
    superblock.s_prealloc_blocks    = 0;
    superblock.s_prealloc_dir_blocks= 0;

    /* write superblock to block 1 */
    memset(block_buf.buf, 0, BLOCK_SIZE);
    memcpy(block_buf.buf, &superblock, sizeof(superblock));
    write_blocks(&block_buf, 1, 1);

    /* init empty bgd table and write block 2 */
    memset(&bgd_table, 0, sizeof(bgd_table));
    for (uint32_t i = 0; i < GROUPS_COUNT; ++i) {
        bgd_table.table[i].bg_block_bitmap = 0;
        bgd_table.table[i].bg_inode_bitmap = 0;
        bgd_table.table[i].bg_inode_table  = 0;
        bgd_table.table[i].bg_free_blocks_count = BLOCKS_PER_GROUP;
        bgd_table.table[i].bg_free_inodes_count = INODES_PER_GROUP;
        bgd_table.table[i].bg_used_dirs_count = 0;
    }
    memset(block_buf.buf, 0, BLOCK_SIZE);
    memcpy(block_buf.buf, &bgd_table, sizeof(bgd_table));
    write_blocks(&block_buf, 2, 1);

    /* Create root inode (inode 1) as a directory */
    struct EXT2Inode root_inode;
    memset(&root_inode, 0, sizeof(root_inode));
    root_inode.i_mode = EXT2_S_IFDIR;
    root_inode.i_size = BLOCK_SIZE;  // Root directory uses one block
    root_inode.i_blocks = 1;
    
    /* Allocate a block for root directory using the bitmap */
    uint32_t root_dir_block = find_free_block(FIRST_DATA_BLOCK);
    if (root_dir_block == 0) {
        root_dir_block = FIRST_DATA_BLOCK;  // Fallback
        set_block_used(root_dir_block);
    }
    root_inode.i_block[0] = root_dir_block;
    
    /* Initialize root directory with '.' and '..' entries */
    memset(block_buf.buf, 0, BLOCK_SIZE);
    struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry *)block_buf.buf;
    e->inode = 1;
    e->rec_len = get_entry_record_len(1);
    e->name_len = 1;
    e->file_type = EXT2_FT_DIR;
    get_entry_name(e)[0] = '.';
    
    uint32_t off = e->rec_len;
    struct EXT2DirectoryEntry *e2 = get_directory_entry(block_buf.buf, off);
    e2->inode = 1; /* root's parent is itself */
    e2->rec_len = BLOCK_SIZE - off;
    e2->name_len = 2;
    e2->file_type = EXT2_FT_DIR;
    get_entry_name(e2)[0] = '.';
    get_entry_name(e2)[1] = '.';
    
    /* Write root directory block */
    write_blocks(&block_buf, root_dir_block, 1);
    
    /* Write root inode to inode table (inode 1 is at index 0 in group 0) */
    uint32_t inode_table_block = 3; /* Start after superblock (1) and BGD (2) */
    uint32_t local = inode_to_local(1); /* Should be 0 for inode 1 */
    uint32_t inode_size = sizeof(struct EXT2Inode);
    uint32_t inodes_per_block = BLOCK_SIZE / inode_size;
    uint32_t block_offset = local / inodes_per_block;
    uint32_t offset_in_block = (local % inodes_per_block) * inode_size;
    
    read_blocks(&block_buf, inode_table_block + block_offset, 1);
    memcpy((uint8_t*)block_buf.buf + offset_in_block, &root_inode, sizeof(root_inode));
    write_blocks(&block_buf, inode_table_block + block_offset, 1);
}

/* Helper: scan inode blocks and mark them as used in bitmap */
static void scan_inode_blocks(struct EXT2Inode *node) {
    if (!node || node->i_mode == 0) return;
    
    uint32_t pointers_per_block = BLOCK_SIZE / sizeof(uint32_t);
    
    /* Direct blocks (0-11) */
    for (int i = 0; i < 12; ++i) {
        if (node->i_block[i] != 0 && node->i_block[i] >= FIRST_DATA_BLOCK) {
            set_block_used(node->i_block[i]);
        }
    }
    
    /* Single indirect (block 12) */
    if (node->i_block[12] != 0) {
        set_block_used(node->i_block[12]);
        struct BlockBuffer ib;
        read_blocks(&ib, node->i_block[12], 1);
        uint32_t *arr = (uint32_t*)ib.buf;
        for (uint32_t i = 0; i < pointers_per_block; ++i) {
            if (arr[i] != 0 && arr[i] >= FIRST_DATA_BLOCK) {
                set_block_used(arr[i]);
            }
        }
    }
    
    /* Double indirect (block 13) */
    if (node->i_block[13] != 0) {
        set_block_used(node->i_block[13]);
        struct BlockBuffer dib;
        read_blocks(&dib, node->i_block[13], 1);
        uint32_t *l1_arr = (uint32_t*)dib.buf;
        
        for (uint32_t i = 0; i < pointers_per_block; ++i) {
            if (l1_arr[i] != 0) {
                set_block_used(l1_arr[i]);
                struct BlockBuffer ib;
                read_blocks(&ib, l1_arr[i], 1);
                uint32_t *l2_arr = (uint32_t*)ib.buf;
                
                for (uint32_t j = 0; j < pointers_per_block; ++j) {
                    if (l2_arr[j] != 0 && l2_arr[j] >= FIRST_DATA_BLOCK) {
                        set_block_used(l2_arr[j]);
                    }
                }
            }
        }
    }
}

/* Rebuild block bitmap by scanning all used inodes */
static void rebuild_block_bitmap(void) {
    init_block_bitmap();  // Start fresh with metadata blocks marked
    
    struct EXT2Inode inode;
    uint32_t total_inodes = superblock.s_inodes_count;
    
    for (uint32_t ino = superblock.s_first_ino; ino <= total_inodes; ++ino) {
        read_inode(ino, &inode);
        if (inode.i_mode != 0) {
            scan_inode_blocks(&inode);
        }
    }
}

void initialize_filesystem_ext2(void) {
    if (is_empty_storage()) {
        create_ext2();
    } else {
        read_blocks(&block_buf, 1, 1);
        memcpy(&superblock, block_buf.buf, sizeof(superblock));
        read_blocks(&block_buf, 2, 1);
        memcpy(&bgd_table, block_buf.buf, sizeof(bgd_table));
        
        /* Rebuild in-memory block bitmap from existing data */
        rebuild_block_bitmap();
    }
}

/* ----------------- inode read/write helpers ----------------- */

/* read_inode: read inode struct from appropriate inode table area */
void read_inode(uint32_t inode, struct EXT2Inode *out_inode) {
    if (inode == 0) {
        memset(out_inode, 0, sizeof(*out_inode));
        return;
    }
    uint32_t local = inode_to_local(inode);
    uint32_t bgd = inode_to_bgd(inode);
    uint32_t inode_table_block = bgd_table.table[bgd].bg_inode_table;
    if (inode_table_block == 0) {
        inode_table_block = 3u + (bgd * INODES_TABLE_BLOCK_COUNT);
    }
    uint32_t inode_size = sizeof(struct EXT2Inode);
    uint32_t inodes_per_block = BLOCK_SIZE / inode_size;
    uint32_t block_offset = local / inodes_per_block;
    uint32_t offset_in_block = (local % inodes_per_block) * inode_size;

    struct BlockBuffer buf;
    read_blocks(&buf, inode_table_block + block_offset, 1);
    memcpy(out_inode, (uint8_t*)buf.buf + offset_in_block, sizeof(struct EXT2Inode));
}

/* write_inode: write inode struct back to disk */
void write_inode(uint32_t inode, struct EXT2Inode *node) {
    if (inode == 0) return;
    uint32_t local = inode_to_local(inode);
    uint32_t bgd = inode_to_bgd(inode);
    uint32_t inode_table_block = bgd_table.table[bgd].bg_inode_table;
    if (inode_table_block == 0) {
        inode_table_block = 3u + (bgd * INODES_TABLE_BLOCK_COUNT);
    }
    uint32_t inode_size = sizeof(struct EXT2Inode);
    uint32_t inodes_per_block = BLOCK_SIZE / inode_size;
    uint32_t block_offset = local / inodes_per_block;
    uint32_t offset_in_block = (local % inodes_per_block) * inode_size;

    struct BlockBuffer buf;
    read_blocks(&buf, inode_table_block + block_offset, 1);
    memcpy((uint8_t*)buf.buf + offset_in_block, node, sizeof(*node));
    write_blocks(&buf, inode_table_block + block_offset, 1);
}

/* ----------------- directory & entry helpers ----------------- */

/* find_entry_in_dir: search by name in parent's direct blocks (naive) */
uint32_t find_entry_in_dir(struct EXT2Inode *parent_node, const char *name, uint16_t name_len, uint32_t *out_entry_offset) {
    if (!parent_node) return 0;
    for (int i = 0; i < 12; ++i) {
        uint32_t b = parent_node->i_block[i];
        if (b == 0) continue;
        struct BlockBuffer buf;
        read_blocks(&buf, b, 1);
        uint32_t off = 0;
        while (off < BLOCK_SIZE) {
            struct EXT2DirectoryEntry *e = get_directory_entry(buf.buf, off);
            if (e->inode != 0 && e->name_len == name_len) {
                char *entry_name = get_entry_name((void*)e);
                bool same = true;
                for (uint16_t k = 0; k < name_len; ++k) {
                    if (entry_name[k] != name[k]) { same = false; break; }
                }
                if (same) {
                    if (out_entry_offset) *out_entry_offset = (b * BLOCK_SIZE) + off; /* pseudo */
                    return e->inode;
                }
            }
            if (e->rec_len == 0) break;
            off += e->rec_len;
        }
    }
    return 0;
}

/* init_directory_table: write '.' and '..' into a fresh directory block */
void init_directory_table(struct EXT2Inode *node, uint32_t inode, uint32_t parent_inode) {
    if (!node) return;
    struct BlockBuffer buf;
    memset(buf.buf, 0, BLOCK_SIZE);

    struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry *)buf.buf;
    e->inode = inode;
    e->rec_len = get_entry_record_len(1);
    e->name_len = 1;
    e->file_type = EXT2_FT_DIR;
    get_entry_name(e)[0] = '.';

    uint32_t off = e->rec_len;
    struct EXT2DirectoryEntry *e2 = get_directory_entry(buf.buf, off);
    e2->inode = parent_inode;
    e2->rec_len = BLOCK_SIZE - off;
    e2->name_len = 2;
    e2->file_type = EXT2_FT_DIR;
    get_entry_name(e2)[0] = '.';
    get_entry_name(e2)[1] = '.';

    /* Allocate a block for this directory using the helper function */
    uint32_t chosen_block = find_free_block(FIRST_DATA_BLOCK);
    if (chosen_block == 0) {
        /* No free block found - this is a critical error */
        /* Don't fallback to FIRST_DATA_BLOCK as that would overwrite root! */
        return;  /* Leave node->i_block[0] as 0 to indicate failure */
    }

    node->i_block[0] = chosen_block;
    node->i_blocks = 1;
    node->i_size = BLOCK_SIZE;  /* Directory has content (. and ..) */

    /* write prepared directory block */
    write_blocks(&buf, chosen_block, 1);
}

/* check if directory empty (excluding '.' and '..') */
bool is_directory_empty(uint32_t inode) {
    struct EXT2Inode node;
    read_inode(inode, &node);
    for (int i = 0; i < 12; ++i) {
        uint32_t b = node.i_block[i];
        if (b == 0) continue;
        struct BlockBuffer buf;
        read_blocks(&buf, b, 1);
        uint32_t off = 0;
        while (off < BLOCK_SIZE) {
            struct EXT2DirectoryEntry *e = get_directory_entry(buf.buf, off);
            if (e->inode != 0) {
                char *ename = get_entry_name(e);
                if (e->name_len == 1 && ename[0] == '.') {
                    // skip
                } else if (e->name_len == 2 && ename[0] == '.' && ename[1] == '.') {
                    // skip
                } else {
                    return false;
                }
            }
            if (e->rec_len == 0) break;
            off += e->rec_len;
        }
    }
    return true;
}

/* ----------------- allocation helpers (naive) ----------------- */

/* find a free inode by scanning for i_mode == 0; update superblock count (best effort) */
uint32_t allocate_node(void) {
    struct EXT2Inode tmp;
    uint32_t total = superblock.s_inodes_count;
    for (uint32_t ino = superblock.s_first_ino; ino <= total; ++ino) {
        read_inode(ino, &tmp);
        if (tmp.i_mode == 0) {
            superblock.s_free_inodes_count--;
            struct BlockBuffer sb;
            memset(sb.buf, 0, BLOCK_SIZE);
            memcpy(sb.buf, &superblock, sizeof(superblock));
            write_blocks(&sb, 1, 1);
            return ino;
        }
    }
    return 0;
}

/* Helper: zero out a block and mark it as free */
static void zero_block(uint32_t block_num) {
    if (block_num == 0) return;
    if (block_num < FIRST_DATA_BLOCK) return;  // Don't free metadata blocks
    struct BlockBuffer z;
    memset(z.buf, 0, BLOCK_SIZE);
    write_blocks(&z, block_num, 1);
    set_block_free(block_num);  // Mark block as free in bitmap
}

/* Helper: find a free block starting from given block number */
static uint32_t find_free_block(uint32_t start_from) {
    uint32_t total_blocks = DISK_SPACE / BLOCK_SIZE;
    for (uint32_t b = start_from; b < total_blocks; ++b) {
        if (!is_block_used(b)) {
            set_block_used(b);  // Mark as used immediately
            return b;
        }
    }
    return 0;  // No free block found
}

/* deallocate_node: zero blocks used and clear inode */
void deallocate_node(uint32_t inode) {
    if (inode == 0) return;
    struct EXT2Inode node;
    read_inode(inode, &node);
    uint32_t pointers_per_block = BLOCK_SIZE / sizeof(uint32_t);
    
    /* Direct blocks (0-11) */
    for (int i = 0; i < 12; ++i) {
        if (node.i_block[i] != 0) {
            zero_block(node.i_block[i]);
            node.i_block[i] = 0;
        }
    }
    
    /* Single indirect (block 12) */
    if (node.i_block[12] != 0) {
        struct BlockBuffer ib;
        read_blocks(&ib, node.i_block[12], 1);
        uint32_t *arr = (uint32_t*)ib.buf;
        for (uint32_t i = 0; i < pointers_per_block; ++i) {
            if (arr[i] != 0) {
                zero_block(arr[i]);
            }
        }
        zero_block(node.i_block[12]);
        node.i_block[12] = 0;
    }
    
    /* Double indirect (block 13) */
    if (node.i_block[13] != 0) {
        struct BlockBuffer dib;
        read_blocks(&dib, node.i_block[13], 1);
        uint32_t *l1_arr = (uint32_t*)dib.buf;
        
        for (uint32_t i = 0; i < pointers_per_block; ++i) {
            if (l1_arr[i] != 0) {
                /* This points to another indirect block */
                struct BlockBuffer ib;
                read_blocks(&ib, l1_arr[i], 1);
                uint32_t *l2_arr = (uint32_t*)ib.buf;
                
                for (uint32_t j = 0; j < pointers_per_block; ++j) {
                    if (l2_arr[j] != 0) {
                        zero_block(l2_arr[j]);
                    }
                }
                zero_block(l1_arr[i]);
            }
        }
        zero_block(node.i_block[13]);
        node.i_block[13] = 0;
    }
    
    /* Triple indirect (block 14) - usually not needed for 4MB disk */
    if (node.i_block[14] != 0) {
        /* For completeness, but unlikely to be used */
        zero_block(node.i_block[14]);
        node.i_block[14] = 0;
    }

    /* Clear inode and write back */
    memset(&node, 0, sizeof(node));
    write_inode(inode, &node);
    superblock.s_free_inodes_count++;
    struct BlockBuffer sb;
    memset(sb.buf, 0, BLOCK_SIZE);
    memcpy(sb.buf, &superblock, sizeof(superblock));
    write_blocks(&sb, 1, 1);
}

/* allocate_node_blocks: allocate up to single indirect, write file data into blocks */
void allocate_node_blocks(void *ptr, struct EXT2Inode *node, uint32_t prefered_bgd) {
    (void)prefered_bgd;
    if (!node) return;
    uint32_t bytes = node->i_size;
    uint32_t blocks_needed = (bytes + BLOCK_SIZE - 1) / BLOCK_SIZE;
    uint8_t *data = (uint8_t*)ptr;
    uint32_t written = 0;
    uint32_t next_block = FIRST_DATA_BLOCK;  /* Start from first safe data block */

    /* direct blocks (0-11) */
    for (int i = 0; i < 12 && blocks_needed > 0; ++i) {
        uint32_t chosen = find_free_block(next_block);
        if (chosen == 0) return;
        next_block = chosen + 1;  /* Next search starts after this block */
        
        node->i_block[i] = chosen;
        struct BlockBuffer wb;
        memset(wb.buf, 0, BLOCK_SIZE);
        uint32_t tocopy = (blocks_needed == 1) ? (node->i_size - written) : BLOCK_SIZE;
        if (tocopy > BLOCK_SIZE) tocopy = BLOCK_SIZE;
        memcpy(wb.buf, data + written, tocopy);
        write_blocks(&wb, chosen, 1);
        written += tocopy;
        blocks_needed--;
        node->i_blocks++;
    }

    /* single indirect if still needed (block 12) */
    if (blocks_needed > 0) {
        uint32_t indirect_block = find_free_block(next_block);
        if (indirect_block == 0) return;
        next_block = indirect_block + 1;
        
        struct BlockBuffer indirect_buf;
        memset(indirect_buf.buf, 0, BLOCK_SIZE);
        uint32_t *arr = (uint32_t*)indirect_buf.buf;
        uint32_t pointers_per_block = BLOCK_SIZE / sizeof(uint32_t);

        for (uint32_t p = 0; p < pointers_per_block && blocks_needed > 0; ++p) {
            uint32_t chosen = find_free_block(next_block);
            if (chosen == 0) break;
            next_block = chosen + 1;
            
            arr[p] = chosen;
            struct BlockBuffer wb;
            memset(wb.buf, 0, BLOCK_SIZE);
            uint32_t tocopy = (blocks_needed == 1) ? (node->i_size - written) : BLOCK_SIZE;
            if (tocopy > BLOCK_SIZE) tocopy = BLOCK_SIZE;
            memcpy(wb.buf, data + written, tocopy);
            write_blocks(&wb, chosen, 1);
            written += tocopy;
            blocks_needed--;
            node->i_blocks++;
        }
        write_blocks(&indirect_buf, indirect_block, 1);
        node->i_block[12] = indirect_block;
        node->i_blocks++;  /* Count the indirect block itself */
    }
}

/* sync_node: wrapper to write inode */
void sync_node(struct EXT2Inode *node, uint32_t inode) {
    write_inode(inode, node);
}

/* ----------------- CRUD main functions ----------------- */

/* stat: get inode metadata by name within parent */
int8_t stat(struct EXT2DriverRequest *request) {
    if (!request) return -1;
    if (request->parent_inode == 0) return 3;
    struct EXT2Inode parent;
    read_inode(request->parent_inode, &parent);
    if (!(parent.i_mode & EXT2_S_IFDIR)) return 1;
    uint32_t found = find_entry_in_dir(&parent, request->name, request->name_len, NULL);
    if (found == 0) return 2;
    struct EXT2Inode inode;
    read_inode(found, &inode);
    if (request->buf && request->buffer_size >= sizeof(struct EXT2Inode)) {
        memcpy(request->buf, &inode, sizeof(struct EXT2Inode));
    }
    return 0;
}

/* read_directory: copy directory raw blocks into buffer */
int8_t read_directory(struct EXT2DriverRequest *prequest) {
    if (!prequest) return -1;
    uint32_t parent = prequest->parent_inode;
    if (parent == 0) return 3;
    struct EXT2Inode parent_node;
    read_inode(parent, &parent_node);
    if (!(parent_node.i_mode & EXT2_S_IFDIR)) return 1;

    uint32_t total_copied = 0;
    for (int i = 0; i < 12; ++i) {
        uint32_t b = parent_node.i_block[i];
        if (b == 0) continue;
        struct BlockBuffer buf;
        read_blocks(&buf, b, 1);
        uint32_t copy = (prequest->buffer_size - total_copied);
        if (copy > BLOCK_SIZE) copy = BLOCK_SIZE;
        memcpy((uint8_t*)prequest->buf + total_copied, buf.buf, copy);
        total_copied += copy;
        if (total_copied >= prequest->buffer_size) break;
    }
    return 0;
}

/* read: read a file's content into request.buf up to buffer_size */
int8_t read(struct EXT2DriverRequest request) {
    if (request.parent_inode == 0) return 4;
    struct EXT2Inode parent_node;
    read_inode(request.parent_inode, &parent_node);
    if (!(parent_node.i_mode & EXT2_S_IFDIR)) return 4;

    uint32_t found_inode = find_entry_in_dir(&parent_node, request.name, request.name_len, NULL);
    if (found_inode == 0) return 3;

    struct EXT2Inode file_node;
    read_inode(found_inode, &file_node);
    if (file_node.i_mode & EXT2_S_IFDIR) return 1;

    uint32_t bytes_to_read = request.buffer_size;
    if (bytes_to_read > file_node.i_size) bytes_to_read = file_node.i_size;

    uint32_t copied = 0;
    uint8_t *out = (uint8_t*)request.buf;

    for (int i = 0; i < 12 && copied < bytes_to_read; ++i) {
        uint32_t b = file_node.i_block[i];
        if (b == 0) continue;
        struct BlockBuffer buf;
        read_blocks(&buf, b, 1);
        uint32_t tocopy = bytes_to_read - copied;
        if (tocopy > BLOCK_SIZE) tocopy = BLOCK_SIZE;
        memcpy(out + copied, buf.buf, tocopy);
        copied += tocopy;
    }

    if (copied < bytes_to_read && file_node.i_block[12] != 0) {
        struct BlockBuffer ib;
        read_blocks(&ib, file_node.i_block[12], 1);
        uint32_t *arr = (uint32_t*)ib.buf;
        uint32_t count = BLOCK_SIZE / sizeof(uint32_t);
        for (uint32_t p = 0; p < count && copied < bytes_to_read; ++p) {
            if (arr[p] == 0) break;
            struct BlockBuffer db;
            read_blocks(&db, arr[p], 1);
            uint32_t tocopy = bytes_to_read - copied;
            if (tocopy > BLOCK_SIZE) tocopy = BLOCK_SIZE;
            memcpy(out + copied, db.buf, tocopy);
            copied += tocopy;
        }
    }

    return 0;
}

/* write: create file or directory and write content */
int8_t write(struct EXT2DriverRequest *request) {
    if (!request) return -1;
    uint32_t parent = request->parent_inode;
    if (parent == 0) return 2;
    struct EXT2Inode parent_node;
    read_inode(parent, &parent_node);
    if (!(parent_node.i_mode & EXT2_S_IFDIR)) return 2;

    uint32_t exists = find_entry_in_dir(&parent_node, request->name, request->name_len, NULL);
    if (exists != 0) return 1;

    uint32_t new_inode = allocate_node();
    if (new_inode == 0) return -1;

    struct EXT2Inode node;
    memset(&node, 0, sizeof(node));
    if (request->buffer_size == 0) {
        node.i_mode = EXT2_S_IFDIR;
        node.i_size = 0;
        node.i_blocks = 1;
        init_directory_table(&node, new_inode, parent);
    } else {
        node.i_mode = EXT2_S_IFREG;
        node.i_size = request->buffer_size;
        node.i_blocks = 0;
        allocate_node_blocks(request->buf, &node, inode_to_bgd(new_inode));
    }
    sync_node(&node, new_inode);

    /* append entry to parent: find space in existing block or allocate new */
    bool appended = false;
    uint16_t new_entry_size = get_entry_record_len(request->name_len);
    
    for (int i = 0; i < 12 && !appended; ++i) {
        uint32_t b = parent_node.i_block[i];
        struct BlockBuffer buf;
        
        if (b == 0) {
            /* Allocate a new block for parent directory */
            uint32_t chosen = find_free_block(FIRST_DATA_BLOCK);
            if (chosen == 0) return -1;
            
            parent_node.i_block[i] = chosen;
            parent_node.i_blocks++;
            memset(buf.buf, 0, BLOCK_SIZE);
            
            struct EXT2DirectoryEntry *e = (struct EXT2DirectoryEntry *)buf.buf;
            e->inode = new_inode;
            e->name_len = request->name_len;
            e->file_type = request->is_directory ? EXT2_FT_DIR : EXT2_FT_REG_FILE;
            e->rec_len = BLOCK_SIZE;  /* First entry spans whole block */
            char *nm = get_entry_name(e);
            for (uint8_t k = 0; k < request->name_len; ++k) nm[k] = request->name[k];
            
            write_blocks(&buf, chosen, 1);
            appended = true;
            break;
        }
        
        /* Try to find space in existing block */
        read_blocks(&buf, b, 1);
        uint32_t off = 0;
        
        while (off < BLOCK_SIZE) {
            struct EXT2DirectoryEntry *e = get_directory_entry(buf.buf, off);
            if (e->rec_len == 0) break;  /* Safety check */
            
            if (e->inode == 0) {
                /* Empty slot - can we use it? */
                if (e->rec_len >= new_entry_size) {
                    e->inode = new_inode;
                    e->name_len = request->name_len;
                    e->file_type = request->is_directory ? EXT2_FT_DIR : EXT2_FT_REG_FILE;
                    char *nm = get_entry_name(e);
                    for (uint8_t k = 0; k < request->name_len; ++k) nm[k] = request->name[k];
                    write_blocks(&buf, b, 1);
                    appended = true;
                    break;
                }
            } else {
                /* Check if there's slack space after this entry */
                uint16_t actual_size = get_entry_record_len(e->name_len);
                uint16_t slack = e->rec_len - actual_size;
                
                if (slack >= new_entry_size) {
                    /* Split this entry's rec_len */
                    uint16_t old_rec_len = e->rec_len;
                    e->rec_len = actual_size;
                    
                    /* Create new entry in the slack space */
                    uint32_t new_off = off + actual_size;
                    struct EXT2DirectoryEntry *ne = get_directory_entry(buf.buf, new_off);
                    ne->inode = new_inode;
                    ne->rec_len = old_rec_len - actual_size;
                    ne->name_len = request->name_len;
                    ne->file_type = request->is_directory ? EXT2_FT_DIR : EXT2_FT_REG_FILE;
                    char *nm = get_entry_name(ne);
                    for (uint8_t k = 0; k < request->name_len; ++k) nm[k] = request->name[k];
                    
                    write_blocks(&buf, b, 1);
                    appended = true;
                    break;
                }
            }
            off += e->rec_len;
        }
    }

    sync_node(&parent_node, request->parent_inode);

    if (!appended) {
        deallocate_node(new_inode);
        return -1;
    }

    return 0;
}

/* delete: remove entry and free inode/blocks */
int8_t delete(struct EXT2DriverRequest request) {
    uint32_t parent = request.parent_inode;
    if (parent == 0) return 3;
    struct EXT2Inode parent_node;
    read_inode(parent, &parent_node);
    if (!(parent_node.i_mode & EXT2_S_IFDIR)) return 3;

    uint32_t found_inode = 0;
    uint32_t found_block = 0;
    uint32_t found_offset = 0;
    for (int i = 0; i < 12; ++i) {
        uint32_t b = parent_node.i_block[i];
        if (b == 0) continue;
        struct BlockBuffer buf;
        read_blocks(&buf, b, 1);
        uint32_t off = 0;
        while (off < BLOCK_SIZE) {
            struct EXT2DirectoryEntry *e = get_directory_entry(buf.buf, off);
            if (e->inode != 0 && e->name_len == request.name_len) {
                char *nm = get_entry_name(e);
                bool same = true;
                for (uint8_t k = 0; k < request.name_len; ++k) if (nm[k] != request.name[k]) { same = false; break; }
                if (same) {
                    found_inode = e->inode;
                    found_block = b;
                    found_offset = off;
                    break;
                }
            }
            if (e->rec_len == 0) break;
            off += e->rec_len;
        }
        if (found_inode) break;
    }
    if (!found_inode) return 1;

    struct EXT2Inode target;
    read_inode(found_inode, &target);
    if (request.is_directory) {
        if (!(target.i_mode & EXT2_S_IFDIR)) return 1;
        if (!is_directory_empty(found_inode)) return 2;
    } else {
        if (target.i_mode & EXT2_S_IFDIR) return 1;
    }

    struct BlockBuffer buf;
    read_blocks(&buf, found_block, 1);
    struct EXT2DirectoryEntry *e = get_directory_entry(buf.buf, found_offset);
    e->inode = 0;
    write_blocks(&buf, found_block, 1);

    deallocate_node(found_inode);

    return 0;
}

