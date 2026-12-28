// Build twice with M2W_SWITCH_ACTIVE_HIGH set to 0 and 1.
#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#define GPIO_IN 0
static bool level;
static void gpio_init(unsigned pin){assert(pin==8);}
static void gpio_set_dir(unsigned pin,bool dir){assert(pin==8 && dir==GPIO_IN);}
static void gpio_set_pulls(unsigned pin,bool up,bool down){
    assert(pin==8 && up!=down && down==M2W_SWITCH_ACTIVE_HIGH);
}
static bool gpio_get(unsigned pin){assert(pin==8);return level;}
#include "setup_switch.h"
int main(void){
    level=M2W_SWITCH_ACTIVE_HIGH;
    setup_switch_init();
    for(int i=0;i<240;i++)assert(!setup_switch_down());
    level=!level;
    assert(!setup_switch_down());
    level=!level;
    assert(setup_switch_down());
    assert(setup_switch_down());
    level=!level;
    assert(!setup_switch_down());
    return 0;
}
