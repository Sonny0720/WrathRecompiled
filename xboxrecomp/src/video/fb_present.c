/**
 * Show the guest framebuffer in a window.
 *
 * The title renders into its own framebuffer in guest RAM and tells the kernel
 * where it is through AvSetDisplayMode; on hardware the CRTC scans that memory
 * out. Nothing here scans anything out, so however much of the GPU is
 * implemented, none of it is observable. This is the other half: a window that
 * reads that memory and puts it on screen.
 *
 * Deliberately plain GDI rather than the D3D8 layer. The point is to display
 * whatever the guest actually wrote, so the fewer stages between guest memory
 * and the screen the better -- and it must keep working while the D3D8 layer
 * is busy with something else, such as the FMV player's own window.
 *
 * Off unless RECOMP_FB_WINDOW is set.
 */
#include <stdint.h>

#if defined(_WIN32)
#include <windows.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

extern ptrdiff_t xbox_GetMemoryOffset(void);
extern void nvhw_window_set(uintptr_t);
extern int nvhw_window_active(void);

static volatile LONG s_fb_running;
static uint32_t      s_fb_va, s_fb_pitch, s_fb_width = 640, s_fb_height = 480;
static uint32_t     *s_rgb;           /* converted 32-bit copy for GDI */
static uint32_t s_output_width=640,s_output_height=480;
#include "fb_settings.h"
static volatile LONG s_mouse_x,s_mouse_y,s_mouse_time;
static HWND s_fb_hwnd;
static volatile LONG s_menu_cursor_seen,s_native_menu_cursor;
static SRWLOCK s_text_lock=SRWLOCK_INIT;
static DWORD s_text_seen;
static unsigned s_text_read,s_text_write;
static unsigned char s_text_queue[128];
static volatile LONG s_text_confirm_until;
void xbox_MenuTextConfirm(void){InterlockedExchange(&s_text_confirm_until,(LONG)(GetTickCount()+100));}
void xbox_MenuTextActive(void){AcquireSRWLockExclusive(&s_text_lock);DWORD now=GetTickCount();if((DWORD)(now-s_text_seen)>=150)s_text_read=s_text_write;s_text_seen=now;ReleaseSRWLockExclusive(&s_text_lock);}
static int menu_text_active(void){AcquireSRWLockShared(&s_text_lock);int active=s_text_seen&&(DWORD)(GetTickCount()-s_text_seen)<150;ReleaseSRWLockShared(&s_text_lock);return active;}
int xbox_MenuTextRead(void){AcquireSRWLockExclusive(&s_text_lock);int c=-1;if(s_text_read!=s_text_write)c=s_text_queue[s_text_read++%128];ReleaseSRWLockExclusive(&s_text_lock);return c;}
void xbox_MenuCursorVisible(void){InterlockedExchange(&s_menu_cursor_seen,(LONG)GetTickCount());}
static int menu_cursor_visible(void){LONG seen=InterlockedCompareExchange(&s_menu_cursor_seen,0,0);return InterlockedCompareExchange(&s_native_menu_cursor,0,0)||(seen&&(DWORD)(GetTickCount()-(DWORD)seen)<750);}
static void refresh_cursor(HWND h){POINT point;if(GetCursorPos(&point)&&WindowFromPoint(point)==h)SetCursor(menu_cursor_visible()?LoadCursorA(NULL,IDC_ARROW):NULL);}
uintptr_t xbox_FramebufferWindowHandle(void) {return (uintptr_t)s_fb_hwnd;}
static volatile LONG s_menu_pointer_x,s_menu_pointer_y,s_menu_pointer_serial;
int xbox_MenuPointer(float *x,float *y,uint32_t *serial) {
    LONG seen=InterlockedCompareExchange(&s_menu_pointer_serial,0,0);
    if(!seen)return 0;
    *x=(float)InterlockedCompareExchange(&s_menu_pointer_x,0,0)/256;
    *y=(float)InterlockedCompareExchange(&s_menu_pointer_y,0,0)/256;
    *serial=(uint32_t)seen;return 1;
}
static void fb_pointer_coords(HWND h,LPARAM l,float *x,float *y){
    RECT r;GetClientRect(h,&r);float aspect=(getenv("RECOMP_WIDESCREEN")&&atoi(getenv("RECOMP_WIDESCREEN")))?16.0f/9.0f:4.0f/3.0f;
    float width=(float)r.right,height=width/aspect;if(height>r.bottom){height=(float)r.bottom;width=height*aspect;}
    if(width<1||height<1){*x=*y=-1;return;}*x=((short)LOWORD(l)-(r.right-width)*.5f)*640/width;*y=((short)HIWORD(l)-(r.bottom-height)*.5f)*480/height;
}
static void menu_pointer(HWND h,LPARAM l) {
    float x,y;fb_pointer_coords(h,l,&x,&y);
    InterlockedExchange(&s_menu_pointer_x,(LONG)(x*256));
    InterlockedExchange(&s_menu_pointer_y,(LONG)(y*256));
    InterlockedIncrement(&s_menu_pointer_serial);
}
static volatile LONG s_wheel_up_until,s_wheel_down_until;
static volatile LONG s_menu_left_press,s_menu_left_down,s_menu_wheel;
static SRWLOCK s_scroll_lock=SRWLOCK_INIT;
static float s_scroll_rect[8];static DWORD s_scroll_seen;
void xbox_MenuScrollTarget(float x,float y,float w,float h,float lx,float ly,float lw,float lh){
    AcquireSRWLockExclusive(&s_scroll_lock);float r[8]={x,y,w,h,lx,ly,lw,lh};memcpy(s_scroll_rect,r,sizeof r);s_scroll_seen=GetTickCount();ReleaseSRWLockExclusive(&s_scroll_lock);
}
static int menu_scroll_hit(int list){
    float x,y;uint32_t serial;if(!xbox_MenuPointer(&x,&y,&serial))return 0;
    AcquireSRWLockShared(&s_scroll_lock);int hit=0;
    if(GetTickCount()-s_scroll_seen<250){for(int i=0;i<=(list?4:0);i+=4){float *r=s_scroll_rect+i;if(x>=r[0]&&y>=r[1]&&x<=r[0]+r[2]&&y<=r[1]+r[3])hit=1;}}
    ReleaseSRWLockShared(&s_scroll_lock);return hit;
}
void xbox_MenuMouse(uint32_t *press,int *down,int *wheel){*press=(uint32_t)InterlockedCompareExchange(&s_menu_left_press,0,0);*down=InterlockedCompareExchange(&s_menu_left_down,0,0);*wheel=InterlockedCompareExchange(&s_menu_wheel,0,0);}
static volatile LONG s_army_actions,s_army_blocked;
void xbox_MenuArmyBlocked(int blocked){InterlockedExchange(&s_army_blocked,blocked?(LONG)GetTickCount():0);}
void xbox_MenuArmyActions(int active){InterlockedExchange(&s_army_actions,active?(LONG)GetTickCount():0);}
static int army_mouse_action(void){
    if(!s_army_actions||GetTickCount()-(DWORD)s_army_actions>250)return 0;
    float x,y;uint32_t serial;if(!xbox_MenuPointer(&x,&y,&serial)||y<411||y>442)return 0;
    return x>=15&&x<=180?'E':x>=445&&x<=635?'C':0;
}
static int s_drag_x,s_drag_y;

