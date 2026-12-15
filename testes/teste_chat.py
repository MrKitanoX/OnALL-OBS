"""Chat unificado contra APIs falsas: Twitch (EventSub por WebSocket), YouTube (streamList) e Kick
(canal Pusher do site + API oficial). Também o chat na tela (página e eventos em 127.0.0.1:17565)."""
import os, socket, urllib.request
os.environ["ONALL_API_TESTE"] = "18080"
os.environ["ONALL_PORTA_TELA"] = "18565"  # o OBS de verdade pode estar aberto na 17565
from visual import *
import api_falsa as api

erros = 0
DESL, SEMPERM, CONECTANDO, ESPERANDO, CONECTADO, ERRO = range(6)


def ok(cond, texto):
    global erros
    erros += not cond
    print("OK   " if cond else "FALHA", texto, flush=True)


def logado(escopos=True):
    p = CFG / "plugin_config/onall-obs"; p.mkdir(parents=True, exist_ok=True); d = {}
    esc = {"twitch": ["channel:manage:broadcast", "user:read:chat", "user:write:chat", "moderator:manage:chat_messages",
                      "moderator:manage:banned_users"],
           "kick": ["channel:read", "chat:write", "moderation:ban", "moderation:chat_message:manage"],
           "youtube": ["https://www.googleapis.com/auth/youtube"]}
    for plat, uid in (("twitch", "77"), ("youtube", "UC1"), ("kick", "55")):
        t = api.novo_token(plat)
        d[plat] = {"client_id": "cliente-" + plat, "segredo": proteger("segredo-" + plat) if plat != "twitch" else "",
                   "acesso": proteger(t["access_token"]), "renovacao": proteger(t["refresh_token"]), "nome": "N" + plat,
                   "usuario": uid, "login": "canal", "escopos": esc[plat] if escopos or plat == "youtube" else [],
                   "vence": int(time.time()) + 3600}
    (p / "contas.json").write_text(json.dumps(d), encoding="utf8")


def chat(o):
    return o.ml("chat_estado")


def estados(o):
    return {p["plataforma"]: p["estado"] for p in chat(o)["plataformas"]}


def esperar(cond, limite=15):
    fim = time.time() + limite
    while time.time() < fim:
        r = cond()
        if r: return r
        time.sleep(0.2)
    return None


def mensagem(o, texto):
    return esperar(lambda: next((m for m in chat(o)["mensagens"] if m["texto"] == texto), None))


class Ouvinte:
    """Lê os eventos do chat na tela como a fonte de navegador do OBS."""
    def __init__(self):
        self.s = socket.create_connection(("127.0.0.1", 18565), timeout=1)
        self.s.sendall(b"GET /eventos HTTP/1.1\r\nHost: 127.0.0.1\r\n\r\n")
        self.dados = b""; self.vivo = True
        threading.Thread(target=self.ler, daemon=True).start()

    def ler(self):
        while self.vivo:
            try:
                p = self.s.recv(65536)
                if not p: break
                self.dados += p
            except socket.timeout:
                continue
            except OSError:
                break

    def eventos(self):
        return self.dados.decode("utf8", "replace")


import threading


