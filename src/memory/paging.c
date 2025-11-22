#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/memory/paging.h"

__attribute__((aligned(0x1000))) struct PageDirectory _paging_kernel_page_directory = {
    .table = {
        [0] = {
            .flag.present_bit       = 1,
            .flag.write_bit         = 1,
            .flag.use_pagesize_4_mb = 1,
            .lower_address          = 0,
        },
        [0x300] = {
            .flag.present_bit       = 1,
            .flag.write_bit         = 1,
            .flag.use_pagesize_4_mb = 1,
            .lower_address          = 0,
        },
    }
};

static struct PageManagerState page_manager_state = {
    .page_frame_map = {
        [0]                            = true,
        [1 ... PAGE_FRAME_MAX_COUNT-1] = false
    },
    .free_page_frame_count = PAGE_FRAME_MAX_COUNT - 1,
    .last_allocated_idx = 1 //indeks terakhir yang dipakai
};

void update_page_directory_entry(
    struct PageDirectory *page_dir,
    void *physical_addr, 
    void *virtual_addr, 
    struct PageDirectoryEntryFlag flag
) {
    uint32_t page_index = ((uint32_t) virtual_addr >> 22) & 0x3FF;
    uint32_t phys_addr = (uint32_t)(uintptr_t) physical_addr;
    
    page_dir->table[page_index].flag          = flag;
    page_dir->table[page_index].lower_address = (phys_addr >> 22) & 0x3FF;
    page_dir->table[page_index].higher_address = 0;
    page_dir->table[page_index].pat = 0;
    page_dir->table[page_index].reserved = 0;
    page_dir->table[page_index].global_page = 0;
    page_dir->table[page_index].ignored = 0;
    flush_single_tlb(virtual_addr);
}

void flush_single_tlb(void *virtual_addr) {
    asm volatile("invlpg (%0)" : /* <Empty> */ : "b"(virtual_addr): "memory");
}



/* --- Memory Management --- */
// TODO: Implement
bool paging_allocate_check(uint32_t amount) {
    // TODO: Check whether requested amount is available
    uint32_t need = (amount + PAGE_FRAME_SIZE - 1) / PAGE_FRAME_SIZE;
    return (page_manager_state.free_page_frame_count >= need);
}


bool paging_allocate_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
    //     /**
    //      * TODO: Find free physical frame and map virtual frame into it
    //      * - Find free physical frame in page_manager_state.page_frame_map[] using any strategies
    //      * - Mark page_manager_state.page_frame_map[]
    //      * - Update page directory with user flags:
    //      *     > present bit    true
    //      *     > write bit      true
    //      *     > user bit       true
    //      *     > pagesize 4 mb  true
    //      */ 
    uint32_t va = (uint32_t)virtual_addr;

    if (page_manager_state.free_page_frame_count == 0)
        return false;

    /* buat memastikan va nya ke align 4MB */
    if ((va & (PAGE_FRAME_SIZE - 1)) != 0)
        return false;

    /* Hitung index PDE untuk 4MB pages (bits 22..31) */
    uint32_t page_index = (va >> 22) & 0x3FF;

    /* Cek apakah PDE sudah terpakai (present). */
    /* Allow replacement if entry [0] exists but doesn't have user_bit (old identity mapping) */
    if (page_dir->table[page_index].flag.present_bit) {
        if (page_index == 0 && page_dir->table[page_index].flag.user_bit == 0) {
            // Entry [0] exists but is old identity mapping (no user_bit) - clear it properly
            // Clear all fields of the entry
            page_dir->table[page_index].flag.present_bit = 0;
            page_dir->table[page_index].flag.write_bit = 0;
            page_dir->table[page_index].flag.user_bit = 0;
            page_dir->table[page_index].flag.write_through = 0;
            page_dir->table[page_index].flag.cache_disabled = 0;
            page_dir->table[page_index].flag.accessed = 0;
            page_dir->table[page_index].flag.dirty = 0;
            page_dir->table[page_index].flag.use_pagesize_4_mb = 0;
            page_dir->table[page_index].global_page = 0;
            page_dir->table[page_index].ignored = 0;
            page_dir->table[page_index].pat = 0;
            page_dir->table[page_index].reserved = 0;
            page_dir->table[page_index].higher_address = 0;
            page_dir->table[page_index].lower_address = 0;
            flush_single_tlb(virtual_addr);
        } else {
            // Entry already present and is a valid user entry - cannot allocate
            return false;
        }
    }

    /* Pastikan last_allocated_idx valid */
    if (page_manager_state.last_allocated_idx == 0)
        page_manager_state.last_allocated_idx = 1;
    if (page_manager_state.last_allocated_idx >= PAGE_FRAME_MAX_COUNT)
        page_manager_state.last_allocated_idx = 1;

    /* Next-fit */
    uint32_t start = page_manager_state.last_allocated_idx;
    uint32_t i = start;
    bool found = false;

    do {
        if (i == 0) { 
            i = 1;
            if (i == start) break;
        }
        if (!page_manager_state.page_frame_map[i]) {
            found = true;
            break;
        }
        i++;
        if (i >= PAGE_FRAME_MAX_COUNT) i = 1; 
    } while (i != start);

    if (!found) return false;

    // Tandai frame dipakai 
    page_manager_state.page_frame_map[i] = true;
    page_manager_state.free_page_frame_count--;

    // Update pointer next-fit ke index setelah yang dipakai 
    page_manager_state.last_allocated_idx = i + 1;
    if (page_manager_state.last_allocated_idx >= PAGE_FRAME_MAX_COUNT)
        page_manager_state.last_allocated_idx = 1;

    // Siapkan flag PDE 
    struct PageDirectoryEntryFlag flag = {
        .present_bit = 1,
        .write_bit = 1,
        .user_bit = 1,
        .use_pagesize_4_mb = 1
    };

    // Hitung physical base address
    void *physical_addr = (void *)(uintptr_t)(i * (uint32_t)PAGE_FRAME_SIZE);

    /* Pastikan entry sudah benar-benar clear sebelum update */
    if (page_dir->table[page_index].flag.present_bit != 0) {
        // Force clear if somehow still present
        page_dir->table[page_index].flag.present_bit = 0;
        flush_single_tlb(virtual_addr);
    }

    /* Update PDE (pastikan fungsi ini juga men-set proper fields dan melakukan flush TLB jika perlu) */
    update_page_directory_entry(page_dir, physical_addr, virtual_addr, flag);

    /* Jika update_page_directory_entry tidak flush TLB, lakukan invalidasi TLB untuk virtual_addr di sini. */
    /* flush_single_tlb(virtual_addr); */

    return true;
}