/* A finished frame, taken at the flip and shown until the next one.
 *
 * The window used to convert straight out of guest memory every 16 ms. Even
 * pointed at the buffer the title had just finished, that races the executor
 * drawing the next frame into the other one and, whenever the two swap, puts
 * a half-drawn image on the screen -- which is the flicker. Copying the
 * finished frame once per flip means the window never reads memory the
 * rasteriser is writing, so what it shows cannot be half of anything.
 *
 * Two buffers and an index, swapped after the copy completes, so the window
 * thread is never reading the one being filled. */
static uint32_t     *s_present[2];
static volatile LONG s_present_idx = -1;   /* -1 until the first flip */
static SRWLOCK s_present_lock=SRWLOCK_INIT;

void xbox_FramebufferWindowSet(uint32_t fb_va, uint32_t pitch)
{
    /* RECOMP_FB_VA pins the window to one guest address instead of following
     * whichever surface is being drawn into. A black window cannot distinguish
     * "the read path is broken" from "the title rendered black", and pointing
     * it at memory known to have content settles that. */
    const char *pin = getenv("RECOMP_FB_VA");

    s_fb_va = pin ? (uint32_t)strtoul(pin, NULL, 0) : fb_va;
    if (pitch)
        s_fb_pitch = pitch;
}

