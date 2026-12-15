"""Live horizontal tem de sobreviver à troca de coleção; compara vazamentos com e sem o plugin."""
import shutil
from ambiente import *
def trocar(o):
    o.pedir("CreateSceneCollection",sceneCollectionName="Outra"); time.sleep(2)
    o.pedir("SetCurrentSceneCollection",sceneCollectionName="Teste"); time.sleep(2)
for plugin in (False,True):
    preparar([destino("H",19351),destino("V",19354,vertical=True)])
    if not plugin: shutil.rmtree(OBS/"plugins")
    with Obs() as o:
        time.sleep(2)
        if plugin:
            o.ml("ativar_vertical"); s=[servidor(19351,"a"),servidor(19354,"b")]; time.sleep(1)
            o.ml("iniciar",id="H"); o.ml("iniciar",id="V")
            o.esperar(lambda e:e["H"]["estado"]==e["V"]["estado"]=="ao_vivo",20,"live"); time.sleep(2)
        trocar(o)
        if plugin: print({k:v["estado"] for k,v in o.estados().items()}); o.ml("parar_todas"); time.sleep(2)
        print("plugin" if plugin else "sem plugin","codigo",o.fechar())
    print(log_obs().splitlines()[-1])
