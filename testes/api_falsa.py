"""Imita as APIs da Twitch, do Kick e do YouTube segundo a documentação oficial.
Roda só em 127.0.0.1. O plugin chega aqui por ONALL_API_TESTE=<porta>."""
import base64, hashlib, json, socket, struct, threading, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import parse_qs, urlparse

PORTA = 18080
pedidos = []            # (método, host, caminho, consulta, corpo)
falhar = {}             # "host/caminho" -> (status, corpo) para forçar erro
demora = {}             # "host/caminho" -> segundos
est = {}


def zerar():
    pedidos.clear(); falhar.clear(); demora.clear(); est.clear()
    est.update(n=0, tokens={}, renov={}, codigos={}, device=0, validade=14400,
               twitch={"title": "Título antigo", "game_id": "509658", "game_name": "Just Chatting", "tags": ["Português"],
                       "broadcaster_language": "pt", "content_classification_labels": [], "is_branded_content": False},
               kick={"stream_title": "Kick antigo", "category": {"id": 15, "name": "Just Chatting"}, "custom_tags": ["br"]},
               streams=[], lives={}, videos={}, miniaturas={},
               escopos=None, ws=[], inscricoes=[], yt_ativa=False, yt_fila=[], yt_chamadas=0, enviadas=[], moderadas=[])


zerar()


def novo_token(plat):
    est["n"] += 1
    a, r = f"acesso-{plat}-{est['n']}", f"renov-{plat}-{est['n']}"
    est["tokens"][a] = (plat, time.time() + est["validade"])
    est["renov"][r] = plat
    t = {"access_token": a, "refresh_token": r, "expires_in": est["validade"], "token_type": "bearer"}
    # Escopos devolvidos como cada plataforma faz: lista na Twitch, texto no Google e no Kick.
    pedidos_esc = est.get("escopos_pedidos", {}).get(plat, "")
    esc = est["escopos"] if est["escopos"] is not None else pedidos_esc
    t["scope"] = esc.split() if plat == "twitch" else esc
    return t


# ------------------------------------------------------------------ WebSocket mínimo (RFC 6455)
class Ws:
    def __init__(self, sock, tipo):
        self.sock, self.tipo, self.trava, self.vivo, self.sessao = sock, tipo, threading.Lock(), True, None

    def manda(self, obj):
        b = (obj if isinstance(obj, str) else json.dumps(obj)).encode()
        n = len(b)
        cab = bytes([0x81, n]) if n < 126 else bytes([0x81, 126]) + struct.pack(">H", n) if n < 65536 else bytes([0x81, 127]) + struct.pack(">Q", n)
        with self.trava:
            try: self.sock.sendall(cab + b)
            except OSError: self.vivo = False

    def le(self):
        def exato(n):
            d = b""
            while len(d) < n:
                p = self.sock.recv(n - len(d))
                if not p: raise ConnectionError
                d += p
            return d
        a, b = exato(2)
        op, n = a & 0x0F, b & 0x7F
        if n == 126: n = struct.unpack(">H", exato(2))[0]
        elif n == 127: n = struct.unpack(">Q", exato(8))[0]
        mascara = exato(4) if b & 0x80 else b"\0\0\0\0"
        dados = bytes(x ^ mascara[i % 4] for i, x in enumerate(exato(n)))
        return op, dados

    def fecha(self):
        self.vivo = False
        try: self.sock.shutdown(socket.SHUT_RDWR)
        except OSError: pass


def ws_manda(tipo, obj):
    n = 0
    for c in list(est["ws"]):
        if c.tipo == tipo and c.vivo: c.manda(obj); n += 1
    return n


def twitch_evento(assunto, evento):
    for c in list(est["ws"]):
        if c.tipo == "twitch" and c.vivo and any(i["sessao"] == c.sessao and i["type"] == assunto for i in est["inscricoes"]):
            c.manda({"metadata": {"message_id": str(time.time()), "message_type": "notification",
                                  "subscription_type": assunto, "subscription_version": "1"},
                     "payload": {"subscription": {"type": assunto}, "event": evento}})


def kick_evento(evento, dados):
    ws_manda("kick", {"event": evento, "channel": "chatrooms.990.v2", "data": json.dumps(dados)})


