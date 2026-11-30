/* Keep native controls readable in small game windows; scroll their canvas. */
typedef struct {HWND child;int x,y;} MenuLayoutItem;
typedef struct {int x,y,width,height,stack,busy,count;MenuLayoutItem items[192];} MenuLayout;
static MenuLayout *menu_layout(HWND h){return (MenuLayout *)GetPropA(h,"WrathMenuLayout");}
static void menu_layout_init(HWND h,int width,int height){
    MenuLayout *s=calloc(1,sizeof *s);if(!s)return;s->width=width;s->height=height;
    for(HWND c=GetWindow(h,GW_CHILD);c&&s->count<192;c=GetWindow(c,GW_HWNDNEXT)){
        RECT r;GetWindowRect(c,&r);MapWindowPoints(NULL,h,(POINT *)&r,2);s->items[s->count++]=(MenuLayoutItem){c,r.left,r.top};
    }SetPropA(h,"WrathMenuLayout",s);
    SetWindowLongPtrA(h,GWL_STYLE,GetWindowLongPtrA(h,GWL_STYLE)|WS_CLIPCHILDREN);
}
static void menu_layout_place(HWND h){
    MenuLayout *s=menu_layout(h);if(!s||s->busy)return;s->busy=1;
    int width=s->stack?580:s->width,height=s->height+(s->stack?620:0);RECT r;
    for(int i=0;i<3;i++){GetClientRect(h,&r);ShowScrollBar(h,SB_VERT,height>r.bottom);ShowScrollBar(h,SB_HORZ,width>r.right);}
    GetClientRect(h,&r);SCROLLINFO si={sizeof si,SIF_RANGE|SIF_PAGE|SIF_POS,0,width-1,(UINT)r.right,s->x,0};SetScrollInfo(h,SB_HORZ,&si,TRUE);s->x=GetScrollPos(h,SB_HORZ);
    si.nMax=height-1;si.nPage=r.bottom;si.nPos=s->y;SetScrollInfo(h,SB_VERT,&si,TRUE);s->y=GetScrollPos(h,SB_VERT);
    /* Move the canvas as one operation. Per-control immediate paints copied
     * stale pixels and the resize timer kept moving controls already in place. */
    int changed=0;HDWP batch=BeginDeferWindowPos(s->count);
    for(int i=0;i<s->count;i++){MenuLayoutItem *p=s->items+i;int right=s->stack&&p->x>=580;
        int x=p->x-(right?560:0)-s->x,y=p->y+(right?620:0)-s->y;
        RECT old;GetWindowRect(p->child,&old);MapWindowPoints(NULL,h,(POINT *)&old,2);
        if(old.left==x&&old.top==y)continue;
        changed=1;
        if(batch)batch=DeferWindowPos(batch,p->child,NULL,x,y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW|SWP_NOCOPYBITS);
    }
    if(batch){if(!EndDeferWindowPos(batch))batch=NULL;}
    if(!batch&&changed)for(int i=0;i<s->count;i++){MenuLayoutItem *p=s->items+i;int right=s->stack&&p->x>=580;
        SetWindowPos(p->child,NULL,p->x-(right?560:0)-s->x,p->y+(right?620:0)-s->y,0,0,SWP_NOSIZE|SWP_NOZORDER|SWP_NOACTIVATE|SWP_NOREDRAW|SWP_NOCOPYBITS);
    }
    if(changed)RedrawWindow(h,NULL,NULL,RDW_INVALIDATE|RDW_ERASE|RDW_ALLCHILDREN|RDW_UPDATENOW);
    s->busy=0;
}
static void menu_layout_position(HWND h,HWND child,int x,int y,int width,int height){
    MenuLayout *s=menu_layout(h);if(!s){MoveWindow(child,x,y,width,height,TRUE);return;}
    for(int i=0;i<s->count;i++)if(s->items[i].child==child){s->items[i].x=x;s->items[i].y=y;break;}
    /* Preserve the combo list's original height; tabs only move buttons. */
    SetWindowPos(child,NULL,0,0,width,height,SWP_NOMOVE|SWP_NOZORDER|SWP_NOACTIVATE);menu_layout_place(h);
}
static int menu_layout_message(HWND h,UINT message,WPARAM w){
    MenuLayout *s=menu_layout(h);if(!s)return 0;
    if(message==WM_VSCROLL||message==WM_HSCROLL||message==WM_MOUSEWHEEL){
        int vertical=message!=WM_HSCROLL,bar=vertical?SB_VERT:SB_HORZ;SCROLLINFO info={sizeof info,SIF_ALL};GetScrollInfo(h,bar,&info);int next=info.nPos;
        if(message==WM_MOUSEWHEEL)next-=GET_WHEEL_DELTA_WPARAM(w)/WHEEL_DELTA*60;
        else switch(LOWORD(w)){case SB_LINEUP:next-=28;break;case SB_LINEDOWN:next+=28;break;case SB_PAGEUP:next-=info.nPage;break;case SB_PAGEDOWN:next+=info.nPage;break;case SB_THUMBTRACK:case SB_THUMBPOSITION:next=info.nTrackPos;break;case SB_TOP:next=0;break;case SB_BOTTOM:next=info.nMax;break;}
        if(vertical)s->y=next<0?0:next;else s->x=next<0?0:next;menu_layout_place(h);return 1;
    }return 0;
}
static void menu_layout_destroy(HWND h){MenuLayout *s=menu_layout(h);RemovePropA(h,"WrathMenuLayout");free(s);}
