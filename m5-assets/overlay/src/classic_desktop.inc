/* Original classic presentation for native desktop and real Win16 clients.
 * Included by shell.c: e is the serialized runtime state, never global GUI
 * input injected into a guest without the explicit route in classic_input.inc.
 */
#include "classic_icons.h"
enum { CG_PM=1,CG_MAIN,CG_ACC,CG_FILES,CG_GUEST,CG_DIALOG,CG_READER };
enum { MN_NONE, MN_FILE, MN_OPTIONS, MN_WINDOW, MN_HELP, MN_FRAME, MN_FM_FILE, MN_FM_VIEW, MN_FM_DISK, MN_FM_HELP };
static const uint32_t cbg=0xc0c0c0,cwhite=0xffffff,cink=0x202020,cblue=0x000080,cgray=0x808080;
static const wm_rect init_bounds[8]={
    {0,0,1,1},{92,150,638,478},{3,43,473,265},{24,64,495,288},
    {0,0,578,375},{184,138,544,362},{165,121,475,352},{106,116,533,389}
};
static uint16_t focused(void);
static bool open_selected(void);
static void close_app(const char *);
static void render(void);
static bool hit(wm_rect r,int x,int y){return x>=r.l&&x<r.r&&y>=r.t&&y<r.b;}
static int limit_i(int x,int a,int b){return x<a?a:x>b?b:x;}
static bool ui_glyph(void*unused,uint32_t ch,wm_glyph*g){
    (void)unused;
#ifdef INH_LOCAL_ASSETS
    if(local_asset_glyph("SHELL_FONT",ch,g,8,11,8))return true;
#endif
    if(ch==0xa9){g->w=7;g->h=11;g->advance=8;uint8_t rows[]={0x1c,0x22,0x49,0x55,0x51,0x51,0x55,0x49,0x22,0x1c,0};for(unsigned y=0;y<11;++y)g->rows[y]=rows[y];return true;}
    if(ch<32||ch>126)return false;
    g->w=7;g->h=11;g->advance=8;
    for(unsigned y=0;y<11;++y){uint8_t src=font[ch-32][y*7/11];uint32_t r=0;
        for(unsigned x=0;x<7;++x)if(src&(1u<<(4-(x*5/7))))r|=1u<<x;
        g->rows[y]=r;
    }return true;
}
static void ui_text(wm_canvas*c,int x,int y,const char*s,uint32_t color){
    uint32_t cp[86];size_t n=0;while(n<SIZE(cp)&&s[n]){cp[n]=(uint8_t)s[n];++n;}wm_text(c,x,y,cp,n,ui_glyph,0,color);
}
static void ui_bold(wm_canvas*c,int x,int y,const char*s,uint32_t color){ui_text(c,x,y,s,color);ui_text(c,x+1,y,s,color);}
static unsigned textwidth(const char*s){unsigned n=0;
#ifdef INH_LOCAL_ASSETS
    unsigned w=0;while(s[n]&&n<86){wm_glyph g;if(ui_glyph(0,(uint8_t)s[n++],&g))w+=g.advance;}return w;
#else
    while(s[n]&&n<86)++n;return n*8;
#endif
}
static void centered(wm_canvas*c,int l,int t,int w,const char*s,uint32_t col){ui_text(c,l+(w-(int)textwidth(s))/2,t,s,col);}
static void edge(wm_canvas*c,int l,int t,int r,int b,bool sunken){
    uint32_t top=sunken?0x505050:0xffffff,bot=sunken?0xffffff:0x404040;
    wm_line(c,l,t,r-1,t,top);wm_line(c,l,t,l,b-1,top);wm_line(c,l,b-1,r-1,b-1,bot);wm_line(c,r-1,t,r-1,b-1,bot);
}
static void button(wm_canvas*c,int l,int t,int r,int b){rect(c,l,t,r,b,cbg);edge(c,l,t,r,b,false);}
static unsigned which(wm_handle h){for(unsigned i=1;i<SIZE(e.frame);++i)if(e.frame[i]==h)return i;return 0;}
static bool geometry_of(unsigned id,wm_rect*r){return id&&id<SIZE(e.frame)&&wm_screen_bounds(&e.desk,e.frame[id],r,0)==WM_OK;}
static bool shown(unsigned id){wm_info q;return id&&wm_query(&e.desk,e.frame[id],&q)==WM_OK&&(q.flags&WM_VISIBLE);}
static void raise_frame(unsigned id){
    if(!id||id>=SIZE(e.frame))return;
    if(id==CG_MAIN||id==CG_ACC)(void)wm_raise(&e.desk,e.frame[CG_PM]);
    (void)wm_show(&e.desk,e.frame[id],true);(void)wm_raise(&e.desk,e.frame[id]);(void)wm_set_focus(&e.desk,e.frame[id]);
}
static void show_frame(unsigned id){if(id==CG_MAIN||id==CG_ACC)(void)wm_show(&e.desk,e.frame[CG_PM],true);raise_frame(id);}
static void minimize_frame(unsigned id){
    if(id==CG_DIALOG)return;
    (void)wm_show(&e.desk,e.frame[id],false);
    if(id==CG_MAIN||id==CG_ACC)raise_frame(CG_PM);
    else if(id!=CG_PM&&shown(CG_PM))raise_frame(CG_PM);
}
static void reset_layout(void){
    for(unsigned i=1;i<=CG_FILES;++i){(void)wm_set_bounds(&e.desk,e.frame[i],init_bounds[i]);(void)wm_show(&e.desk,e.frame[i],true);e.maximized[i]=false;}
    raise_frame(CG_FILES);raise_frame(CG_MAIN);raise_frame(CG_ACC);
    m2_log("M5 DESKTOP LAYOUT RESET\n");
}
static wm_rect fit_frame(unsigned id,int x,int y,int w,int h){
    int l=0,t=0,r=(int)M3_W,b=(int)M3_H;
    if(id==CG_MAIN||id==CG_ACC){wm_info pm;(void)wm_query(&e.desk,e.frame[CG_PM],&pm);l=5;t=49;r=pm.bounds.r-pm.bounds.l-5;b=pm.bounds.b-pm.bounds.t-17;}
    if(w>r-l)w=r-l;
    if(h>b-t)h=b-t;
    x=limit_i(x,l,r-w);y=limit_i(y,t,b-h);return (wm_rect){x,y,x+w,y+h};
}
static void maximize_frame(unsigned id){
    wm_info q;if(!id||id==CG_DIALOG||wm_query(&e.desk,e.frame[id],&q)!=WM_OK)return;
    if(e.maximized[id]){(void)wm_set_bounds(&e.desk,e.frame[id],e.restore[id]);e.maximized[id]=false;}
    else{
        e.restore[id]=q.bounds;wm_rect r=fit_frame(id,0,0,2000,2000);
        (void)wm_set_bounds(&e.desk,e.frame[id],r);e.maximized[id]=true;
    }raise_frame(id);m2_log("M5 FRAME MAXIMIZE/RESTORE\n");
}
static bool desktop_init(void){
    wm_surface s={e.fb,SIZE(e.fb),M3_W,M3_W,M3_H};
    if(wm_init(&e.desk,&s,0x008080)!=WM_OK)return false;
    const unsigned order[]={CG_FILES,CG_PM,CG_MAIN,CG_ACC,CG_GUEST,CG_DIALOG,CG_READER};
    for(unsigned i=0;i<SIZE(order);++i){unsigned id=order[i];wm_info q={
        .parent=(id==CG_MAIN||id==CG_ACC)?e.frame[CG_PM]:0,.bounds=init_bounds[id],
        .color=cbg,.flags=WM_FOCUSABLE|(id<=CG_FILES?WM_VISIBLE:0),.tag=id};
        if(wm_create(&e.desk,&q,&e.frame[id])!=WM_OK)return false;
        e.restore[id]=q.bounds;
    }
    raise_frame(CG_ACC);e.desk_ready=true;e.last_hit=-1;return true;
}
static bool accessory(unsigned i){return i<e.count&&(!strcmp(e.files[i].name,"NOTES.EXE")||!strcmp(e.files[i].name,"WIN16APP.EXE")||!strcmp(e.files[i].name,"CALC.EXE")||!strcmp(e.files[i].name,"CLOCK.EXE"));}
static unsigned item_icon(const char*n){
    if(!strcmp(n,"NOTES.EXE"))return IC_NOTES;
    if(!strcmp(n,"CALC.EXE"))return
#ifdef INH_LOCAL_ASSETS
        IC_CALC;
#else
        IC_DECIMAL;
#endif
    if(!strcmp(n,"CLOCK.EXE"))return IC_CLOCK;
    if(!strcmp(n,"FILEPROB.EXE"))return IC_FILES;
    if(!strcmp(n,"GDITEST.EXE"))return IC_GRAPHICS;
    if(!strcmp(n,"MSGDEMO.EXE"))return IC_MESSAGE;
    if(!strcmp(n,"BITS.EXE"))return IC_BITS;
    if(!strcmp(n,"DECI.EXE"))return IC_DECIMAL;
    return IC_INFO;
}
static const char*item_name(const char*n){
    if(!strcmp(n,"NOTES.EXE"))return "Notes";
    if(!strcmp(n,"CALC.EXE"))return "Calculator";
    if(!strcmp(n,"CLOCK.EXE"))return "Clock";
    if(!strcmp(n,"FILEPROB.EXE"))return "File Test";
    if(!strcmp(n,"GDITEST.EXE"))return "Graphics";
    if(!strcmp(n,"MSGDEMO.EXE"))return "Messages";
    if(!strcmp(n,"BITS.EXE"))return "Bit Logic";
    if(!strcmp(n,"DECI.EXE"))return "Decimal";
    if(!strcmp(n,"WIN16APP.EXE"))return "Win16 App";
    return n;
}
#define ITEM_FILES 100u
#define ITEM_HELP 101u
static unsigned group_items(unsigned id,unsigned out[12]){
    unsigned n=0;if(id==CG_MAIN)out[n++]=ITEM_FILES;
    for(unsigned i=0;i<e.count;++i)if(accessory(i)==(id==CG_ACC))out[n++]=i;
    if(id==CG_ACC)out[n++]=ITEM_HELP;
    return n;
}
static void focus_selected_group(void){show_frame(accessory(e.selected)?CG_ACC:CG_MAIN);}
static wm_rect icon_cell(int w,unsigned i){
    unsigned cols=(unsigned)(w>80?(w-20)/75:1);if(!cols)cols=1;
    int x=8+(int)(i%cols)*75,y=27+(int)(i/cols)*67;
    return (wm_rect){x,y,x+76,y+65};
}
static void frame_title(wm_canvas*c,unsigned id,int w,int h,const char*title){
    bool active=wm_get_focus(&e.desk)==e.frame[id]||
        (id==CG_PM&&(wm_get_focus(&e.desk)==e.frame[CG_MAIN]||wm_get_focus(&e.desk)==e.frame[CG_ACC]));
    rect(c,0,0,w,h,cbg);wm_frame(c,(wm_rect){0,0,w,h},0x222222);edge(c,1,1,w-1,h-1,false);
    edge(c,3,3,w-3,h-3,true);
    int top=5,bottom=23;
    rect(c,5,top,w-5,bottom,active?cblue:0xb0b0b0);
    button(c,5,top,23,bottom);rect(c,9,13,19,15,0x383838);
    button(c,w-41,top,w-23,bottom);button(c,w-23,top,w-5,bottom);
    for(int k=0;k<4;++k){rect(c,w-37+k,10+k,w-28-k,11+k,cink);rect(c,w-19+k,13-k,w-10-k,14-k,cink);}
    wm_canvas titleclip=*c;wm_clip(&titleclip,(wm_rect){24,top,w-42,bottom});ui_bold(&titleclip,24+(w-66-(int)textwidth(title))/2,8,title,active?cwhite:cink);
}
static void scroll_frame(wm_canvas*c,int w,int h){
    rect(c,w-20,25,w-5,h-19,cbg);edge(c,w-20,25,w-5,h-19,true);
    button(c,w-20,25,w-5,40);button(c,w-20,h-34,w-5,h-19);
    for(int k=0;k<4;++k){rect(c,w-16+k,31-k,w-9-k,32-k,cink);rect(c,w-16+k,h-28+k,w-9-k,h-27+k,cink);}
    rect(c,5,h-18,w-19,h-5,cbg);edge(c,5,h-18,w-19,h-5,true);
}
static void group_draw(wm_canvas*c,unsigned id,int w,int h){
    rect(c,5,24,w-5,h-5,cwhite);edge(c,5,24,w-5,h-5,true);
    scroll_frame(c,w,h);
    unsigned items[12],n=group_items(id,items);
    wm_canvas pane=*c;wm_clip(&pane,(wm_rect){7,26,w-21,h-19});
    for(unsigned i=0;i<n;++i){unsigned a=items[i];wm_rect r=icon_cell(w,i);
        classic_icon(&pane,r.l+22,r.t+4,a==ITEM_FILES?IC_FILES:a==ITEM_HELP?IC_INFO:item_icon(e.files[a].name));
        const char*name=a==ITEM_FILES?"File Manager":a==ITEM_HELP?"About":item_name(e.files[a].name);
        const bool active=a<e.count&&e.selected==a;
        int left=r.l+(76-(int)textwidth(name))/2;
        if(active)rect(&pane,left-2,r.t+42,left+(int)textwidth(name)+2,r.t+56,cblue);
        if(a==ITEM_FILES){
            centered(&pane,r.l,r.t+42,76,"File",cink);centered(&pane,r.l,r.t+54,76,"Manager",cink);
        } else centered(&pane,r.l,r.t+43,76,name,active?cwhite:cink);
    }
}
static void manager_draw(wm_canvas*c,int w,int h){
    rect(c,5,24,w-5,44,cwhite);edge(c,5,24,w-5,44,true);
    ui_bold(c,12,28,"File",cink);ui_bold(c,57,28,"Options",cink);ui_bold(c,124,28,"Window",cink);ui_bold(c,187,28,"Help",cink);
    rect(c,6,46,w-6,h-20,cwhite);edge(c,6,46,w-6,h-20,true);
    rect(c,6,h-19,w-6,h-5,cbg);edge(c,6,h-19,w-6,h-5,true);
    wm_canvas status=*c;wm_clip(&status,(wm_rect){9,h-18,w-9,h-5});ui_text(&status,11,h-17,e.status,cink);
    if(!shown(CG_MAIN)){classic_icon(c,18,h-65,IC_FOLDER);ui_text(c,16,h-30,"Main",cink);}
    if(!shown(CG_ACC)){classic_icon(c,107,h-65,IC_FOLDER);ui_text(c,88,h-30,"Accessories",cink);}
}
static void collect_file(void*ctx,const w31f_entry*ent){(void)ctx;
    if(e.fs_count<SIZE(e.fs_items)&&ent->name[0]!='.')e.fs_items[e.fs_count++]=*ent;}
