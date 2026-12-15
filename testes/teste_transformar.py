"""Transformar na tela vertical: girar, espelhar, centralizar, encaixar/esticar/preencher, copiar e colar,
redefinir, editar valores e recortar pela alça. Confere tudo pelo obs-websocket (transformação real do OBS)."""
import math, time
from visual import *

erros = 0
def ok(cond, texto):
    global erros
    erros += not cond
    print("OK   " if cond else "FALHA", texto, flush=True)

def perto(a, b, tol=0.6):
    return all(abs(x - y) <= tol for x, y in zip(a, b))

def item(o, nome):
    cu = [c for c in o.pedir("GetCanvasList")["canvases"] if "OnALL" in c["canvasName"]][0]["canvasUuid"]
    for s in o.pedir("GetSceneList", canvasUuid=cu)["scenes"]:
        if s["sceneName"] == "Jogo vertical":
            for i in o.pedir("GetSceneItemList", sceneUuid=s["sceneUuid"])["sceneItems"]:
                if i["sourceName"] == nome:
                    return i["sceneItemTransform"]

def centro(t):
    # Centro da caixa: posição (alinhamento em cima à esquerda) + metade do tamanho girado.
    w = (t["sourceWidth"] - t["cropLeft"] - t["cropRight"]) * t["scaleX"]
    h = (t["sourceHeight"] - t["cropTop"] - t["cropBottom"]) * t["scaleY"]
    a = math.radians(t["rotation"])
    return (t["positionX"] + w / 2 * math.cos(a) - h / 2 * math.sin(a),
            t["positionY"] + w / 2 * math.sin(a) + h / 2 * math.cos(a))

def faz(o, nome, acao, **x):
    return o.ml("vertical_transformar", fonte=nome, acao=acao, **x)

