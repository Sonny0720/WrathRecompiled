"""Exercise scrolling only inside an owned, disposable game lobby."""
import sys, ctypes as C, time, json
from ctypes import wintypes as W
folder=sys.argv[1];label=sys.argv[2] if len(sys.argv)>2 else "menu"
sys.argv=[sys.argv[0],folder,"0","0","--inspect"]
import probe_window_input as probe
u=probe.u
u.GetAncestor.argtypes=[W.HWND,W.UINT];u.GetAncestor.restype=W.HWND
u.SetWindowPos.argtypes=[W.HWND,W.HWND,C.c_int,C.c_int,C.c_int,C.c_int,W.UINT]
u.SendMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM]
root=u.GetAncestor(probe.h,2);u.SetWindowPos(root,None,0,0,660,520,0x16);time.sleep(.8)
found=[]
def visit(h,l):
 n=C.create_unicode_buffer(256);u.GetClassNameW(h,n,256)
 if n.value=="WrathOnlineLobby":found.append(h)
 return True
u.EnumChildWindows(probe.h,probe.callback(visit),0)
assert len(found)==1,found
h=found[0]
def positions():
 result={}
 def child(c,l):
  r=W.RECT();u.GetWindowRect(c,C.byref(r));u.MapWindowPoints(None,h,C.byref(r),2)
  result[int(c)]=(r.left,r.top,r.right-r.left,r.bottom-r.top)
  return True
 u.EnumChildWindows(h,probe.callback(child),0)
 return result
u.SendMessageW(h,0x115,6,0);time.sleep(.1);before=positions()
for _ in range(15):u.SendMessageW(h,0x20A,((-120)&65535)<<16,0)
time.sleep(.1);after=positions()
assert before.keys()==after.keys()
shifts={before[c][1]-after[c][1] for c in before}
assert len(shifts)==1 and next(iter(shifts))>0,shifts
u.SendMessageW(h,0x115,6,0);time.sleep(.1)
assert positions()==before,"controls did not return to their original positions"
# Capture the native child directly, including clipped/repainted controls.
from PIL import Image
g=C.WinDLL("gdi32");u.GetDC.argtypes=[W.HWND];u.GetDC.restype=W.HDC
u.PrintWindow.argtypes=[W.HWND,W.HDC,W.UINT]
g.CreateCompatibleDC.argtypes=[W.HDC];g.CreateCompatibleDC.restype=W.HDC
g.CreateCompatibleBitmap.argtypes=[W.HDC,C.c_int,C.c_int];g.CreateCompatibleBitmap.restype=W.HBITMAP
g.SelectObject.argtypes=[W.HDC,W.HANDLE];g.SelectObject.restype=W.HANDLE
g.GetDIBits.argtypes=[W.HDC,W.HBITMAP,W.UINT,W.UINT,C.c_void_p,C.c_void_p,W.UINT]
g.DeleteObject.argtypes=[W.HANDLE];g.DeleteDC.argtypes=[W.HDC];u.ReleaseDC.argtypes=[W.HWND,W.HDC]
r=W.RECT();u.GetClientRect(h,C.byref(r));dc=u.GetDC(h);mem=g.CreateCompatibleDC(dc);bmp=g.CreateCompatibleBitmap(dc,r.right,r.bottom);old=g.SelectObject(mem,bmp)
u.PrintWindow(h,mem,1);info=C.create_string_buffer(40);C.memmove(info,__import__('struct').pack('<IiiHHIIiiII',40,r.right,-r.bottom,1,32,0,0,0,0,0,0),40)
data=C.create_string_buffer(r.right*r.bottom*4);g.GetDIBits(mem,bmp,0,r.bottom,data,info,0)
Image.frombytes('RGB',(r.right,r.bottom),data.raw,'raw','BGRX').save(probe.folder.parent/(label+'-scroll.png'))
g.SelectObject(mem,old);g.DeleteObject(bmp);g.DeleteDC(mem);u.ReleaseDC(h,dc)
print(json.dumps(dict(menu=label,controls=len(before),scroll_distance=next(iter(shifts)),round_trip=True)))