/* Called by the pushbuffer executor when the title flips. */
void xbox_FramebufferWindowPresent(uint32_t fb_va, uint32_t pitch)
{
    const uint8_t *src;
    LONG next;
    uint32_t bpp, x, y;
    uint32_t hw_width=0,hw_height=0;const uint32_t *hardware;
    extern const uint32_t *nvhw_present_pixels(uint32_t,uint32_t *,uint32_t *);

    if (!s_fb_running || !fb_va || !pitch)
        return;
    if (getenv("RECOMP_FB_VA"))
        return;                       /* pinned: leave the old path alone */
    hardware=nvhw_present_pixels(fb_va,&hw_width,&hw_height);
    if(nvhw_window_active() && !hardware){s_fb_va=fb_va;s_fb_pitch=pitch;return;}
    AcquireSRWLockExclusive(&s_present_lock);
    next = (s_present_idx == 0) ? 1 : 0;
    if (!s_present[next]) {
        s_present[next] = (uint32_t *)calloc((size_t)s_output_width * s_output_height,
                                             4);
        if (!s_present[next]) {
            ReleaseSRWLockExclusive(&s_present_lock);
            return;
        }
    }
    bpp = pitch / s_fb_width;
    hardware=nvhw_present_pixels(fb_va,&hw_width,&hw_height);
    if(hardware && hw_width==s_output_width && hw_height==s_output_height) {
        memcpy(s_present[next],hardware,(size_t)hw_width*hw_height*4);
        InterlockedExchange(&s_present_idx,next);ReleaseSRWLockExclusive(&s_present_lock);return;
    }
    src = (const uint8_t *)((uintptr_t)fb_va + xbox_GetMemoryOffset());
    for (y = 0; y < s_output_height; y++) {
        const uint8_t *row = src + (size_t)(y*s_fb_height/s_output_height) * pitch;
        uint32_t *dst = s_present[next] + (size_t)y * s_output_width;

        if (bpp == 4) {
            for(x=0;x<s_output_width;x++)dst[x]=((const uint32_t *)row)[x*s_fb_width/s_output_width];
        } else if (bpp == 2) {
            const uint16_t *p = (const uint16_t *)row;
            for (x = 0; x < s_output_width; x++) {
                uint16_t v = p[x*s_fb_width/s_output_width];
                uint32_t r = (uint32_t)((v >> 11) & 0x1F) * 255u / 31u;
                uint32_t g = (uint32_t)((v >>  5) & 0x3F) * 255u / 63u;
                uint32_t b = (uint32_t)( v        & 0x1F) * 255u / 31u;
                dst[x] = (r << 16) | (g << 8) | b;
            }
        } else {
            memset(dst, 0, (size_t)s_output_width * 4);
        }
    }
    /* Published only once it is whole. */
    InterlockedExchange(&s_present_idx, next);
    ReleaseSRWLockExclusive(&s_present_lock);
}

/* Which keys are down, for the pad stand-in in src/input.
 *
 * GetAsyncKeyState looked like the cheaper way to ask and does not work
 * here: it reads a state Wine keeps for the X server, and a guest process
 * drawing through GDI never sees it change. The window that has the focus
 * is the thing that receives the keys, so that is what has to remember
 * them.
 *
 * Reading this needs no lock. Each entry is written only by the window
 * thread and read only by the USB thread, one byte at a time, and a press
 * seen a frame late is indistinguishable from one made a frame later. */
static volatile unsigned char s_key_down[256];

/* Title bar, the way ps3recomp's window shows it. Written by the flip,
 * read once a second by the window thread; a torn read shows one stale
 * number for a second, which nobody can tell apart from a real one. */
static wchar_t       s_title[48] = L"Xbox Recomp";
static volatile LONG s_flips;
static volatile LONG s_frame_draws;

void xbox_FramebufferWindowSetTitle(const uint16_t *name, int max_chars)
{
    int i;
    for (i = 0; i < max_chars && i < 47 && name[i]; i++)
        s_title[i] = (wchar_t)name[i];
    if (i)
        s_title[i] = 0;
}

void xbox_FramebufferWindowFrameStats(uint32_t draws)
{
    InterlockedIncrement(&s_flips);
    InterlockedExchange(&s_frame_draws, (LONG)draws);
}

int xbox_FramebufferKeyDown(int vk)
{
    if(vk==VK_SPACE&&s_text_confirm_until&&(LONG)((DWORD)s_text_confirm_until-GetTickCount())>0)return 1;
    if(menu_text_active()&&((vk>='A'&&vk<='Z')||(vk>='0'&&vk<='9')||vk==VK_SPACE||vk==VK_RETURN||vk==VK_BACK))return 0;
    if(vk==VK_F13)return s_wheel_up_until && (LONG)((DWORD)s_wheel_up_until-GetTickCount())>0;
    if(vk==VK_F14)return s_wheel_down_until && (LONG)((DWORD)s_wheel_down_until-GetTickCount())>0;
    if(vk==VK_LBUTTON&&s_army_blocked&&GetTickCount()-(DWORD)s_army_blocked<250)return 0;
    if(s_key_down[VK_LBUTTON]){int action=army_mouse_action();if(action){if(vk==VK_LBUTTON)return 0;if(vk==action)return 1;}}
    if ((unsigned)vk > 255)
        return 0;
    return s_key_down[vk] != 0;
}

int xbox_FramebufferMouseAxis(int axis)
{
    if(GetTickCount()-(DWORD)s_mouse_time>80)return 0;
    return axis?s_mouse_y:s_mouse_x;
}

#include "../input/sony_gamepad.h"

