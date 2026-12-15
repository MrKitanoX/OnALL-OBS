"""Deixa um OBS de teste com o chat ligado por 90 s, mandando mensagens falsas, para ver o chat na tela."""
import os
os.environ["ONALL_API_TESTE"] = "18080"
from teste_chat import logado, estados, esperar, api, CONECTADO
from visual import *
api.ligar(); api.zerar(); preparar([]); logado(); api.est["yt_ativa"] = True
falas = [("twitch", "Fulano", "#1E90FF", "boa noite, chat!"), ("kick", "beltrano_kick", "#00FF7F", "salve do kick"),
         ("youtube", "Ciclano YT", "", "primeira vez aqui"), ("twitch", "outra_pessoa", "#FF69B4", "que jogada!!"),
         ("youtube", "Maria", "", "manda um salve pro Brasil")]
with Obs() as o:
    esperar(lambda: all(v == CONECTADO for v in estados(o).values()), 25)
    print("pronto", flush=True)
    fim = time.time() + 90; i = 0
    while time.time() < fim:
        p, autor, cor, texto = falas[i % len(falas)]; i += 1
        if p == "twitch":
            api.twitch_evento("channel.chat.message", {"message_id": f"m{i}", "chatter_user_id": str(i), "chatter_user_name": autor,
                              "color": cor, "message": {"text": texto}, "badges": []})
        elif p == "kick":
            api.kick_evento("App\\Events\\ChatMessageEvent", {"id": f"m{i}", "content": texto, "sender": {"id": i, "username": autor,
                            "identity": {"color": cor, "badges": []}}})
        else:
            sc = i % 3 == 0
            api.est["yt_fila"].append({"id": f"m{i}", "snippet": {"type": "superChatEvent" if sc else "textMessageEvent", "displayMessage": texto,
                "publishedAt": "2026-12-14T10:00:00.000Z", **({"superChatDetails": {"amountDisplayString": "R$ 5,00", "userComment": texto}} if sc else {})},
                "authorDetails": {"displayName": autor, "channelId": f"UC{i}"}})
        time.sleep(2)
    o.fechar()
