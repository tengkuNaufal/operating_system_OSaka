#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/stdlib/string.h"
#include "header/filesystem/ext2.h"

const uint8_t fs_signature[BLOCK_SIZE] = {
    'C', 'o', 'u', 'r', 's', 'e', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ', ' ',  ' ',
    'D', 'e', 's', 'i', 'g', 'n', 'e', 'd', ' ', 'b', 'y', ' ', ' ', ' ', ' ',  ' ',
    'L', 'a', 'b', ' ', 'S', 'i', 's', 't', 'e', 'r', ' ', 'I', 'T', 'B', ' ',  ' ',
    'M', 'a', 'd', 'e', ' ', 'w', 'i', 't', 'h', ' ', '<', '3', ' ', ' ', ' ',  ' ',
    '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '-', '2', '0', '2', '5', '\n',
    [BLOCK_SIZE-2] = 'O',
    [BLOCK_SIZE-1] = 'k',
}

char *get_entry_name(void *entry){
    return (char *)((uint8_t *)entry + sizeof(struct EXT2DirectoryEntry));
}

struct EXT2DirectoryEntry *get_directory_entry(void *ptr, uint32_t offset){
    return (struct EXT2DirectoryEntry *)((uint8_t *)ptr + offset);
}

struct EXT2DirectoryEntry *get_next_directory_entry(struct EXT2DirectoryEntry *entry) {
    if (!entry) return NULL;
    uint16_t rec_len = entry->rec_len;
    if (rec_len == 0) return NULL;
    return (struct EXT2DirectoryEntry *)((uint8_t *)entry + rec_len);
}

uint16_t get_entry_record_len(uint8_t name_len) {
    uint16_t base = sizeof(struct EXT2DirectoryEntry);
    uint16_t total = base + (uint16_t)name_len;
    /* align to 4 bytes */
    uint16_t rem = total & 3u;
    if (rem) total += (4u - rem);
    return total;
}

uint32_t get_dir_first_child_offset(void *ptr) {
    struct EXT2DirectoryEntry *first = (struct EXT2DirectoryEntry *)ptr;
    if (first->inode == 0) return UINT32_MAX;
    uint16_t rec = first->rec_len;
    if (rec == 0) return UINT32_MAX;
    return (uint32_t)rec;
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

struct EXT2Superblock superblock;
struct EXT2BlockGroupDescriptorTable bgd_table;
struct BlockBuffer block_buf;

bool is_empty_storage(void) {
    read_blocks(&block_buf, BOOT_SECTOR, 1);  // Baca sektor 0
    return memcmp(block_buf.buf, fs_signature, sizeof(fs_signature)) != 0;
}

void create_ext2(void) {
    // 1️⃣ Tulis signature ke boot sector
    memset(block_buf.buf, 0, sizeof(block_buf.buf));
    memcpy(block_buf.buf, fs_signature, sizeof(fs_signature));
    write_blocks(&block_buf, BOOT_SECTOR, 1);

    // 2️⃣ Inisialisasi superblock di RAM
    memset(&superblock, 0, sizeof(superblock));
    superblock.s_inodes_count       = INODES_PER_GROUP * GROUPS_COUNT;
    superblock.s_blocks_count       = DISK_SPACE / BLOCK_SIZE;
    superblock.s_free_blocks_count  = superblock.s_blocks_count - 3; // asumsi 3 block terpakai
    superblock.s_free_inodes_count  = superblock.s_inodes_count - 1; // root terpakai 1
    superblock.s_first_data_block   = 1; // block pertama data setelah boot sector
    superblock.s_first_ino          = 1; // root inode
    superblock.s_blocks_per_group   = BLOCKS_PER_GROUP;
    superblock.s_inodes_per_group   = INODES_PER_GROUP;
    superblock.s_magic              = EXT2_SUPER_MAGIC;
    superblock.s_prealloc_blocks    = 0;
    superblock.s_prealloc_dir_blocks = 0;

    // 3️⃣ Tulis superblock ke block 1
    memset(block_buf.buf, 0, sizeof(block_buf.buf));
    memcpy(block_buf.buf, &superblock, sizeof(superblock));
    write_blocks(&block_buf, 1, 1);

    // 4️⃣ Inisialisasi block group descriptor table kosong
    memset(&bgd_table, 0, sizeof(bgd_table));
    for (uint32_t i = 0; i < GROUPS_COUNT; i++) {
        bgd_table.table[i].bg_block_bitmap = 0;
        bgd_table.table[i].bg_inode_bitmap = 0;
        bgd_table.table[i].bg_inode_table  = 0;
        bgd_table.table[i].bg_free_blocks_count = BLOCKS_PER_GROUP;
        bgd_table.table[i].bg_free_inodes_count = INODES_PER_GROUP;
        bgd_table.table[i].bg_used_dirs_count = 0;
    }

    // 5️⃣ Tulis BGD table ke block 2
    memset(block_buf.buf, 0, sizeof(block_buf.buf));
    memcpy(block_buf.buf, &bgd_table, sizeof(bgd_table));
    write_blocks(&block_buf, 2, 1);
}

void initialize_filesystem_ext2(void) {
    if (is_empty_storage()) {
        create_ext2();
    } else {
        // Baca superblock (block 1)
        read_blocks(&block_buf, 1, 1);
        memcpy(&superblock, block_buf.buf, sizeof(superblock));

        // Baca block group descriptor table (block 2)
        read_blocks(&block_buf, 2, 1);
        memcpy(&bgd_table, block_buf.buf, sizeof(bgd_table));
    }
}