// gameControl.c
#include <stdint.h>
#include "screenControl.h"
#include "gameControl.h"   // se till att denna finns
// #include "buttonControl.h" // inte nödvändig här

extern void print(const char*);
extern void print_hex32(unsigned int);

/* === HW för lite entropi till seed === */
#define REG32(a) (*(volatile uint32_t*)(a))
#define PIXEL_BASE   0x04000100u
#define PB_BUFFER    0x00
#define PB_STATUS    0x0C
#define BTN_BASE     0x040000E0u
#define SW_BASE      0x04000010u

/* === Spelkonstanter (matchar screenControl) === */
#define WIDTH   320
#define HEIGHT  240
#define PADDLE_W     40
#define PADDLE_H     6
#define PADDLE_STEP  6
#define BALL_R       3
#define PADDLE_Y   (HEIGHT - 1 - PADDLE_H - 2)

#define CLAMP(v, lo, hi) do { if ((v) < (lo)) (v) = (lo); else if ((v) > (hi)) (v) = (hi); } while(0)

/* ---- internt state ---- */
static int paddle_x_local = (WIDTH - PADDLE_W)/2;
static int ball_x_local   = WIDTH/2;
static int ball_y_local   = BALL_R;
static int vx = 1;
static int vy = 1;

/* ---- enkel RNG: xorshift32 ---- */
static uint32_t rng_state = 0x12345678u;
static inline void rng_seed(uint32_t s){ if (s) rng_state = s; }
static inline uint32_t rng_next(void){
    uint32_t x = rng_state;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return (rng_state = x);
}
static inline int rand_range(int lo, int hi){             // inklusivt intervall
    uint32_t r = rng_next();
    uint32_t span = (uint32_t)(hi - lo + 1);
    return lo + (int)(r % span);
}

/* ---- spawn från taket, slumpad X och sidledshastighet ---- */
static void spawn_ball_from_top_random(void){
    ball_x_local = rand_range(BALL_R, WIDTH - 1 - BALL_R);
    ball_y_local = BALL_R;          // precis under taket
    vy = 1;                         // nedåt
    vx = rand_range(-2, 2);
    if (vx == 0) vx = 1;            // undvik helt lodrätt
    screen_set_ball(ball_x_local, ball_y_local);
}

/* ===== API som anropas utifrån ===== */
void player_movement(int direction) {
    if (direction) {                          // 1 = vänster
        if (paddle_x_local > 0) paddle_x_local -= PADDLE_STEP;
        if (paddle_x_local < 0) paddle_x_local = 0;
        move_left();
    } else {                                  // 0 = höger
        if (paddle_x_local < WIDTH - PADDLE_W) paddle_x_local += PADDLE_STEP;
        if (paddle_x_local > WIDTH - PADDLE_W) paddle_x_local = WIDTH - PADDLE_W;
        move_right();
    }
}

void init_game(void) {
    /* seed RNG från lite “rörliga” register */
    uint32_t seed = REG32(PIXEL_BASE + PB_BUFFER)
                  ^ REG32(PIXEL_BASE + PB_STATUS)
                  ^ REG32(BTN_BASE)
                  ^ REG32(SW_BASE);
    rng_seed(seed);

    paddle_x_local = (WIDTH - PADDLE_W) / 2;
    screen_set_score(0);

    /* slumpa första bollen från taket */
    spawn_ball_from_top_random();
}

/* lite vinkel beroende på träffpunkt på paddeln */
static void tweak_angle_after_paddle_hit(int hit_x) {
    int center = paddle_x_local + PADDLE_W/2;
    int dx = hit_x - center;                 // negativ = vänsterkant, positiv = högerkant
    int kick = dx / (PADDLE_W/8);            // grovt [-2..2]
    if (kick > 2)  kick = 2;
    if (kick < -2) kick = -2;

    vx += kick;
    CLAMP(vx, -3, 3);
    if (vx == 0) vx = (kick >= 0 ? 1 : -1);  // undvik 0
}

void game_tick(void) {
    int next_x = ball_x_local + vx;
    int next_y = ball_y_local + vy;

    /* väggar */
    if (next_x - BALL_R < 0)              { next_x = BALL_R;                 vx = -vx; }
    if (next_x + BALL_R > WIDTH - 1)      { next_x = (WIDTH-1) - BALL_R;     vx = -vx; }

    /* tak */
    if (next_y - BALL_R < 0)              { next_y = BALL_R;                 vy = -vy; }

    /* paddel (bara när vi är på väg neråt) */
    if (vy > 0) {
        int top_before  = ball_y_local + BALL_R;
        int top_after   = next_y       + BALL_R;
        if (top_before < PADDLE_Y && top_after >= PADDLE_Y) {
            if (next_x >= paddle_x_local && next_x <= paddle_x_local + PADDLE_W - 1) {
                next_y = PADDLE_Y - BALL_R;
                vy = -vy;
                tweak_angle_after_paddle_hit(next_x);
                score_inc();                               // +1 poäng
            }
        }
    }

    /* golv = “förlust” → reset & ny slumpad spawn från taket */
    if (next_y + BALL_R >= HEIGHT) {
        score_reset();
        reset_player_and_ball();                           // ritar paddel + default-boll
        /* ersätt default-bollen med en slumpad i taket */
        spawn_ball_from_top_random();
        return;
    }

    /* uppdatera position */
    ball_x_local = next_x;
    ball_y_local = next_y;
    screen_set_ball(ball_x_local, ball_y_local);
}
