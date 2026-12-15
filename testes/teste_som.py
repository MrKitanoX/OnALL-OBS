"""Som de mensagem nova no chat: desligado de início, liga e desliga, não toca nas próprias mensagens,
no máximo um som por enxurrada, fica guardado ao reabrir o OBS. O arquivo do som é um WAV válido."""
import os, wave
os.environ["ONALL_API_TESTE"] = "18080"
SOM = os.path.join(os.environ.get("TEMP", "."), "onall_som_teste.wav")
os.environ["ONALL_SOM_SALVAR"] = SOM
from teste_chat import logado, estados, esperar, mensagem, api, CONECTADO
from visual import *

erros = 0
def ok(cond, texto):
    global erros
    erros += not cond
    print("OK   " if cond else "FALHA", texto, flush=True)

n = 0
def fala(o, autor="Fulano", dono=False):
    global n
    n += 1
    api.twitch_evento("channel.chat.message", {"message_id": f"s{n}", "chatter_user_id": str(n), "chatter_user_name": autor,
                      "message": {"text": f"mensagem {n}"}, "badges": [{"set_id": "broadcaster"}] if dono else []})
    return mensagem(o, f"mensagem {n}")

def sons(o):
    return o.ml("chat_estado")["sons_tocados"]

if os.path.exists(SOM): os.remove(SOM)
api.ligar(); api.zerar(); preparar([]); logado()
with Obs() as o:
    esperar(lambda: estados(o).get("twitch") == CONECTADO, 20)
    ok(o.ml("chat_estado")["som"] is False, "som começa desligado")
    fala(o); time.sleep(1)
    ok(sons(o) == 0, "desligado: mensagem nova não toca")
    o.ml("chat_som", ligado=True)
    ok(o.ml("chat_estado")["som"] is True, "ligar o som")
    fala(o); time.sleep(0.3)
    ok(sons(o) == 1, f"ligado: mensagem nova toca ({sons(o)})")
    time.sleep(1); fala(o, "streamer", dono=True); time.sleep(0.3)
    ok(sons(o) == 1, "mensagem do próprio canal não toca")
    time.sleep(1)
    for _ in range(6): fala(o)
    time.sleep(0.3)
    ok(sons(o) == 2, f"6 mensagens seguidas tocam uma vez só ({sons(o) - 1})")
    time.sleep(1); fala(o); time.sleep(0.3)
    ok(sons(o) == 3, "depois da enxurrada, volta a tocar")
    ok(o.fechar() == 0, "OBS fecha")
cfg = json.loads((CFG / "plugin_config/onall-obs/chat.json").read_text(encoding="utf8"))
ok(cfg.get("som") is True, f"escolha guardada em chat.json {cfg}")
with Obs() as o:
    esperar(lambda: estados(o).get("twitch") == CONECTADO, 20)
    ok(o.ml("chat_estado")["som"] is True, "reabrir o OBS: som continua ligado")
    h = abrir(o, 1700, 1000); time.sleep(1.5)
    foto(h, SAIDA.parent / "chat_som.png")
    from PIL import Image
    Image.open(SAIDA.parent / "chat_som.png").crop((1340, 340, 1700, 460)).resize((720, 240)).save(SAIDA.parent / "chat_som_topo.png")
    o.ml("chat_som")
    ok(o.ml("chat_estado")["som"] is False, "chat_som sem valor inverte (desliga)")
    fala(o); time.sleep(0.5)
    ok(sons(o) == 0, "desligado de novo: não toca")
    ok(o.fechar() == 0, "OBS fecha")

with wave.open(SOM) as w:
    q = w.readframes(w.getnframes())
    import array; a = array.array("h", q)
    ok((w.getnchannels(), w.getsampwidth(), w.getframerate()) == (1, 2, 44100), "som: WAV mono 16 bits 44,1 kHz")
    dur = w.getnframes() / 44100; pico = max(abs(x) for x in a) / 32767
    ok(0.2 < dur < 0.5 and 0.15 < pico < 0.5, f"som: {dur:.2f} s, pico {pico:.0%} do volume")
    ok(abs(a[-1]) < 300, "som: termina sem estalo")
print("TUDO OK" if not erros else f"{erros} FALHAS")
