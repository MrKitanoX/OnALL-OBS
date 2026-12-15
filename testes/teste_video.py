"""Opções avançadas de vídeo e atraso, conferidas no vídeo que chega ao servidor."""
from visual import *
m=midia_teste(); FP=str(FF/"ffprobe.exe")
preparar([destino("meio",19351,divisor_fps=2,keyframe=1,altura=720,encoder_extra={"preset":"p1","bf":"0","profile":"main"}),
          destino("normal",19352,encoder_extra={}),destino("x264",19353,encoder="obs_x264",altura=480,encoder_extra={"preset":"ultrafast"}),
          destino("atraso",19354,atraso=5),destino("rede",19355,ajustar_rede=True)])
with Obs() as o:
    o.pedir("CreateInput",sceneName="Cena",inputName="Jogo",inputKind="ffmpeg_source",inputSettings={"local_file":str(m),"looping":True})
    s=[servidor(19351+i,n) for i,n in enumerate(("meio","normal","x264","atraso","rede"))]; time.sleep(1)
    for n in ("meio","normal","x264","atraso","rede"): o.ml("iniciar",id=n)
    o.esperar(lambda e:all(v["estado"]=="ao_vivo" for v in e.values()),20,"lives"); time.sleep(9)
    print("encoders:",o.ml("estado")["encoders_de_video"],"(esperado 4: 'atraso' divide com 'normal')"); o.ml("parar_todas"); time.sleep(8); print("fechou",o.fechar())
for n in ("meio","normal","x264","atraso","rede"):
    f=max((x for x in SAIDA.iterdir() if x.stem==n and x.suffix!=".log"),key=lambda x:x.stat().st_size)
    j=json.loads(subprocess.run([FP,"-v","error","-select_streams","v","-show_entries","stream=profile,width,height,r_frame_rate,has_b_frames:packet=pts_time,flags","-of","json",str(f)],capture_output=True,text=True).stdout)
    st=j["streams"][0]; pk=j["packets"]; ks=[float(p["pts_time"]) for p in pk if "K" in p["flags"]]; dur=float(pk[-1]["pts_time"])-float(pk[0]["pts_time"])
    print(f"{n:7}",st["width"],"x",st["height"],st["profile"],"b",st["has_b_frames"],f"fps {len(pk)/dur:.1f} keyframe a cada {(ks[-1]-ks[0])/max(1,len(ks)-1):.2f}s dur {dur:.1f}")
l=log_obs(); print([x.strip() for x in l.splitlines() if "preset" in x.lower()][:8])
