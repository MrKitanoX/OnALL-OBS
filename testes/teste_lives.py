"""Teste ponta a ponta: várias lives ao mesmo tempo, tela vertical, queda e fechamento."""
import sys, time
from ambiente import *

falhas = []


def conferir(nome, ok, detalhe=""):
    print(("  OK    " if ok else "  FALHA ") + nome + (f"  [{detalhe}]" if detalhe != "" else ""), flush=True)
    if not ok:
        falhas.append(nome)


preparar([
    destino("h1", 19351),
    destino("h2", 19352),                                    # igual à h1: deve dividir o encoder
    destino("h720", 19353, altura=720, bitrate=2500),
    destino("vert", 19354, vertical=True, bitrate=3000),
    destino("igual", 19355, usar_principal=True, com_live=True),
    destino("fora", 19399),                                  # ninguém escutando
])
midia = midia_teste()

with Obs() as o:
    print("1) carregamento e cena")
    conferir("plugin carregou", "[OnALL] versão" in log_obs())
    cena = o.pedir("GetCurrentProgramScene")["currentProgramSceneName"]
    o.pedir("CreateInput", sceneName=cena, inputName="Teste", inputKind="ffmpeg_source",
            inputSettings={"local_file": str(midia), "looping": True})
    conferir("tela vertical ativada", o.ml("ativar_vertical")["ok"])
    o.ml("copiar_cena", nome="Copia", preencher=True)
    time.sleep(2)

    print("2) erros esperados")
    o.ml("iniciar", id="igual")
    e = o.estados()["igual"]
    conferir("'igual à live' sem live dá erro claro", e["estado"] == "erro" and "live principal" in e["erro"])
    o.ml("iniciar", id="fora")
    e = o.esperar(lambda e: e["fora"]["estado"] == "erro", 40, "fora")["fora"]
    conferir("servidor fora do ar dá erro em português", "conectar" in e["erro"], e["erro"].replace("\n", " / "))

    print("3) quatro lives ao mesmo tempo")
    ids = ["h1", "h2", "h720", "vert"]
    srv = {n: servidor(p, n) for n, p in zip(ids, (19351, 19352, 19353, 19354))}
    time.sleep(1)
    for i in ids:
        o.ml("iniciar", id=i)
    o.esperar(lambda e: all(e[i]["estado"] == "ao_vivo" for i in ids), 20, "quatro ao vivo")
    conferir("as quatro ficaram ao vivo", True)
    time.sleep(10)
    st = o.ml("estado")
    conferir("h1 e h2 dividem encoder (3 no total)", st["encoders_de_video"] == 3, st["encoders_de_video"])
    med = {p["id"]: p for p in st["plataformas"]}
    conferir("medidor de bitrate", all(med[i]["kbps"] > 300 for i in ids), {i: med[i]["kbps"] for i in ids})
    conferir("nenhum quadro perdido", all(med[i]["perdidos"] == 0 for i in ids))

    print("4) live principal junto, com plataforma que reaproveita o encoder")
    srv["principal"] = servidor(PORTA_PRINCIPAL, "principal")
    srv["igual"] = servidor(19355, "igual")
    time.sleep(1)
    o.pedir("StartStream")
    o.esperar(lambda e: e["igual"]["estado"] == "ao_vivo", 20, "igual ao vivo")
    conferir("plataforma começou junto com a live do OBS", True)
    time.sleep(6)
    o.pedir("StopStream")
    o.esperar(lambda e: e["igual"]["estado"] == "parada", 20, "igual parar")
    conferir("plataforma parou junto com a live do OBS", True)
    conferir("as outras continuaram", all(o.estados()[i]["estado"] == "ao_vivo" for i in ids))

    print("5) gravação e clipe verticais durante a live")
    conferir("gravação iniciou", o.ml("gravar_vertical", ligar=True)["erro"] == "")
    conferir("replay iniciou", o.ml("replay_vertical", ligar=True)["erro"] == "")
    time.sleep(7)
    o.ml("salvar_clipe")
    time.sleep(3)
    o.ml("gravar_vertical", ligar=False)
    o.ml("replay_vertical", ligar=False)
    time.sleep(2)
    for padrao, nome in (("Vertical *.mp4", "gravação"), ("Clipe vertical *.mp4", "clipe")):
        arqs = list(SAIDA.glob(padrao))
        r = analisar(arqs[0]) if arqs else None
        conferir(f"{nome} em MP4 válido", bool(r) and r["video"] == "h264 1080x1920", r)

    print("6) queda e reconexão")
    srv["h2"].kill()
    o.esperar(lambda e: e["h2"]["estado"] == "reconectando", 15, "h2 reconectando")
    conferir("queda detectada", True)
    srv["h2b"] = servidor(19352, "h2b")
    o.esperar(lambda e: e["h2"]["estado"] == "ao_vivo", 40, "h2 voltar")
    conferir("voltou sozinha", True)
    conferir("as outras não caíram", all(o.estados()[i]["estado"] == "ao_vivo" for i in ("h1", "h720", "vert")))
    time.sleep(4)

    print("7) parar")
    o.ml("parar_todas")
    o.esperar(lambda e: all(p["estado"] in ("parada", "erro") for p in e.values()), 20, "parar todas")
    conferir("todas pararam", True)
    conferir("encoders liberados", o.ml("estado")["encoders_de_video"] == 0)
    for p in srv.values():
        try:
            p.wait(8)
        except Exception:
            p.kill()

    print("8) o que cada servidor recebeu")
    esperado = {"h1": "h264 1920x1080", "h2b": "h264 1920x1080", "h720": "h264 1280x720", "vert": "h264 1080x1920",
                "principal": "h264 1920x1080", "igual": "h264 1920x1080"}
    volumes = {}
    for n, v in esperado.items():
        r = analisar(SAIDA / f"{n}.flv")
        conferir(f"{n}", bool(r) and r["video"] == v and r["audios"] == 1, r)
        if r:
            volumes[n] = r["volume_db"]

    print("9) fechar o OBS com lives no ar")
    srv2 = [servidor(19351, "fim1"), servidor(19354, "fim2")]
    time.sleep(1)
    o.ml("iniciar", id="h1")
    o.ml("iniciar", id="vert")
    o.esperar(lambda e: e["h1"]["estado"] == e["vert"]["estado"] == "ao_vivo", 20, "lives finais")
    cod = o.fechar()
    conferir("fechou sem travar nem quebrar", cod == 0, cod)
    for p in srv2:
        p.kill()

