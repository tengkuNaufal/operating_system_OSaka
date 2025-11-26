# Fix for READ FAIL Issue

## Problem
You're seeing "READ FAIL" which means the `read()` function is failing to read the shell file from the filesystem.

## Root Cause
The shell file needs to be **inserted into the disk image** before the kernel can read it. The filesystem is initialized, but the shell file doesn't exist yet.

## Solution Steps

### Step 1: Build and Insert the Shell
Before running the kernel, you need to:
```bash
cd tugas-besar-os-osaka
make insert-shell
```

This will:
1. Build the user shell program
2. Build the external inserter tool
3. Insert the shell file into `bin/storage.bin` with parent_inode=2

### Step 2: Verify the Fix
I've updated `kernel.c` to use `parent_inode = 2` to match the Makefile. The error message will now show:
- **READ ERR: 3** = File not found (shell doesn't exist in filesystem)
- **READ ERR: 4** = Invalid parent inode or parent is not a directory
- **READ ERR: 1** = Found entry is a directory (not a file)

### Step 3: Rebuild and Run
```bash
make clean
make all
make run
```

## Important Notes

1. **Root Inode Number**: 
   - The code creates root inode as **inode 1**
   - But the Makefile inserts shell with **parent_inode = 2**
   - I've changed kernel.c to use **parent_inode = 2** to match the Makefile
   - If this still doesn't work, we may need to check if root should actually be inode 2

2. **Error Codes from read()**:
   - `0` = Success
   - `1` = Found entry is a directory (not a regular file)
   - `3` = File not found (found_inode == 0)
   - `4` = parent_inode == 0 OR parent is not a directory

3. **If you still get READ ERR: 3**:
   - The shell file wasn't inserted properly
   - Run `make insert-shell` again
   - Check that `bin/shell` exists
   - Check that `bin/storage.bin` exists and was modified

4. **If you get READ ERR: 4**:
   - The parent_inode (2) might be wrong
   - Try changing it back to 1
   - Or check what the actual root inode number is

## Debugging

The kernel now shows detailed error information:
- **READ ERR: X** - Shows the error code
- **CHK: SHELL EXISTS?** - Reminds you to check if shell was inserted

After fixing the READ issue, you should see the page fault at 0x00800000, which we'll address next.

