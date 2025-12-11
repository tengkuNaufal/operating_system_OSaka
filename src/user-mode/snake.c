/**
 * Snake Game for Osaka OS
 * Uses only stack memory - no static/global variables
 * 
 * Controls: W/S/A/D to move, R to restart, Q to quit
 */

#include "header/user/syscall.h"

// === Constants ===
#define SCREEN_WIDTH  80
#define SCREEN_HEIGHT 25
#define GAME_WIDTH    78
#define GAME_HEIGHT   22
#define GAME_OFFSET_X 1
#define GAME_OFFSET_Y 2
#define MAX_SNAKE_LENGTH 200
#define INITIAL_LENGTH   3

#define DIR_UP    0
#define DIR_DOWN  1
#define DIR_LEFT  2
#define DIR_RIGHT 3

#define COLOR_BLACK   0x0
#define COLOR_GREEN   0xA
#define COLOR_RED     0xC
#define COLOR_YELLOW  0xE
#define COLOR_WHITE   0xF
#define COLOR_CYAN    0xB

// === Data Structures (all on stack) ===
struct Point {
    int16_t x;
    int16_t y;
};

struct Game {
    struct Point snake[MAX_SNAKE_LENGTH];
    struct Point food;
    int16_t snake_length;
    int16_t direction;
    int16_t next_direction;
    int16_t game_over;
    int16_t game_running;
    int32_t score;
    int32_t high_score;
    uint32_t rand_seed;
};

// === Inline Helper Functions ===

static inline void put_char(struct Game *g, int x, int y, char c, uint8_t fg, uint8_t bg) {
    (void)g;  // Unused, but keeps consistent API
    if (x >= 0 && x < SCREEN_WIDTH && y >= 0 && y < SCREEN_HEIGHT) {
        sys_putchar_at((uint8_t)y, (uint8_t)x, c, fg, bg);
    }
}

static inline uint32_t rand_next(struct Game *g) {
    g->rand_seed = g->rand_seed * 1103515245 + 12345;
    return (g->rand_seed >> 16) & 0x7FFF;
}

// === Display Functions ===

static void draw_border(struct Game *g) {
    put_char(g, 0, 1, '+', COLOR_CYAN, COLOR_BLACK);
    for (int x = 1; x < SCREEN_WIDTH - 1; x++) {
        put_char(g, x, 1, '-', COLOR_CYAN, COLOR_BLACK);
    }
    put_char(g, SCREEN_WIDTH - 1, 1, '+', COLOR_CYAN, COLOR_BLACK);
    
    for (int y = 2; y < SCREEN_HEIGHT - 1; y++) {
        put_char(g, 0, y, '|', COLOR_CYAN, COLOR_BLACK);
        put_char(g, SCREEN_WIDTH - 1, y, '|', COLOR_CYAN, COLOR_BLACK);
    }
    
    put_char(g, 0, SCREEN_HEIGHT - 1, '+', COLOR_CYAN, COLOR_BLACK);
    for (int x = 1; x < SCREEN_WIDTH - 1; x++) {
        put_char(g, x, SCREEN_HEIGHT - 1, '-', COLOR_CYAN, COLOR_BLACK);
    }
    put_char(g, SCREEN_WIDTH - 1, SCREEN_HEIGHT - 1, '+', COLOR_CYAN, COLOR_BLACK);
}