def principal():
    global erros
    api.ligar()
    api.zerar(); preparar([]); logado()
    with Obs() as o:
        ok(esperar(lambda: estados(o).get("twitch") == CONECTADO and estados(o).get("kick") == CONECTADO),
           f"Twitch e Kick conectam sozinhos ao abrir o OBS -> {estados(o)}")
        # O chat do YouTube vem desligado (gasta a cota da API): nenhuma chamada ao YouTube até a pessoa ligar.
        time.sleep(3)
        ok(estados(o).get("youtube") == DESL and chat(o).get("youtube") is False,
           "YouTube: chat desligado por padrão -> %s" % estados(o).get("youtube"))
        yt = [p for p in api.pedidos if "liveBroadcasts" in p[2] or "liveChat" in p[2]]
        ok(not yt, f"YouTube desligado não gasta cota ({len(yt)} chamadas)")
        o.ml("chat_youtube", ligado=True)
        ok(esperar(lambda: estados(o).get("youtube") == ESPERANDO), "YouTube espera a live começar -> %s" % estados(o).get("youtube"))
        ok(chat(o).get("youtube") is True and esperar(lambda: estados(o).get("twitch") == CONECTADO),
           "ligar o YouTube fica gravado e a Twitch continua conectada")
        ins = [i["type"] for i in api.est["inscricoes"]]
        ok(sorted(ins) == sorted(["channel.chat.message", "channel.chat.message_delete", "channel.chat.clear_user_messages"]),
           f"Twitch: inscrições no EventSub {ins}")
        wsk = [p for p in api.pedidos if p[0] == "WS" and "pusher" in p[1]]
        ok(wsk and "protocol=7" in "&".join(f"{k}={v}" for k, v in wsk[-1][3].items()), "Kick: canal Pusher aberto com a chave buscada no site")
        sub = [p[4] for p in api.pedidos if p[0] == "WSMSG" and p[1] == "kick" and p[4].get("event") == "pusher:subscribe"]
        ok(sub and sub[0]["data"]["channel"] == "chatrooms.990.v2", f"Kick: entrou na sala do canal {sub[:1]}")

        ouv = Ouvinte()
        pagina = urllib.request.urlopen("http://127.0.0.1:18565/chat", timeout=3).read().decode()
        ok("EventSource('/eventos')" in pagina, "chat na tela: página servida em 127.0.0.1:18565/chat")
        logo = urllib.request.urlopen("http://127.0.0.1:18565/logo/kick.png", timeout=3).read()
        ok(logo[:4] == b"\x89PNG", "chat na tela: logos em PNG")

        api.twitch_evento("channel.chat.message", {"message_id": "t1", "chatter_user_id": "900", "chatter_user_name": "Fulano",
                                                   "chatter_user_login": "fulano", "color": "#00FF00",
                                                   "message": {"text": "oi da twitch", "fragments": []},
                                                   "badges": [{"set_id": "moderator", "id": "1", "info": ""}],
                                                   "cheer": {"bits": 100}})
        m = mensagem(o, "oi da twitch")
        ok(m and m["autor"] == "Fulano" and m["moderador"] and m["destaque"] == "100 bits", f"Twitch: mensagem chega -> {m}")
        api.kick_evento("App\\Events\\ChatMessageEvent", {"id": "k-uuid-1", "chatroom_id": 990, "content": "oi do kick [emote:37226:KEKW]",
                                                          "type": "message", "sender": {"id": 901, "username": "Beltrano", "slug": "beltrano",
                                                          "identity": {"color": "#FF0000", "badges": [{"type": "subscriber", "text": "Sub"}]}}})
        m = mensagem(o, "oi do kick KEKW")
        ok(m and m["autor"] == "Beltrano" and m["autor_id"] == "901", f"Kick: mensagem chega, emote vira nome -> {m}")

        # YouTube: live no ar; reiniciar faz procurar na hora (no uso real, a live do OnALL OBS acorda a busca)
        api.est["yt_ativa"] = True
        o.ml("chat_reiniciar")
        ok(esperar(lambda: estados(o).get("youtube") == CONECTADO, 20), "YouTube: acha a live e conecta ao chat")
        time.sleep(1)
        api.est["yt_fila"].append({"id": "y-1", "snippet": {"type": "textMessageEvent", "displayMessage": "oi do youtube",
                                                             "publishedAt": "2026-12-14T10:00:00.000Z"},
                                   "authorDetails": {"displayName": "Ciclano", "channelId": "UC9", "isChatSponsor": True}})
        api.est["yt_fila"].append({"id": "y-2", "snippet": {"type": "superChatEvent", "displayMessage": "R$ 10,00 de Ciclano",
                                   "publishedAt": "2026-12-14T10:00:01.000Z",
                                   "superChatDetails": {"amountDisplayString": "R$ 10,00", "userComment": "valeu!"}},
                                   "authorDetails": {"displayName": "Ciclano", "channelId": "UC9"}})
        m = mensagem(o, "oi do youtube")
        ok(m and m["autor"] == "Ciclano", f"YouTube: mensagem chega pelo fluxo contínuo -> {m}")
        m = mensagem(o, "valeu!")
        ok(m and m["destaque"] == "R$ 10,00", f"YouTube: Super Chat com valor -> {m}")
        antes = api.est["yt_chamadas"]; time.sleep(25)
        gasto = api.est["yt_chamadas"] - antes
        ok(2 <= gasto <= 3, f"YouTube: em 25 s abriu o fluxo {gasto} vezes (no máximo 1 a cada 10 s, 5 da cota cada)")

        # Enviar para todas
        o.ml("chat_enviar", texto="olá, chat!")
        ok(esperar(lambda: sorted(p for p, t in api.est["enviadas"] if t == "olá, chat!") == ["kick", "twitch", "youtube"]),
           f"enviar para as três plataformas -> {api.est['enviadas']}")
        o.ml("chat_enviar", texto="só no kick", plataformas="kick")
        ok(esperar(lambda: ("kick", "só no kick") in api.est["enviadas"]) and not any(t == "só no kick" and p != "kick" for p, t in api.est["enviadas"]),
           "enviar para uma plataforma só")

        # Moderação
        for p, i, a in (("twitch", "t1", "900"), ("kick", "k-uuid-1", "901"), ("youtube", "y-1", "UC9")):
            o.ml("chat_moderar", plataforma=p, id=i, autor_id=a, acao="apagar")
            o.ml("chat_moderar", plataforma=p, id=i, autor_id=a, acao="silenciar")
            o.ml("chat_moderar", plataforma=p, id=i, autor_id=a, acao="banir")
        esperar(lambda: len(api.est["moderadas"]) >= 9)
        mod = sorted(map(tuple, api.est["moderadas"]), key=str)
        ok(("twitch", "apagar", "t1") in mod and ("kick", "apagar", "k-uuid-1") in mod and ("youtube", "apagar", "y-1") in mod,
           "apagar mensagem nas três")
        ok(("twitch", "banir", "900", 600) in mod and ("kick", "banir", "901", 10) in mod and ("youtube", "banir", "UC9", 600) in mod,
           "silenciar 10 min (Twitch em segundos, Kick em minutos, YouTube em segundos)")
        ok(("twitch", "banir", "900", None) in mod and ("kick", "banir", "901", None) in mod and ("youtube", "banir", "UC9", None) in mod,
           "banir de vez nas três (sem duração)")

        # Apagadas pela plataforma chegam ao chat na tela
        api.twitch_evento("channel.chat.message_delete", {"message_id": "t1", "target_user_id": "900"})
        api.kick_evento("App\\Events\\MessageDeletedEvent", {"id": "x", "message": {"id": "k-uuid-1"}})
        ok(esperar(lambda: '"chave":"twitch|t1"' in ouv.eventos() and '"chave":"kick|k-uuid-1"' in ouv.eventos()),
           "chat na tela: mensagens apagadas somem")
        ok("oi da twitch" in ouv.eventos() and "oi do kick KEKW" in ouv.eventos() and "valeu!" in ouv.eventos(),
           "chat na tela: recebe as mensagens das três plataformas")

        # Twitch pede reconexão: troca de endereço sem perder mensagens nem se inscrever de novo
        n = len(api.est["inscricoes"])
        velho = [c for c in api.est["ws"] if c.tipo == "twitch" and c.vivo][-1]
        velho.manda({"metadata": {"message_type": "session_reconnect"},
                     "payload": {"session": {"id": velho.sessao, "reconnect_url": f"wss://eventsub.wss.twitch.tv/ws?reconnect={velho.sessao}"}}})
        ok(esperar(lambda: not velho.vivo and any(c.tipo == "twitch" and c.vivo and c is not velho for c in api.est["ws"])),
           "Twitch: session_reconnect abre o endereço novo e fecha o velho")
        api.twitch_evento("channel.chat.message", {"message_id": "t2", "chatter_user_id": "902", "chatter_user_name": "Depois",
                                                   "message": {"text": "depois da troca"}, "badges": []})
        ok(mensagem(o, "depois da troca") and len(api.est["inscricoes"]) == n, "Twitch: mensagens continuam sem inscrever de novo")

        # Queda: o servidor derruba o Kick; o plugin volta sozinho
        for c in [c for c in api.est["ws"] if c.tipo == "kick" and c.vivo]: c.fecha()
        time.sleep(1)
        ok(esperar(lambda: estados(o).get("kick") == CONECTADO and sum(c.tipo == "kick" and c.vivo for c in api.est["ws"]) == 1, 20),
           "Kick: reconecta sozinho depois de cair")
        api.kick_evento("pusher:ping", {})
        ok(esperar(lambda: any(p[0] == "WSMSG" and p[1] == "kick" and p[4].get("event") == "pusher:pong" for p in api.pedidos)),
           "Kick: responde ao ping do canal")

        # Live do YouTube acaba
        api.est["yt_ativa"] = False
        ok(esperar(lambda: estados(o).get("youtube") == ESPERANDO, 20), "YouTube: fim da live volta a esperar")
        ws_antes = sum(1 for p in api.pedidos if p[0] == "WS")
        o.ml("chat_youtube", ligado=False)
        ok(esperar(lambda: estados(o).get("youtube") == DESL, 10), "YouTube: desligar a caixa para só o chat do YouTube")
        time.sleep(2)
        ok(estados(o).get("twitch") == CONECTADO and estados(o).get("kick") == CONECTADO
           and sum(1 for p in api.pedidos if p[0] == "WS") == ws_antes,
           "Twitch e Kick continuam conectados sem reconectar")
        ouv.vivo = False
        c = o.fechar(); ok(c == 0, f"OBS fecha com o chat conectado (código {c})")

    # Contas conectadas antes do chat: pede para entrar de novo, sem quebrar a live
    api.zerar(); preparar([]); logado(escopos=False)
    with Obs() as o:
        e = esperar(lambda: (lambda x: x if x.get("twitch") == SEMPERM and x.get("kick") == SEMPERM else None)(estados(o)))
        ok(bool(e), f"sem a permissão do chat: Twitch e Kick pedem para entrar de novo -> {estados(o)}")
        ok(not any(p[0] == "WS" for p in api.pedidos), "sem permissão, nenhuma conexão de chat é aberta")
        c = o.fechar(); ok(c == 0, f"OBS fecha (código {c})")
    print("TUDO OK" if not erros else f"{erros} FALHAS")


if __name__ == "__main__":
    principal()
