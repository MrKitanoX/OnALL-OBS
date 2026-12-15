"""Foto do menu Transformar da tela vertical e da janela Editar transformação."""
from visual import *
import ctypes
F = SAIDA.parent
def cl(h, x, y): clicar(h, x - 8, y - 31)
preparar([])
with Obs() as o:
    cena = o.pedir("GetCurrentProgramScene")["currentProgramSceneName"]
    o.pedir("CreateInput", sceneName=cena, inputName="Webcam", inputKind="color_source_v3",
            inputSettings={"color": 0xFF3366FF, "width": 600, "height": 400})
    time.sleep(1); h = abrir(o, 1900, 1000)
    cl(h, 1721, 384); time.sleep(1.5)
    o.ml("ativar_vertical"); o.ml("copiar_cena", nome="Jogo vertical", preencher=False); time.sleep(1.2)
    o.ml("vertical_transformar", fonte="Webcam", acao="definir", rotacao=30)
    o.ml("vertical_transformar", fonte="Webcam", acao="centralizar")
    time.sleep(.8)
    cand = [(c, r) for c, r in filhas(h) if not filhas(c) and r[0] > 60 + 1550 and r[1] < 60 + 200 and r[3] - r[1] > 100]
    print("cand", cand)
    c, r = max(cand, key=lambda x: x[1][0])
    L, A = r[2] - r[0], r[3] - r[1]; e = min(L / 1080, A / 1920); ox, oy = (L - 1080 * e) / 2, (A - 1920 * e) / 2
    P = lambda x, y: (ox + x * e, oy + y * e)
    antes = {t for _, t in janelas(o.p.pid)}
    clicar(c, *P(540, 960)); time.sleep(.5); foto(h, F / "transformar_previa.png")
    antes = {x for x, _ in janelas(o.p.pid)}
    mouse(c, 0x204, *P(540, 960), 2); mouse(c, 0x205, *P(540, 960)); time.sleep(1)
    def ret(x):
        q = w.RECT(); u.GetWindowRect(w.HWND(x), ctypes.byref(q)); return (q.left, q.top, q.right, q.bottom)
    print([(x, t, ret(x)) for x, t in janelas(o.p.pid)])
    menus = [m_ for m_, t in janelas(o.p.pid) if m_ not in antes and ret(m_)[2] - ret(m_)[0] > 20]
    print("menus", menus)
    m = menus[0]
    foto(m, F / "transformar_menu.png")
    tecla = lambda x, k: (u.PostMessageW(w.HWND(x), 0x100, k, 0), u.PostMessageW(w.HWND(x), 0x101, k, 0xC0000000), time.sleep(.4))
    tecla(m, 0x28); tecla(m, 0x27); time.sleep(.8)
    subs = [x for x, t in janelas(o.p.pid) if x not in antes and x not in menus and ret(x)[2] - ret(x)[0] > 20 and t]
    print("sub", [(x, ret(x)) for x in subs])
    if subs:
        sub = subs[0]; foto(sub, F / "transformar_submenu.png")
        tecla(sub, 0x0D); time.sleep(1.5)
        d = achar(o, "Editar transformação")
        print("janela", d)
        if d:
            foto(d, F / "transformar_janela.png"); u.PostMessageW(w.HWND(d), 0x10, 0, 0); time.sleep(.6)
    for x, t in janelas(o.p.pid):  # fecha menus que sobraram
        if x not in antes and ret(x)[2] - ret(x)[0] > 20: u.PostMessageW(w.HWND(x), 0x100, 0x1B, 0); time.sleep(.3)
    t = [i for i in o.pedir("GetSceneItemList", sceneName="Jogo vertical", canvasName=None)["sceneItems"]] if 0 else None
    print("fechou:", o.fechar())
