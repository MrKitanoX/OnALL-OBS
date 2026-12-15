"""Fotografa o painel de chat com mensagens falsas das três plataformas."""
import os
os.environ["ONALL_API_TESTE"] = "18080"
from teste_chat import logado, estados, esperar, api, CONECTADO
from visual import *
api.ligar(); api.zerar(); preparar([]); logado(); api.est["yt_ativa"] = True
with Obs() as o:
    esperar(lambda: all(v == CONECTADO for v in estados(o).values()), 25)
    print(estados(o))
    api.twitch_evento("channel.chat.message", {"message_id": "a", "chatter_user_id": "1", "chatter_user_name": "Fulano", "color": "#1E90FF",
                      "message": {"text": "boa noite, chat! bora ver essa gameplay"}, "badges": [{"set_id": "subscriber"}]})
    time.sleep(.3)
    api.kick_evento("App\\Events\\ChatMessageEvent", {"id": "b", "content": "salve do kick [emote:1:KEKW]", "sender": {"id": 2, "username": "beltrano_kick",
                    "identity": {"color": "#00FF7F", "badges": [{"type": "moderator"}]}}})
    time.sleep(.3)
    api.est["yt_fila"].append({"id": "c", "snippet": {"type": "superChatEvent", "publishedAt": "2026-12-14T10:00:01.000Z",
                               "superChatDetails": {"amountDisplayString": "R$ 20,00", "userComment": "manda um salve pro Brasil!"}},
                               "authorDetails": {"displayName": "Ciclano YT", "channelId": "UC9", "isChatSponsor": True}})
    time.sleep(.3)
    api.twitch_evento("channel.chat.message", {"message_id": "d", "chatter_user_id": "3", "chatter_user_name": "streamer_dono", "color": "#9146FF",
                      "message": {"text": "valeu galera, mensagem longa para ver como a quebra de linha funciona no painel estreito do OBS"},
                      "badges": [{"set_id": "broadcaster"}]})
    time.sleep(.3)
    api.est["yt_fila"].append({"id": "e", "snippet": {"type": "textMessageEvent", "displayMessage": "primeira vez aqui 👋", "publishedAt": "2026-12-14T10:00:02.000Z"},
                               "authorDetails": {"displayName": "Maria", "channelId": "UC8"}})
    time.sleep(3)
    h = abrir(o, 1700, 1000); time.sleep(1.5)
    foto(h, SAIDA.parent / "chat_obs.png")
    from PIL import Image
    Image.open(SAIDA.parent / "chat_obs.png").crop((1340, 50, 1700, 960)).save(SAIDA.parent / "chat_painel.png")
    o.fechar()
