#include "usb_boot.h"
bool hid_find_pipe(const uint8_t*p,size_t n,unsigned want,hid_pipe*out){
    if(!p||!out||want>2||n<9||p[0]<9||p[1]!=2||!p[4]||!p[5])return false;
    size_t end=p[2]|((size_t)p[3]<<8);if(end>n||end<p[0])return false;
    uint8_t proto=0,iface=0;hid_pipe best={0};
    for(size_t i=p[0];i<end;){
        if(end-i<2)return false;
        size_t l=p[i];if(l<2||l>end-i)return false;
        if(p[i+1]==4){
            if(l<9)return false;
            iface=p[i+2];uint8_t v=p[i+7];proto=0;
            if(p[i+3]==0&&p[i+4]&&p[i+5]==3&&p[i+6]==1&&(v==1||v==2)&&(!want||v==want))proto=v;
        }else if(p[i+1]==5){
            if(l<7)return false;
            uint8_t addr=p[i+2],attr=p[i+3];uint16_t size=(uint16_t)(p[i+4]|((unsigned)p[i+5]<<8));
            if(!best.proto&&proto&&(addr&0xf0)==0x80&&(addr&15)&&((attr&3)==3)&&
               p[i+6]&&size>=(proto==1?8:3)&&size<=64)
                best=(hid_pipe){p[5],iface,proto,addr,p[i+6],size};
        }else if(p[i+1]==2)return false;
        i+=l;
    }
    if(!best.proto)return false;
    *out=best;return true;
}
