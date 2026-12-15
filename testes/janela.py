"""Captura e clique nas janelas do OBS de teste por mensagens, sem mexer no mouse do usuário."""
import ctypes, ctypes.wintypes as w, subprocess, struct
from ambiente import FF
u, g = ctypes.windll.user32, ctypes.windll.gdi32
u.SetProcessDpiAwarenessContext(ctypes.c_void_p(-4))
for f in (u.GetWindowDC, u.PrintWindow, g.CreateCompatibleDC, g.CreateCompatibleBitmap, g.SelectObject): f.restype = ctypes.c_void_p
PROC = ctypes.WINFUNCTYPE(ctypes.c_bool, w.HWND, w.LPARAM)

def janelas(pid):
    r = []
    def cb(h, _):
        p = w.DWORD(); u.GetWindowThreadProcessId(h, ctypes.byref(p))
        if p.value == pid and u.IsWindowVisible(h):
            t = ctypes.create_unicode_buffer(300); u.GetWindowTextW(h, t, 300); r.append((h, t.value))
        return True
    u.EnumWindows(PROC(cb), 0); return r

def filhas(h):
    r = []
    def cb(c, _):
        if u.IsWindowVisible(c):
            x = w.RECT(); u.GetWindowRect(c, ctypes.byref(x)); r.append((c, (x.left, x.top, x.right, x.bottom)))
        return True
    u.EnumChildWindows(h, PROC(cb), 0); return r

def foto(h, arq):
    x = w.RECT(); u.GetWindowRect(h, ctypes.byref(x)); lw, lh = x.right - x.left, x.bottom - x.top
    dc = u.GetWindowDC(w.HWND(h)); m = g.CreateCompatibleDC(ctypes.c_void_p(dc)); b = g.CreateCompatibleBitmap(ctypes.c_void_p(dc), lw, lh)
    g.SelectObject(ctypes.c_void_p(m), ctypes.c_void_p(b)); u.PrintWindow(w.HWND(h), ctypes.c_void_p(m), 2)
    cab = struct.pack("<IiiHHIIiiII", 40, lw, -lh, 1, 32, 0, 0, 0, 0, 0, 0); buf = ctypes.create_string_buffer(lw * lh * 4)
    g.GetDIBits(ctypes.c_void_p(m), ctypes.c_void_p(b), 0, lh, buf, ctypes.create_string_buffer(cab), 0)
    subprocess.run([FF / "ffmpeg.exe", "-y", "-v", "error", "-f", "rawvideo", "-pix_fmt", "bgr0", "-s", f"{lw}x{lh}", "-i", "-", "-frames:v", "1", str(arq)], input=buf.raw, check=True)
    g.DeleteObject(ctypes.c_void_p(b)); g.DeleteDC(ctypes.c_void_p(m)); u.ReleaseDC(w.HWND(h), ctypes.c_void_p(dc)); return lw, lh

def mouse(h, msg, x, y, botao=0):
    u.PostMessageW(w.HWND(h), msg, botao, (int(y) << 16) | (int(x) & 0xFFFF))
