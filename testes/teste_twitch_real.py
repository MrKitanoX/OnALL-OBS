"""HTTPS real com a Twitch, sem conta: um token inválido tem de voltar como 'venceu' (a resposta veio dela).
A live não chega a sair: sem chave, o plugin para antes."""
import os
os.environ.pop("ONALL_API_TESTE",None)
from visual import *
preparar([destino("Twitch",19351,plataforma="twitch",chave="",usar_conta=True)])
alvo=OBS/"plugins/onall-obs"; shutil.rmtree(alvo)
subprocess.run([str(RAIZ/"build/teste-instalador.exe"),"/VERYSILENT","/SUPPRESSMSGBOXES",f"/DIR={alvo}"],check=True)
ident=json.loads((alvo/"data/apps.json").read_text())["twitch"]["client_id"]; print("ID no instalador:",ident)
p=CFG/"plugin_config/onall-obs"; p.mkdir(parents=True,exist_ok=True)
def guardar(c): (p/"contas.json").write_text(json.dumps(c),encoding="utf8")
guardar({"twitch":{"client_id":ident,"acesso":proteger("invalido"),"renovacao":proteger("invalido"),"vence":0,"nome":"x","usuario":"1"}})
with Obs() as o:
    o.ml("iniciar",id="Twitch"); time.sleep(5); e=o.estados()["Twitch"]; print(e["estado"],"|",e["erro"])
guardar({})
with Obs() as o:
    time.sleep(1.5); h=abrir(o,1700,1000); clicar(h,1663,71); time.sleep(.8); clicar(achar(o,"Adicionar plataforma"),65,59); time.sleep(.8)
    foto(achar(o,"Adicionar Twitch"),SAIDA.parent/"real.png")
