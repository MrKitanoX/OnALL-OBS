"""Conta conectada de ponta a ponta, com APIs e servidores falsos neste PC:
login pela tela, informações da live, chave automática, live criada no YouTube, edição ao vivo, erros e token vencido."""
from visual_config import *
WM_CHAR=0x102
def digitar(h,t):
    for c in t: u.PostMessageW(w.HWND(h),WM_CHAR,ord(c),0); time.sleep(.02)
erros=[]
def ok(c,t):
    print(("OK   " if c else "FALHA"),t,flush=True)
    if not c: erros.append(t)
def corpos(m,fim): return [p[4] for p in api.pedidos if p[0]==m and p[2].endswith(fim)]
def ler_json(): return json.loads((CFG/"basic"/"profiles"/"Teste"/"onall.json").read_text(encoding="utf8"))["destinos"]
def ate(f,s=15):
    for _ in range(s*5):
        if f(): return True
        time.sleep(.2)
    return False
def botao(d,foto_):
    foto(d,F/foto_); g=__import__("PIL.Image",fromlist=["x"]).open(F/foto_).convert("RGB")
    return next(y for y in range(g.height-110,110,-1) if g.getpixel((186,y))==(108,85,245))-15
XY={"twitch":(73,90),"youtube":(187,90),"kick":(298,90)}
api.ligar(); m=midia_teste()
preparar([destino("Twitch",19351,plataforma="twitch",chave="",usar_conta=True),destino("Sem chave",1,plataforma="steam",chave=""),
          destino("TikTok",19354,plataforma="tiktok")]); contas(twitch=1,kick=1,youtube=1)