static void refresh_files(void){
    e.fs_count=0;
    if(e.source_data)(void)w31f_list(&e.volume,"/",collect_file,0);
    unsigned n=e.source_data?e.fs_count:e.count;if(e.file_selected>=n)e.file_selected=0;
    if(e.file_scroll>e.file_selected)e.file_scroll=e.file_selected;
}
static unsigned file_count(void){return e.source_data?e.fs_count:e.count;}
static void file_draw(wm_canvas*c,int w,int h){
    rect(c,5,24,w-5,42,cwhite);
    const char*names[]={"File","Disk","Tree","View","Options","Window","Help"};const int xpos[]={12,53,97,145,194,263,335};
    for(unsigned i=0;i<7;++i)ui_bold(c,xpos[i],27,names[i],cink);
    rect(c,5,43,w-5,69,cbg);edge(c,5,43,w-5,69,true);
    rect(c,12,47,w>300?200:110,65,cwhite);edge(c,12,47,w>300?200:110,65,true);
    ui_text(c,19,50,e.source_data?"C: \\":"D: \\APPS",cink);
    int tx=w>300?207:116;
    button(c,tx,45,tx+70,67);
#ifdef INH_LOCAL_ASSETS
    if(local_asset_bitmap(c,tx+5,49,12,12,"TOOLBAR_OPEN"))ui_text(c,tx+22,50,"Open",cink);else
#endif
    ui_text(c,tx+8,50,"Open",cink);
    button(c,tx+77,45,tx+151,67);
#ifdef INH_LOCAL_ASSETS
    if(local_asset_bitmap(c,tx+80,49,12,12,"TOOLBAR_REFRESH")){wm_canvas clip=*c;wm_clip(&clip,(wm_rect){tx+94,46,tx+150,66});ui_text(&clip,tx+94,50,"Refresh",cink);}else
#endif
    ui_text(c,tx+83,50,"Refresh",cink);
    rect(c,5,71,w-5,91,cbg);edge(c,5,71,w-5,91,true);
    button(c,13,73,71,89);button(c,82,73,140,89);
#ifdef INH_LOCAL_ASSETS
    if(!local_asset_bitmap(c,17,76,16,9,"TOOLBAR_DRIVE_APPS")&&!local_asset_bitmap(c,17,76,15,9,"TOOLBAR_DRIVE"))
#endif
    {icon_box(c,17,76,15,9,0x444444);icon_border(c,17,76,15,9,0x101010);icon_box(c,19,82,11,1,0x8ee88e);}
    ui_text(c,37,75,"D:",e.source_data?cink:cblue);
#ifdef INH_LOCAL_ASSETS
    if(!local_asset_bitmap(c,86,76,16,9,"TOOLBAR_DRIVE_DATA")&&!local_asset_bitmap(c,86,76,15,9,"TOOLBAR_DRIVE"))
#endif
    {icon_box(c,86,76,15,9,0x444444);icon_border(c,86,76,15,9,0x101010);icon_box(c,88,82,11,1,0x8ee88e);}
    ui_text(c,106,75,"C:",e.source_data?cblue:cink);
    rect(c,5,93,w-5,h-20,cbg);edge(c,5,93,w-5,h-20,true);
    rect(c,8,96,w-8,113,0xb0b0b0);wm_frame(c,(wm_rect){8,96,w-8,113},0x333333);
    centered(c,12,99,w-24,e.source_data?"C:\\*.*":"D:\\APPS\\*.*",cink);
    rect(c,8,115,w-8,h-23,cwhite);edge(c,8,115,w-8,h-23,true);
    int split=w<320?100:w*43/100;
    rect(c,10,117,split,h-25,cwhite);rect(c,split,117,split+3,h-25,cbg);
#ifdef INH_LOCAL_ASSETS
    if(!local_asset_bitmap(c,21,131,16,16,"TOOLBAR_DIR_OPEN"))
#endif
    {classic_icon(c,13,123,IC_FOLDER);}
    ui_text(c,49,131,e.source_data?"C:":"D:",cink);
    wm_line(c,28,157,28,177,cgray);wm_line(c,28,177,39,177,cgray);
#ifdef INH_LOCAL_ASSETS
    if(!local_asset_bitmap(c,45,168,16,16,"TOOLBAR_DIR_CLOSED"))
#endif
    {classic_icon(c,37,160,IC_FOLDER);}
    ui_text(c,73,169,e.source_data?"DATA":"APPS",cink);
    wm_canvas pane=*c;wm_clip(&pane,(wm_rect){split+5,117,w-10,h-25});
    rect(&pane,split+5,117,w-10,134,cbg);ui_text(&pane,split+8,119,"Name",cink);ui_text(&pane,w-100,119,"Bytes",cink);
    unsigned n=file_count();for(unsigned row=0;row<(unsigned)((h-161)/19)&&row+e.file_scroll<n;++row){
        unsigned i=row+e.file_scroll;int y=136+(int)row*19;
        const char*name=e.source_data?e.fs_items[i].name:e.files[i].name;
        unsigned size=e.source_data?e.fs_items[i].size:e.files[i].size;
        bool select=i==e.file_selected;
        if(select)rect(&pane,split+5,y,w-12,y+17,cblue);
#ifdef INH_LOCAL_ASSETS
        if(!local_asset_bitmap(&pane,split+6,y,16,16,e.source_data?"TOOLBAR_FILE_DOC":"TOOLBAR_FILE_APP"))
#endif
        {icon_box(&pane,split+9,y+3,10,11,cwhite);icon_border(&pane,split+9,y+3,10,11,cink);}
        ui_text(&pane,split+24,y+3,name,select?cwhite:cink);
        char size_text[12];udec(size_text,sizeof size_text,size);ui_text(&pane,w-96,y+3,size_text,select?cwhite:cink);
    }
    rect(c,5,h-19,w-5,h-5,cbg);edge(c,5,h-19,w-5,h-5,true);
    ui_text(c,11,h-17,e.source_data?m4_scratch_label(&e.storage):"Application volume (read-only)",cink);
}
static void open_file(void){
    unsigned n=file_count();if(e.file_selected>=n)return;
    if(!e.source_data){if(!e.running){e.selected=e.file_selected;(void)open_selected();}return;}
    w31f_entry*f=&e.fs_items[e.file_selected];if(f->attr&W31F_ATTR_DIR)return;
    copy(e.read_title,sizeof e.read_title,f->name);
    size_t got=0;unsigned len=f->size<sizeof e.read_text-1?f->size:sizeof e.read_text-1;
    if(w31f_read(&e.volume,f->name,0,e.read_text,len,&got)!=W31F_OK){copy(e.status,sizeof e.status,"Read failed");return;}
    e.read_text[got]=0;for(size_t i=0;i<got;++i)if((uint8_t)e.read_text[i]<32&&e.read_text[i]!='\n'&&e.read_text[i]!='\r'&&e.read_text[i]!='\t')e.read_text[i]='.';
    show_frame(CG_READER);e.reader_open=true;m2_log("M5 FILE VIEW READ ");m2_log(f->name);m2_log("\n");
}
static void reader_draw(wm_canvas*c,int w,int h){
    rect(c,6,24,w-6,h-6,cwhite);edge(c,6,24,w-6,h-6,true);
    wm_canvas pane=*c;wm_clip(&pane,(wm_rect){9,28,w-9,h-9});
    char line[74];unsigned i=0,col=0;int y=32;
    unsigned chars=(unsigned)(w-26)/8;if(chars>73)chars=73;
    while(y<h-18&&i<sizeof e.read_text&&e.read_text[i]){
        char ch=e.read_text[i++];
        if(ch=='\r')continue;
        if(ch=='\n'||col>=chars){line[col]=0;ui_text(&pane,13,y,line,cink);y+=15;col=0;if(ch=='\n')continue;}
        line[col++]=ch=='\t'?' ':ch;
    }
    line[col]=0;if(col&&y<h-18)ui_text(&pane,13,y,line,cink);
}
static void about_desktop(void){
    copy(e.read_title,sizeof e.read_title,"About inh Desk");
    copy(e.read_text,sizeof e.read_text,"inh Desk / M5\nNative ARM64 Program Manager\n\nIndependent classic Win16 subsystem.\nPrograms are loaded from the boot volume.\nNotes uses the actual guest FAT storage.\n\nDouble-click an icon to open it.\nF2/F3: guest menu / system menu\nF4/F5: resize guest, Escape: stop\nF10: close desktop safely");
    show_frame(CG_READER);e.reader_open=true;
}
static bool viewport(wm_rect*r){
    wm_rect f;if(!e.show_preview||!e.preview_w||!e.preview_h||!geometry_of(CG_GUEST,&f))return false;
    unsigned w=(unsigned)(f.r-f.l-18),h=(unsigned)(f.b-f.t-52);
    if(!w||!h)return false;
    unsigned ww=w,hh=e.preview_h*w/e.preview_w;
    if(hh>h){hh=h;ww=e.preview_w*h/e.preview_h;}if(!ww||!hh)return false;
    int left=f.l+9+(int)(w-ww)/2,top=f.t+45+(int)(h-hh)/2;
    *r=(wm_rect){left,top,left+(int)ww,top+(int)hh};return true;
}
static void preview_draw(wm_canvas*c,int w,int h){
    rect(c,5,24,w-5,43,cbg);ui_text(c,12,28,"Menu",cink);ui_text(c,62,28,"System",cink);
    const ui_menu*m=um_window_menu(&e.um,focused(),false);
    if(m){char old[24]={0};int xx=122;for(unsigned i=0;i<m->count&&xx<w-55;++i){const char*group=m->items[i].group;if(strcmp(group,old)){ui_text(c,xx,28,group,cink);copy(old,sizeof old,group);xx+=70;}}}
    rect(c,5,44,w-5,h-5,cwhite);edge(c,5,44,w-5,h-5,true);
    wm_rect r,f;if(!viewport(&r)||!geometry_of(CG_GUEST,&f))return;
    r.l-=f.l;r.r-=f.l;r.t-=f.t;r.b-=f.t;
    wm_canvas pane=*c;wm_clip(&pane,(wm_rect){7,45,w-7,h-7});
    for(int y=r.t;y<r.b;++y)for(int x=r.l;x<r.r;++x)
        wm_pixel(&pane,x,y,e.preview[((unsigned)(y-r.t)*e.preview_h/(unsigned)(r.b-r.t))*e.preview_w+(unsigned)(x-r.l)*e.preview_w/(unsigned)(r.r-r.l)]);
}
static wm_rect dlg_control(const ui_dialog*d,const ui_control*t){
    wm_rect f;if(!geometry_of(CG_DIALOG,&f))return (wm_rect){0,0,0,0};
    int w=f.r-f.l-20,h=f.b-f.t-38;
    return (wm_rect){f.l+10+t->x*w/d->w,f.t+28+t->y*h/d->h,
          f.l+10+(t->x+t->w)*w/d->w,f.t+28+(t->y+t->h)*h/d->h};
}
static void dialog_draw(wm_canvas*c,const ui_dialog*d){
    wm_rect f;if(!d||!geometry_of(CG_DIALOG,&f))return;
    if(d->box)ui_text(c,15,48,d->text,cink);
    for(unsigned i=0;i<d->n;++i){
        const ui_control*t=&d->item[i];wm_rect r=dlg_control(d,t);r.l-=f.l;r.r-=f.l;r.t-=f.t;r.b-=f.t;
        if(t->kind==0x80){button(c,r.l,r.t,r.r,r.b);centered(c,r.l,r.t+(r.b-r.t-11)/2,r.r-r.l,t->text,cink);}
        else if((t->style&31u)==3u){
            uint32_t px[256];if(um_icon(&e.um,t->id,cbg,px))
                for(int y=0;y<16;++y)for(int x=0;x<16;++x)icon_box(c,r.l+x*2,r.t+y*2,2,2,px[y*16+x]);
        }else ui_text(c,r.l,r.t,t->text,cink);
    }
}
static void desk_paint(void*ctx,wm_handle wh,const wm_info*q,wm_canvas*c){
    (void)ctx;(void)wh;unsigned id=q->tag;int w=q->bounds.r-q->bounds.l,h=q->bounds.b-q->bounds.t;
    const char*title=id==CG_PM?"Program Manager":id==CG_MAIN?"Main":id==CG_ACC?"Accessories":id==CG_FILES?"File Manager":id==CG_READER?e.read_title:e.active;
    if(id==CG_GUEST){const char*t=ug_title(&e.ug,e.preview_hwnd);if(t&&t[0])title=t;}
    if(id==CG_DIALOG&&um_active_dialog(&e.um))title=um_active_dialog(&e.um)->title;
    frame_title(c,id,w,h,title);
    switch(id){
    case CG_PM:manager_draw(c,w,h);break;case CG_MAIN:case CG_ACC:group_draw(c,id,w,h);break;
    case CG_FILES:file_draw(c,w,h);break;case CG_GUEST:preview_draw(c,w,h);break;
    case CG_DIALOG:dialog_draw(c,um_active_dialog(&e.um));break;case CG_READER:reader_draw(c,w,h);break;
    }
}
static const ui_menu *current_menu(void){return e.running?um_window_menu(&e.um,focused(),e.system_menu):0;}
static bool menu_item_live(const ui_menu*m,unsigned i){return m&&i<m->count&&m->items[i].id&&!(m->items[i].flags&0x803);}
static void toggle_menu(bool sys){
    if(e.show_menu&&e.system_menu==sys)e.show_menu=false;
    else {e.system_menu=sys;e.show_menu=true;e.menu_index=0;e.native_menu=0;
        const ui_menu*m=current_menu();if(!m){e.show_menu=false;return;}
        while(e.menu_index<m->count&&!menu_item_live(m,e.menu_index))++e.menu_index;
        if(e.menu_index==m->count)e.show_menu=false;}
}
static wm_rect popup_rect(bool guest,unsigned count){
    wm_rect f;unsigned owner=guest?CG_GUEST:e.native_menu==MN_FRAME?e.menu_group:e.native_menu>=MN_FM_FILE?CG_FILES:CG_PM;
    if(!geometry_of(owner,&f))f=(wm_rect){80,22,628,454};
    int left=f.l+(guest?8:e.native_menu==MN_OPTIONS?55:e.native_menu==MN_WINDOW?120:e.native_menu==MN_HELP?185:e.native_menu==MN_FM_VIEW?55:e.native_menu==MN_FM_DISK?105:e.native_menu==MN_FM_HELP?255:8);
    int top=f.t+(e.native_menu==MN_FRAME&&!guest?24:42);
    int h=6+(int)count*19,leftmax=(int)M3_W-244;
    left=limit_i(left,0,leftmax);top=limit_i(top,0,(int)M3_H-h);
    return (wm_rect){left,top,left+240,top+h};
}
static const char*const file_choices[]={"Open selected","File Manager","Exit Desktop"};
static const char*const options_choices[]={"Arrange windows","View storage"};
static const char*const window_choices[]={"Main","Accessories","File Manager"};
static const char*const help_choices[]={"About inh Desk"};
static const char*const frame_choices[]={"Restore / maximize","Minimize","Close"};
static const char*const fm_file_choices[]={"Open selected","Close File Manager"};
static const char*const fm_view_choices[]={"Refresh listing","Show applications","Show data files"};
static const char*const fm_disk_choices[]={"D: Applications (boot)","C: Data (scratch)"};
static const char*const fm_help_choices[]={"About inh Desk"};
static const char*const* native_choices(unsigned*n){
    switch(e.native_menu){
    case MN_FILE:*n=3;return file_choices;case MN_OPTIONS:*n=2;return options_choices;case MN_WINDOW:*n=3;return window_choices;
    case MN_HELP:*n=1;return help_choices;case MN_FRAME:*n=3;return frame_choices;
    case MN_FM_FILE:*n=2;return fm_file_choices;case MN_FM_VIEW:*n=3;return fm_view_choices;
    case MN_FM_DISK:*n=2;return fm_disk_choices;case MN_FM_HELP:*n=1;return fm_help_choices;
    default:*n=0;return 0;}
}
static void popup_draw(wm_canvas*c){
    if(e.show_menu){const ui_menu*m=current_menu();if(!m)return;
        unsigned n=m->count>18?18:m->count;wm_rect r=popup_rect(true,n);rect(c,r.l,r.t,r.r,r.b,cbg);edge(c,r.l,r.t,r.r,r.b,false);
        for(unsigned i=0;i<n;++i){int y=r.t+3+(int)i*19;const ui_item*t=&m->items[i];
            if(i==e.menu_index)rect(c,r.l+2,y,r.r-2,y+18,cblue);
            if(!t->id)wm_line(c,r.l+6,y+9,r.r-7,y+9,cgray);
            else{ui_text(c,r.l+6,y+3,t->group,i==e.menu_index?cwhite:cink);ui_text(c,r.l+83,y+3,t->text,i==e.menu_index?cwhite:menu_item_live(m,i)?cink:cgray);}
        }
    }else if(e.native_menu){
        unsigned n=0;const char*const*names=native_choices(&n);if(!names)return;
        wm_rect r=popup_rect(false,n);rect(c,r.l,r.t,r.r,r.b,cbg);edge(c,r.l,r.t,r.r,r.b,false);
        for(unsigned i=0;i<n;++i)ui_text(c,r.l+8,r.t+6+(int)i*19,names[i],cink);
    }
}
static void desktop_cursor(wm_canvas*c){
    if(!e.mouse_seen)return;
#ifdef INH_LOCAL_ASSETS
    if(local_asset_cursor(c,e.mouse_x,e.mouse_y))return;
#endif
    const uint16_t shape[]={1,3,7,15,31,63,127,255,511,63,55,99,67,0};
    for(int y=0;y<13;++y)for(int x=0;x<9;++x)if(shape[y]&(1u<<x)){
        bool ink=(x==0||!(shape[y]&(2u<<x))||!(shape[y+1]&(1u<<x)));
        wm_pixel(c,e.mouse_x+x,e.mouse_y+y,ink?0x101010:0xffffff);
    }
}
static void sync_desktop(void){
    if(e.running&&!e.guest_open){
        e.guest_open=true;e.maximized[CG_GUEST]=false;(void)wm_set_bounds(&e.desk,e.frame[CG_GUEST],init_bounds[CG_GUEST]);show_frame(CG_GUEST);
    }
    if(!e.running&&e.guest_open){e.guest_open=false;(void)wm_show(&e.desk,e.frame[CG_GUEST],false);focus_selected_group();}
    const ui_dialog*d=um_active_dialog(&e.um);
    if(d&&!e.dialog_open){e.dialog_open=true;show_frame(CG_DIALOG);}
    if(!d&&e.dialog_open){e.dialog_open=false;(void)wm_show(&e.desk,e.frame[CG_DIALOG],false);if(e.running)show_frame(CG_GUEST);}
    if(e.running&&e.show_preview&&!d&&!e.maximized[CG_GUEST]){
        wm_info q;(void)wm_query(&e.desk,e.frame[CG_GUEST],&q);
        unsigned scale=e.preview_w<50?4:e.preview_w<=260&&e.preview_h<=180?2:1;
        int w=(int)e.preview_w*(int)scale+22,h=(int)e.preview_h*(int)scale+58;if(w<235)w=235;
        if(h<135)h=135;
        wm_rect r=fit_frame(CG_GUEST,q.bounds.l,q.bounds.t,w,h);
        if(r.r-r.l!=q.bounds.r-q.bounds.l||r.b-r.t!=q.bounds.b-q.bounds.t)(void)wm_set_bounds(&e.desk,e.frame[CG_GUEST],r);
    }
}
static void render(void){
    if(!e.desk_ready&&!desktop_init())return;
    sync_desktop();refresh_files();
    /* Full damage avoids stale cursor/menu pixels while preserving native z-order. */
    (void)wm_invalidate(&e.desk,WM_DESKTOP,0);
#ifdef INH_LOCAL_ASSETS
    (void)wm_render_with_background(&e.desk,desk_paint,0,local_asset_background);
#else
    (void)wm_render(&e.desk,desk_paint,0);
#endif
    wm_message event;while(wm_poll(&e.desk,&event)==WM_OK){}
    wm_canvas c;wm_surface sf={e.fb,SIZE(e.fb),M3_W,M3_W,M3_H};
    if(wm_canvas_for(&c,&sf)){
        if(!shown(CG_PM)){classic_icon(&c,33,429,
#ifdef INH_LOCAL_ASSETS
            IC_PROGRAMS
#else
            IC_FOLDER
#endif
            );centered(&c,4,464,92,"Programs",cwhite);}
        if(!shown(CG_FILES)){classic_icon(&c,132,429,IC_FILES);centered(&c,103,464,92,"Files",cwhite);}
        if(e.running&&!shown(CG_GUEST)){classic_icon(&c,231,429,item_icon(e.active));centered(&c,202,464,92,"Application",cwhite);}
        popup_draw(&c);desktop_cursor(&c);
    }
    m3_present(e.fb,M3_W,M3_H);
}
