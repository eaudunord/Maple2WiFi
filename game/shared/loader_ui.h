// 640x480 RGB565. All drawing stays in the loader, before game handoff.
#pragma once
typedef struct {uint16_t offset; int8_t x,y; uint8_t w,h,advance;} Glyph;
#include "glyphs.h"
#define COLOR(v) ((((v)>>8)&0xf800)|(((v)>>5)&0x7e0)|(((v)>>3)&31))
enum { bg=COLOR(0x0c1822), panel=COLOR(0x152837), edge=COLOR(0x294256),
       white=COLOR(0xedf6ff), mint=COLOR(0x71e2cb), dim=COLOR(0xb3cad9),
       gold=COLOR(0xffda93), ink=COLOR(0x09242a) };
static void box(int x,int y,int w,int h,int r,int color){
    for(int j=0;j<h;j++){
        int d=j<h-j-1?j:h-j-1,cut=0;
        if(d<r)while((r-cut)*(r-cut)+(r-d)*(r-d)>r*r)cut++;
        for(int i=cut;i<w-cut;i++)vram_s[(y+j)*640+x+i]=color;
    }
}
static const Glyph *letter(const Glyph *font,unsigned c){
    return font+((c>=32 && c<=126?c:'?')-32);
}
static int measure(const Glyph *font,const char *s){
    int w=0;
    while(*s)w+=letter(font,*s++)->advance;
    return w;
}
static int mix(int a,int b,int t){
    if(t==3)return b;
    int u=3-t;
    return ((((a>>11)*u+(b>>11)*t)/3)<<11) |
           (((((a>>5)&63)*u+((b>>5)&63)*t)/3)<<5) |
           (((a&31)*u+(b&31)*t)/3);
}
static void glyph(int x,int y,const Glyph *g,int color){
    for(int j=0,k=0;j<g->h;j++)for(int i=0;i<g->w;i++,k++){
        int a=coverage[g->offset+k/4]>>((k%4)*2)&3;
        int px=x+i+g->x,py=y+j+g->y;
        if(!a || (unsigned)px>=640 || (unsigned)py>=480)continue;
        volatile uint16_t *p=vram_s+py*640+px;
        *p=mix(*p,color,a);
    }
}
static void label(int x,int y,int max,const Glyph *font,int color,const char *s){
    int end=x+max;
    if(measure(font,s)>max){
        font=body;
        if(measure(font,s)>max){
            int dots=measure(font,"...");
            while(*s && x+letter(font,*s)->advance+dots<=end){
                const Glyph *g=letter(font,*s++);
                glyph(x,y,g,color);x+=g->advance;
            }
            s="...";
        }
    }
    while(*s){
        const Glyph *g=letter(font,*s);
        glyph(x,y,g,font==logo && *s=='2'?mint:color);
        x+=g->advance;s++;
    }
}
static void middle(int y,const Glyph *font,int color,const char *s){
    if(measure(font,s)>548)font=body;
    int w=measure(font,s);
    label(w>548?46:(640-w)/2,y,548,font,color,s);
}
static void header(void){
    vid_clear(12,24,34);
    label(44,71,300,logo,white,"Maple2WiFi");
    const char *mode=launch.retail?"Disc":"openMenu";
    const char *version="Loader " STAGE_STRING(M2W_STAGE_RELEASE);
    int x=596-measure(body,version);
    label(x,63,175,body,dim,version);
    box(x-15,47,2,18,0,edge);
    label(x-30-measure(body,mode),63,180,body,dim,mode);
    box(44,95,552,2,0,edge);
}
static void card(void){
    header();
    box(44,119,552,202,0,edge);
    box(46,121,548,198,0,panel);
}
static void show(const char *s){
    header();middle(244,heading,white,s);
}
static void line(unsigned row,const char *s){
    int y=row==3?286:row==4?320:row==5?184:row*32+92;
    if(y<458)middle(y,body,dim,s);
}
static void dot(int x,int y,int radius,int color){
    for(int j=-radius;j<radius;j++)for(int i=-radius;i<radius;i++)
        if((2*i+1)*(2*i+1)+(2*j+1)*(2*j+1)<=4*radius*radius)
            vram_s[(y+j)*640+x+i]=color;
}
static void badge(int x,int y,char key){
    // Default openMenu Folders theme fills, quantized once to RGB565.
    int color=key=='A'?COLOR(0xee4035):key=='B'?COLOR(0x0f75bd):
              key=='Y'?COLOR(0x7cc245):COLOR(0xf6ee31);
    dot(x,y,18,bg);dot(x,y,16,color);
    const Glyph *g=letter(body,key);
    glyph(x-g->x-g->w/2,y-g->y-g->h/2,g,key=='B'?COLOR(0x021323):ink);
}
// Identical glyph advances and a one-pixel heavier stroke for both states.
static void choice_box(int x,int y,int w,const char *text,int selected){
    box(x,y,w,54,0,selected?mint:edge);
    if(!selected)box(x+2,y+2,w-4,50,0,panel);
    if(selected)badge(x+37,y+27,'A');
    for(int dx=0;dx<2;dx++)
        label(x+68+dx,y+34,w-80,body,selected?ink:white,text);
}
static const char *choices[3];
static void draw_choices(int selected){
    choice_box(44,333,552,choices[0],selected==0);
    if(choices[1])choice_box(44,397,choices[2]?270:552,choices[1],selected==1);
    if(choices[2])choice_box(326,397,270,choices[2],selected==2);
}
static void actions(const char *top,const char *left,const char *right){
    choices[0]=top;choices[1]=left;choices[2]=right;
    draw_choices(0);
}
static void notice(const char *tag,const char *name,const char *a,const char *b){
    card();
    dot(82,154,12,gold);dot(82,154,10,panel);
    box(81,147,2,9,0,gold);box(81,158,2,3,0,gold);
    label(104,161,460,body,gold,tag);
    label(70,217,500,heading,white,name);
    label(70,264,500,body,dim,a);
    label(70,293,500,body,dim,b);
}
static void swap_screen(void){
    card();
    label(70,187,500,heading,white,"Insert your game");
    label(70,236,500,body,dim,"Remove the boot disc and insert your");
    label(70,266,500,body,dim,"original GD-ROM. Then close the lid.");
    actions("Check disc",NULL,NULL);
    middle(430,body,dim,"Controller in A  /  Maple2WiFi in D");
}
static void ready_screen(const char *name,const char *type,const char *region,const char *provider){
    card();dot(82,154,12,mint);dot(82,154,10,panel);
    for(int i=0;i<5;i++)box(75+i,153+i,3,3,0,mint);
    for(int i=0;i<10;i++)box(79+i,157-i,3,3,0,mint);
    label(104,161,450,body,mint,"Patch found");
    int w=measure(body,region);if(w>200)w=200;
    label(570-w,161,w,body,dim,region);
    label(70,218,500,heading,white,name);
    label(70,261,150,body,dim,"Connection");
    label(570-measure(body,type),261,340,body,white,type);
    label(70,296,150,body,dim,"Patch source");
    w=measure(body,provider);if(w>340)w=340;
    label(570-w,296,w,body,white,provider);
    actions("Launch with patch","Boot normally","More info");
}
static void detail_row(int i,const char *key,const char *value){
    int y=205+41*i;
    label(70,y,145,body,dim,key);
    int w=measure(body,value);if(w>343)w=343;
    label(570-w,y,w,body,white,value);
    if(i<2)box(70,y+13,500,1,0,edge);
}
