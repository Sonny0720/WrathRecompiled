"""Capture only the owned decoder regression window during actual playback."""
from pathlib import Path
import ctypes as C,struct,subprocess,time
from ctypes import wintypes as W
ROOT=Path(__file__).resolve().parents[1];out=ROOT/'diagnostics/movie-decoder-check'
u=C.WinDLL('user32');g=C.WinDLL('gdi32')
u.GetWindowThreadProcessId.argtypes=[W.HWND,C.POINTER(W.DWORD)]
u.GetClientRect.argtypes=[W.HWND,C.POINTER(W.RECT)];u.GetDC.argtypes=[W.HWND];u.GetDC.restype=W.HDC
u.ReleaseDC.argtypes=[W.HWND,W.HDC]
u.ClientToScreen.argtypes=[W.HWND,C.POINTER(W.POINT)]
u.SetWindowPos.argtypes=[W.HWND,W.HWND,C.c_int,C.c_int,C.c_int,C.c_int,W.UINT]
g.CreateCompatibleDC.argtypes=[W.HDC];g.CreateCompatibleDC.restype=W.HDC
g.CreateDIBSection.argtypes=[W.HDC,C.c_void_p,W.UINT,C.POINTER(C.c_void_p),W.HANDLE,W.DWORD];g.CreateDIBSection.restype=W.HBITMAP
g.SelectObject.argtypes=[W.HDC,W.HANDLE];g.SelectObject.restype=W.HANDLE
g.BitBlt.argtypes=[W.HDC,C.c_int,C.c_int,C.c_int,C.c_int,W.HDC,C.c_int,C.c_int,W.DWORD]
g.DeleteObject.argtypes=[W.HANDLE];g.DeleteDC.argtypes=[W.HDC]
proc=None
with (out/'visual-capture.log').open('wb') as log:
    try:
        proc=subprocess.Popen([str(ROOT/'build/RelWithDebInfo/wrath_movie_regression.exe'),str(ROOT/'MoviesPC/Logo_Collective.mp4')],cwd=ROOT,stdout=log,stderr=log,creationflags=subprocess.CREATE_NO_WINDOW)
        found=[];cb=C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
        def visit(h,l):
            pid=W.DWORD();u.GetWindowThreadProcessId(h,C.byref(pid))
            if pid.value==proc.pid:found.append(h)
            return True
        callback=cb(visit);start=time.monotonic()
        while not found and time.monotonic()-start<1:u.EnumWindows(callback,0);time.sleep(.03)
        if not found:raise RuntimeError('Owned decoder window missing')
        h=found[0];u.SetWindowPos(h,W.HWND(-1),0,0,0,0,0x13)
        time.sleep(.9);r=W.RECT();u.GetClientRect(h,C.byref(r));w,height=r.right,r.bottom
        origin=W.POINT();u.ClientToScreen(h,C.byref(origin))
        info=struct.pack('<IiiHHIIiiII',40,w,-height,1,32,0,w*height*4,0,0,0,0)
        header=C.create_string_buffer(info);pixels=C.c_void_p();dc=u.GetDC(None);memory=g.CreateCompatibleDC(dc)
        bitmap=g.CreateDIBSection(dc,header,0,C.byref(pixels),None,0);old=g.SelectObject(memory,bitmap)
        try:
            if not g.BitBlt(memory,0,0,w,height,dc,origin.x,origin.y,0x00CC0020):raise RuntimeError('Capture failed')
            g.GdiFlush();data=C.string_at(pixels,w*height*4)
            (out/'embedded-movie.bmp').write_bytes(struct.pack('<2sIHHI',b'BM',54+len(data),0,0,54)+info+data)
        finally:g.SelectObject(memory,old);g.DeleteObject(bitmap);g.DeleteDC(memory);u.ReleaseDC(None,dc)
        proc.wait(timeout=10)
    finally:
        if proc and proc.poll() is None:proc.kill();proc.wait()
print(out/'embedded-movie.bmp')