static volatile LONG s_main_quit_seen,s_native_options_seen,s_saved_data_seen,s_saved_data_request,s_saved_data_active,s_saved_data_back;
void xbox_SavedDataTarget(int active){
    InterlockedExchange(&s_saved_data_active,active);
    InterlockedExchange(&s_saved_data_seen,active?(LONG)GetTickCount():0);
}
int xbox_TakeSavedDataRequest(void){return InterlockedExchange(&s_saved_data_request,0)!=0;}
int xbox_TakeSavedDataBack(void){return InterlockedExchange(&s_saved_data_back,0)!=0;}
static int saved_data_back(void){if(s_saved_data_active!=2||(DWORD)(GetTickCount()-(DWORD)s_saved_data_seen)>=250)return 0;InterlockedExchange(&s_saved_data_back,1);return 1;}
static int saved_data_press(void){
    DWORD seen=(DWORD)InterlockedCompareExchange(&s_saved_data_seen,0,0);
    float x,y;uint32_t serial;
    if(!seen||GetTickCount()-seen>=250||!xbox_MenuPointer(&x,&y,&serial)||
       (s_saved_data_active==1&&(x<180||x>455||y<155||y>=185)))return 0;
    InterlockedExchange(&s_saved_data_request,1);
    return 1;
}
void xbox_NativeSettingsTarget(int active){InterlockedExchange(&s_native_options_seen,active?(LONG)GetTickCount():0);}
static void (*s_online_menu)(void *,int);
static void (*s_discord_link)(void *);
void xbox_MainMenuDiscordTarget(void (*callback)(void *)){s_discord_link=callback;}
void xbox_MainMenuOnlineTarget(void (*callback)(void *,int)) { s_online_menu=callback; }
void xbox_MainMenuQuitTarget(void) { InterlockedExchange(&s_main_quit_seen,(LONG)GetTickCount()); }
void xbox_MainMenuActivate(unsigned choice){if(choice<3&&s_fb_hwnd)PostMessageA(s_fb_hwnd,WM_APP+70,choice,0);}
static int main_quit_active(void) { LONG seen=InterlockedCompareExchange(&s_main_quit_seen,0,0);return seen && (DWORD)(GetTickCount()-(DWORD)seen)<250; }
static void quit_desktop(HWND h) {
    HWND root=GetAncestor(h,GA_ROOT);
    if(root!=h)PostMessageA(root,WM_CLOSE,0,0);else ExitProcess(0);
}
static int main_quit_hit(HWND h,LPARAM l) {
    float x,y;fb_pointer_coords(h,l,&x,&y);
    return x>=205 && x<=440 && y>=345 && y<=374;
}