preparar([])
with Obs() as o:
    cena = o.pedir("GetCurrentProgramScene")["currentProgramSceneName"]
    o.pedir("CreateInput", sceneName=cena, inputName="Webcam", inputKind="color_source_v3",
            inputSettings={"color": 0xFF3366FF, "width": 600, "height": 400})
    o.pedir("CreateInput", sceneName=cena, inputName="Logo", inputKind="color_source_v3",
            inputSettings={"color": 0xFFFFCC00, "width": 200, "height": 200})
    time.sleep(1)
    o.ml("ativar_vertical"); o.ml("copiar_cena", nome="Jogo vertical", preencher=False); time.sleep(1.2)

    ok(faz(o, "Webcam", "redefinir")["ok"], "redefinir responde")
    t = item(o, "Webcam")
    ok(perto((t["positionX"], t["positionY"], t["rotation"], t["scaleX"], t["scaleY"]), (0, 0, 0, 1, 1)) and
       t["boundsType"] == "OBS_BOUNDS_NONE", "redefinir: posição 0, sem giro, escala 1, sem caixa")

    faz(o, "Webcam", "centralizar"); t = item(o, "Webcam")
    ok(perto((t["positionX"], t["positionY"]), (240, 760)), f"centralizar na tela -> {t['positionX']}, {t['positionY']}")

    faz(o, "Webcam", "girar_horario"); t = item(o, "Webcam")
    ok(abs(t["rotation"] - 90) < 0.01 and perto(centro(t), (540, 960)), f"girar 90° horário em volta do centro -> rot {t['rotation']}, centro {centro(t)}")
    faz(o, "Webcam", "girar_180"); t = item(o, "Webcam")
    ok(abs(t["rotation"] - 270) < 0.01 and perto(centro(t), (540, 960)), f"girar 180° -> rot {t['rotation']}")
    faz(o, "Webcam", "girar_anti_horario"); faz(o, "Webcam", "girar_anti_horario"); faz(o, "Webcam", "girar_anti_horario"); t = item(o, "Webcam")
    ok(abs(t["rotation"]) < 0.01 and perto((t["positionX"], t["positionY"]), (240, 760)), f"três vezes anti-horário volta ao começo -> {t['rotation']}, {t['positionX']}, {t['positionY']}")

    faz(o, "Webcam", "espelhar_horizontal"); t = item(o, "Webcam")
    ok(t["scaleX"] == -1 and t["scaleY"] == 1 and perto(centro(t), (540, 960)), f"espelhar na horizontal no lugar -> escala {t['scaleX']}, centro {centro(t)}")
    faz(o, "Webcam", "espelhar_vertical"); t = item(o, "Webcam")
    ok(t["scaleY"] == -1 and perto(centro(t), (540, 960)), "espelhar na vertical no lugar")
    faz(o, "Webcam", "redefinir")

    faz(o, "Webcam", "definir", x=10, y=20)
    faz(o, "Webcam", "centralizar_horizontal"); t = item(o, "Webcam")
    ok(perto((t["positionX"], t["positionY"]), (240, 20)), f"centralizar na horizontal só mexe no X -> {t['positionX']}, {t['positionY']}")
    faz(o, "Webcam", "centralizar_vertical"); t = item(o, "Webcam")
    ok(perto((t["positionX"], t["positionY"]), (240, 760)), "centralizar na vertical só mexe no Y")

    for acao, tipo in (("esticar", "OBS_BOUNDS_STRETCH"), ("encaixar", "OBS_BOUNDS_SCALE_INNER"), ("preencher", "OBS_BOUNDS_SCALE_OUTER")):
        faz(o, "Webcam", acao); t = item(o, "Webcam")
        ok(t["boundsType"] == tipo and perto((t["boundsWidth"], t["boundsHeight"]), (1080, 1920)), f"{acao}: caixa {t['boundsType']} do tamanho da tela")
    faz(o, "Webcam", "original"); t = item(o, "Webcam")
    ok(t["boundsType"] == "OBS_BOUNDS_NONE" and perto((t["scaleX"], t["scaleY"]), (1, 1)), "tamanho original")

    faz(o, "Webcam", "definir", x=100, y=200, rotacao=45, largura=300, altura=100, recorte_esquerda=100, alinhamento=0)
    t = item(o, "Webcam")
    ok(perto((t["positionX"], t["positionY"], t["rotation"]), (100, 200, 45)) and t["cropLeft"] == 100 and t["alignment"] == 0,
       f"editar valores: posição, rotação, recorte e alinhamento -> {t['positionX']}, {t['positionY']}, {t['rotation']}, recorte {t['cropLeft']}")
    ok(perto((t["scaleX"], t["scaleY"]), (300 / 500, 100 / 400), 0.002), f"editar tamanho vira escala sobre a parte visível -> {t['scaleX']:.3f}, {t['scaleY']:.3f}")
    faz(o, "Webcam", "definir", caixa=2, caixa_largura=500, caixa_altura=500, caixa_alinhamento=0, cortar_na_caixa=True)
    t = item(o, "Webcam")
    ok(t["boundsType"] == "OBS_BOUNDS_SCALE_INNER" and perto((t["boundsWidth"], t["boundsHeight"]), (500, 500)) and t["boundsAlignment"] == 0,
       "editar caixa delimitadora")

    faz(o, "Webcam", "copiar"); faz(o, "Logo", "colar")
    a, b = item(o, "Webcam"), item(o, "Logo")
    ok(all(abs(a[k] - b[k]) < 0.01 for k in ("positionX", "positionY", "rotation", "boundsWidth")) and b["boundsType"] == a["boundsType"]
       and b["cropLeft"] == 100, "copiar e colar a transformação em outra fonte")

    # Recorte pela alça (Alt + arrastar): a imagem não anda, só some a parte cortada.
    faz(o, "Webcam", "redefinir"); faz(o, "Webcam", "centralizar")
    faz(o, "Webcam", "recortar_alca", alca=7, x=240 + 150, y=960); t = item(o, "Webcam")
    ok(t["cropLeft"] == 150 and perto((t["positionX"], t["positionY"]), (390, 760)), f"alça da esquerda corta 150 e a borda direita fica -> recorte {t['cropLeft']}, x {t['positionX']}")
    faz(o, "Webcam", "recortar_alca", alca=2, x=840 - 100, y=760 + 50); t = item(o, "Webcam")
    ok(t["cropRight"] == 100 and t["cropTop"] == 50 and perto((t["positionX"], t["positionY"]), (390, 810)),
       f"canto de cima à direita corta 100 e 50, embaixo à esquerda fica -> {t['cropRight']}, {t['cropTop']}, pos {t['positionX']}, {t['positionY']}")
    faz(o, "Webcam", "recortar_alca", alca=7, x=0, y=960); t = item(o, "Webcam")
    ok(t["cropLeft"] == 0, "puxar a alça para fora desfaz o recorte, sem recorte negativo")

    faz(o, "Webcam", "girar_horario"); faz(o, "Webcam", "redefinir"); faz(o, "Webcam", "centralizar")
    faz(o, "Webcam", "girar_horario")
    t0 = item(o, "Webcam")
    # Girada 90°, a alça 7 (lado esquerdo da imagem) fica em cima na tela: puxar para baixo corta a esquerda.
    faz(o, "Webcam", "recortar_alca", alca=7, x=540, y=960 - 300 + 100); t = item(o, "Webcam")
    ok(t["cropLeft"] == 100, f"recorte funciona com a fonte girada -> {t['cropLeft']}")

    r = o.ml("vertical_transformar", fonte="Nao existe", acao="girar_horario")
    ok(r.get("erro") == "fonte não está na cena vertical", "fonte fora da cena vertical dá erro claro")
    ok(o.ml("vertical_transformar", fonte="Webcam", acao="voar").get("erro") == "ação desconhecida", "ação desconhecida dá erro")
    ok(o.fechar() == 0, "OBS fecha")

print("TUDO OK" if not erros else f"{erros} FALHAS")
