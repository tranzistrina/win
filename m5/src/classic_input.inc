/* Native shell pointer and layered hit testing. Win16 client conversion uses
 * the exact canonical viewport produced by classic_desktop.inc. */
static void request_guest_close(void){
    if(!e.running)return;
    uint16_t h=focused();if(h)(void)um_post(&e.um,h,UM_CLOSE,0,0);else close_app("Stopped");
}
static void native_action(unsigned i){
    switch(e.native_menu){
    case MN_FILE:if(i==0){if(!e.running)(void)open_selected();}else if(i==1)show_frame(CG_FILES);else if(i==2&&!e.running)e.want_exit=true;break;
    case MN_OPTIONS:if(!i)reset_layout();else{e.source_data=true;e.file_selected=e.file_scroll=0;show_frame(CG_FILES);}break;
    case MN_WINDOW:if(i<3)show_frame(i==0?CG_MAIN:i==1?CG_ACC:CG_FILES);break;
    case MN_HELP:case MN_FM_HELP:about_desktop();break;
    case MN_FM_FILE:if(!i)open_file();else minimize_frame(CG_FILES);break;
    case MN_FM_VIEW:if(i){e.source_data=i==2;e.file_selected=e.file_scroll=0;}refresh_files();break;
    case MN_FM_DISK:e.source_data=i!=0;e.file_selected=e.file_scroll=0;refresh_files();break;
    case MN_FRAME:
        if(!i)maximize_frame(e.menu_group);else if(i==1)minimize_frame(e.menu_group);
        else if(i==2){if(e.menu_group==CG_GUEST)request_guest_close();else if(e.menu_group==CG_PM&&!e.running)e.want_exit=true;else minimize_frame(e.menu_group);}
        break;
    default:break;
    }
}
static bool second_click(int item){
    uint32_t now=m5_ticks_ms();bool second=e.last_hit==item&&now-e.last_click<=600u;
    e.last_hit=second?-1:item;e.last_click=now;return second;
}
static void click_group(unsigned id,int x,int y,int w){
    unsigned items[12],n=group_items(id,items);
    for(unsigned i=0;i<n;++i)if(hit(icon_cell(w,i),x,y)){
        unsigned a=items[i];bool second=second_click((int)a);
        if(a==ITEM_FILES){if(second)show_frame(CG_FILES);else copy(e.status,sizeof e.status,"File Manager - double-click to open");}
        else if(a==ITEM_HELP){if(second)about_desktop();else copy(e.status,sizeof e.status,"About - double-click to open");}
        else{
            if(e.selected!=a){e.selected=a;logapp("M3 SELECT ",e.files[a].name,"");}
            copy(e.status,sizeof e.status,"Double-click icon or press Enter");
            if(second&&!e.running)(void)open_selected();
        }
        return;
    }
    e.last_hit=-1;
}
static bool frame_click(unsigned id,int x,int y,int w){
    if(y>=5&&y<23){
        if(x<24){e.native_menu=MN_FRAME;e.menu_group=id;return true;}
        if(x>=w-41&&x<w-23){minimize_frame(id);return true;}
        if(x>=w-23){maximize_frame(id);return true;}
        if(!e.maximized[id]){
            wm_info q;if(wm_query(&e.desk,e.frame[id],&q)==WM_OK){
                e.drag=e.frame[id];e.drag_start=q.bounds;e.drag_x=e.mouse_x;e.drag_y=e.mouse_y;(void)wm_set_capture(&e.desk,e.drag);
            }
        }
        return true;
    }return false;
}
static void move_drag(void){
    unsigned id=which(e.drag);wm_rect s=e.drag_start;
    if(!id)return;
    wm_rect r=fit_frame(id,s.l+e.mouse_x-e.drag_x,s.t+e.mouse_y-e.drag_y,s.r-s.l,s.b-s.t);
    (void)wm_set_bounds(&e.desk,e.drag,r);
}
static void guest_pointer(hid_event*v,uint16_t h,wm_rect r){
    bool down=v->kind==HID_BUTTON_DOWN,up=v->kind==HID_BUTTON_UP,left=v->button==1;
    unsigned bit=v->button==1?1u:v->button==2?2u:v->button==3?16u:0u;
    int x=e.mouse_x,y=e.mouse_y;uint16_t msg=0x200;
    if(e.mouse_hwnd!=h){e.mouse_hwnd=h;e.mouse_buttons=0;}
    bool inside=hit(r,x,y);
    if((!inside&&!e.mouse_buttons)||(down&&(!inside||!bit))||(up&&!(e.mouse_buttons&bit)))return;
    if(down||up){
        if(down)e.mouse_buttons|=bit;else e.mouse_buttons&=~bit;
        msg=(uint16_t)((left?0x201:v->button==2?0x204:0x207)+(unsigned)up);
    }
    x=limit_i(x,r.l,r.r-1);y=limit_i(y,r.t,r.b-1);
    unsigned cx=(unsigned)e.client_x+(unsigned)(x-r.l)*e.preview_w/(unsigned)(r.r-r.l);
    unsigned cy=(unsigned)e.client_y+(unsigned)(y-r.t)*e.preview_h/(unsigned)(r.b-r.t);
    uint16_t wp=(uint16_t)e.mouse_buttons;if(v->mods&0x22u)wp|=4;if(v->mods&0x11u)wp|=8;
    if(!um_post(&e.um,h,msg,wp,cx|(cy<<16))){close_app("Pointer queue full");return;}
    m2_log("M3 POINTER ROUTED TO GUEST\n");
}
static void pointer_event(hid_event*v){
    e.mouse_seen=true;e.mouse_x=limit_i(v->x,0,(int)M3_W-1);e.mouse_y=limit_i(v->y,0,(int)M3_H-1);
    bool down=v->kind==HID_BUTTON_DOWN,up=v->kind==HID_BUTTON_UP,left=v->button==1;
    int x=e.mouse_x,y=e.mouse_y;
    if(e.drag){if(v->kind==HID_MOVE)move_drag();else if(up&&left){move_drag();e.drag=0;(void)wm_set_capture(&e.desk,0);m2_log("M5 FRAME MOVED\n");}render();return;}
    const ui_dialog*d=um_active_dialog(&e.um);
    if(d){if(down&&left)for(unsigned i=0;i<d->n;++i)if(d->item[i].kind==0x80&&hit(dlg_control(d,&d->item[i]),x,y)){(void)um_dialog_command(&e.um,d->item[i].id);break;}render();return;}
    wm_rect r;uint16_t h=focused();
    if(e.running&&e.mouse_buttons&&h&&h==e.preview_hwnd&&viewport(&r)){guest_pointer(v,h,r);render();return;}
    if(e.show_menu||e.native_menu){
        if(down&&left){
            unsigned n=0;if(e.show_menu){const ui_menu*m=current_menu();n=m?m->count:0;if(n>18)n=18;}else (void)native_choices(&n);
            wm_rect pr=popup_rect(e.show_menu,n);
            if(hit(pr,x,y)&&y>=pr.t+3){unsigned i=(unsigned)(y-pr.t-3)/19;
                if(i<n){if(e.show_menu){const ui_menu*m=current_menu();if(menu_item_live(m,i))(void)um_menu_command(&e.um,h,e.system_menu,i);}
                         else native_action(i);}
            }e.native_menu=0;e.show_menu=false;
        }render();return;
    }
    if(y>=425&&down&&left&&!wm_at(&e.desk,x,y)){
        if(x<99&&!shown(CG_PM))show_frame(CG_PM);
        else if(x<198&&!shown(CG_FILES))show_frame(CG_FILES);
        else if(x<297&&e.running&&!shown(CG_GUEST))show_frame(CG_GUEST);
        render();return;
    }
    unsigned id=which(wm_at(&e.desk,x,y));
    wm_rect abs;if(!id||!geometry_of(id,&abs)){render();return;}
    int lx=x-abs.l,ly=y-abs.t,w=abs.r-abs.l,ht=abs.b-abs.t;
    if(down&&left){raise_frame(id);if(frame_click(id,lx,ly,w)){render();return;}}
    if(id==CG_GUEST&&e.running){
        if(down&&left&&ly>=24&&ly<43){toggle_menu(lx>=58&&lx<121);render();return;}
        if(h&&h==e.preview_hwnd&&viewport(&r)&&hit(r,x,y)){guest_pointer(v,h,r);render();return;}
    }
    if(down&&left){
        if(id==CG_PM){
            if(ly>=24&&ly<44){e.native_menu=lx<53?MN_FILE:lx<119?MN_OPTIONS:lx<182?MN_WINDOW:MN_HELP;}
            else if(ly>ht-80){if(lx<80&&!shown(CG_MAIN))show_frame(CG_MAIN);else if(lx<180&&!shown(CG_ACC))show_frame(CG_ACC);}
        }else if(id==CG_MAIN||id==CG_ACC)click_group(id,lx,ly,w);
        else if(id==CG_FILES){
            if(ly>=24&&ly<42){e.native_menu=lx<50?MN_FM_FILE:lx<95?MN_FM_DISK:lx<225?MN_FM_VIEW:lx<333?MN_FM_DISK:MN_FM_HELP;}
            else if(ly>=43&&ly<69){int tx=w>300?207:116;if(lx>=tx&&lx<tx+70)open_file();else if(lx>=tx+77&&lx<tx+151)refresh_files();}
            else if(ly>=71&&ly<91){
                if(lx<72){e.source_data=false;e.file_selected=e.file_scroll=0;}
                else if(lx<142){e.source_data=true;e.file_selected=e.file_scroll=0;}
            }else if(ly>=136&&ly<ht-23&&lx>(w<320?100:w*43/100)){
                unsigned i=e.file_scroll+(unsigned)(ly-136)/19;if(i<file_count()){e.file_selected=i;if(second_click(200+(int)i))open_file();}
            }else if(lx<w*43/100&&ly>=117&&ly<ht-23){e.source_data=!e.source_data;e.file_selected=e.file_scroll=0;}
        }
    }
    render();
}