with Obs() as o:
    time.sleep(1.5); h=abrir(o,1700,1000)
    e=o.estados(); ok([k for k,v in e.items() if v["configurada"]]==["TikTok"],"só a plataforma configurada entra no painel")
    foto(h,F/"t_so_configuradas.png")
    # --- Twitch: já existe sem chave; adicionar de novo reaproveita
    cl(h,1671,102); cl(achar(o,"Adicionar"),*XY["twitch"]); time.sleep(.5); d=achar(o,"Adicionar Twitch")
    cl(d,230,botao(d,"t_twitch_conta.png")); foto(d,F/"t_esperando.png"); time.sleep(4.5); foto(d,F/"t_twitch.png")
    ok(any(p[2]=="helix/users" for p in api.pedidos),"login da Twitch pelo código")
    cl(d,704,593); time.sleep(1); L=ler_json()
    ok(len(L)==3 and L[0]["usar_conta"] and L[0]["info"]["titulo"]=="Título antigo","Twitch salva e reaproveitada: "+L[0]["info"]["titulo"])
    # --- Kick e YouTube
    for p,tit in (("kick","KickTeste"),("youtube","Canal YT")):
        cl(h,1671,102); cl(achar(o,"Adicionar"),*XY[p]); time.sleep(.5); d=next(x for x,t in janelas(o.p.pid) if t.startswith("Adicionar "))
        cl(d,230,botao(d,f"t_{p}_conta.png")); ok(ate(lambda: any(s["id"]==0 for s in []) or json.loads((CFG/"plugin_config/onall-obs/contas.json").read_text(encoding="utf8"))[p].get("nome")==tit),f"login {p} com PKCE")
        time.sleep(1.2); foto(d,F/f"t_{p}.png")
        if p=="youtube":
            cl(d,704,593); foto(h,F/"t_aviso.png"); av=[x for x,t in janelas(o.p.pid) if t.startswith("Adicionar Y") and x!=d]
            ok(len(av)==1,"YouTube sem título é recusado com aviso"); fechar(av[0])
            cl(d,450,120); digitar(d,"Minha live de teste"); time.sleep(.3); foto(d,F/"t_youtube2.png")
        cl(d,704,593); time.sleep(1)
    L=ler_json(); ids={x["plataforma"]:x["id"] for x in L}; print({x["plataforma"]:(x["usar_conta"],x["info"]["titulo"]) for x in L})
    ok("cliente" not in json.dumps(L) and "acesso-" not in (CFG/"plugin_config/onall-obs/contas.json").read_text(encoding="utf8"),"tokens gravados só criptografados")
    if not all(x['servidor'].startswith('rtmp://127.0.0.1') for x in L if x['plataforma']=='twitch'): raise SystemExit('Twitch sairia deste PC: '+str(L))
    # --- transmitir
    s=[servidor(19351,"tw"),servidor(19352,"yt"),servidor(19353,"kc")]; time.sleep(1); api.pedidos.clear()
    for p in ("twitch","youtube","kick"): o.ml("iniciar",id=ids[p])
    e=o.esperar(lambda e:all(e[ids[p]]["estado"]=="ao_vivo" for p in ("twitch","youtube","kick")),25,"lives com conta")
    ok(not any(v["aviso"] for v in e.values()),"lives no ar com a chave da conta, sem avisos: "+str([v["aviso"] for v in e.values()]))
    live=api.est["lives"]["live1"]
    ok(live["entrada"]=="st0" and live["contentDetails"]["enableAutoStart"] and live["snippet"]["title"]=="Minha live de teste","live criada e ligada no YouTube")
    ok(corpos("PATCH","helix/channels")[-1]["title"]=="Título antigo" and len(corpos("PATCH","helix/channels")[-1]["content_classification_labels"])==6,"Twitch recebeu as informações")
    time.sleep(1); foto(h,F/"t_vivo.png")
    # --- editar no ar, para todas
    api.pedidos.clear(); o.ml("definir_info",id=ids["twitch"],titulo="Título novo ao vivo",todas=True)
    ok(ate(lambda: api.est["twitch"]["title"]==api.est["kick"]["stream_title"]==api.est["videos"]["live1"]["snippet"]["title"]=="Título novo ao vivo"),"título trocado nas três com a live no ar")
    v=api.est["videos"]["live1"]; ok(v["snippet"]["categoryId"]=="24" and v["status"]["embeddable"],"YouTube: o resto do vídeo foi preservado")
    ok(all(o.estados()[ids[p]]["estado"]=="ao_vivo" for p in ("twitch","youtube","kick")),"lives não caíram na edição")
    # --- token vencido + várias chamadas juntas (Twitch só aceita cada renovação uma vez)
    for t in api.est["tokens"]: api.est["tokens"][t]=(api.est["tokens"][t][0],0)
    for k in range(4): o.ml("definir_info",id=ids["twitch"],titulo=f"Renovado {k}",todas=False)
    ok(ate(lambda: api.est["twitch"]["title"]=="Renovado 3"),"token vencido renovado sozinho e a última edição vale")
    time.sleep(1); ok(not o.estados()[ids["twitch"]]["aviso"],"sem erro com pedidos simultâneos: "+o.estados()[ids["twitch"]]["aviso"])
    o.ml("parar_todas"); ok(ate(lambda: api.est["lives"]["live1"]["estado"]=="complete"),"live encerrada no YouTube ao parar")
    # --- falhas
    api.falhar["www.googleapis.com/youtube/v3/liveBroadcasts"]=(403,{"error":{"message":"x","errors":[{"reason":"liveStreamingNotEnabled"}]}})
    api.falhar["api.twitch.tv/helix/streams/key"]=(503,{})
    s=[servidor(19351,"tw2")]; time.sleep(1); o.ml("iniciar",id=ids["youtube"]); o.ml("iniciar",id=ids["twitch"]); time.sleep(4); e=o.estados()
    ok(e[ids["youtube"]]["estado"]=="erro" and "24 horas" in e[ids["youtube"]]["erro"],"conta sem live liberada: "+e[ids["youtube"]].get("erro","")[:60])
    ok(e[ids["twitch"]]["estado"]=="ao_vivo" and e[ids["twitch"]]["aviso"],"API da Twitch fora: live começa com a última chave. Aviso: "+e[ids["twitch"]]["aviso"])
    foto(h,F/"t_falhas.png"); o.ml("parar_todas"); time.sleep(2); api.falhar.clear()
    api.demora["api.kick.com/public/v1/channels"]=3; n=len(api.pedidos); o.ml("iniciar",id=ids["kick"]); time.sleep(.7)
    ok(o.estados()[ids["kick"]]["preparando"],"mostra que está preparando"); o.ml("parar",id=ids["kick"]); time.sleep(7)
    ok(o.estados()[ids["kick"]]["estado"]=="parada","cancelar durante o preparo não deixa a live começar depois")
    o.ml("iniciar",id=ids["kick"]); time.sleep(.5); t=time.time(); c=o.fechar(); ok(c==0,f"fechar o OBS no meio do preparo: código {c} em {time.time()-t:.1f}s")
    l=log_obs(); print(l.splitlines()[-1]); ok(not any(x in l for x in ("acesso-","renov-","chave-d","segredo-")),"nenhuma chave ou token no log")
print("TUDO OK" if not erros else f"{len(erros)} FALHAS: {erros}")
