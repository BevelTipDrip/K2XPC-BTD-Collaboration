import sys,time,ctypes,os,re
from ctypes import wintypes as w
from PIL import Image
u=ctypes.windll.user32; g=ctypes.windll.gdi32; u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4)); u.GetDC.restype=u.GetWindowDC.restype=g.CreateCompatibleDC.restype=g.CreateCompatibleBitmap.restype=ctypes.c_void_p
g.CreateCompatibleBitmap.argtypes=[ctypes.c_void_p,ctypes.c_int,ctypes.c_int]; g.CreateCompatibleDC.argtypes=[ctypes.c_void_p]; g.SelectObject.argtypes=[ctypes.c_void_p]*2; u.PrintWindow.argtypes=[w.HWND,ctypes.c_void_p,w.UINT]; g.GetDIBits.argtypes=[ctypes.c_void_p,ctypes.c_void_p,w.UINT,w.UINT,ctypes.c_void_p,ctypes.c_void_p,w.UINT]
r='build/runs/'+sys.argv[1]; n=0; end=time.time()+float(sys.argv[2])
def find():
    out=[]
    def f(h,_):
        b=ctypes.create_unicode_buffer(200); u.GetWindowTextW(h,b,200)
        if u.IsWindowVisible(h) and b.value.startswith('Killzone 2 -'): out.append(h)
        return True
    u.EnumWindows(ctypes.WINFUNCTYPE(ctypes.c_bool,w.HWND,w.LPARAM)(f),0); return out
while time.time()<end:
    for h in find()[:1]:
        c=w.RECT(); u.GetClientRect(h,ctypes.byref(c)); W,H=c.right,c.bottom
        if W<100: continue
        d=u.GetDC(None); m=g.CreateCompatibleDC(d); b=g.CreateCompatibleBitmap(d,W,H); g.SelectObject(m,b); u.PrintWindow(h,m,3)
        bi=(ctypes.c_uint32*10)(40,W,(-H)&0xFFFFFFFF,1|32<<16,0,0,0,0,0,0); buf=ctypes.create_string_buffer(W*H*4); g.GetDIBits(m,b,0,H,buf,bi,0); Image.frombuffer('RGB',(W,H),buf,'raw','BGRX',0,1).save(r+'_w%02d.png'%n); n+=1
    time.sleep(1.5)
print(n,'pictures')
