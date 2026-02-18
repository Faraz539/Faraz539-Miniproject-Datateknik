#include <stdint.h>
#include "buttonControl.h"
#include "screenControl.h"
#include "gameControl.h"   


extern void print(const char*);

void handle_interrupt(unsigned cause){}

int main(void) {
    screen_init();
    init_game();        // <-- ny
    check_control();    // din loop som anropar game_tick()
    return 0;
}
