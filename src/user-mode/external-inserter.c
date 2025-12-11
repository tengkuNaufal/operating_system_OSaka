#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#include "header/filesystem/ext2.h"
#include "header/driver/disk.h"
#include "header/stdlib/string.h"

// Global variable
uint8_t *image_storage;
uint8_t *file_buffer;
uint8_t read_buffer[4 * 1024 * 1024];  // Untuk validasi read

void read_blocks(void *ptr, uint32_t logical_block_address, uint8_t block_count) {
    for (int i = 0; i < block_count; i++) {
        memcpy(
            (uint8_t*) ptr + BLOCK_SIZE*i, 
            image_storage + BLOCK_SIZE*(logical_block_address+i), 
            BLOCK_SIZE
        );
    }
}

void write_blocks(const void *ptr, uint32_t logical_block_address, uint8_t block_count) {
    for (int i = 0; i < block_count; i++) {
        memcpy(
            image_storage + BLOCK_SIZE*(logical_block_address+i), 
            (uint8_t*) ptr + BLOCK_SIZE*i, 
            BLOCK_SIZE
        );
    }
}

int main(int argc, char *argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Usage: ./inserter <file or folder to insert> <parent inode index> <storage>\n");
        return 1;
    }

    // Allocate memory for storage and file buffer
    image_storage = malloc(4 * 1024 * 1024);
    file_buffer = malloc(4 * 1024 * 1024);
    if (!image_storage || !file_buffer) {
        fprintf(stderr, "Error: Memory allocation failed\n");
        return 1;
    }

    // Load storage image into memory
    FILE *fptr = fopen(argv[3], "rb");
    if (!fptr) {
        fprintf(stderr, "Error: Cannot open disk image %s\n", argv[3]);
        free(image_storage);
        free(file_buffer);
        return 1;
    }
    fread(image_storage, 4 * 1024 * 1024, 1, fptr);
    fclose(fptr);

    // Load target file to insert
    FILE *fptr_target = fopen(argv[1], "rb");
    size_t filesize = 0;
    if (!fptr_target) {
        fprintf(stderr, "Error: Cannot open target file %s\n", argv[1]);
        free(image_storage);
        free(file_buffer);
        return 1;
    }
    filesize = fread(file_buffer, 1, 4 * 1024 * 1024, fptr_target);
    fclose(fptr_target);

    // Print file info
    printf("Filename : %s\n", argv[1]);
    printf("Filesize : %lu bytes\n", filesize);

    // Setup EXT2
    initialize_filesystem_ext2();

    // Extract filename only (tanpa path)
    char *filename_only = strrchr(argv[1], '/');
    filename_only = filename_only ? filename_only + 1 : argv[1];
    // Handle Windows path separator as well
    char *filename_only_win = strrchr(filename_only, '\\');
    filename_only = filename_only_win ? filename_only_win + 1 : filename_only;
    uint32_t filename_length = strlen(filename_only);

    // Build request
    struct EXT2DriverRequest request = {
        .buf = file_buffer,
        .buffer_size = filesize,
        .name = filename_only,
        .name_len = filename_length,
        .parent_inode = 2,
        .is_directory = false
    };
    sscanf(argv[2], "%u", &request.parent_inode);

    // Optional: Check apakah file sudah ada
    struct EXT2DriverRequest reqread = request;
    reqread.buf = read_buffer;

    int8_t retcode = read(reqread);
    if (retcode == 0) {
        bool same = true;
        for (uint32_t i = 0; i < filesize; i++) {
            if (read_buffer[i] != file_buffer[i]) {
                same = false;
                break;
            }
        }
        printf("File already exists. Contents are %s\n", same ? "same" : "different");
    }

    // Try to write
    retcode = write(&request);
    if (retcode == 1) {
        // File exists, try to delete and write again
        delete(request);
        retcode = write(&request);
    }

    if (retcode == 0)
        puts("Write success");
    else if (retcode == 1)
        puts("Error: File/folder name already exists");
    else if (retcode == 2)
        puts("Error: Invalid parent inode index");
    else
        puts("Error: Unknown");

    // Save image back to disk
    fptr = fopen(argv[3], "wb");
    if (!fptr) {
        fprintf(stderr, "Error: Cannot write to disk image %s\n", argv[3]);
        free(image_storage);
        free(file_buffer);
        return 1;
    }
    fwrite(image_storage, 4 * 1024 * 1024, 1, fptr);
    fflush(fptr);  // Ensure data is written to OS buffers
    fclose(fptr);  // fclose() also flushes the stream, ensuring data is written

    free(image_storage);
    free(file_buffer);
    return 0;
}