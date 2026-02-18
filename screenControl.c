#include <stdint.h>
extern void print(const char*);
extern void print_hex32(unsigned int);

/* ===== Pixel Buffer DMA (320x240, 8-bit RGB 3-3-2) ===== */
#define REG32(a) (*(volatile uint32_t *)(a))
#define PIXEL_BASE     0x04000100u
#define PB_BUFFER        0x00  /* front buffer addr (write=swap trigger) */
#define PB_BACKBUFFER    0x04  /* back buffer addr  */
#define PB_RESOLUTION    0x08  /* [31:16]=Y, [15:0]=X */
#define PB_STATUS        0x0C  /* [7:4]=bytes/px, [1]=A(addr mode), [0]=S(swap busy)
                                  [23:16]=X bits, [31:24]=Y bits */

/* ===== Colors ===== */
#define COLOR_BLACK 0x00
#define COLOR_WHITE 0xFF

/* ===== Screen state ===== */
static volatile uint8_t *front_buf;
static volatile uint8_t *back_buf;
static int SCR_W, SCR_H;
static int BYTES_PER_PIXEL;
static int X_BITS, Y_BITS;
static int ADDR_MODE_CONSEC;  // 1 = consecutive, 0 = X-Y
/* ===== Game state ===== */
static int score = 0;

/* Paddle (player) */
static const int PADDLE_W = 40;
static const int PADDLE_H = 6;
static const int PADDLE_STEP = 6;
static int paddle_x;
static int paddle_y;

/* Ball */
static const int BALL_R = 3;
static int ball_x, ball_y;

/* ---------- pixel helpers ---------- */
static inline uint32_t pixel_offset(int x, int y) {
    if (ADDR_MODE_CONSEC) {             // linjär: y*W + x
        return (uint32_t)(y * SCR_W + x);
    } else {                            // X-Y: (y<<X_BITS) | x
        return ((uint32_t)y << X_BITS) | (uint32_t)x;
    }
}

static inline void putp(volatile uint8_t *buf, int x, int y, uint8_t c) {
    if ((unsigned)x < (unsigned)SCR_W && (unsigned)y < (unsigned)SCR_H)
        buf[pixel_offset(x, y) * BYTES_PER_PIXEL] = c;
}
static void clear_to_color(volatile uint8_t *buf, uint8_t c) {
    uint32_t n = (uint32_t)SCR_W * (uint32_t)SCR_H * (uint32_t)BYTES_PER_PIXEL;
    for (uint32_t i=0;i<n;++i) buf[i] = c;
}
static void draw_fill_rect(volatile uint8_t *buf,int x0,int y0,int x1,int y1,uint8_t c){
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 >= SCR_W) x1 = SCR_W - 1;
    if (y1 >= SCR_H) y1 = SCR_H - 1;
    for (int y=y0; y<=y1; ++y)
        for (int x=x0; x<=x1; ++x)
            putp(buf, x, y, c);
}
static void draw_fill_circle(volatile uint8_t *buf,int cx,int cy,int r,uint8_t c){
    int r2=r*r;
    for(int dy=-r;dy<=r;++dy) for(int dx=-r;dx<=r;++dx)
        if(dx*dx+dy*dy<=r2) putp(buf,cx+dx,cy+dy,c);
}/* ----- 5x7 text (Score) ----- */
/* ----- 5x7 text (Score) – kolumnvis, LSB = översta raden ----- */
static const uint8_t FONT5x7[][5] = {
    /* ' '  */ {0x00,0x00,0x00,0x00,0x00},
    /* ':'  */ {0x00,0x14,0x00,0x14,0x00},
    /* '0'  */ {0x3E,0x51,0x49,0x45,0x3E},
    /* '1'  */ {0x00,0x42,0x7F,0x40,0x00},
    /* '2'  */ {0x42,0x61,0x51,0x49,0x46},
    /* '3'  */ {0x21,0x41,0x45,0x4B,0x31},
    /* '4'  */ {0x18,0x14,0x12,0x7F,0x10},
    /* '5'  */ {0x27,0x45,0x45,0x45,0x39},
    /* '6'  */ {0x3C,0x4A,0x49,0x49,0x30},
    /* '7'  */ {0x01,0x71,0x09,0x05,0x03},
    /* '8'  */ {0x36,0x49,0x49,0x49,0x36},
    /* '9'  */ {0x06,0x49,0x49,0x29,0x1E},
    /* 'S'  */ {0x26,0x49,0x49,0x49,0x32},
    /* 'c'  */ {0x1C,0x22,0x22,0x22,0x14},
    /* 'o'  */ {0x1C,0x22,0x22,0x22,0x1C},
    /* 'r'  */ {0x00,0x3E,0x04,0x02,0x02},
    /* 'e'  */ {0x1C,0x2A,0x2A,0x2A,0x18},
};

static int glyph_index(char ch) {
    if (ch == ' ') return 0;
    if (ch == ':') return 1;
    if (ch >= '0' && ch <= '9') return 2 + (ch - '0');  // 0..9
    if (ch == 'S') return 12;
    if (ch == 'c') return 13;
    if (ch == 'o') return 14;
    if (ch == 'r') return 15;
    if (ch == 'e') return 16;
    return 0; // fallback space
}

static void draw_text(volatile uint8_t *buf,int x,int y,const char*s){
    for(int i=0;s[i];++i) draw_char5x7(buf,x+i*6,y,s[i]);
}
static void draw_score(volatile uint8_t *buf,int x,int y,int s){
    char label[20] = {'S','c','o','r','e',':',' ',0};
    int pos = 7, t = s;
    if (t==0) label[pos++]='0';
    else{
        char tmp[10]; int k=0;
        while(t>0){ tmp[k++] = '0'+(t%10); t/=10; }
        for(int i=k-1;i>=0;--i) label[pos++]=tmp[i];
    }
    label[pos]=0;
    draw_text(buf,x,y,label);
}

