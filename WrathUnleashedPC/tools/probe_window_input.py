"""Send a menu pointer event only to this project's copied diagnostic window."""
from pathlib import Path
import ctypes as C,sys,time
from ctypes import wintypes as W
ROOT=Path(__file__).resolve().parents[1]
folder=(ROOT/'diagnostics'/sys.argv[1]).resolve()
if not folder.is_relative_to(ROOT/'diagnostics'):raise ValueError('Diagnostic folder required')
u=C.WinDLL('user32');k=C.WinDLL('kernel32')
k.OpenProcess.argtypes=[W.DWORD,W.BOOL,W.DWORD];k.OpenProcess.restype=W.HANDLE
k.QueryFullProcessImageNameW.argtypes=[W.HANDLE,W.DWORD,W.LPWSTR,C.POINTER(W.DWORD)];k.CloseHandle.argtypes=[W.HANDLE]
u.GetWindowThreadProcessId.argtypes=[W.HWND,C.POINTER(W.DWORD)];u.GetClassNameW.argtypes=[W.HWND,W.LPWSTR,C.c_int]
u.GetClientRect.argtypes=[W.HWND,C.POINTER(W.RECT)];u.PostMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM]
found=[];callback=C.WINFUNCTYPE(W.BOOL,W.HWND,W.LPARAM)
def check(h,l):
    name=C.create_unicode_buffer(256);u.GetClassNameW(h,name,256)
    if name.value=='XboxRecompFramebuffer':
        pid=W.DWORD();u.GetWindowThreadProcessId(h,C.byref(pid));p=k.OpenProcess(0x1000,False,pid.value)
        if p:
            path=C.create_unicode_buffer(32768);n=W.DWORD(32768)
            if k.QueryFullProcessImageNameW(p,0,path,C.byref(n)) and Path(path.value).resolve().parent==folder:found.append(h)
            k.CloseHandle(p)
    return True
visit=callback(check)
def top(h,l):
    check(h,l);u.EnumChildWindows(h,visit,0);return True
u.EnumWindows(callback(top),0)
if len(set(found))!=1:raise RuntimeError(f'Expected one owned framebuffer, got {found}')
h=found[0]
if '--skip-movie' in sys.argv:
    movies=[]
    def movie(h,l):
        name=C.create_unicode_buffer(256);u.GetClassNameW(h,name,256)
        if name.value=='WrathEmbeddedMovie':movies.append(h)
        return True
    u.EnumChildWindows(h,callback(movie),0)
    if not movies:raise RuntimeError('No owned movie is playing')
    for child in movies:u.PostMessageW(child,0x201,1,100|(100<<16));time.sleep(.05);u.PostMessageW(child,0x202,0,100|(100<<16))
    print('Skipped owned movie');sys.exit(0)
if '--leave-online' in sys.argv or '--check-no-leave' in sys.argv or '--check-leave-unique' in sys.argv:
    import json
    u.GetAncestor.argtypes=[W.HWND,W.UINT];u.GetAncestor.restype=W.HWND
    u.GetMenu.argtypes=[W.HWND];u.GetMenu.restype=W.HMENU
    u.GetSubMenu.argtypes=[W.HMENU,C.c_int];u.GetSubMenu.restype=W.HMENU
    u.GetMenuState.argtypes=[W.HMENU,W.UINT,W.UINT];u.GetMenuState.restype=W.UINT
    root=u.GetAncestor(h,2);menu=u.GetMenu(root)
    if '--check-leave-unique' in sys.argv:
        u.SendMessageW.argtypes=[W.HWND,W.UINT,W.WPARAM,W.LPARAM]
        u.GetMenuItemCount.argtypes=[W.HMENU];u.GetMenuItemID.argtypes=[W.HMENU,C.c_int]
        settings=u.GetSubMenu(menu,0)
        def counts():return [sum(u.GetMenuItemID(m,i)==1065 for i in range(u.GetMenuItemCount(m))) for m in (menu,settings)]
        for _ in range(100):u.SendMessageW(root,0x8000+65,1,0)
        enabled=counts()
        u.SendMessageW(root,0x8000+65,0,0);disabled=counts()
        u.SendMessageW(root,0x8000+65,1,0);restored=counts()
        report=dict(enabled=enabled,disabled=disabled,restored=restored)
        (folder/'leave-unique.json').write_text(json.dumps(report))
        if report!=dict(enabled=[1,1],disabled=[0,0],restored=[1,1]):raise RuntimeError(report)
        print(json.dumps(report));sys.exit(0)
    states=[u.GetMenuState(menu,1065,0),u.GetMenuState(u.GetSubMenu(menu,0),1065,0)]
    if '--check-no-leave' in sys.argv:
        if states!=[0xffffffff,0xffffffff]:raise RuntimeError(f'Leave unexpectedly offered: {states}')
        print('No client Leave command on owned window',hex(root));sys.exit(0)
    if any(state==0xffffffff or state&3 for state in states):raise RuntimeError(f'Leave must be enabled in both menus: {states}')
    (folder/'leave-command.json').write_text(json.dumps({'root':root,'menu_states':states}),encoding='utf-8')
    u.PostMessageW(root,0x111,1065,0)
    print('Sent Leave Online Game to owned persistent frame',hex(root))
    sys.exit(0)
