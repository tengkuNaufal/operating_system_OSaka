/**
 * Snake Game for Osaka OS
 * A simple snake game running in user mode
 * 
 * Controls:
 *   W/↑ - Move Up
 *   S/↓ - Move Down
 *   A/← - Move Left
 *   D/→ - Move Right
 *   R   - Restart
 *   Q   - Quit
 */

#include "header/user/syscall.h"

// === Game Constants ===
#define SCREEN_WIDTH  80
#define SCREEN_HEIGHT 25
#define GAME_WIDTH    78
#define GAME_HEIGHT   22
#define GAME_OFFSET_X 1
#define GAME_OFFSET_Y 2

#define MAX_SNAKE_LENGTH 200
#define INITIAL_LENGTH   3
#define GAME_SPEED       80000000  // Delay loop iterations

// Direction constants
#define DIR_UP    0
#define DIR_DOWN  1
#define DIR_LEFT  2
#define DIR_RIGHT 3

// Colors
#define COLOR_BLACK   0x0
#define COLOR_GREEN   0xA
#define COLOR_RED     0xC
#define COLOR_YELLOW  0xE
#define COLOR_WHITE   0xF
#define COLOR_CYAN    0xB
#define COLOR_BLUE    0x1
#define COLOR_MAGENTA 0xD

// === Data Structures ===
struct Point {
    int x;
    int y;
};

// === Game State ===
static struct Point snake[MAX_SNAKE_LENGTH];
static int snake_length;
static int direction;
static int next_direction;
static struct Point food;
static int score;
static int high_score = 0;
static int game_over;
static int game_running;

// Simple random number generator (LCG)
static uint32_t rand_seed = 12345;

static uint32_t rand(void) {
    rand_seed = rand_seed * 1103515245 + 12345;
    return (rand_seed >> 16) & 0x7FFF;
}

static void srand(uint32_t seed) {
    rand_seed = seed;
}

// === Display Functions ===

// Put character at specific position
static void put_char_at(int x, int y, char c, uint8_t fg, uint8_t bg) {
    sys_set_cursor((uint8_t)y, (uint8_t)x);
    sys_putchar(c, fg, bg);
}

// Put string at specific position
static void put_str_at(int x, int y, const char *str, uint8_t fg, uint8_t bg) {
    sys_set_cursor((uint8_t)y, (uint8_t)x);
    sys_puts(str, fg, bg);
}

// Print a number at position
static void put_num_at(int x, int y, int num, uint8_t fg, uint8_t bg) {
    char buf[12];
    int i = 0;
    
    if (num == 0) {
        buf[i++] = '0';
    } else {
        int temp = num;
        char tmp[12];
        int j = 0;
        while (temp > 0) {
            tmp[j++] = '0' + (temp % 10);
            temp /= 10;
        }
        while (j > 0) {
            buf[i++] = tmp[--j];
        }
    }
    buf[i] = '\0';
    put_str_at(x, y, buf, fg, bg);
}

// Draw the game border
static void draw_border(void) {
    // Top border
    put_char_at(0, 1, '+', COLOR_CYAN, COLOR_BLACK);
    for (int x = 1; x < SCREEN_WIDTH - 1; x++) {
        put_char_at(x, 1, '-', COLOR_CYAN, COLOR_BLACK);
    }
    put_char_at(SCREEN_WIDTH - 1, 1, '+', COLOR_CYAN, COLOR_BLACK);
    
    // Side borders
    for (int y = 2; y < SCREEN_HEIGHT - 1; y++) {
        put_char_at(0, y, '|', COLOR_CYAN, COLOR_BLACK);
        put_char_at(SCREEN_WIDTH - 1, y, '|', COLOR_CYAN, COLOR_BLACK);
    }
    
    // Bottom border
    put_char_at(0, SCREEN_HEIGHT - 1, '+', COLOR_CYAN, COLOR_BLACK);
    for (int x = 1; x < SCREEN_WIDTH - 1; x++) {
        put_char_at(x, SCREEN_HEIGHT - 1, '-', COLOR_CYAN, COLOR_BLACK);
    }
    put_char_at(SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1, '+', COLOR_CYAN, COLOR_BLACK);
}