static LRESULT CALLBACK fb_wndproc(HWND h, UINT m, WPARAM w, LPARAM l)
{
    switch (m) {
    case WM_ENTERMENULOOP:
    case WM_EXITMENULOOP:
    case FB_MENU_CURSOR_MESSAGE: {
        int active=m==WM_ENTERMENULOOP||(m==FB_MENU_CURSOR_MESSAGE&&w);
        InterlockedExchange(&s_native_menu_cursor,active);
        if(active){
            s_key_down[VK_LBUTTON]=s_key_down[VK_RBUTTON]=s_key_down[VK_MBUTTON]=0;
            s_mouse_x=s_mouse_y=0;InterlockedExchange(&s_menu_left_down,0);
            if(GetCapture()==h)ReleaseCapture();
            SetCursor(LoadCursorA(NULL,IDC_ARROW));
        }else refresh_cursor(h);
        return 0;
    }
    case WM_APP+67:if(GetParent(h))PostMessageA(GetAncestor(h,GA_ROOT),WM_APP+67,0,0);else fb_native_settings(h);return 0;
    case WM_APP+70:
        if(main_quit_active()){if(w==0)quit_desktop(h);else if(w<=2&&s_online_menu)s_online_menu(h,w==2);}return 0;
    case WM_SETCURSOR:if(LOWORD(l)==HTCLIENT&&(HWND)w==h){SetCursor(menu_cursor_visible()?LoadCursorA(NULL,IDC_ARROW):NULL);return TRUE;}break;
    case WM_INPUT:xbox_InputRawMessage((HRAWINPUT)l);return DefWindowProcA(h,m,w,l);
    case WM_INPUT_DEVICE_CHANGE:if(w==GIDC_REMOVAL)xbox_InputRawRemoved((HANDLE)l);return 0;
    case WM_APP+61:SetFocus(h);return 0;
    case WM_COMMAND:fb_command(h,LOWORD(w));return 0;
    case WM_LBUTTONDOWN:case WM_RBUTTONDOWN:
        menu_pointer(h,l);
        if(m==WM_RBUTTONDOWN&&saved_data_back())return 0;
        if(m==WM_LBUTTONDOWN&&saved_data_press())return 0;
        if(m==WM_LBUTTONDOWN&&s_native_options_seen&&(DWORD)(GetTickCount()-(DWORD)s_native_options_seen)<250){float x,y;uint32_t serial;if(xbox_MenuPointer(&x,&y,&serial)&&x>=180&&x<=470&&y>=150&&y<177){PostMessageA(h,WM_APP+67,0,0);return 0;}}
        if(m==WM_LBUTTONDOWN){InterlockedExchange(&s_menu_left_down,1);InterlockedIncrement(&s_menu_left_press);if(menu_scroll_hit(0)){xbox_InputMouseUsed();SetFocus(h);SetCapture(h);return 0;}}
        if(m==WM_LBUTTONDOWN && main_quit_active() && main_quit_hit(h,l)){quit_desktop(h);return 0;}
        if(m==WM_LBUTTONDOWN && main_quit_active() && s_discord_link){float x,y;uint32_t serial;if(xbox_MenuPointer(&x,&y,&serial)&&x>=25&&x<=180&&y>=447&&y<=472){s_discord_link(h);return 0;}}
        if(m==WM_LBUTTONDOWN && main_quit_active() && s_online_menu){float x,y;uint32_t serial;if(xbox_MenuPointer(&x,&y,&serial)&&y>=376&&y<=402&&x>=145&&x<=500){s_online_menu(h,x>=335);return 0;}}
        xbox_InputMouseUsed();SetFocus(h);SetCapture(h);s_key_down[m==WM_LBUTTONDOWN?VK_LBUTTON:VK_RBUTTON]=1;return 0;
    case WM_LBUTTONUP:case WM_RBUTTONUP:
        if(m==WM_LBUTTONUP)InterlockedExchange(&s_menu_left_down,0);
        s_key_down[m==WM_LBUTTONUP?VK_LBUTTON:VK_RBUTTON]=0;
        if(!s_key_down[VK_MBUTTON] && !s_key_down[VK_LBUTTON] && !s_key_down[VK_RBUTTON])ReleaseCapture();return 0;
    case WM_MBUTTONDOWN:
        xbox_InputMouseUsed();
        SetFocus(h);SetCapture(h);s_key_down[VK_MBUTTON]=1;
        s_drag_x=(short)LOWORD(l);s_drag_y=(short)HIWORD(l);return 0;
    case WM_MBUTTONUP:
        s_key_down[VK_MBUTTON]=0;s_mouse_x=s_mouse_y=0;ReleaseCapture();return 0;
    case WM_MOUSEMOVE:
        menu_pointer(h,l);
        if(m==WM_LBUTTONDOWN&&s_native_options_seen&&(DWORD)(GetTickCount()-(DWORD)s_native_options_seen)<250){float x,y;uint32_t serial;if(xbox_MenuPointer(&x,&y,&serial)&&x>=180&&x<=470&&y>=150&&y<177){PostMessageA(h,WM_APP+67,0,0);return 0;}}
        if(s_key_down[VK_MBUTTON]) {
            int x=(short)LOWORD(l),y=(short)HIWORD(l);
            int dx=(x-s_drag_x)*2048,dy=(s_drag_y-y)*2048;
            s_drag_x=x;s_drag_y=y;
            s_mouse_x=dx>32767?32767:dx< -32767?-32767:dx;
            s_mouse_y=dy>32767?32767:dy< -32767?-32767:dy;
            s_mouse_time=(LONG)GetTickCount();
        }
        return 0;
    case WM_MOUSEWHEEL:
        xbox_InputMouseUsed();
        if(menu_scroll_hit(1)){InterlockedExchangeAdd(&s_menu_wheel,(short)HIWORD(w));return 0;}
        if((short)HIWORD(w)>0)s_wheel_up_until=(LONG)(GetTickCount()+180);
        else s_wheel_down_until=(LONG)(GetTickCount()+180);
        return 0;
    case WM_CLOSE:
    case WM_DESTROY:
        InterlockedExchange(&s_fb_running, 0);
        if(getenv("RECOMP_CLOSE_EXITS") && atoi(getenv("RECOMP_CLOSE_EXITS")))ExitProcess(0);
        return 0;

    case WM_CHAR:
        if(menu_text_active()){
            AcquireSRWLockExclusive(&s_text_lock);
            if(s_text_write-s_text_read<128&&(w==8||w==13||w==32||w==45||(w>='0'&&w<='9')||(w>='A'&&w<='Z')||(w>='a'&&w<='z')))s_text_queue[s_text_write++%128]=(unsigned char)w;
            ReleaseSRWLockExclusive(&s_text_lock);
        }
        return 0;
    case WM_KEYDOWN:
    case WM_SYSKEYDOWN:
        if(w==VK_ESCAPE&&saved_data_back())return 0;
        if(w==VK_F12 && main_quit_active()){quit_desktop(h);return 0;}
        xbox_InputKeyboardUsed();
        if(w==VK_RETURN && (GetKeyState(VK_MENU)&0x8000)){if(GetParent(h))PostMessageA(GetParent(h),WM_COMMAND,1020,0);else fb_fullscreen(h);return 0;}
        if(w==VK_F10 && GetParent(h)){PostMessageA(GetParent(h),WM_APP+62,0,0);return 0;}
        if(w==VK_F10){POINT point={10,10};ClientToScreen(h,&point);TrackPopupMenu(GetSubMenu(s_settings_menu,0),TPM_LEFTALIGN|TPM_TOPALIGN,point.x,point.y,0,h,NULL);return 0;}
        if ((unsigned)w < 256)
            s_key_down[w] = 1;
        /* RECOMP_KEY_TRACE: each key as it arrives, edge-triggered.
         *
         * The obvious diagnostic -- sampling which keys are held, once a
         * second, from the input path -- cannot tell a key that was never
         * pressed from one that was tapped: a 100 ms press is caught about
         * one time in ten. That ambiguity is expensive when the only way
         * to test is to ask someone to press a key and describe what
         * happened. This answers "did it arrive" on its own. */
        if (getenv("RECOMP_KEY_TRACE")) {
            static unsigned n;
            if (n++ < 40) {
                fprintf(stderr, "  [KEY] down vk=0x%02X\n", (unsigned)w);
                fflush(stderr);
            }
        }
        /* System keys still go to Windows, or Alt+F4 stops closing us. */
        return m == WM_SYSKEYDOWN ? DefWindowProcA(h, m, w, l) : 0;

    case WM_KEYUP:
    case WM_SYSKEYUP:
        if ((unsigned)w < 256)
            s_key_down[w] = 0;
        return m == WM_SYSKEYUP ? DefWindowProcA(h, m, w, l) : 0;

    /* Alt-tabbing away with a key held would leave it held for ever. */
    case WM_KILLFOCUS:
        InterlockedExchange(&s_text_confirm_until,0);
        InterlockedExchange(&s_menu_left_down,0);
        memset((void *)s_key_down, 0, sizeof s_key_down);
        s_mouse_x=s_mouse_y=s_wheel_up_until=s_wheel_down_until=0;
        if(GetCapture()==h)ReleaseCapture();
        return 0;
    }
    return DefWindowProcA(h, m, w, l);
}

