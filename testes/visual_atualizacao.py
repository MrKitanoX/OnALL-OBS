"""Fotografa o aviso de versão nova no painel OnALL OBS."""
import os
os.environ["ONALL_API_TESTE"] = "18080"
os.environ.setdefault("ONALL_PORTA_TELA", "18565")
from visual import *
import api_falsa as api
api.ligar(); api.zerar(); preparar([local("Twitch", 1935, "twitch")]); api.est["gh_tag"] = "v0.4.0"
with Obs() as o:
    time.sleep(9)
    h = abrir(o, 1700, 1000); time.sleep(1.5)
    foto(h, SAIDA.parent / "atualizacao_obs.png")
    o.fechar()
