"""Fotos dos painéis e do cadastro no OBS de teste. Os servidores são todos locais."""
from ambiente import *
from janela import *

WM_MOUSEMOVE, WM_DOWN, WM_UP = 0x200, 0x201, 0x202


def local(nome, porta, plataforma, **x):
    # Plataforma manual (servidor livre) para o cartão ter o logo certo e a live ir para o PC.
    return destino(nome, porta, plataforma=plataforma, **x)


def clicar(h, x, y):
    for m, b in ((WM_MOUSEMOVE, 0), (WM_DOWN, 1), (WM_UP, 0)):
        mouse(h, m, x, y, b)
        time.sleep(.08)


def achar(o, inicio):
    return next((h for h, t in janelas(o.p.pid) if t.startswith(inicio)), None)


def abrir(o, larg=1700, alt=1000):
    h = achar(o, "OBS")
    u.SetWindowPos(w.HWND(h), None, 60, 60, larg, alt, 0x14)
    time.sleep(1)
    return h


if __name__ == "__main__":
    m = midia_teste()
    preparar([])
    with Obs() as o:
        h = abrir(o)
        foto(h, SAIDA.parent / "foto_vazio.png")
    preparar([local("Kick", 19351, "kick"), local("TikTok", 19354, "tiktok", vertical=True),
              local("Instagram", 19355, "instagram", vertical=True), local("Servidor próprio", 19399, "outro"),
              destino("Twitch", 0, plataforma="twitch", servidor="auto", bitrate=6000),
              destino("YouTube", 0, plataforma="youtube", servidor="rtmps://a.rtmps.youtube.com:443/live2", bitrate=9000)])
    with Obs() as o:
        cena = o.pedir("GetCurrentProgramScene")["currentProgramSceneName"]
        o.pedir("CreateInput", sceneName=cena, inputName="Jogo", inputKind="ffmpeg_source",
                inputSettings={"local_file": str(m), "looping": True})
        time.sleep(1)
        o.ml("ativar_vertical")
        o.ml("copiar_cena", nome="Jogo vertical", preencher=True)
        s = [servidor(19351, "a"), servidor(19354, "b"), servidor(19355, "c")]
        time.sleep(1)
        for i in ("Kick", "TikTok", "Instagram", "Servidor próprio"):  # nunca Twitch/YouTube: são servidores reais
            o.ml("iniciar", id=i)
        time.sleep(6)
        h = abrir(o)
        foto(h, SAIDA.parent / "foto_vivo.png")
        o.ml("parar_todas")
        time.sleep(2)