/* The display formats an Xbox front buffer is actually set to. The pitch says
 * how wide a row is in bytes, so pitch/width gives the pixel size; the exact
 * component layout only matters for 16-bit, where 5:6:5 and 1:5:5:5 differ. */
static void fb_convert(const uint8_t *src, uint32_t bpp)
{
    uint32_t x, y;

    for (y = 0; y < s_fb_height; y++) {
        const uint8_t *row = src + (size_t)y * s_fb_pitch;
        uint32_t *dst = s_rgb + (size_t)y * s_fb_width;

        if (bpp == 4) {
            memcpy(dst, row, (size_t)s_fb_width * 4);
        } else if (bpp == 2) {
            const uint16_t *p = (const uint16_t *)row;
            for (x = 0; x < s_fb_width; x++) {
                uint16_t v = p[x];
                uint32_t r = (uint32_t)((v >> 11) & 0x1F) * 255u / 31u;
                uint32_t g = (uint32_t)((v >>  5) & 0x3F) * 255u / 63u;
                uint32_t b = (uint32_t)( v        & 0x1F) * 255u / 31u;
                dst[x] = (r << 16) | (g << 8) | b;
            }
        } else {
            memset(dst, 0, (size_t)s_fb_width * 4);
        }
    }
}

/* Write what the window is currently showing to a 24-bit BMP.
 *
 * A black window is ambiguous: it means either that the read path is wrong or
 * that the title really did render black. Dumping the same converted pixels
 * the window draws settles which, and does it without a screenshot. */
int xbox_FramebufferDumpBmp(const char *path)
{
    FILE *f;
    uint32_t width=s_present_idx>=0?s_output_width:s_fb_width;
    uint32_t height=s_present_idx>=0?s_output_height:s_fb_height;
    uint32_t row = ((width * 3u) + 3u) & ~3u;
    uint32_t img = row * height, total = 54u + img, y, x;
    uint8_t hdr[54], *line;

    if (!s_rgb || !s_fb_va)
        return -1;
    f = fopen(path, "wb");
    if (!f)
        return -1;
    memset(hdr, 0, sizeof(hdr));
    hdr[0] = 'B'; hdr[1] = 'M';
    memcpy(hdr + 2, &total, 4);
    hdr[10] = 54; hdr[14] = 40;
    memcpy(hdr + 18, &width, 4);
    memcpy(hdr + 22, &height, 4);
    hdr[26] = 1; hdr[28] = 24;
    memcpy(hdr + 34, &img, 4);
    fwrite(hdr, 1, sizeof(hdr), f);

    line = (uint8_t *)calloc(1, row);
    for (y = 0; y < height; y++) {
        const uint32_t *src = s_rgb + (size_t)(height - 1 - y) * width;
        for (x = 0; x < width; x++) {
            line[x * 3 + 0] = (uint8_t)(src[x] & 0xFF);
            line[x * 3 + 1] = (uint8_t)((src[x] >> 8) & 0xFF);
            line[x * 3 + 2] = (uint8_t)((src[x] >> 16) & 0xFF);
        }
        fwrite(line, 1, row, f);
    }
    free(line);
    fclose(f);
    fprintf(stderr, "  [FBWIN] wrote %s (%ux%u from 0x%08X)\n",
            path, width, height, s_fb_va);
    return 0;
}

