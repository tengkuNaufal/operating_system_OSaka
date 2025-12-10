/**
 * Clock Widget for Osaka OS
 * Displays real-time clock in the bottom-right corner of the screen
 * 
 * Features:
 *   - Displays HH:MM:SS format with real RTC time
 *   - Updates every second
 *   - Always stays at bottom-right (row 24, last 10 columns)
 *   - Use 'kill <pid>' from shell to stop
 */

#include "header/user/syscall.h"

// === Constants ===
// Clock position - always at absolute row 24 (last row), right side
#define CLOCK_ROW     24
#define CLOCK_COL     70  // Position 70-79 for "[HH:MM:SS]"

// Colors
#define COLOR_BLACK   0x0
#define COLOR_GREEN   0xA
#define COLOR_WHITE   0xF
#define COLOR_CYAN    0xB

// Update interval (in ticks, ~100 ticks = 1 second)
#define UPDATE_INTERVAL 50

// === Global State ===
static uint8_t last_seconds = 0xFF;

// === Display Functions ===

// Write 2-digit number at position using direct framebuffer write
static void write_2digit(uint8_t row, uint8_t col, uint8_t num, uint8_t fg, uint8_t bg) {
    sys_putchar_at(row, col, '0' + (num / 10) % 10, fg, bg);
    sys_putchar_at(row, col + 1, '0' + (num % 10), fg, bg);
}

// Draw clock frame "[  :  :  ]" at fixed position
static void draw_clock_frame(void) {
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 0, '[', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 3, ':', COLOR_WHITE, COLOR_BLACK);
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 6, ':', COLOR_WHITE, COLOR_BLACK);
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 9, ']', COLOR_CYAN, COLOR_BLACK);
}

// Update clock display with RTC time
static void update_clock(void) {
    uint32_t rtc = sys_get_rtc();
    
    uint8_t hours = (rtc >> 16) & 0xFF;
    uint8_t minutes = (rtc >> 8) & 0xFF;
    uint8_t seconds = rtc & 0xFF;
    
    // Only update display if seconds changed
    if (seconds != last_seconds) {
        last_seconds = seconds;
        
        // Redraw frame (in case it was overwritten)
        draw_clock_frame();
        
        // Display time digits
        write_2digit(CLOCK_ROW, CLOCK_COL + 1, hours, COLOR_GREEN, COLOR_BLACK);
        write_2digit(CLOCK_ROW, CLOCK_COL + 4, minutes, COLOR_GREEN, COLOR_BLACK);
        write_2digit(CLOCK_ROW, CLOCK_COL + 7, seconds, COLOR_GREEN, COLOR_BLACK);
    }
}

// Simple delay
static void delay(void) {
    uint32_t start = sys_get_tick();
    while (sys_get_tick() - start < UPDATE_INTERVAL) {
        // Busy wait
    }
}

// === Main Entry Point ===
int main(void) {
    // Draw initial clock frame
    draw_clock_frame();
    
    // Main loop - runs forever until killed
    while (1) {
        // Update clock display with real time
        update_clock();
        
        // Small delay between updates
        delay();
    }
    
    // Exit (never reached)
    sys_exit();
    return 0;
}
