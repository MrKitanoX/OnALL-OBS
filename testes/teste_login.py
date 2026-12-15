"""Login de um clique: app embutido (apps.json) e app que a pessoa já cadastrou."""
from visual_config import *
from PIL import Image
XY={"twitch":(73,90),"youtube":(187,90),"kick":(298,90)}; erros=0
import sys
if len(sys.argv)>1: XY={k:XY[k] for k in sys.argv[1:]}
def botao(d,n):
    foto(d,F/n); g=Image.open(F/n).convert("RGB"); return next(y for y in range(g.height-110,110,-1) if g.getpixel((186,y))==(108,85,245))-15
def nomes(): 
    f=CFG/"plugin_config/onall-obs/contas.json"; return {k:v.get("nome") for k,v in json.loads(f.read_text(encoding="utf8")).items()} if f.exists() else {}
def espera(f,q):
    t=time.time()
    while time.time()-t<8:
        r=f()
        if r:
            if time.time()-t>1: print("   demorou",round(time.time()-t,1),q,flush=True)
            return r
        time.sleep(.1)
    raise TimeoutError(f"{modo} {q}: {janelas(o.p.pid)}")
api.ligar()
for modo in ("embutido","cadastrado","nenhum"):
    api.zerar(); preparar([]); (OBS/"plugins/onall-obs/data").mkdir(exist_ok=True); aj=OBS/"plugins/onall-obs/data/apps.json"; aj.unlink(missing_ok=True)
    if modo=="embutido": aj.write_text(json.dumps({p:{"client_id":"cliente-"+p,**({} if p=="twitch" else {"client_secret":"segredo-"+p})} for p in XY}))
    if modo=="cadastrado": contas(**{p:1 for p in XY})
    with Obs() as o:
        time.sleep(1.5); h=abrir(o,1700,1000)
        for p in XY:
            espera(lambda: len(janelas(o.p.pid))==1,"dialogo anterior fechar"); cl(h,1671,102)
            g=espera(lambda: achar(o,"Adicionar plataforma"),"grade"); cl(g,*XY[p])
            d=espera(lambda: next((x for x,t in janelas(o.p.pid) if t.startswith("Adicionar ") and t!="Adicionar plataforma"),None),"configuracao "+p)
            y=botao(d,f"l_{modo}_{p}.png")
            if modo!="nenhum":
                cl(d,230,y); t=time.time()
                while p not in {k for k,v in nomes().items() if v} and time.time()-t<12: time.sleep(.2)
                bom=bool(nomes().get(p)); erros+=not bom; print("OK   " if bom else "FALHA",modo,p,"um clique ->",nomes().get(p),flush=True)
                esc=json.loads((CFG/"plugin_config/onall-obs/contas.json").read_text(encoding="utf8"))[p].get("escopos",[])
                quer={"twitch":"user:read:chat","kick":"chat:write","youtube":"https://www.googleapis.com/auth/youtube"}[p]
                bom=quer in esc; erros+=not bom; print("OK   " if bom else "FALHA",modo,p,"permissão do chat guardada ->",quer in esc,flush=True)
            if modo=="nenhum" and p=="twitch":
                # ID colado com espaço e quebra de linha no meio, como sai ao copiar do site
                cl(d,454,267)
                for ch in "cliente-\n twitch ": u.PostMessageW(w.HWND(d),0x0102,ord(ch),0); time.sleep(.03)
                time.sleep(.3); cl(d,230,botao(d,"l_colado.png")); t=time.time()
                while not nomes().get(p) and time.time()-t<12: time.sleep(.2)
                ident=json.loads((CFG/"plugin_config/onall-obs/contas.json").read_text(encoding="utf8")).get(p,{}).get("client_id")
                bom=ident=="cliente-twitch" and bool(nomes().get(p)); erros+=not bom; print("OK   " if bom else "FALHA","ID colado com espacos ->",repr(ident),nomes().get(p),flush=True)
            fechar(d)
        c=o.fechar(); erros+=c!=0; print(modo,"fechou",c)
    aj.unlink(missing_ok=True)
im=[] if len(sys.argv)>1 else [Image.open(F/f"l_{x}.png") for x in ("embutido_twitch","embutido_youtube","embutido_kick","nenhum_twitch")]
if im: W,H=im[0].size; t=Image.new("RGB",(2*W+10,2*H+10),(90,90,90)); [t.paste(x,((i%2)*(W+10),(i//2)*(H+10))) for i,x in enumerate(im)]; t.save(F/"c_folha.png")
print("TUDO OK" if not erros else f"{erros} FALHAS")
