"""Percorre a configuração com cliques e fotografa cada página. Contas e servidores são falsos e locais."""
import os
os.environ["ONALL_API_TESTE"]="18080"
from visual import *
import api_falsa as api
F=SAIDA.parent
def contas(**c):
    p=CFG/"plugin_config"/"onall-obs"; p.mkdir(parents=True,exist_ok=True)
    (p/"contas.json").write_text(json.dumps({k:{"client_id":"cliente-"+k,"segredo":proteger("segredo-"+k) if k!="twitch" else ""} for k in c}),encoding="utf8")
def cl(h,x,y): clicar(h,x-8,y-31); time.sleep(.5)
def fechar(d): u.PostMessageW(w.HWND(d),0x10,0,0); time.sleep(.5)
if __name__=="__main__":
    api.ligar(); preparar([]); contas(twitch=1,kick=1,youtube=1)
    with Obs() as o:
        time.sleep(1.5); h=abrir(o,1700,1000); foto(h,F/"c_vazio.png")
        cl(h,1671,102); d=achar(o,"Adicionar"); foto(d,F/"c_escolha.png")
        cl(d,73,90); time.sleep(.6); d=achar(o,"Adicionar"); foto(d,F/"c_conta.png")
        fechar(d); cl(h,1671,102); d=achar(o,"Adicionar"); cl(d,380,90); time.sleep(.6); d=achar(o,"Adicionar"); foto(d,F/"c_tiktok.png")
        fechar(d)
        print(janelas(o.p.pid))
