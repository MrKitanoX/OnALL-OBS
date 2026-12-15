from visual import *
F=SAIDA.parent
def cl(h,x,y): clicar(h,x-8,y-31)
def arrastar(c,a,b,n=12,mk=0):
    mouse(c,WM_MOUSEMOVE,*a); time.sleep(.1); mouse(c,WM_DOWN,*a,1|mk); time.sleep(.15)
    for i in range(1,n+1): mouse(c,WM_MOUSEMOVE,a[0]+(b[0]-a[0])*i/n,a[1]+(b[1]-a[1])*i/n,1|mk); time.sleep(.03)
    mouse(c,WM_UP,*b); time.sleep(.6)
def itens(o):
    o.pedir("SaveReplayBuffer") if 0 else None
    cs=[c for c in o.pedir("GetCanvasList")["canvases"] if "OnALL" in c["canvasName"]]
    cu=cs[0]["canvasUuid"]; r={}
    for s in o.pedir("GetSceneList",canvasUuid=cu)["scenes"]:
        if s["sceneName"]=="Jogo vertical":
            for i in o.pedir("GetSceneItemList",sceneUuid=s["sceneUuid"])["sceneItems"]:
                t=i["sceneItemTransform"]; r[i["sourceName"]]=tuple(round(t[k],1) for k in("positionX","positionY","width","height"))
    return r
m=midia_teste()
preparar([local("Kick",19351,"kick"),destino("Twitch",0,plataforma="twitch",servidor="auto"),local("TikTok",19354,"tiktok",vertical=True)])
with Obs() as o:
    cena=o.pedir("GetCurrentProgramScene")["currentProgramSceneName"]
    o.pedir("CreateInput",sceneName=cena,inputName="Jogo",inputKind="ffmpeg_source",inputSettings={"local_file":str(m),"looping":True})
    o.pedir("CreateInput",sceneName=cena,inputName="Webcam",inputKind="color_source_v3",inputSettings={"color":0xFFFFFFFF,"width":600,"height":400})
    time.sleep(1.5); h=abrir(o,1900,1000)
    cl(h,1900-32,102); time.sleep(1); d=achar(o,"Adicionar"); foto(d,F/"foto_cadastro.png"); u.PostMessageW(w.HWND(d),0x10,0,0); time.sleep(.5)
    cl(h,1900-292,926); time.sleep(1)
    o.ml("ativar_vertical"); o.ml("copiar_cena",nome="Jogo vertical",preencher=False); time.sleep(1.2)
    antes=itens(o); print("inicio        ",antes)
    # a prévia é a folha mais alta na faixa da direita sem filhos
    cand=[(c,r) for c,r in filhas(h) if not filhas(c) and r[0]>60+1150 and r[3]-r[1]>300]
    print("candidatas",cand); c,r=max(cand,key=lambda x:x[1][0])
    L,A=r[2]-r[0],r[3]-r[1]; e=min(L/1080,A/1920); ox,oy=(L-1080*e)/2,(A-1920*e)/2
    P=lambda x,y:(ox+x*e,oy+y*e)
    bx,by,bw,bh=antes["Webcam"]
    arrastar(c,P(bx+bw/2,by+bh/2),P(bx+bw/2+300,by+bh/2+500)); i1=itens(o); print("mover +300+500",i1["Webcam"])
    bx,by,bw,bh=i1["Webcam"]
    arrastar(c,P(bx+bw,by+bh),P(bx+bw*1.5,by+bh*1.5)); i2=itens(o); print("canto x1.5     ",i2["Webcam"])
    bx,by,bw,bh=i2["Webcam"]
    arrastar(c,P(bx,by),P(bx+bw/2,by+bh/2)); i3=itens(o); print("canto oposto /2",i3["Webcam"], "fim esperado",(bx+bw,by+bh))
    bx,by,bw,bh=i3["Webcam"]
    arrastar(c,P(bx+bw,by+bh/2),P(bx+bw*1.4,by+bh/2)); i4=itens(o); print("lado x1.4      ",i4["Webcam"])
    bx,by,bw,bh=i4["Webcam"]
    arrastar(c,P(bx+bw/2,by+bh/2),P(bw/2+12,by+bh/2)); print("ima na borda   ",itens(o)["Webcam"])
    print("jogo intacto   ",itens(o)["Jogo"]==antes["Jogo"])
    foto(h,F/"foto_v2.png")
    print("--- trocas com live vertical no ar")
    s=[servidor(19354,"t1"),servidor(19351,"t2")]; time.sleep(1); o.ml("iniciar",id="TikTok"); o.ml("iniciar",id="Kick")
    o.esperar(lambda e:e["TikTok"]["estado"]==e["Kick"]["estado"]=="ao_vivo",20,"live")
    o.ml("gravar_vertical",ligar=True); time.sleep(2)
    o.pedir("CreateSceneCollection",sceneCollectionName="Outra"); time.sleep(2)
    st=o.ml("estado"); print("outra colecao: vertical",st["vertical_ativa"],{p["id"]:p["estado"] for p in st["plataformas"]})
    o.pedir("SetCurrentSceneCollection",sceneCollectionName="Teste"); time.sleep(2)
    print("voltou: vertical",o.ml("estado")["vertical_ativa"],"itens iguais",itens(o)["Jogo"]==antes["Jogo"],itens(o)["Webcam"])
    s=[servidor(19354,"t3")]; time.sleep(1); o.ml("iniciar",id="TikTok"); o.esperar(lambda e:e["TikTok"]["estado"]=="ao_vivo",20,"live2")
    o.pedir("CreateProfile",profileName="P2"); time.sleep(2); print("perfil novo, plataformas:",list(o.estados()))
    o.pedir("SetCurrentProfile",profileName="Teste"); time.sleep(2); print("perfil de volta:",list(o.estados()))
    print("fechou:",o.fechar()); print(log_obs().splitlines()[-1])
