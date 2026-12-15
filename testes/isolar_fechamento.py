import sys, shutil
from ambiente import *
def rodar(nome, acao=None, plugin=True):
    preparar([destino("h1", 19351)])
    if not plugin: shutil.rmtree(OBS / "plugins")
    with Obs() as o:
        time.sleep(3)
        if acao: acao(o)
        time.sleep(1)
        t=time.time(); c=o.fechar()
        print(f"{nome}: codigo={c} em {time.time()-t:.1f}s", flush=True)
    print("     ", " | ".join(log_obs().splitlines()[-3:])[:330], flush=True)
def live(o):
    s=servidor(19351,"x"); time.sleep(1); o.ml("iniciar",id="h1"); time.sleep(3); o.ml("parar_todas"); time.sleep(2)
rodar("sem plugin", plugin=False)
rodar("plugin parado")
rodar("live horizontal encerrada", live)
rodar("vertical ativa", lambda o:o.ml("ativar_vertical"))
def duas(o):
    o.ml("ativar_vertical"); a=servidor(19351,"a"); b=servidor(19354,"b"); time.sleep(1)
    o.ml("iniciar",id="h1"); o.ml("iniciar",id="vert"); time.sleep(3)
    o.ml("gravar_vertical",ligar=True); time.sleep(3)
    print("   estados:", {k:v["estado"] for k,v in o.estados().items()})
_prep=preparar
def preparar(_): _prep([destino("h1",19351),destino("vert",19354,vertical=True)])
rodar("lives + gravacao vertical no ar", duas)
g=list(SAIDA.glob("Vertical *.mp4")); print("   gravacao ao fechar:", analisar(g[0]) if g else None)