class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass

    def sai(self, status, corpo=None, cab=()):
        b = b"" if corpo is None else json.dumps(corpo).encode()
        self.send_response(status)
        for k, v in cab: self.send_header(k, v)
        self.send_header("Content-Length", str(len(b)))
        self.end_headers()
        self.wfile.write(b)

    def trata(self):
        u = urlparse(self.path)
        _, host, cam = u.path.split("/", 2)
        q = {k: v[0] for k, v in parse_qs(u.query, keep_blank_values=True).items()}
        bruto = self.rfile.read(int(self.headers.get("Content-Length") or 0))
        tipo = self.headers.get("Content-Type", "")
        if "json" in tipo: c = json.loads(bruto)
        elif "form" in tipo: c = {k: v[0] for k, v in parse_qs(bruto.decode()).items()}
        else: c = bruto
        pedidos.append((self.command, host, cam, q, c))
        alvo = f"{host}/{cam}"
        time.sleep(demora.get(alvo, 0))
        if alvo in falhar: return self.sai(*falhar[alvo])
        return self.rota(self.command, alvo, q, c)

    def trata_get(self):
        if self.headers.get("Upgrade", "").lower() == "websocket": return self.websocket()
        return self.trata()

    do_GET = trata_get
    do_POST = do_PUT = do_PATCH = do_DELETE = trata

    def websocket(self):
        u = urlparse(self.path)
        tipo = "twitch" if u.path.startswith("/eventsub.wss.twitch.tv") else "kick" if "pusher.com" in u.path else None
        pedidos.append(("WS", u.path.split("/")[1], u.path, {k: v[0] for k, v in parse_qs(u.query).items()}, None))
        if tipo is None or (tipo == "kick" and "/app/34bf7a0ff419a2a775b9" not in u.path and not est.get("kick_chave_livre")):
            return self.sai(404, {"erro": "ws"})
        chave = self.headers["Sec-WebSocket-Key"]
        aceite = base64.b64encode(hashlib.sha1((chave + "258EAFA5-E914-47DA-95CA-C5AB0DC85B11").encode()).digest()).decode()
        self.send_response(101)
        self.send_header("Upgrade", "websocket"); self.send_header("Connection", "Upgrade")
        self.send_header("Sec-WebSocket-Accept", aceite); self.end_headers(); self.wfile.flush()
        c = Ws(self.connection, tipo); est["ws"].append(c)
        if tipo == "twitch":
            q = {k: v[0] for k, v in parse_qs(u.query).items()}
            c.sessao = q.get("reconnect") or f"sessao{len(est['ws'])}"  # reconexão mantém as inscrições
            c.manda({"metadata": {"message_type": "session_welcome"}, "payload": {"session": {
                "id": c.sessao, "status": "connected", "keepalive_timeout_seconds": 30, "reconnect_url": None}}})
        else:
            c.manda({"event": "pusher:connection_established", "data": json.dumps({"socket_id": "1.2", "activity_timeout": 120})})
        try:
            while c.vivo:
                op, d = c.le()
                if op == 8: break
                if op == 9: continue
                if op != 1: continue
                o = json.loads(d)
                pedidos.append(("WSMSG", tipo, "", {}, o))
                if tipo == "kick" and o.get("event") == "pusher:subscribe":
                    c.sala = o["data"]["channel"]
                    c.manda({"event": "pusher_internal:subscription_succeeded", "channel": c.sala, "data": "{}"})
                elif tipo == "kick" and o.get("event") == "pusher:ping":
                    c.manda({"event": "pusher:pong", "data": "{}"})
        except (ConnectionError, OSError, ValueError):
            pass
        c.vivo = False
        self.close_connection = True

    def stream_youtube(self, q):
        est["yt_chamadas"] += 1
        if not est["yt_ativa"]: return self.sai(403, {"error": {"errors": [{"reason": "liveChatEnded"}]}})
        self.send_response(200); self.send_header("Content-Type", "application/json"); self.end_headers()
        def lote(itens):
            return {"kind": "youtube#liveChatMessageListResponse", "nextPageToken": f"p{est['yt_chamadas']}", "items": itens}
        self.wfile.write(b"[" + json.dumps(lote(est["yt_fila"][:])).encode()); self.wfile.flush()
        est["yt_fila"].clear()
        fim = time.time() + 2.5
        while time.time() < fim and est["yt_ativa"]:
            time.sleep(0.1)
            if est["yt_fila"]:
                itens = est["yt_fila"][:]; est["yt_fila"].clear()
                self.wfile.write(b"\n," + json.dumps(lote(itens)).encode()); self.wfile.flush()
        self.wfile.write(b"]"); self.wfile.flush()
        self.close_connection = True

    def rota(self, m, a, q, c):
        # ---- versão nova no GitHub
        if a == "api.github.com/repos/MrKitanoX/OnALL-OBS/releases/latest":
            if "gh_tag" not in est: return self.sai(404, {"message": "Not Found"})
            return self.sai(200, {"tag_name": est["gh_tag"], "html_url": est.get("gh_url",
                                  "https://github.com/MrKitanoX/OnALL-OBS/releases/tag/" + est["gh_tag"])})
        # ---- logins
        if a == "id.twitch.tv/oauth2/device":
            est.setdefault("escopos_pedidos", {})["twitch"] = c.get("scopes", "")
            if c.get("client_id") != "cliente-twitch": return self.sai(400, {"status": 400, "message": "invalid client"})
            return self.sai(200, {"device_code": "dev1", "expires_in": 1800, "interval": 1, "user_code": "ABCDEFGH",
                                  "verification_uri": "https://www.twitch.tv/activate?public=true&device-code=ABCDEFGH"})
        if a == "id.twitch.tv/oauth2/token":
            if c["grant_type"].endswith("device_code"):
                assert c["device_code"] == "dev1" and "client_secret" not in c
                est["device"] += 1
                if est["device"] < 3: return self.sai(400, {"status": 400, "message": "authorization_pending"})
                return self.sai(200, novo_token("twitch"))
            if est["renov"].pop(c["refresh_token"], None) != "twitch":  # uso único
                return self.sai(400, {"error": "Bad Request", "status": 400, "message": "Invalid refresh token"})
            return self.sai(200, novo_token("twitch"))
        if a in ("id.kick.com/oauth/authorize", "accounts.google.com/o/oauth2/v2/auth"):
            assert q["code_challenge_method"] == "S256" and q["response_type"] == "code"
            est["codigos"]["cod1"] = (q["code_challenge"], q["redirect_uri"], q["client_id"])
            est.setdefault("escopos_pedidos", {})["kick" if "kick" in a else "youtube"] = q.get("scope", "")
            return self.sai(302, None, [("Location", f"{q['redirect_uri']}?code=cod1&state={q['state']}")])
        if a in ("id.kick.com/oauth/token", "oauth2.googleapis.com/token"):
            plat = "kick" if "kick" in a else "youtube"
            if c.get("client_secret") != "segredo-" + plat: return self.sai(401, {"error": "invalid_client"})
            if c["grant_type"] == "authorization_code":
                desafio, volta, cliente = est["codigos"].pop(c["code"])
                certo = base64.urlsafe_b64encode(hashlib.sha256(c["code_verifier"].encode()).digest()).rstrip(b"=").decode()
                if (certo, c["redirect_uri"], c["client_id"]) != (desafio, volta, cliente):
                    return self.sai(400, {"error": "invalid_grant"})
                return self.sai(200, novo_token(plat))
            if est["renov"].get(c["refresh_token"]) != plat: return self.sai(400, {"error": "invalid_grant"})
            t = novo_token(plat)
            if plat == "youtube": del t["refresh_token"]   # o Google não manda outro
            return self.sai(200, t)
        if "revoke" in a: return self.sai(200)

        # ---- site do Kick (sem login): sala do chat e chave do canal público
        if a.startswith("kick.com/api/v2/channels/"):
            if a.endswith("/kickteste"): return self.sai(200, {"id": 4321, "slug": "kickteste", "chatroom": {"id": 990}})
            return self.sai(404, {"message": "Not found"})
        if a == "web.kick.com/api/v1/realtime/channels/4321/chat/connection":
            prov = [p["provider"] for p in c["capabilities"]["accepted_providers"]]
            assert prov == ["pusher"], prov
            return self.sai(200, {"data": {"connections": [{"credentials": {"app_key": "34bf7a0ff419a2a775b9", "cluster": "us2"},
                                                             "provider": "pusher"}], "mode": "websocket"}})

        # ---- APIs: exigem token válido
        plat, vence = est["tokens"].get(self.headers.get("Authorization", "")[7:], (None, 0))
        dono = "twitch" if "twitch" in a else "kick" if "kick" in a else "youtube"
        if plat != dono or vence < time.time(): return self.sai(401, {"message": "invalid token"})
        if dono == "twitch": return self.twitch(m, a.split("helix/")[1], q, c)
        if dono == "kick": return self.kick(m, a.split("public/")[1], q, c)
        return self.youtube(m, a, q, c)

    def twitch(self, m, a, q, c):
        if self.headers.get("Client-Id") != "cliente-twitch": return self.sai(401, {"message": "Client ID missing"})
        if a == "users": return self.sai(200, {"data": [{"id": "77", "login": "canal", "display_name": "CanalTeste"}]})
        if a == "streams/key": return self.sai(200, {"data": [{"stream_key": "chave-da-twitch"}]})
        if a == "eventsub/subscriptions":
            assert c["transport"]["method"] == "websocket" and c["condition"] == {"broadcaster_user_id": "77", "user_id": "77"}
            if est["escopos"] is not None and "user:read:chat" not in est["escopos"]:
                return self.sai(403, {"message": "subscription missing proper authorization"})
            if not any(w.sessao == c["transport"]["session_id"] and w.vivo for w in est["ws"]):
                return self.sai(400, {"message": "websocket transport session does not exist or has already disconnected"})
            est["inscricoes"].append({"type": c["type"], "sessao": c["transport"]["session_id"]})
            return self.sai(202, {"data": [{"id": str(len(est["inscricoes"])), "status": "enabled", "type": c["type"]}]})
        if a == "chat/messages":
            assert c["broadcaster_id"] == c["sender_id"] == "77"
            est["enviadas"].append(("twitch", c["message"]))
            return self.sai(200, {"data": [{"message_id": "m1", "is_sent": True, "drop_reason": None}]})
        if a == "moderation/chat":
            assert m == "DELETE" and q["broadcaster_id"] == q["moderator_id"] == "77"
            est["moderadas"].append(("twitch", "apagar", q["message_id"])); return self.sai(204)
        if a == "moderation/bans":
            assert q["broadcaster_id"] == q["moderator_id"] == "77"
            est["moderadas"].append(("twitch", "banir", c["data"]["user_id"], c["data"].get("duration")))
            return self.sai(200, {"data": [{"user_id": c["data"]["user_id"]}]})
        if a == "search/categories":
            return self.sai(200, {"data": [{"id": "33214", "name": "Fortnite"}, {"id": "2", "name": "Fortnite Festival"}]})
        assert a == "channels" and q["broadcaster_id"] == "77"
        if m == "GET": return self.sai(200, {"data": [est["twitch"]]})
        if len(c.get("title", "x")) > 140: return self.sai(400, {"message": "Title exceeds the 140 character limit."})
        if any(not t.isalnum() or len(t) > 25 for t in c.get("tags", [])) or len(c.get("tags", [])) > 10:
            return self.sai(400, {"message": "invalid tags"})
        est["twitch"].update(c)
        return self.sai(204)

    def kick(self, m, a, q, c):
        if a == "v1/users": return self.sai(200, {"data": [{"user_id": 55, "name": "KickTeste"}], "message": "OK"})
        if a == "v1/chat":
            assert c["type"] == "user" and c["broadcaster_user_id"] == 55 and isinstance(c["broadcaster_user_id"], int)
            est["enviadas"].append(("kick", c["content"]))
            return self.sai(200, {"data": {"is_sent": True, "message_id": "k1"}, "message": "OK"})
        if a.startswith("v1/chat/"):
            assert m == "DELETE"
            est["moderadas"].append(("kick", "apagar", a.split("/")[-1])); return self.sai(204)
        if a == "v1/moderation/bans":
            assert c["broadcaster_user_id"] == 55 and isinstance(c["user_id"], int)
            assert "duration" not in c or 1 <= c["duration"] <= 10080
            est["moderadas"].append(("kick", "banir", str(c["user_id"]), c.get("duration")))
            return self.sai(200, {"data": {}, "message": "OK"})
        if a == "v2/categories": return self.sai(200, {"data": [], "message": "OK", "pagination": {"next_cursor": ""}})
        if a == "v1/categories": return self.sai(200, {"data": [{"id": 28, "name": "Fortnite", "thumbnail": ""}], "message": "OK"})
        assert a == "v1/channels"
        if m == "GET":
            k = est["kick"]
            return self.sai(200, {"message": "OK", "data": [{"broadcaster_user_id": 55, "slug": "kickteste", "stream_title": k["stream_title"],
                "category": k["category"], "stream": {"key": "chave-do-kick", "url": "rtmp://127.0.0.1:19353/live",
                                                      "custom_tags": k["custom_tags"]}}]})
        assert isinstance(c.get("category_id", 1), int)
        est["kick"].update(c)
        return self.sai(204)

    def youtube(self, m, a, q, c):
        if a == "www.googleapis.com/upload/youtube/v3/thumbnails/set":
            est["miniaturas"][q["videoId"]] = len(c); return self.sai(200, {})
        a = a.split("youtube/v3/")[1]
        if a == "channels": return self.sai(200, {"items": [{"id": "UC1", "snippet": {"title": "Canal YT"}}]})
        if a == "videoCategories":
            return self.sai(200, {"items": [{"id": "20", "snippet": {"title": "Jogos", "assignable": True}},
                                            {"id": "24", "snippet": {"title": "Entretenimento", "assignable": True}},
                                            {"id": "30", "snippet": {"title": "Filmes", "assignable": False}}]})
        if a == "liveStreams":
            if m == "GET": return self.sai(200, {"items": est["streams"]})
            assert c["cdn"]["resolution"] == c["cdn"]["frameRate"] == "variable"
            s = {"id": f"st{len(est['streams'])}", "snippet": c["snippet"], "cdn": {**c["cdn"], "ingestionInfo": {
                "streamName": "chave-do-youtube", "ingestionAddress": "rtmp://127.0.0.1:19352/live",
                "rtmpsIngestionAddress": "rtmp://127.0.0.1:19352/live"}}}
            est["streams"].append(s); return self.sai(200, s)
        if a == "liveChat/messages/stream": return self.stream_youtube(q)
        if a == "liveChat/messages":
            assert m in ("POST", "DELETE")
            if m == "DELETE": est["moderadas"].append(("youtube", "apagar", q["id"])); return self.sai(204)
            sn = c["snippet"]; assert sn["liveChatId"] == "chat1" and sn["type"] == "textMessageEvent"
            est["enviadas"].append(("youtube", sn["textMessageDetails"]["messageText"])); return self.sai(200, {"id": "y1"})
        if a == "liveChat/bans":
            sn = c["snippet"]; assert sn["liveChatId"] == "chat1"
            est["moderadas"].append(("youtube", "banir", sn["bannedUserDetails"]["channelId"], sn.get("banDurationSeconds")))
            return self.sai(200, {"id": "b1"})
        if a == "liveBroadcasts":
            if m == "GET" and q.get("broadcastStatus") == "active":
                return self.sai(200, {"items": [{"id": "live9", "snippet": {"liveChatId": "chat1"}}] if est["yt_ativa"] else []})
            if m == "GET": return self.sai(200, {"items": []})
            assert c["snippet"]["title"] and c["snippet"]["scheduledStartTime"].endswith("Z") and c["status"]["privacyStatus"]
            i = f"live{len(est['lives']) + 1}"
            est["lives"][i] = {"id": i, **c, "estado": "ready", "entrada": None}
            est["videos"][i] = {"id": i, "snippet": {**c["snippet"], "categoryId": "24", "tags": []},
                                "status": {**c["status"], "embeddable": True}}
            return self.sai(200, {"id": i})
        if a == "liveBroadcasts/bind":
            est["lives"][q["id"]]["entrada"] = q["streamId"]; return self.sai(200, {"id": q["id"]})
        if a == "liveBroadcasts/transition":
            est["lives"][q["id"]]["estado"] = q["broadcastStatus"]; return self.sai(200, {"id": q["id"]})
        if a == "videos":
            if m == "GET":
                v = est["videos"].get(q["id"]); return self.sai(200, {"items": [v] if v else []})
            if not c["snippet"].get("title") or not c["snippet"].get("categoryId"):
                return self.sai(400, {"error": {"message": "The request metadata is invalid."}})
            est["videos"][c["id"]].update(snippet=c["snippet"], status=c["status"])  # o que faltar some, como no real
            return self.sai(200, {})
        raise AssertionError(a)


def ligar():
    s = ThreadingHTTPServer(("127.0.0.1", PORTA), H)
    threading.Thread(target=s.serve_forever, daemon=True).start()
    return s