/* ----- buffer swap ----- */
static void swap_buffers_and_wait(void){
    // (valfritt) säkerställ att BackBuffer != 0, annars hoppa över swap
    uint32_t bb = REG32(PIXEL_BASE + PB_BACKBUFFER);
    if (bb == 0u) return;

    // trigga swap: skriv VAD SOM HELST till Buffer (värdet ignoreras)
    REG32(PIXEL_BASE + PB_BUFFER) = 0xDEADBEEF;

    // vänta tills S=0 → bytet klart
    while (REG32(PIXEL_BASE + PB_STATUS) & 0x1) { }

    front_buf = (volatile uint8_t *)REG32(PIXEL_BASE + PB_BUFFER);
    back_buf  = (volatile uint8_t *)REG32(PIXEL_BASE + PB_BACKBUFFER);
}


/* ----- render ----- */
static void render_scene(void){
    volatile uint8_t *buf = front_buf;      // <— skriv bara till front
    clear_to_color(buf, COLOR_WHITE);
    draw_fill_rect(buf, paddle_x, paddle_y,
                   paddle_x + PADDLE_W - 1, paddle_y + PADDLE_H - 1, COLOR_BLACK);
    draw_fill_circle(buf, ball_x, ball_y, BALL_R, COLOR_BLACK);
    draw_score(buf, 4, 4, score);
    // ingen swap här
}


static void vga_fill_white_test(void){
    volatile uint8_t *buf = (volatile uint8_t *)REG32(PIXEL_BASE + PB_BUFFER);
    uint32_t n = (uint32_t)SCR_W * (uint32_t)SCR_H * (uint32_t)BYTES_PER_PIXEL;
    for (uint32_t i = 0; i < n; ++i) buf[i] = 0xFF;   // vit = 0xFF för 8bpp eller 0xFFFF för 16bpp (vi fyller alla bytes ändå)
    // hörn + center svarta prickar
    putp(buf, 0, 0, COLOR_BLACK);
    putp(buf, SCR_W-1, 0, COLOR_BLACK);
    putp(buf, 0, SCR_H-1, COLOR_BLACK);
    putp(buf, SCR_W-1, SCR_H-1, COLOR_BLACK);
    putp(buf, SCR_W/2, SCR_H/2, COLOR_BLACK);
}


void dump_vga_regs(void){
    unsigned buf = REG32(PIXEL_BASE + PB_BUFFER);
    unsigned bb  = REG32(PIXEL_BASE + PB_BACKBUFFER);
    unsigned res = REG32(PIXEL_BASE + PB_RESOLUTION);
    unsigned st  = REG32(PIXEL_BASE + PB_STATUS);

    print("VGA regs:\n  BUFFER=");    print_hex32(buf);  print("\n");
    print("  BACKBUF=");              print_hex32(bb);   print("\n");
    print("  RES   =");               print_hex32(res);  print("\n");
    print("  STATUS=");               print_hex32(st);   print("\n");
}

void screen_init(void){
    uint32_t res = REG32(PIXEL_BASE + PB_RESOLUTION);
    uint32_t st  = REG32(PIXEL_BASE + PB_STATUS);
    SCR_W = (int)(res & 0xFFFF);
    SCR_H = (int)(res >> 16);
    uint32_t b_raw = (st >> 4) & 0xF;   // B-fältet
    BYTES_PER_PIXEL = (int)(b_raw + 1); // 0->1B, 1->2B, 2->3B, 3->4B

    X_BITS = (int)((st >> 16) & 0xFF);
    Y_BITS = (int)((st >> 24) & 0xFF);
    ADDR_MODE_CONSEC = (int)((st >> 1) & 0x1);  // 1 = consecutive

    front_buf = (volatile uint8_t *)REG32(PIXEL_BASE + PB_BUFFER);
    back_buf  = (volatile uint8_t *)REG32(PIXEL_BASE + PB_BACKBUFFER);

    dump_vga_regs();  // <-- skriv ut så vi ser vad HW säger

    paddle_x = (SCR_W - PADDLE_W) / 2;
    paddle_y = SCR_H - 1 - PADDLE_H - 2;
    ball_x   = SCR_W / 2;
    ball_y   = BALL_R;
    score = 0;

    // Kör vit-test direkt
    vga_fill_white_test();   // <--- läggs till nedan
}

void move_left(void){
    if (paddle_x > 0) paddle_x -= PADDLE_STEP;
    if (paddle_x < 0) paddle_x = 0;
    render_scene();
}

void move_right(void){
    if (paddle_x < SCR_W - PADDLE_W) paddle_x += PADDLE_STEP;
    if (paddle_x > SCR_W - PADDLE_W) paddle_x = SCR_W - PADDLE_W;
    render_scene();
}

/* score-funktioner */
void score_inc(void){ score++; render_scene(); }
void score_reset(void){ score = 0; render_scene(); }

/* reset endast spelare + boll (inte score) */
void reset_player_and_ball(void){
    paddle_x = (SCR_W - PADDLE_W) / 2;
    paddle_y = SCR_H - 1 - PADDLE_H - 2;
    ball_x   = SCR_W / 2;
    ball_y   = BALL_R;
    render_scene();
}

/* (ev. nyttiga setters) */
void screen_set_ball(int x,int y){ ball_x=x; ball_y=y; render_scene(); }
void screen_set_score(int s){ score=s; render_scene(); }