bool paging_free_user_page_frame(struct PageDirectory *page_dir, void *virtual_addr) {
    /* Validasi dasar */
    if (!page_dir || !virtual_addr) return false;

    /* Hitung index PDE (bits 22..31 untuk 4MB page) */
    uint32_t page_index = (((uint32_t)virtual_addr) >> 22) & 0x3FF;

    /* Pastikan entry present sebelum baca alamat */
    if (!page_dir->table[page_index].flag.present_bit) {
        return false; /* tidak ada page untuk dibebaskan */
    }

    /* Pastikan ini memang 4MB page dan milik user (agar tidak melepaskan PDE kernel) */
    if (!page_dir->table[page_index].flag.use_pagesize_4_mb) {
        return false; /* bukan 4MB mapping — jangan sentuh */
    }
    if (!page_dir->table[page_index].flag.user_bit) {
        return false; /* jangan membebaskan page yang bukan user-owned */
    }

    /* Ambil raw 32-bit entry dan reconstruct physical frame index:
       Untuk 4MB page, base address berada di bits 22..31.
       Index frame = physical_base / PAGE_FRAME_SIZE = (raw >> 22) & 0x3FF
       (mengasumsikan PAGE_FRAME_MAX_COUNT == 1024) */
    uint32_t *pde_ptr = (uint32_t *)&page_dir->table[page_index];
    uint32_t pde_raw = *pde_ptr;
    uint32_t physical_frame_index = (pde_raw >> 22) & 0x3FF;

    /* Validasi index dalam range */
    if (physical_frame_index == 0 || physical_frame_index >= PAGE_FRAME_MAX_COUNT) {
        /* index 0 mungkin reserved untuk kernel; jika bukan kebijakanmu, sesuaikan */
        return false;
    }

    /* Cek double-free: pastikan frame benar-benar sedang dipakai */
    if (!page_manager_state.page_frame_map[physical_frame_index]) {
        /* Sudah bebas sebelumnya -> indikasi bug (double free) */
        return false;
    }

    /* Tandai frame sebagai bebas */
    page_manager_state.page_frame_map[physical_frame_index] = false;
    page_manager_state.free_page_frame_count++;

    /* Clear seluruh PDE (set raw entry ke 0) untuk menghapus semua flags/alamat */
    *pde_ptr = 0;

    /* Flush TLB untuk alamat virtual tersebut */
    flush_single_tlb(virtual_addr);

    return true;
}

