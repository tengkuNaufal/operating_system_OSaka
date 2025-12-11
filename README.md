![Credit: 朧月](mascot.jpg)

# OSaka
こんにちは, OSaka へようこそ~ ⸜(｡˃ ᵕ ˂ )⸝♡ 

OSaka is a simple x86 32-bit operating system developed as a final project for the IF2130 Operating System course. The OS features a multitasking kernel with EXT2 filesystem support, user-mode programs, and a comprehensive shell interface. 

## Table of Contents

- [Project Overview](#project-overview)
- [Features](#features)
- [Requirements](#requirements)
- [Installation and Setup](#installation-and-setup)
- [Running the OS](#running-the-os)
- [Shell Commands](#shell-commands)
- [User Programs](#user-programs)
- [Project Structure](#project-structure)
- [Testing](#testing)
- [Troubleshooting](#troubleshooting)

## Project Overview

OSaka OS is a bare-metal operating system that demonstrates core OS concepts including:

- *Kernel Development*: Custom kernel with GDT, IDT, and interrupt handling
- *Memory Management*: Virtual memory with paging support
- *Process Management*: Multitasking with process scheduling
- *File System*: EXT2 filesystem implementation
- *User Interface*: Text-based shell with Unix-like commands
- *Device Drivers*: Keyboard and disk I/O support

The system runs on x86 architecture and boots from a CD-ROM image using GRUB bootloader.

## Features
The development of this assignment follows a milestone structure corresponding to the [Specification Book](https://docs.google.com/document/d/14q36BnuP9DiMr9wTOVrEEoj_d5YzaoNYzY5EqbNPuNs/edit?tab=t.0).

### Core Kernel Features

- *Global Descriptor Table (GDT)*: Memory segmentation setup
- *Interrupt Descriptor Table (IDT)*: Hardware interrupt handling
- *Task State Segment (TSS)*: User/kernel mode switching
- *Paging*: Virtual memory management with 4MB page frames
- *Preemptive Multitasking*: Round-robin process scheduling
- *System Calls*: Interface between user programs and kernel

### File System

- *EXT2 Support*: Full read/write EXT2 filesystem implementation
- *Directory Operations*: Create, list, navigate directories
- *File Operations*: Create, read, write, delete files
- *Path Resolution*: Absolute and relative path support

### Shell Interface

- *Command Line Interface*: Interactive shell with command history
- *Pipeline Support*: Chain commands with | operator
- *I/O Redirection*: > and >> for output redirection
- *Background Processes*: Execute programs in background

### Device Drivers

- *Keyboard Driver*: PS/2 keyboard input with interrupt handling
- *Disk Driver*: ATA hard disk I/O operations
- *Frame Buffer*: VGA text mode display (80x25 characters)

## Requirements

### Software Requirements

- *NASM* (Netwide Assembler): Assembly code compilation
- *GCC* (GNU C Compiler): C code compilation with cross-compilation support
- *GNU Binutils* (ld, objcopy): Linking and binary manipulation
- *QEMU*: x86 system emulation for testing
- *GNU Make*: Build automation
- *genisoimage*: ISO image creation for bootable CD
- *GDB* (optional): Kernel debugging

### Hardware Requirements

- x86-compatible system (real hardware or emulator)
- At least 4MB RAM (for basic operation)
- CD-ROM drive or ISO image support

### Development Environment

- Linux/Windows with WSL (recommended)
- All tools must support 32-bit x86 compilation

## Installation and Setup

### 1. Install Dependencies

*Ubuntu/Debian:*
```
sudo apt update
sudo apt install -y nasm gcc-multilib qemu-system-x86 make genisoimage gdb
```

*Arch Linux:*
```
sudo pacman -S nasm gcc qemu make cdrtools gdb
```

*macOS (with Homebrew):*
```
brew install nasm gcc qemu make cdrtools gdb
```

*Windows (with WSL):*
```
sudo apt update
sudo apt install -y nasm gcc qemu-system-x86 make genisoimage gdb
```

### 2. Clone Repository
```
git clone https://github.com/labsister23/tugas-besar-os-osaka
```

## Running the OS

# Build and run the OS
```
make run
```

This command will:

1. Compile the kernel and user programs
2. Create a disk image with the filesystem
3. Generate a bootable ISO image
4. Launch QEMU emulator

### Detailed Build Process
# Build kernel only
```
make kernel
```
# Create disk image
```
make disk
```
# Compile and insert shell
```
make insert-shell
```
# Compile and insert additional programs
```
make insert-clock
make insert-snake
make insert-text
```
# Create ISO image
```
make iso
```
# Run in QEMU
```
make run
```
# Run with GDB debugging support
```
make run  # Then in another terminal:
gdb -ex "target remote localhost:1234" bin/kernel
```

## Shell Commands

The OSaka Shell provides a Unix-like command interface. Type help in the shell for a list of available commands.

### File and Directory Operations

- pwd - Print current working directory
- ls [path] - List directory contents
- cd <path> - Change directory
- mkdir <name> - Create directory
- touch <name> - Create empty file
- cp <src> <dst> - Copy file or directory
- mv <src> <dst> - Move/rename file or directory
- rm <path> - Remove file or directory
- cat <file> - Display file contents

### Text Processing

- echo <text> - Print text to screen
- echo <text> > <file> - Write text to file
- echo <text> >> <file> - Append text to file
- grep <pattern> <file> - Search for pattern in file
- grep -i <pattern> <file> - Case-insensitive search
- grep -n <pattern> <file> - Show line numbers
- head <file> - Display first 10 lines of file
- tail <file> - Display last 10 lines of file
- wc <file> - Count lines, words, characters
- sort <file> - Sort lines alphabetically
- uniq <file> - Remove duplicate lines

### System Information

- ps - List running processes
- clock - Display system time
- whereis <name> - Locate file in filesystem

### Process Management

- exec <program> - Execute a program
- kill <pid> - Terminate a process

### Search and Navigation

- find <path> -name <pattern> - Find files by name
- find <path> -type <f|d> - Find files by type (file/directory)

### Shell Utilities

- clear - Clear screen
- help - Show available commands
- man <command> - Show command manual
- exit - Exit shell (not implemented - shell is persistent)

### Pipeline Support

Commands can be chained using the pipe operator |:
```
ls | grep txt
cat file.txt | wc
ps | grep shell
```

## User Programs

### Shell

The main user interface program that provides the command-line environment.

### Clock

A simple clock widget that displays the current system time.

### Snake Game

A classic Snake game implemented as a user-mode program.

## Project Structure

```
tugas-besar-os-OSaka/
├── Makefile                     # Build configuration
├── README.md                    # Project documentation
├── TEST_PLAN.md                 # Test plan and test cases
├── mascot.jpg                   # Project mascot image

├── bin/                         # Build output directory
│   ├── kernel                   # Compiled kernel binary
│   ├── os.iso                   # Bootable OS image
│   ├── storage.bin              # Disk image used by the OS
│   ├── shell                    # User-mode shell program
│   ├── clock                    # User-mode clock program
│   ├── snake                    # User-mode snake game
│   ├── inserter                 # External file inserter tool
│   └── test.txt                 # Test file produced/used by programs

├── other/
│   └── grub1                    # GRUB bootloader files

└── src/
    ├── crt0.s                   # C runtime startup
    ├── kernel.c                 # Main kernel logic
    ├── kernel-entrypoint.s      # Kernel entry point (assembly)
    ├── intsetup.s               # Interrupt setup code
    ├── linker.ld                # Kernel linker script
    ├── menu.lst                 # GRUB menu configuration
    ├── user-linker.ld           # Linker script for user-mode programs

    ├── cpu/
    │   ├── gdt.c                # Global Descriptor Table setup
    │   ├── idt.c                # Interrupt Descriptor Table setup
    │   ├── interrupt.c          # Interrupt handlers
    │   └── portio.c             # Low-level I/O port routines

    ├── driver/
    │   ├── disk.c               # ATA disk driver
    │   └── keyboard.c           # PS/2 keyboard driver

    ├── filesystem/
    │   └── ext2.c               # EXT2 filesystem implementation

    ├── header/                  # Header files (original structure preserved)
    │   ├── cpu/
    │   │   ├── gdt.h
    │   │   ├── idt.h
    │   │   ├── interrupt.h
    │   │   └── portio.h
    │   ├── driver/
    │   │   ├── disk.h
    │   │   └── keyboard.h
    │   ├── filesystem/
    │   │   └── ext2.h
    │   ├── kernel-entrypoint.h
    │   ├── memory/
    │   │   └── paging.h
    │   ├── process/
    │   │   └── process.h
    │   ├── scheduler/
    │   │   └── scheduler.h
    │   ├── stdlib/
    │   │   └── string.h
    │   ├── text/
    │   │   └── framebuffer.h
    │   └── user/
    │       └── syscall.h

    ├── memory/
    │   └── paging.c             # Paging / virtual memory system

    ├── process/
    │   └── process.c            # Process control blocks, process management

    ├── scheduler/
    │   └── scheduler.c          # Round-robin scheduler implementation

    ├── stdlib/
    │   └── string.c             # Simple string library implementation

    ├── text/
    │   └── framebuffer.c        # VGA text mode driver

    └── user-mode/
        ├── user-shell.c         # User-mode shell
        ├── clock.c              # Clock program
        ├── snake.c              # Snake game
        ├── external-inserter.c  # File insertion utility
        └── test.txt             # Test file for user programs

```

## Testing

The project includes a comprehensive test plan (TEST_PLAN.md) with test cases for:

- Filesystem operations
- Shell commands
- Process management
- Error handling

Run tests by following the test plan document.

## Troubleshooting

### Common Issues

*QEMU doesn't start:*

- Ensure all dependencies are installed
- Check that qemu-system-i386 is available
- Verify ISO image was created successfully

*Shell doesn't load:*

- Check that storage.bin disk image exists
- Verify shell was inserted into filesystem
- Check kernel logs for errors

*Commands not working:*

- Ensure correct syntax
- Check file permissions (EXT2 implementation may have limitations)
- Verify filesystem integrity

*Build errors:*

- Ensure GCC supports 32-bit compilation (gcc -m32)
- Check that all source files are present
- Verify NASM is correctly installed

