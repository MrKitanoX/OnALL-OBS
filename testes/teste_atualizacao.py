"""Aviso de versão nova: consulta o GitHub (falso) no máximo uma vez por dia, mostra só versão maior que a
instalada, "agora não" esconde até sair outra, só abre página do próprio projeto e não quebra sem internet."""
import os, json, time
os.environ["ONALL_API_TESTE"] = "18080"
os.environ["ONALL_PORTA_TELA"] = "18565"
from visual import *
import api_falsa as api

erros = 0
def ok(cond, texto):
    global erros
    erros += not cond
    print("OK   " if cond else "FALHA", texto, flush=True)

ARQ = CFG / "plugin_config/onall-obs/atualizacao.json"
GH = "api.github.com"

def consultas():
    return sum(1 for p in api.pedidos if p[1] == GH)

def esperar(cond, limite=15):
    fim = time.time() + limite
    while time.time() < fim:
        r = cond()
        if r: return r
        time.sleep(0.3)
    return None

def estado(o):
    return o.ml("estado")

def abrir_e_ver(espera=9):
    with Obs() as o:
        time.sleep(espera)  # a consulta sai 5 s depois de abrir
        e = estado(o)
        c = o.fechar()
    return e, c

api.ligar()
api.zerar(); preparar([])
api.est["gh_tag"] = "v9.9.9"
with Obs() as o:
    atual = estado(o)["versao"]
    ok(esperar(lambda: estado(o)["versao_nova"] == "9.9.9"), f"versão nova aparece (instalada {atual})")
    ok(estado(o)["versao_nova_url"] == "https://github.com/MrKitanoX/OnALL-OBS/releases/tag/v9.9.9", "link do release certo")
    ok(consultas() == 1, f"uma consulta ao GitHub ({consultas()})")
    cab = [p for p in api.pedidos if p[1] == GH][0]
    ok(cab[0] == "GET" and not cab[4], "consulta é um GET sem corpo (não envia dados)")
    ok(o.fechar() == 0, "OBS fecha")

antes = consultas()
e, c = abrir_e_ver()
ok(e["versao_nova"] == "9.9.9" and consultas() == antes, "reabrir no mesmo dia usa o guardado, sem consultar de novo")

with Obs() as o:
    esperar(lambda: estado(o)["versao_nova"] == "9.9.9")
    o.ml("atualizacao_ignorar")
    ok(esperar(lambda: estado(o)["versao_nova"] == ""), "X esconde o aviso")
    o.fechar()
e, c = abrir_e_ver()
ok(e["versao_nova"] == "", "versão ignorada não volta ao reabrir")

# Passou um dia e saiu outra versão: avisa de novo.
d = json.loads(ARQ.read_text(encoding="utf8")); d["consultado"] = 0; ARQ.write_text(json.dumps(d), encoding="utf8")
api.est["gh_tag"] = "v9.9.10"
e, c = abrir_e_ver()
ok(e["versao_nova"] == "9.9.10", f"versão seguinte avisa de novo -> {e['versao_nova']!r}")

# Mesma versão que a instalada: nada.
api.zerar(); preparar([]); api.est["gh_tag"] = "v" + atual
e, c = abrir_e_ver()
ok(e["versao_nova"] == "" and consultas() == 1, "mesma versão da instalada não avisa")

# Link estranho no GitHub: abre só a página de versões do projeto.
api.zerar(); preparar([]); api.est["gh_tag"] = "v9.9.9"; api.est["gh_url"] = "https://exemplo.invalido/baixe-aqui"
e, c = abrir_e_ver()
ok(e["versao_nova_url"] == "https://github.com/MrKitanoX/OnALL-OBS/releases/latest", f"link de fora é trocado -> {e['versao_nova_url']}")

# GitHub fora do ar: sem aviso, sem travar, e tenta de novo na próxima abertura.
api.zerar(); preparar([]); api.falhar[GH + "/repos/MrKitanoX/OnALL-OBS/releases/latest"] = (500, {"message": "erro"})
e, c = abrir_e_ver()
ok(e["versao_nova"] == "" and c == 0, "GitHub com erro: sem aviso e OBS fecha normal")
api.falhar.clear(); api.est["gh_tag"] = "v9.9.9"
e, c = abrir_e_ver()
ok(e["versao_nova"] == "9.9.9", "depois do erro, tenta de novo na próxima abertura")

print("TUDO OK" if not erros else f"{erros} FALHAS")
