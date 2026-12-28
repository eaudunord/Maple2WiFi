#pragma once
// Pico 2 W physical pin 11. Keep the front switch input-only.
#define SETUP_SWITCH_GPIO 8u
static bool setup_switch_armed;
static void setup_switch_init(void){
    gpio_init(SETUP_SWITCH_GPIO);
    gpio_set_dir(SETUP_SWITCH_GPIO,GPIO_IN);
    gpio_set_pulls(SETUP_SWITCH_GPIO,!M2W_SWITCH_ACTIVE_HIGH,M2W_SWITCH_ACTIVE_HIGH);
    setup_switch_armed=false;
}
static bool setup_switch_down(void){
    bool pressed=gpio_get(SETUP_SWITCH_GPIO)==M2W_SWITCH_ACTIVE_HIGH;
    // A stuck switch or a button held through reboot must first be released.
    if(!pressed)setup_switch_armed=true;
    return setup_switch_armed && pressed;
}
