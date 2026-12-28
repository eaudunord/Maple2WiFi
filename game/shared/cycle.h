#pragma once
// Header format at each final destination. The local boot loader supplies
// both lengths and CRCs. The Pico chooses neither addresses nor sizes.
typedef struct {unsigned length,hash;} Part;
typedef struct {Part game,web;unsigned generation;} Pair;
typedef struct {void (*start)(void);Pair pair;} Image;
#define GAME 0x8c177ea0u
#define WEB 0x8c00ca00u
#define LOW 0x8c008300u
#define APP 0x8c010000u
#define GAME_SIZE_CC 0x176160u
#define GAME_CRC_CC 0x83e2ca42u
#define WEB_SIZE_CC 0x2aeaa4u
#define WEB_CRC_CC 0xceec9661u
static int receive_image(unsigned dest,unsigned cap,Part part,Pair pair){
    Image *im=(Image*)(dest|0x20000000u);
    if(part.length<sizeof(Image) || !pull((uint8_t*)im,cap,part.length,part.hash,fetch))return 0;
    im->pair=pair;
    return 1;
}