static DWORD WINAPI fb_thread(LPVOID unused)
{
    HWND hwnd;
    HDC hdc;
    BITMAPINFO bi;
    RECT r;

    (void)unused;

    {
        WNDCLASSA wc;
        memset(&wc, 0, sizeof(wc));
        wc.lpfnWndProc   = fb_wndproc;
        wc.hInstance     = GetModuleHandleA(NULL);
        wc.hIcon         = LoadIconA(wc.hInstance,MAKEINTRESOURCEA(101));
        wc.hCursor       = LoadCursorA(NULL, IDC_ARROW);
        wc.lpszClassName = "XboxRecompFramebuffer";
        RegisterClassA(&wc);
    }
    r.left = 0; r.top = 0; r.right = (LONG)s_fb_width; r.bottom = (LONG)s_fb_height;
    AdjustWindowRect(&r, WS_OVERLAPPEDWINDOW, FALSE);
    s_settings_menu=fb_menu();
    HWND parent=NULL;const char *parent_text=getenv("RECOMP_WINDOW_PARENT");
    if(parent_text)parent=(HWND)(uintptr_t)_strtoui64(parent_text,NULL,10);
    hwnd = CreateWindowExA(0, "XboxRecompFramebuffer", "Xbox Recomp - Framebuffer",
                           parent?(WS_CHILD|WS_VISIBLE):(WS_OVERLAPPEDWINDOW|WS_VISIBLE),
                           CW_USEDEFAULT, CW_USEDEFAULT,
                           r.right - r.left, r.bottom - r.top,
                           parent, parent?NULL:s_settings_menu, GetModuleHandleA(NULL), NULL);
    s_fb_hwnd=hwnd;
    if (!hwnd) {
        InterlockedExchange(&s_fb_running, 0);
        return 0;
    }
    xbox_InputWindowAttach(hwnd);
    hdc = GetDC(hwnd);
    nvhw_window_set((uintptr_t)hwnd);
    if(parent){RECT client;GetClientRect(parent,&client);SetWindowPos(hwnd,NULL,0,0,client.right,client.bottom,SWP_NOZORDER);SetFocus(hwnd);}
    else {
        const char *height=getenv("RECOMP_WINDOW_HEIGHT");fb_resize(hwnd,height?atoi(height):720);
        if(getenv("RECOMP_FULLSCREEN") && atoi(getenv("RECOMP_FULLSCREEN")))fb_fullscreen(hwnd);
    }

    memset(&bi, 0, sizeof(bi));
    bi.bmiHeader.biSize        = sizeof(bi.bmiHeader);
    bi.bmiHeader.biWidth       = (LONG)s_output_width;
    bi.bmiHeader.biHeight      = -(LONG)s_output_height;   /* top-down */
    bi.bmiHeader.biPlanes      = 1;
    bi.bmiHeader.biBitCount    = 32;
    bi.bmiHeader.biCompression = BI_RGB;

    s_rgb = (uint32_t *)calloc((size_t)s_output_width * s_output_height, 4);

    fprintf(stderr, "  [FBWIN] framebuffer window open (%ux%u)\n",
            s_fb_width, s_fb_height);

    while (InterlockedCompareExchange(&s_fb_running, 1, 1)) {
        refresh_cursor(hwnd);
        MSG msg;
        while (PeekMessageA(&msg, NULL, 0, 0, PM_REMOVE)) {
            if(fb_native_message(&msg))continue;
            TranslateMessage(&msg);
            DispatchMessageA(&msg);
        }
        if (s_present_idx >= 0 && s_rgb) {
            /* A finished frame, published by the flip. Copied into s_rgb so
             * the dump path and GDI see one consistent image even if the
             * next flip lands mid-blit. */
            AcquireSRWLockShared(&s_present_lock);
            LONG idx = s_present_idx;
            if (s_present[idx])
                memcpy(s_rgb, s_present[idx],
                       (size_t)s_output_width * s_output_height * 4);
            ReleaseSRWLockShared(&s_present_lock);
            if(!nvhw_window_active()) {
            RECT client;int width,height,left,top;GetClientRect(hwnd,&client);
            int wide=getenv("RECOMP_WIDESCREEN")&&atoi(getenv("RECOMP_WIDESCREEN"));width=client.right;height=width*(wide?9:3)/(wide?16:4);if(height>client.bottom){height=client.bottom;width=height*(wide?16:4)/(wide?9:3);}
            left=(client.right-width)/2;top=(client.bottom-height)/2;
            if(left){PatBlt(hdc,0,0,left,client.bottom,BLACKNESS);PatBlt(hdc,left+width,0,client.right-left-width,client.bottom,BLACKNESS);}
            if(top){PatBlt(hdc,0,0,client.right,top,BLACKNESS);PatBlt(hdc,0,top+height,client.right,client.bottom-top-height,BLACKNESS);}
            SetStretchBltMode(hdc,HALFTONE);
            StretchDIBits(hdc,left,top,width,height,
                          0, 0, (int)s_output_width, (int)s_output_height,
                          s_rgb, &bi, DIB_RGB_COLORS, SRCCOPY);
            }
        } else if (!nvhw_window_active() && s_fb_va && s_fb_pitch && s_rgb) {
            /* No flip yet, or pinned with RECOMP_FB_VA: read guest memory as
             * before, which is also what a title that never flips needs. */
            const uint8_t *src =
                (const uint8_t *)((uintptr_t)s_fb_va + xbox_GetMemoryOffset());
            fb_convert(src, s_fb_pitch / s_fb_width);
            BITMAPINFO original=bi;original.bmiHeader.biWidth=s_fb_width;original.bmiHeader.biHeight=-(LONG)s_fb_height;
            StretchDIBits(hdc, 0, 0, (int)s_fb_width, (int)s_fb_height,
                          0, 0, (int)s_fb_width, (int)s_fb_height,
                          s_rgb, &original, DIB_RGB_COLORS, SRCCOPY);
        }
        {
            /* One dump a few seconds in, so the title has had time to render
             * something rather than catching the first blank frame.
             *
             * RECOMP_FB_WINDOW_DUMP_EVERY=<frames> dumps repeatedly instead.
             * This window follows the address AvSetDisplayMode gave, which is
             * what the CRTC scans and therefore what a person sees; the
             * pushbuffer executor's own dump follows its draw surface. With
             * double buffering those are different buffers, and measuring
             * progress from the executor's dump reports a blank screen while
             * the window is showing the title's logo. Ask the window. */
            const char *dump = getenv("RECOMP_FB_DUMP");
            const char *every = getenv("RECOMP_FB_WINDOW_DUMP_EVERY");
            static int frames;
            int period = every ? atoi(every) : 0;
            frames++;
            if (dump && period > 0) {
                if (frames % period == 0)
                    xbox_FramebufferDumpBmp(dump);
            } else if (dump && frames == 600) {
                xbox_FramebufferDumpBmp(dump);
            }
        }
        {
            static DWORD t0;
            static LONG f0;
            DWORD now = GetTickCount();
            if (now - t0 >= 1000) {
                LONG f = s_flips;
                wchar_t tb[128];
                _snwprintf(tb, 127, L"%ls | FPS: %.1f | draws: %ld", s_title,
                           t0 ? (f - f0) * 1000.0 / (now - t0) : 0.0,
                           (long)s_frame_draws);
                tb[127] = 0;
                SetWindowTextW(hwnd, tb);
                if(t0 && getenv("RECOMP_RENDER_PROFILE"))
                    fprintf(stderr,"[FRAME RATE] %.2f FPS, %ld draws\n",
                            (f-f0)*1000.0/(now-t0),(long)s_frame_draws);
                t0 = now; f0 = f;
            }
        }
        Sleep(16);
    }

    nvhw_window_set(0);
    ReleaseDC(hwnd, hdc);
    DestroyWindow(hwnd);
    free(s_rgb);
    s_rgb = NULL;
    return 0;
}

