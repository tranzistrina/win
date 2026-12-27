#ifndef INH_CLASSIC_ICONS_H
#define INH_CLASSIC_ICONS_H
/* Original procedurally drawn 32x32 monochrome/color icons. No imported artwork. */
enum { IC_FOLDER, IC_FILES, IC_NOTES, IC_GRAPHICS, IC_MESSAGE, IC_BITS, IC_DECIMAL, IC_INFO, IC_FILE, IC_CLOCK
#ifdef INH_LOCAL_ASSETS
, IC_CALC, IC_PROGRAMS
#endif
};
static void icon_box(wm_canvas*c,int x,int y,int w,int h,uint32_t col){
    wm_fill(c,(wm_rect){x,y,x+w,y+h},col);
}
static void icon_border(wm_canvas*c,int x,int y,int w,int h,uint32_t col){
    wm_frame(c,(wm_rect){x,y,x+w,y+h},col);
}
static void classic_icon(wm_canvas*c,int x,int y,unsigned icon){
#ifdef INH_LOCAL_ASSETS
    static const char *const slots[]={"IC_FOLDER","IC_FILES","IC_NOTES","IC_GRAPHICS","IC_MESSAGE","IC_BITS","IC_DECIMAL","IC_INFO","IC_FILE","IC_CLOCK","IC_CALC","IC_PROGRAMS"};
    if(icon<sizeof(slots)/sizeof(slots[0])&&local_asset_icon(c,x,y,slots[icon]))return;
    if(icon==IC_CALC){if(local_asset_icon(c,x,y,"IC_DECIMAL"))return;icon=IC_DECIMAL;}
    if(icon==IC_PROGRAMS){if(local_asset_icon(c,x,y,"IC_FOLDER"))return;icon=IC_FOLDER;}
#endif
    const uint32_t ink=0x171717,gray=0x909090,paper=0xfffce9,blue=0x17368d,gold=0xf5c65c;
    if(icon==IC_FOLDER||icon==IC_FILES){
        icon_box(c,x+2,y+7,15,7,gold);icon_border(c,x+2,y+7,15,7,ink);
        icon_box(c,x+3,y+12,27,17,0xe2a63b);icon_border(c,x+3,y+12,27,17,ink);
        icon_box(c,x+5,y+14,23,2,0xffffb3);
        if(icon==IC_FILES){
            icon_box(c,x+9,y+3,17,21,paper);icon_border(c,x+9,y+3,17,21,ink);
            for(int i=0;i<4;++i)icon_box(c,x+12,y+7+i*4,11,1,gray);
        }
    }else if(icon==IC_NOTES||icon==IC_FILE){
        icon_box(c,x+5,y+2,23,29,gray);icon_box(c,x+3,y+1,23,28,paper);icon_border(c,x+3,y+1,23,28,ink);
        icon_box(c,x+20,y+1,6,6,gold);icon_border(c,x+20,y+1,6,6,ink);
        for(int i=0;i<5;++i)icon_box(c,x+7,y+10+i*3,15-i%2*4,1,blue);
        if(icon==IC_NOTES){
            for(int i=0;i<7;++i)icon_box(c,x+7+i*3,y+26-i*3,3,3,0xe7a342);
            wm_line(c,x+6,y+29,x+9,y+26,ink);icon_box(c,x+25,y+7,3,3,0x983023);
        }
    } else if(icon==IC_GRAPHICS){
        icon_box(c,x+2,y+1,28,24,paper);icon_border(c,x+2,y+1,28,24,ink);
        icon_box(c,x+4,y+3,24,2,blue);
        icon_box(c,x+6,y+8,8,7,0xb85131);icon_box(c,x+15,y+9,10,8,0x278e83);
        wm_line(c,x+8,y+20,x+24,y+7,ink);
        icon_box(c,x+9,y+25,14,3,gray);icon_box(c,x+4,y+28,24,2,ink);
    }else if(icon==IC_MESSAGE){
        icon_box(c,x+2,y+4,28,19,paper);icon_border(c,x+2,y+4,28,19,ink);
        icon_box(c,x+4,y+6,24,3,blue);
        wm_line(c,x+8,y+14,x+12,y+18,ink);wm_line(c,x+12,y+18,x+22,y+10,ink);
        icon_box(c,x+10,y+23,4,4,paper);wm_line(c,x+10,y+27,x+17,y+22,ink);
    }else if(icon==IC_BITS){
        icon_box(c,x+4,y+4,24,24,0x20344b);icon_border(c,x+4,y+4,24,24,ink);
        for(int i=0;i<4;++i){icon_box(c,x+1,y+7+i*6,3,2,gray);icon_box(c,x+28,y+7+i*6,3,2,gray);}
        for(int i=0;i<4;++i)for(int j=0;j<4;++j)if((i+j)%3)icon_box(c,x+8+i*4,y+8+j*4,2,2,0x92ffad);
    }else if(icon==IC_CLOCK){
        for(int yy=1;yy<31;++yy)for(int xx=1;xx<31;++xx){int dx=xx-16,dy=yy-16,rr=dx*dx+dy*dy;
            if(rr<=225)wm_pixel(c,x+xx,y+yy,rr>180?ink:paper);}
        for(int i=0;i<4;++i){int xx=i==1?26:i==3?6:15,yy=i==0?6:i==2?26:15;icon_box(c,x+xx,y+yy,2,2,blue);}
        wm_line(c,x+16,y+16,x+16,y+7,blue);wm_line(c,x+16,y+16,x+22,y+19,ink);icon_box(c,x+15,y+15,3,3,ink);
    }else if(icon==IC_DECIMAL){
        icon_box(c,x+5,y+1,23,30,gray);icon_border(c,x+5,y+1,23,30,ink);
        icon_box(c,x+8,y+4,17,7,0xb9e8ac);icon_border(c,x+8,y+4,17,7,ink);
        for(int i=0;i<3;++i)for(int j=0;j<3;++j)icon_box(c,x+9+i*5,y+15+j*5,3,3,i==2&&j==2?gold:paper);
    }else{
        icon_box(c,x+4,y+3,25,25,paper);icon_border(c,x+4,y+3,25,25,ink);
        icon_box(c,x+6,y+5,21,4,blue);icon_box(c,x+14,y+11,5,4,blue);icon_box(c,x+14,y+17,5,9,blue);
    }
}
#endif