// Draw the header/score area
static void draw_header(void) {
    put_str_at(2, 0, "SNAKE GAME", COLOR_GREEN, COLOR_BLACK);
    put_str_at(20, 0, "Score: ", COLOR_WHITE, COLOR_BLACK);
    put_num_at(27, 0, score, COLOR_YELLOW, COLOR_BLACK);
    put_str_at(35, 0, "High: ", COLOR_WHITE, COLOR_BLACK);
    put_num_at(41, 0, high_score, COLOR_YELLOW, COLOR_BLACK);
    put_str_at(50, 0, "WASD:Move R:Restart Q:Quit", COLOR_CYAN, COLOR_BLACK);
}

// Clear the game area (inside border)
static void clear_game_area(void) {
    for (int y = GAME_OFFSET_Y; y < GAME_OFFSET_Y + GAME_HEIGHT; y++) {
        for (int x = GAME_OFFSET_X; x < GAME_OFFSET_X + GAME_WIDTH; x++) {
            put_char_at(x, y, ' ', COLOR_BLACK, COLOR_BLACK);
        }
    }
}

// === Game Logic ===

// Check if position collides with snake body
static int collides_with_snake(int x, int y, int skip_head) {
    int start = skip_head ? 1 : 0;
    for (int i = start; i < snake_length; i++) {
        if (snake[i].x == x && snake[i].y == y) {
            return 1;
        }
    }
    return 0;
}

// Spawn food at random position
static void spawn_food(void) {
    int attempts = 0;
    do {
        food.x = GAME_OFFSET_X + (rand() % GAME_WIDTH);
        food.y = GAME_OFFSET_Y + (rand() % GAME_HEIGHT);
        attempts++;
    } while (collides_with_snake(food.x, food.y, 0) && attempts < 1000);
}

// Initialize game state
static void init_game(void) {
    // Reset snake
    snake_length = INITIAL_LENGTH;
    
    // Start in middle of screen
    int start_x = GAME_OFFSET_X + GAME_WIDTH / 2;
    int start_y = GAME_OFFSET_Y + GAME_HEIGHT / 2;
    
    for (int i = 0; i < snake_length; i++) {
        snake[i].x = start_x - i;
        snake[i].y = start_y;
    }
    
    direction = DIR_RIGHT;
    next_direction = DIR_RIGHT;
    score = 0;
    game_over = 0;
    
    // Seed random with tick count
    srand(sys_get_tick());
    spawn_food();
}

// Draw the snake
static void draw_snake(void) {
    // Draw head
    put_char_at(snake[0].x, snake[0].y, '@', COLOR_GREEN, COLOR_BLACK);
    
    // Draw body
    for (int i = 1; i < snake_length; i++) {
        put_char_at(snake[i].x, snake[i].y, 'o', COLOR_GREEN, COLOR_BLACK);
    }
}

// Draw the food
static void draw_food(void) {
    put_char_at(food.x, food.y, '*', COLOR_RED, COLOR_BLACK);
}

// Erase the tail (for movement)
static void erase_tail(void) {
    put_char_at(snake[snake_length - 1].x, snake[snake_length - 1].y, ' ', COLOR_BLACK, COLOR_BLACK);
}