void xbox_FramebufferWindowStart(void)
{
    HANDLE th;

    if (!getenv("RECOMP_FB_WINDOW"))
        return;
    {const char *height=getenv("RECOMP_RENDER_HEIGHT");int h=height?atoi(height):480;
     if(h!=480&&h!=720&&h!=1080&&h!=1440)h=480;
     s_output_height=(unsigned)h;s_output_width=(unsigned)h*4/3;}
    if (InterlockedCompareExchange(&s_fb_running, 1, 0) != 0)
        return;
    th = CreateThread(NULL, 0, fb_thread, NULL, 0, NULL);
    if (th)
        CloseHandle(th);
    else
        InterlockedExchange(&s_fb_running, 0);
}

#else
void xbox_FramebufferWindowSet(uint32_t fb_va, uint32_t pitch) { (void)fb_va; (void)pitch; }
void xbox_FramebufferWindowPresent(uint32_t fb_va, uint32_t pitch) { (void)fb_va; (void)pitch; }
void xbox_FramebufferWindowStart(void) {}
int xbox_FramebufferKeyDown(int vk) { (void)vk; return 0; }
int xbox_FramebufferMouseAxis(int axis) {(void)axis;return 0;}
void xbox_FramebufferWindowSetTitle(const uint16_t *n, int m) { (void)n; (void)m; }
void xbox_FramebufferWindowFrameStats(uint32_t draws) { (void)draws; }
#endif
