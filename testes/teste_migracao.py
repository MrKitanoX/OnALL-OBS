"""Troca de nome MultiLive -> OnALL OBS: o MultiLive 0.2.1 de verdade (antigo/multilive-0.2.1.dll) cria contas,
plataformas, tela vertical com cena própria e som do chat ligado; depois o OnALL OBS abre e precisa achar tudo."""
import os, shutil
from pathlib import Path
os.environ["ONALL_API_TESTE"] = os.environ["MULTILIVE_API_TESTE"] = "18080"
os.environ["ONALL_PORTA_TELA"] = os.environ["MULTILIVE_PORTA_TELA"] = "18565"
from teste_chat import logado, esperar, api, CONECTADO
import sys
DLL_ANTIGA = Path(__file__).parent / "antigo" / "multilive-0.2.1.dll"
if not DLL_ANTIGA.exists():
    sys.exit("pulado: falta antigo/multilive-0.2.1.dll (o plugin com o nome antigo, para simular a troca)")
from visual import *

erros = 0
def ok(cond, texto):
    global erros
    erros += not cond
    print("OK   " if cond else "FALHA", texto, flush=True)

ANTIGA = CFG / "plugin_config" / "multilive"
NOVA = CFG / "plugin_config" / "onall-obs"
PERFIL = CFG / "basic" / "profiles" / "Teste"

api.ligar(); api.zerar()
preparar([destino("Servidor A", 19361), destino("Servidor B", 19362, vertical=True)])
(PERFIL / "onall.json").rename(PERFIL / "multilive.json")
logado(); NOVA.rename(ANTIGA)
(ANTIGA / "chat.json").write_text('{"som": true}', encoding="utf8")
shutil.rmtree(OBS / "plugins" / "onall-obs")
(OBS / "plugins" / "multilive").mkdir(parents=True, exist_ok=True)
shutil.copy2(DLL_ANTIGA, OBS / "plugins" / "multilive" / "multilive.dll")

class Antigo(Obs):
    def ml(self, pedido, **dados):
        return self.pedir("CallVendorRequest", vendorName="multilive", requestType=pedido, requestData=dados)["responseData"]

with Antigo() as o:
    ok(len(o.ml("estado")["plataformas"]) == 2, "MultiLive 0.2.1 abre com as 2 plataformas")
    o.ml("ativar_vertical"); o.ml("copiar_cena", nome="Cena vertical antiga", preencher=False); time.sleep(1.5)
    tela = [c for c in o.pedir("GetCanvasList")["canvases"] if c["canvasName"] == "MultiLive Vertical"]
    cenas_antes = sorted(s["sceneName"] for s in o.pedir("GetSceneList", canvasUuid=tela[0]["canvasUuid"])["scenes"])
    ok("Cena vertical antiga" in cenas_antes, f"tela vertical do MultiLive com cenas {cenas_antes}")
    ok(o.ml("chat_estado")["som"] is True, "som do chat ligado no MultiLive")
    ok(o.fechar() == 0, "MultiLive fecha")

instalar_dll()
ok(not (OBS / "plugins" / "multilive").exists(), "plugin antigo removido antes de abrir o OnALL OBS")
with Obs() as o:
    nomes = sorted(p["nome"] for p in o.ml("estado")["plataformas"])
    ok(nomes == ["Servidor A", "Servidor B"], f"plataformas do perfil trazidas de multilive.json {nomes}")
    telas = [c["canvasName"] for c in o.pedir("GetCanvasList")["canvases"]]
    ok("OnALL Vertical" in telas and "MultiLive Vertical" not in telas, f"tela vertical renomeada {telas}")
    tela = [c for c in o.pedir("GetCanvasList")["canvases"] if c["canvasName"] == "OnALL Vertical"]
    cenas = sorted(s["sceneName"] for s in o.pedir("GetSceneList", canvasUuid=tela[0]["canvasUuid"])["scenes"]) if tela else []
    ok(cenas == cenas_antes, f"cenas verticais mantidas {cenas}")
    ok(o.ml("estado")["vertical_ativa"], "tela vertical continua ativa")
    c = o.ml("chat_estado")
    ok(c["som"] is True, "som do chat continua ligado")
    ok(esperar(lambda: {p["plataforma"]: p["estado"] for p in o.ml("chat_estado")["plataformas"]}.get("twitch") == CONECTADO, 20),
       "conta da Twitch trazida e aberta (segredos continuam legíveis)")
    h = abrir(o, 1700, 1000); time.sleep(1.5); foto(h, SAIDA.parent / "migracao.png")
    ok(o.fechar() == 0, "OnALL OBS fecha")
ok(all((ANTIGA / f).exists() for f in ("contas.json", "chat.json")), "pasta antiga continua intacta")
v = json.loads((NOVA / "vertical.json").read_text(encoding="utf8"))
ok(v.get("apresentado") and v.get("apresentado_chat"), f"painéis novos mostrados na primeira vez {v}")
print("TUDO OK" if not erros else f"{erros} FALHAS")