// Move the snake
static void move_snake(void) {
    // Apply buffered direction change
    direction = next_direction;
    
    // Calculate new head position
    int new_x = snake[0].x;
    int new_y = snake[0].y;
    
    switch (direction) {
        case DIR_UP:    new_y--; break;
        case DIR_DOWN:  new_y++; break;
        case DIR_LEFT:  new_x--; break;
        case DIR_RIGHT: new_x++; break;
    }
    
    // Check wall collision
    if (new_x < GAME_OFFSET_X || new_x >= GAME_OFFSET_X + GAME_WIDTH ||
        new_y < GAME_OFFSET_Y || new_y >= GAME_OFFSET_Y + GAME_HEIGHT) {
        game_over = 1;
        return;
    }
    
    // Check self collision
    if (collides_with_snake(new_x, new_y, 1)) {
        game_over = 1;
        return;
    }
    
    // Check food collision
    int ate_food = (new_x == food.x && new_y == food.y);
    
    if (!ate_food) {
        // Erase tail before moving
        erase_tail();
    }
    
    // Move body (shift all segments)
    for (int i = snake_length - 1; i > 0; i--) {
        snake[i] = snake[i - 1];
    }
    
    // Move head
    snake[0].x = new_x;
    snake[0].y = new_y;
    
    if (ate_food) {
        // Grow snake
        if (snake_length < MAX_SNAKE_LENGTH) {
            snake_length++;
        }
        score += 10;
        if (score > high_score) {
            high_score = score;
        }
        spawn_food();
    }
}

// Handle keyboard input
static void handle_input(void) {
    char c = sys_getchar();
    if (c == 0) return;
    
    // Handle direction changes (prevent 180-degree turns)
    switch (c) {
        case 'w':
        case 'W':
            if (direction != DIR_DOWN) next_direction = DIR_UP;
            break;
        case 's':
        case 'S':
            if (direction != DIR_UP) next_direction = DIR_DOWN;
            break;
        case 'a':
        case 'A':
            if (direction != DIR_RIGHT) next_direction = DIR_LEFT;
            break;
        case 'd':
        case 'D':
            if (direction != DIR_LEFT) next_direction = DIR_RIGHT;
            break;
        case 'r':
        case 'R':
            // Restart game
            clear_game_area();
            init_game();
            break;
        case 'q':
        case 'Q':
            // Quit game
            game_running = 0;
            break;
    }
}

// Display game over screen
static void show_game_over(void) {
    int center_x = SCREEN_WIDTH / 2;
    int center_y = SCREEN_HEIGHT / 2;
    
    put_str_at(center_x - 5, center_y - 1, "GAME OVER!", COLOR_RED, COLOR_BLACK);
    put_str_at(center_x - 8, center_y + 1, "Final Score: ", COLOR_WHITE, COLOR_BLACK);
    put_num_at(center_x + 5, center_y + 1, score, COLOR_YELLOW, COLOR_BLACK);
    put_str_at(center_x - 12, center_y + 3, "Press R to Restart, Q to Quit", COLOR_CYAN, COLOR_BLACK);
}

// Simple delay
static void delay(void) {
    for (volatile int i = 0; i < GAME_SPEED; i++) {
        // Busy wait
    }
}

// === Main Entry Point ===
int main(void) {
    // Initialize display
    sys_clear();
    sys_activate_keyboard();
    
    // Draw static elements
    draw_border();
    draw_header();
    
    // Initialize game
    init_game();
    game_running = 1;
    
    // Game loop
    while (game_running) {
        // Handle input
        handle_input();
        
        if (!game_over) {
            // Update game state
            move_snake();
            
            // Draw game
            draw_snake();
            draw_food();
            draw_header();  // Update score display
            
            // Game delay
            delay();
        } else {
            // Game over state
            show_game_over();
            
            // Wait for restart or quit
            char c = sys_getchar();
            if (c == 'r' || c == 'R') {
                clear_game_area();
                init_game();
            } else if (c == 'q' || c == 'Q') {
                game_running = 0;
            }
        }
    }
    
    // Clean up and exit
    sys_clear();
    sys_puts("Thanks for playing Snake!\n", COLOR_GREEN, COLOR_BLACK);
    sys_puts("Returning to shell...\n", COLOR_WHITE, COLOR_BLACK);
    
    // Small delay before exit
    for (volatile int i = 0; i < 50000000; i++);
    
    sys_exit();
    return 0;
}