static void draw_header(struct Game *g) {
    // "SNAKE"
    sys_putchar_at(0, 2, 'S', COLOR_GREEN, COLOR_BLACK);
    sys_putchar_at(0, 3, 'N', COLOR_GREEN, COLOR_BLACK);
    sys_putchar_at(0, 4, 'A', COLOR_GREEN, COLOR_BLACK);
    sys_putchar_at(0, 5, 'K', COLOR_GREEN, COLOR_BLACK);
    sys_putchar_at(0, 6, 'E', COLOR_GREEN, COLOR_BLACK);
    
    // Score
    sys_putchar_at(0, 10, 'S', COLOR_WHITE, COLOR_BLACK);
    sys_putchar_at(0, 11, ':', COLOR_WHITE, COLOR_BLACK);
    
    int32_t s = g->score;
    int digits[6] = {0};
    int n = 0;
    if (s == 0) {
        digits[n++] = 0;
    } else {
        while (s > 0 && n < 6) {
            digits[n++] = s % 10;
            s /= 10;
        }
    }
    for (int i = 0; i < n; i++) {
        sys_putchar_at(0, 12 + i, '0' + digits[n - 1 - i], COLOR_YELLOW, COLOR_BLACK);
    }
    for (int i = n; i < 5; i++) {
        sys_putchar_at(0, 12 + i, ' ', COLOR_BLACK, COLOR_BLACK);
    }
    
    // Controls hint
    sys_putchar_at(0, 50, 'W', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 51, 'A', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 52, 'S', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 53, 'D', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 54, ':', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 55, 'M', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 56, 'o', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 57, 'v', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 58, 'e', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 60, 'R', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 61, ':', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 62, 'R', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 63, 's', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 64, 't', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 66, 'Q', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 67, ':', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 68, 'Q', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 69, 'u', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 70, 'i', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(0, 71, 't', COLOR_CYAN, COLOR_BLACK);
}

static void clear_game_area(struct Game *g) {
    for (int y = GAME_OFFSET_Y; y < GAME_OFFSET_Y + GAME_HEIGHT; y++) {
        for (int x = GAME_OFFSET_X; x < GAME_OFFSET_X + GAME_WIDTH; x++) {
            put_char(g, x, y, ' ', COLOR_BLACK, COLOR_BLACK);
        }
    }
}

// === Game Logic ===

static int collides_with_snake(struct Game *g, int x, int y, int skip_head) {
    int start = skip_head ? 1 : 0;
    for (int i = start; i < g->snake_length; i++) {
        if (g->snake[i].x == x && g->snake[i].y == y) {
            return 1;
        }
    }
    return 0;
}

static void spawn_food(struct Game *g) {
    int attempts = 0;
    do {
        g->food.x = GAME_OFFSET_X + (rand_next(g) % GAME_WIDTH);
        g->food.y = GAME_OFFSET_Y + (rand_next(g) % GAME_HEIGHT);
        attempts++;
    } while (collides_with_snake(g, g->food.x, g->food.y, 0) && attempts < 500);
}

static void init_game(struct Game *g) {
    g->snake_length = INITIAL_LENGTH;
    
    int start_x = GAME_OFFSET_X + GAME_WIDTH / 2;
    int start_y = GAME_OFFSET_Y + GAME_HEIGHT / 2;
    
    for (int i = 0; i < g->snake_length; i++) {
        g->snake[i].x = start_x - i;
        g->snake[i].y = start_y;
    }
    
    g->direction = DIR_RIGHT;
    g->next_direction = DIR_RIGHT;
    g->score = 0;
    g->game_over = 0;
    g->rand_seed = sys_get_tick() + 7919;
    
    spawn_food(g);
}

static void draw_snake(struct Game *g) {
    char head;
    switch (g->direction) {
        case DIR_UP:    head = '^'; break;
        case DIR_DOWN:  head = 'v'; break;
        case DIR_LEFT:  head = '<'; break;
        case DIR_RIGHT: head = '>'; break;
        default:        head = '@'; break;
    }
    put_char(g, g->snake[0].x, g->snake[0].y, head, COLOR_GREEN, COLOR_BLACK);
    
    for (int i = 1; i < g->snake_length; i++) {
        put_char(g, g->snake[i].x, g->snake[i].y, 'o', COLOR_GREEN, COLOR_BLACK);
    }
}

static void draw_food(struct Game *g) {
    put_char(g, g->food.x, g->food.y, '*', COLOR_RED, COLOR_BLACK);
}

static void move_snake(struct Game *g) {
    g->direction = g->next_direction;
    
    int new_x = g->snake[0].x;
    int new_y = g->snake[0].y;
    
    switch (g->direction) {
        case DIR_UP:    new_y--; break;
        case DIR_DOWN:  new_y++; break;
        case DIR_LEFT:  new_x--; break;
        case DIR_RIGHT: new_x++; break;
    }
    
    // Wall collision
    if (new_x < GAME_OFFSET_X || new_x >= GAME_OFFSET_X + GAME_WIDTH ||
        new_y < GAME_OFFSET_Y || new_y >= GAME_OFFSET_Y + GAME_HEIGHT) {
        g->game_over = 1;
        return;
    }
    
    // Self collision
    if (collides_with_snake(g, new_x, new_y, 1)) {
        g->game_over = 1;
        return;
    }
    
    int ate_food = (new_x == g->food.x && new_y == g->food.y);
    
    // Save old tail position BEFORE shifting (needed for growth)
    int old_tail_x = g->snake[g->snake_length - 1].x;
    int old_tail_y = g->snake[g->snake_length - 1].y;
    
    if (!ate_food) {
        // Erase tail
        put_char(g, old_tail_x, old_tail_y, ' ', COLOR_BLACK, COLOR_BLACK);
    }
    
    // Shift body
    for (int i = g->snake_length - 1; i > 0; i--) {
        g->snake[i] = g->snake[i - 1];
    }
    
    g->snake[0].x = new_x;
    g->snake[0].y = new_y;
    
    if (ate_food) {
        if (g->snake_length < MAX_SNAKE_LENGTH) {
            // Set new tail to old tail position (the segment that wasn't erased)
            g->snake[g->snake_length].x = old_tail_x;
            g->snake[g->snake_length].y = old_tail_y;
            g->snake_length++;
        }
        g->score += 10;
        if (g->score > g->high_score) {
            g->high_score = g->score;
        }
        spawn_food(g);
    }
}

static void show_game_over(struct Game *g) {
    int cx = SCREEN_WIDTH / 2;
    int cy = SCREEN_HEIGHT / 2;
    
    // "GAME OVER"
    sys_putchar_at(cy - 1, cx - 4, 'G', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx - 3, 'A', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx - 2, 'M', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx - 1, 'E', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx + 0, ' ', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx + 1, 'O', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx + 2, 'V', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx + 3, 'E', COLOR_RED, COLOR_BLACK);
    sys_putchar_at(cy - 1, cx + 4, 'R', COLOR_RED, COLOR_BLACK);
    
    // "R:Restart Q:Quit"
    sys_putchar_at(cy + 1, cx - 7, 'R', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx - 6, ':', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx - 5, 'R', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx - 4, 'e', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx - 3, 's', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx - 2, 't', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx - 1, 'a', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 0, 'r', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 1, 't', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 2, ' ', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 3, 'Q', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 4, ':', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 5, 'Q', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 6, 'u', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 7, 'i', COLOR_CYAN, COLOR_BLACK);
    sys_putchar_at(cy + 1, cx + 8, 't', COLOR_CYAN, COLOR_BLACK);
    
    (void)g;  // Score display omitted for simplicity
}

// === Main Entry Point ===
int main(void) {
    // ALL state on stack - no static variables!
    struct Game game;
    
    // Zero out the struct
    uint8_t *p = (uint8_t *)&game;
    for (uint32_t i = 0; i < sizeof(struct Game); i++) {
        p[i] = 0;
    }
    
    sys_clear();
    sys_activate_keyboard();
    
    draw_border(&game);
    draw_header(&game);
    init_game(&game);
    game.game_running = 1;
    
    while (game.game_running) {
        char c = sys_getchar();
        if (c != 0) {
            switch (c) {
                case 'w': case 'W':
                    if (game.direction != DIR_DOWN) game.next_direction = DIR_UP;
                    break;
                case 's': case 'S':
                    if (game.direction != DIR_UP) game.next_direction = DIR_DOWN;
                    break;
                case 'a': case 'A':
                    if (game.direction != DIR_RIGHT) game.next_direction = DIR_LEFT;
                    break;
                case 'd': case 'D':
                    if (game.direction != DIR_LEFT) game.next_direction = DIR_RIGHT;
                    break;
                case 'r': case 'R':
                    clear_game_area(&game);
                    init_game(&game);
                    break;
                case 'q': case 'Q':
                    game.game_running = 0;
                    break;
            }
        }
        
        if (!game.game_over) {
            move_snake(&game);
            draw_snake(&game);
            draw_food(&game);
            draw_header(&game);
            
            // Simple delay (6 ticks = ~60ms at 100Hz)
            uint32_t start = sys_get_tick();
            while (sys_get_tick() - start < 6);
        } else {
            show_game_over(&game);
            
            c = sys_getchar();
            if (c == 'r' || c == 'R') {
                clear_game_area(&game);
                init_game(&game);
            } else if (c == 'q' || c == 'Q') {
                game.game_running = 0;
            }
        }
    }
    
    sys_clear();
    sys_exit();
    return 0;
}

