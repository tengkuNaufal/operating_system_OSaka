#ifndef _SCHEDULER_H
#define _SCHEDULER_H

#include <stdint.h>
#include <stdbool.h>
#include <stddef.h>
#include "header/cpu/interrupt.h"
#include "header/process/process.h"

// PIT (Programmable Interval Timer) constants
#define PIT_COMMAND_PORT    0x43
#define PIT_CHANNEL0_PORT   0x40

// PIT frequency settings
// Base frequency: 1193182 Hz
// Divisor = base_freq / desired_freq
// For ~100 Hz timer: 1193182 / 100 = 11932
#define PIT_BASE_FREQUENCY  1193182
#define SCHEDULER_FREQUENCY 100      // 100 Hz = 10ms per tick
#define PIT_DIVISOR         (PIT_BASE_FREQUENCY / SCHEDULER_FREQUENCY)

// Time quantum for round-robin (in ticks)
#define DEFAULT_TIME_QUANTUM 5      // 50ms per process

// Scheduler state
extern bool scheduler_enabled;
extern uint32_t system_tick_count;

/* === PIT Timer Functions === */

/**
 * Initialize the PIT timer
 * Sets up channel 0 for periodic interrupts
 */
void pit_init(void);

/**
 * Activate timer interrupt in PIC
 */
void activate_timer_interrupt(void);

/* === Scheduler Functions === */

/**
 * Initialize the scheduler
 * Should be called after process_init()
 */
void scheduler_init(void);

/**
 * Enable the scheduler
 * Starts preemptive multitasking
 */
void scheduler_enable(void);

/**
 * Disable the scheduler
 * Stops preemptive multitasking
 */
void scheduler_disable(void);

/**
 * Main scheduler tick handler
 * Called on every timer interrupt
 * Handles time quantum and triggers context switch if needed
 * 
 * @param frame Current interrupt frame
 */
void scheduler_tick(struct InterruptFrame *frame);

/**
 * Select the next process to run (Round-Robin)
 * 
 * @return PID of next process to run, or 0 if none
 */
uint32_t scheduler_select_next(void);

/**
 * Perform a context switch to the specified process
 * 
 * @param frame Interrupt frame (will be modified for new process context)
 * @param next_pid PID of process to switch to
 */
void scheduler_context_switch(struct InterruptFrame *frame, uint32_t next_pid);

/**
 * Save the current process context
 * 
 * @param frame Interrupt frame containing current CPU state
 */
void scheduler_save_context(struct InterruptFrame *frame);

/**
 * Load a process context
 * 
 * @param frame Interrupt frame to populate
 * @param pcb Process control block to load from
 */
void scheduler_load_context(struct InterruptFrame *frame, struct ProcessControlBlock *pcb);

/**
 * Yield CPU to next ready process (voluntary context switch)
 */
void scheduler_yield(void);

/**
 * Block the current process (used for I/O wait, etc.)
 */
void scheduler_block_current(void);

/**
 * Unblock a process by PID
 * 
 * @param pid Process to unblock
 */
void scheduler_unblock(uint32_t pid);

/**
 * Get system uptime in ticks
 * 
 * @return Number of timer ticks since boot
 */
uint32_t scheduler_get_tick_count(void);

/**
 * Get system uptime in seconds
 * 
 * @return Seconds since boot
 */
uint32_t scheduler_get_uptime_seconds(void);

#endif


