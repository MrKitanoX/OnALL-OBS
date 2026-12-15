"""Fotografa a tela de conta do YouTube conectado, com a caixa do chat do YouTube (desligada por padrão)."""
import os
os.environ["ONALL_API_TESTE"] = "18080"
os.environ.setdefault("ONALL_PORTA_TELA", "18565")
from visual_config import *
from teste_chat import logado
api.ligar(); api.zerar(); preparar([]); logado()
with Obs() as o:
    time.sleep(1.5); h = abrir(o, 1700, 1000)
    cl(h, 1671, 102); d = achar(o, "Adicionar")
    cl(d, 187, 115); time.sleep(.8); d = achar(o, "Adicionar")
    cl(d, 66, 127); time.sleep(.8); foto(d, F / "c_youtube_chat.png")
    fechar(d); o.fechar()