log = log_obs()
vaz = [l for l in log.splitlines() if "memory leaks" in l]
# 1 já ocorre no OBS puro, sem o plugin (ver isolar_fechamento.py)
conferir("sem vazamento de memória", bool(vaz) and int(vaz[-1].split()[-1]) <= 1, vaz[-1][-40:] if vaz else "sem linha no log")
conferir("nenhuma chave aparece no log", "chave-" not in log)

print("10) reabrir: a tela vertical volta inteira")
with Obs() as o:
    st = o.ml("estado")
    conferir("tela vertical restaurada", st["vertical_ativa"])
    s = servidor(19354, "reaberto")
    time.sleep(2)
    o.ml("iniciar", id="vert")
    o.esperar(lambda e: e["vert"]["estado"] == "ao_vivo", 20, "vert reaberta")
    time.sleep(5)
    o.ml("parar_todas")
    o.esperar(lambda e: e["vert"]["estado"] == "parada", 20, "vert parar")
    s.wait(10)
    r = analisar(SAIDA / "reaberto.flv")
    conferir("vídeo vertical depois de reabrir", bool(r) and r["video"] == "h264 1080x1920", r)
    subprocess.run([FF / "ffmpeg.exe", "-y", "-v", "error", "-ss", "3", "-i", SAIDA / "reaberto.flv", "-frames:v", "1",
                    SAIDA / "reaberto.png"])
    conferir("fechou limpo", o.fechar() == 0)

print("\nvolumes médios (dB):", volumes)
print("RESULTADO:", "TUDO OK" if not falhas else f"{len(falhas)} FALHA(S): {falhas}")
sys.exit(bool(falhas))
