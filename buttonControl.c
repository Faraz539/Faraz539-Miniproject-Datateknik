#include <stdint.h>
#include "buttonControl.h"
#include "gameControl.h"

extern void print(const char*);
extern void print_hex32(unsigned int);


#define BTN_BASE 0x040000E0u  // GPIO Expansion (externa knappar på pin0, pin1, ...)
#define BTN1_BASE 0x040000D0u  // GPIO Expansion (externa knappar på pin0, pin1, ...)
#define SW_BASE  0x04000010u  // Onboard Toggle Switches (in)

#define IORD(base, off) (*((volatile uint32_t *)((base) + (off))))
#define PIO_DATA_OFST 0x0

void handle_left(){
    player_movement(1);
}

void handle_right(){
    player_movement(0);
}

void wait_reset(){
    for (;;) {
        uint32_t BTNS = IORD(BTN1_BASE, PIO_DATA_OFST);
        int BTN1 = ((~BTNS) & 1u) ? 1 : 0;  // knapp på GPIO[1]
        print("INT_STATUS: "); print(BTN1 ? "1" : "0"); print("\n");
        if (BTN1 == 0) { // knapp på GPIO[0]
            print("interupt handled\n");
            break;
        }
        for (volatile int i = 0; i < 30000; ++i) {}
    }
}

void a(){}

void check_control(){
    for (;;) {
        int speed = 100000; // Justera för att ändra hastighet
        game_tick();
        // Läs knappar (active-low på många kort → invertera)
        uint32_t btn_raw = IORD(BTN_BASE, PIO_DATA_OFST);
        int btn0 = ((~btn_raw) & 1u) ? 1 : 0;  // knapp på GPIO[0]
        int btn1 = ((~btn_raw) & 2u) ? 1 : 0;  // knapp på GPIO[1]
        
        // Läs switchar (brukar vara active-high)
        uint32_t sw_raw = IORD(SW_BASE, PIO_DATA_OFST);
        int sw0 = (sw_raw & 1u) ? 1 : 0;       // SW0
        int sw1 = (sw_raw & 2u) ? 1 : 0;       // SW1
        
        if (btn0 || sw1) { 
            if (btn1 || sw0) a();
            else handle_left();
        }
        if (btn1 || sw0) {
            if (btn0 || sw1) a();
            else handle_right();
        }

        // write all states to screen
        print("BTN0: "); print(btn0 ? "1" : "0"); print(", ");
        print("BTN1: "); print(btn1 ? "1" : "0"); print(", ");
        print("SW0: ");  print(sw0  ? "1" : "0");  print(", ");
        print("SW1: ");  print(sw1  ? "1" : "0");  print("\n");        

        // liten throttling så det går att läsa
        for (volatile int i = 0; i < speed; ++i) {}
    }
}