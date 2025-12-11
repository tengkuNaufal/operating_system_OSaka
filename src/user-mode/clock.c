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
#define CLOCK_ROW     24
#define CLOCK_COL     70  // Position 70-79 for "[HH:MM:SS]"

#define COLOR_BLACK   0x0
#define COLOR_GREEN   0xA
#define COLOR_WHITE   0xF
#define COLOR_CYAN    0xB
#define COLOR_YELLOW  0xE

#define UPDATE_INTERVAL 10

// === Clock State (on stack, not heap) ===
struct ClockState {
    uint8_t last_seconds;
    uint8_t last_minutes;
    uint8_t last_hours;
};

// === Display Functions ===

static void write_2digit(uint8_t row, uint8_t col, uint8_t num, uint8_t fg, uint8_t bg) {
    sys_putchar_at(row, col, '0' + (num / 10) % 10, fg, bg);
    sys_putchar_at(row, col + 1, '0' + (num % 10), fg, bg);
}

static void draw_clock_frame(void) {
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 0, '[', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 3, ':', COLOR_WHITE, COLOR_BLACK);
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 6, ':', COLOR_WHITE, COLOR_BLACK);
    sys_putchar_at(CLOCK_ROW, CLOCK_COL + 9, ']', COLOR_CYAN, COLOR_BLACK);
}

static void update_clock(struct ClockState *state) {
    uint32_t rtc = sys_get_rtc();
    
    uint8_t hours = (rtc >> 16) & 0xFF;
    uint8_t minutes = (rtc >> 8) & 0xFF;
    uint8_t seconds = rtc & 0xFF;
    
    if (seconds != state->last_seconds || 
        minutes != state->last_minutes ||
        hours != state->last_hours) {
        
        state->last_seconds = seconds;
        state->last_minutes = minutes;
        state->last_hours = hours;
        
        draw_clock_frame();
        write_2digit(CLOCK_ROW, CLOCK_COL + 1, hours, COLOR_GREEN, COLOR_BLACK);
        write_2digit(CLOCK_ROW, CLOCK_COL + 4, minutes, COLOR_GREEN, COLOR_BLACK);
        write_2digit(CLOCK_ROW, CLOCK_COL + 7, seconds, COLOR_YELLOW, COLOR_BLACK);
    }
}

static void delay(void) {
    uint32_t start = sys_get_tick();
    while (sys_get_tick() - start < UPDATE_INTERVAL) {
        // Wait
    }
}

// === Main Entry Point ===
int main(void) {
    // Use stack-allocated state - no heap needed for clock
    struct ClockState state;
    state.last_seconds = 0xFF;
    state.last_minutes = 0xFF;
    state.last_hours = 0xFF;
    
    draw_clock_frame();
    
    // Main loop - runs forever until killed
    while (1) {
        update_clock(&state);
        delay();
    }
    
    sys_exit();
    return 0;
}
