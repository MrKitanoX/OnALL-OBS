"""Fotografa a tela de conta do YouTube (aviso dos Serviços da API do YouTube) e a do Kick (passo a passo)."""
import os, sys
os.environ["ONALL_API_TESTE"]="18080"
from visual_config import *
api.ligar(); preparar([])
with Obs() as o:
    time.sleep(1.5); h=abrir(o,1700,1000)
    cl(h,1671,102); d=achar(o,"Adicionar"); foto(d,F/"c_escolha.png")
    xy=[tuple(map(int,a.split(","))) for a in sys.argv[1:]]
    for i,(x,y) in enumerate(xy):
        if i: fechar(d); cl(h,1671,102); d=achar(o,"Adicionar")
        cl(d,x,y); time.sleep(.8); d=achar(o,"Adicionar"); foto(d,F/f"c_plat{i}.png")
    fechar(d); o.fechar()
