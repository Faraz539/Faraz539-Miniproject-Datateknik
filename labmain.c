#include <stdint.h>
#include "buttonControl.h"
#include "screenControl.h"
#include "gameControl.h"   


extern void print(const char*);

void handle_interrupt(unsigned cause){}

int main(void) {
    screen_init();
    init_game();  
    check_control();    
    return 0;
}