if '--minimize' in sys.argv or '--restore' in sys.argv:
    u.GetAncestor.argtypes=[W.HWND,W.UINT];u.GetAncestor.restype=W.HWND
    u.ShowWindow.argtypes=[W.HWND,C.c_int];u.ShowWindow(u.GetAncestor(h,2),6 if '--minimize' in sys.argv else 9)
rect=W.RECT();u.GetClientRect(h,C.byref(rect))
scale=min(rect.right/640,rect.bottom/480)
x=int(float(sys.argv[2])*scale+(rect.right-640*scale)/2);y=int(float(sys.argv[3])*scale+(rect.bottom-480*scale)/2)
l=(y<<16)|(x&65535)
if '--inspect' not in sys.argv:u.PostMessageW(h,0x200,0,l)
time.sleep(.3)
if '--text' in sys.argv:
    for character in sys.argv[sys.argv.index('--text')+1]:
        u.PostMessageW(h,0x102,ord(character),0);time.sleep(.08)
if '--key' in sys.argv:
    key=int(sys.argv[sys.argv.index('--key')+1]);u.PostMessageW(h,0x100,key,0);time.sleep(.6);u.PostMessageW(h,0x101,key,0)
if '--click' in sys.argv:
    u.PostMessageW(h,0x201,1,l);time.sleep(.18);u.PostMessageW(h,0x202,0,l)
if '--right-click' in sys.argv:
    u.PostMessageW(h,0x204,2,l);time.sleep(.18);u.PostMessageW(h,0x205,0,l)
if '--wheel' in sys.argv:
    ticks=int(sys.argv[sys.argv.index('--wheel')+1]);u.PostMessageW(h,0x20A,((ticks*120)&65535)<<16,0)
if '--drag-x' in sys.argv:
    target=float(sys.argv[sys.argv.index('--drag-x')+1]);u.PostMessageW(h,0x201,1,l)
    for step in range(1,16):
        xx=int((float(sys.argv[2])+(target-float(sys.argv[2]))*step/15)*scale+(rect.right-640*scale)/2)
        u.PostMessageW(h,0x200,1,(y<<16)|(xx&65535));time.sleep(.05)
    u.PostMessageW(h,0x202,0,(y<<16)|(xx&65535))
if '--drag-y' in sys.argv:
    target=float(sys.argv[sys.argv.index('--drag-y')+1]);u.PostMessageW(h,0x201,1,l)
    for step in range(1,16):
        yy=int((float(sys.argv[3])+(target-float(sys.argv[3]))*step/15)*scale+(rect.bottom-480*scale)/2)
        u.PostMessageW(h,0x200,1,(yy<<16)|(x&65535));time.sleep(.05)
    u.PostMessageW(h,0x202,0,(yy<<16)|(x&65535))
print('Sent to owned framebuffer',hex(h),'client',rect.right,rect.bottom,'point',x,y)
if '--state' in sys.argv:
    import re,struct
    pid=W.DWORD();u.GetWindowThreadProcessId(h,C.byref(pid));process=k.OpenProcess(0x410,False,pid.value)
    k.ReadProcessMemory.argtypes=[W.HANDLE,C.c_void_p,C.c_void_p,C.c_size_t,C.POINTER(C.c_size_t)]
    log=(folder/'run.log').read_text(errors='replace');offset=int(re.findall(r'Xbox memory mapped\. Offset: 0x([0-9a-fA-F]+)',log)[-1],16)
    def read(va,n):
        data=C.create_string_buffer(n);got=C.c_size_t()
        if not k.ReadProcessMemory(process,va+offset,data,n,C.byref(got)):raise C.WinError()
        return data.raw
    def word(va):return struct.unpack('<I',read(va,4))[0]
    shell=word(0x5AABF0);print('Shell',hex(shell),'save index',word(shell+0xA40),'map transition',word(shell+0xC5C),'briefing',read(shell+0xC60,1)[0],'campaign briefing',read(shell+0xC70,1)[0])
    print('Profile device',word(shell+0xE24),'profile slot',word(shell+0xE28))
    menus=re.findall(r'\[MENU CONTROL\] menu=([0-9A-F]+) callback=0022ABA0',log)
    if menus:
        menu=int(menus[-1],16);control=word(menu+0x50);print('Map menu state',word(menu+0x64),'selected',read(word(control+0x34),64).split(b'\0')[0] if control else None)
        for i in range(min(word(menu+0x28),512)):
            c=word(word(menu+0x2C)+i*4);name=read(word(c+0x34),64).split(b'\0')[0]
            if name==b'BriefingText':print('Briefing text rows',word(c+0x94),'total',word(c+0xA0),'height',word(c+0x20),'callback',hex(word(c+0x48)))
    k.CloseHandle(process)
