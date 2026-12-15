#include "chat.hpp"
#include "som.hpp"
#include "config.hpp"

#include "contas.hpp"
#include "http.hpp"
#include "plataformas.hpp"
#include "websocket.hpp"

#include <obs-module.h>

#include <QDateTime>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocale>
#include <QPointer>
#include <QThreadPool>
#include <QRegularExpression>
#include <QUrl>

#include <vector>

namespace {
const char *TWITCH = "https://api.twitch.tv/helix/";
const char *TWITCH_WS = "wss://eventsub.wss.twitch.tv/ws";
const char *YT = "https://www.googleapis.com/youtube/v3/";
const char *KICK = "https://api.kick.com/public/v1/";
const int GUARDAR = 200; // mensagens lembradas para o painel e a tela

QString enc(const QString &t)
{
	return QString::fromLatin1(QUrl::toPercentEncoding(t));
}

QByteArray compacto(const QJsonObject &o)
{
	return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

qint64 agora()
{
	return QDateTime::currentMSecsSinceEpoch();
}
}

static Chat *g_atual = nullptr;

Chat *Chat::atual()
{
	return g_atual;
}

Chat::Chat(Contas &contas, QObject *pai) : QObject(pai), contas_(contas), ponte_(new QObject)
{
	for (const QString &p : plataformas())
		ligacoes_[p];
	connect(&contas_, &Contas::mudou, this, [this](const QString &p) {
		if (!plataformas().contains(p))
			return;
		// O aviso também vem a cada token renovado: recomeça só se a conta ou a permissão mudou.
		const QString agora = contas_.conta(p).usuario + (temPermissao(p) ? "+" : "-");
		if (agora == assinatura_.value(p))
			return;
		assinatura_[p] = agora;
		if (ligado_) {
			desligar();
			ligar();
		}
	});
	som_ = Config::somDoChat();
	youtube_ = Config::chatDoYoutube();
	g_atual = this;
	for (const QString &p : plataformas())
		assinatura_[p] = contas_.conta(p).usuario + (temPermissao(p) ? "+" : "-");
}

void Chat::ligarSom(bool ligado)
{
	if (som_ == ligado)
		return;
	som_ = ligado;
	Config::gravarSomDoChat(ligado);
	emit somMudou(ligado);
}

void Chat::ligarYoutube(bool ligado)
{
	if (youtube_ == ligado)
		return;
	youtube_ = ligado;
	Config::gravarChatDoYoutube(ligado);
	emit youtubeMudou(ligado);
	if (!ligado_)
		return;
	// Liga ou desliga só o YouTube: a Twitch e o Kick continuam conectados.
	pararYoutube();
	iniciar("youtube", geracao_);
}

Chat::~Chat()
{
	if (g_atual == this)
		g_atual = nullptr;
	desligar();
	delete ponte_;
}

const QStringList &Chat::plataformas()
{
	static const QStringList lista = {"twitch", "youtube", "kick"};
	return lista;
}

QStringList Chat::escopos(const QString &p)
{
	if (p == "twitch")
		return {"user:read:chat", "user:write:chat", "moderator:manage:chat_messages", "moderator:manage:banned_users"};
	if (p == "kick")
		return {"chat:write", "moderation:ban", "moderation:chat_message:manage"};
	return {}; // no YouTube, a permissão da live já cobre o chat
}

bool Chat::temPermissao(const QString &p) const
{
	const Conta c = contas_.conta(p);
	if (c.renovacao.isEmpty())
		return false;
	// Contas conectadas antes do chat não guardaram as permissões: pedimos para entrar de novo.
	if (p == "twitch")
		return c.escopos.contains("user:read:chat");
	if (p == "kick")
		return c.escopos.contains("chat:write");
	return true;
}

Chat::Estado Chat::estado(const QString &p) const
{
	QMutexLocker l(&trava_);
	return ligacoes_.at(p).estado;
}

QString Chat::detalhe(const QString &p) const
{
	QMutexLocker l(&trava_);
	const Ligacao &g = ligacoes_.at(p);
	if (!g.detalhe.isEmpty())
		return g.detalhe;
	switch (g.estado) {
	case Estado::Conectado:
		return "Chat conectado.";
	case Estado::Conectando:
		return "Conectando ao chat…";
	case Estado::Esperando:
		return "Esperando a live começar.";
	case Estado::SemPermissao:
		return "Entre de novo na conta para liberar o chat.";
	case Estado::Erro:
		return "O chat caiu. Tentando de novo…";
	default:
		return "Chat desligado.";
	}
}

void Chat::mudar(const QString &p, Estado e, const QString &d)
{
	{
		QMutexLocker l(&trava_);
		Ligacao &g = ligacoes_[p];
		if (g.estado == e && g.detalhe == d)
			return;
		g.estado = e;
		g.detalhe = d;
	}
	QMetaObject::invokeMethod(ponte_, [this, p] { emit estadoMudou(p); }, Qt::QueuedConnection);
}

void Chat::entregar(const MensagemChat &m)
{
	QMetaObject::invokeMethod(
		ponte_,
		[this, m] {
			recentes_.append(m);
			if (recentes_.size() > GUARDAR)
				recentes_.removeFirst();
			// As próprias mensagens não tocam; numa enxurrada, no máximo um som a cada 0,8 s.
			const qint64 agora = QDateTime::currentMSecsSinceEpoch();
			if (som_ && !m.dono && agora - ultimoSom_ >= 800) {
				ultimoSom_ = agora;
				Som::tocarMensagem();
			}
			emit chegou(m);
		},
		Qt::QueuedConnection);
}

void Chat::entregarSumiu(const QString &p, const QString &id)
{
	QMetaObject::invokeMethod(ponte_, [this, p, id] { emit sumiu(p, id); }, Qt::QueuedConnection);
}

QList<MensagemChat> Chat::recentes() const
{
	return recentes_;
}

bool Chat::dormir(int ms)
{
	const int minha = geracao_;
	std::unique_lock l(esperaTrava_);
	espera_.wait_for(l, std::chrono::milliseconds(ms), [&] { return geracao_ != minha || acordarYoutube_; });
	return geracao_ == minha && ligado_;
}

void Chat::ligar()
{
	if (ligado_.exchange(true))
		return;
	const int minha = ++geracao_;
	for (const QString &p : plataformas())
		iniciar(p, minha);
}

void Chat::iniciar(const QString &p, int minha)
{
	if (!contas_.conectada(p)) {
		mudar(p, Estado::Desligado, "Conta não conectada.");
		return;
	}
	if (!temPermissao(p)) {
		mudar(p, Estado::SemPermissao);
		return;
	}
	if (p == "youtube" && !youtube_) {
		mudar(p, Estado::Desligado,
		      "Chat do YouTube desligado para poupar a cota da API. Ligue em Configurar › YouTube › Conta.");
		return;
	}
	mudar(p, Estado::Conectando);
	QMutexLocker l(&trava_);
	Ligacao &g = ligacoes_[p];
	g.linha = std::thread([this, p, minha] {
		if (geracao_ != minha)
			return;
		if (p == "twitch")
			rodarTwitch();
		else if (p == "youtube")
			rodarYoutube();
		else
			rodarKick();
	});
}

void Chat::pararYoutube()
{
	++geracaoYoutube_;
	acordarYoutube_ = true;
	espera_.notify_all();
	std::thread linha;
	{
		QMutexLocker l(&trava_);
		Ligacao &g = ligacoes_["youtube"];
		if (g.fluxo)
			g.fluxo->cancelar();
		linha = std::move(g.linha);
	}
	if (linha.joinable())
		linha.join();
	{
		QMutexLocker l(&trava_);
		ligacoes_["youtube"].fluxo.reset();
		chatYoutube_.clear();
	}
}

void Chat::desligar()
{
	if (!ligado_.exchange(false) && geracao_ == 0)
		return;
	++geracao_;
	espera_.notify_all();
	std::vector<std::thread> linhas;
	{
		QMutexLocker l(&trava_);
		for (auto it = ligacoes_.begin(); it != ligacoes_.end(); ++it) {
			if (it->second.socket)
				it->second.socket->fechar();
			if (it->second.fluxo)
				it->second.fluxo->cancelar();
			if (it->second.linha.joinable())
				linhas.push_back(std::move(it->second.linha));
		}
	}
	for (auto &t : linhas)
		t.join();
	QMutexLocker l(&trava_);
	for (auto it = ligacoes_.begin(); it != ligacoes_.end(); ++it) {
		it->second.socket.reset();
		it->second.fluxo.reset();
		if (it->second.estado != Estado::SemPermissao) {
			it->second.estado = Estado::Desligado;
			it->second.detalhe.clear();
		}
	}
	chatYoutube_.clear();
	l.unlock();
	for (const QString &p : plataformas())
		emit estadoMudou(p);
}

void Chat::liveComecou()
{
	acordarYoutube_ = true;
	espera_.notify_all();
}

// --------------------------------------------------------------- WebSocket

bool Chat::escutar(const std::shared_ptr<WebSocket> &s, int silencio, int limite,
		   const std::function<bool(const QByteArray &)> &tratar, const std::function<void()> &ocioso)
{
	// O WinHTTP não tem prazo para receber no WebSocket: uma thread vigia o silêncio da conexão.
	std::atomic<qint64> ultimo{agora()};
	std::atomic<bool> fim{false};
	std::thread vigia([&] {
		bool avisou = false;
		std::unique_lock l(esperaTrava_);
		while (!fim && ligado_) {
			espera_.wait_for(l, std::chrono::seconds(1));
			const qint64 parado = agora() - ultimo;
			if (parado > limite) {
				s->fechar();
				return;
			}
			if (parado > silencio && !avisou && ocioso) {
				avisou = true;
				l.unlock();
				ocioso();
				l.lock();
			} else if (parado <= silencio) {
				avisou = false;
			}
		}
		if (!ligado_)
			s->fechar();
	});
	QByteArray texto;
	bool seguir = true;
	while (seguir && s->receber(texto)) {
		ultimo = agora();
		seguir = tratar(texto);
	}
	fim = true;
	espera_.notify_all();
	vigia.join();
	return !seguir; // false = caiu; true = tratar() pediu para sair
}

// ------------------------------------------------------------------ Twitch

static MensagemChat lerTwitch(const QJsonObject &e)
{
	MensagemChat m;
	m.plataforma = "twitch";
	m.id = e["message_id"].toString();
	m.autor = e["chatter_user_name"].toString();
	m.autorId = e["chatter_user_id"].toString();
	m.cor = e["color"].toString();
	m.texto = e["message"].toObject()["text"].toString();
	m.quando = agora();
	for (const QJsonValue b : e["badges"].toArray()) {
		const QString s = b.toObject()["set_id"].toString();
		m.dono |= s == "broadcaster";
		m.moderador |= s == "moderator";
		m.apoiador |= s == "subscriber" || s == "founder";
	}
	if (const int bits = e["cheer"].toObject()["bits"].toInt(); bits > 0)
		m.destaque = QString("%1 bits").arg(bits);
	return m;
}

bool Chat::twitchSessao(QString &erro)
{
	const Conta c = contas_.conta("twitch");
	auto socket = std::make_shared<WebSocket>();
	{
		QMutexLocker l(&trava_);
		ligacoes_["twitch"].socket = socket;
	}
	if (!socket->abrir(QString(TWITCH_WS) + "?keepalive_timeout_seconds=30", erro))
		return false;
	int vigia = 30;
	bool inscrito = false;
	for (;;) {
		std::shared_ptr<WebSocket> trocar; // session_reconnect: endereço novo, já aberto
		const bool saiu = escutar(socket, 3600000, (vigia + 10) * 1000, [&](const QByteArray &texto) {
			const QJsonObject o = QJsonDocument::fromJson(texto).object();
			const QJsonObject meta = o["metadata"].toObject(), carga = o["payload"].toObject();
			const QString tipo = meta["message_type"].toString();
			if (tipo == "session_welcome") {
				const QJsonObject s = carga["session"].toObject();
				vigia = qMax(10, s["keepalive_timeout_seconds"].toInt(30));
				if (!inscrito) {
					// Tem de inscrever em até 10 s depois das boas-vindas.
					const QString sessao = s["id"].toString();
					for (const char *evento : {"channel.chat.message", "channel.chat.message_delete",
								   "channel.chat.clear_user_messages"}) {
						const QJsonObject corpo{
							{"type", evento},
							{"version", "1"},
							{"condition", QJsonObject{{"broadcaster_user_id", c.usuario}, {"user_id", c.usuario}}},
							{"transport", QJsonObject{{"method", "websocket"}, {"session_id", sessao}}}};
						QString e;
						const auto r = contas_.api("twitch", "POST", QString(TWITCH) + "eventsub/subscriptions", e,
									   compacto(corpo));
						if (!r.ok() && r.status != 409 && QString(evento) == "channel.chat.message") {
							erro = e;
							return false;
						}
					}
					inscrito = true;
				}
				mudar("twitch", Estado::Conectado);
			} else if (tipo == "session_reconnect") {
				// Abre o novo antes de largar o velho; as inscrições passam junto.
				auto novo = std::make_shared<WebSocket>();
				QString e;
				if (novo->abrir(carga["session"].toObject()["reconnect_url"].toString(), e)) {
					trocar = novo;
					return false;
				}
			} else if (tipo == "notification") {
				const QString assunto = meta["subscription_type"].toString();
				const QJsonObject e = carga["event"].toObject();
				if (assunto == "channel.chat.message")
					entregar(lerTwitch(e));
				else if (assunto == "channel.chat.message_delete")
					entregarSumiu("twitch", e["message_id"].toString());
				else if (assunto == "channel.chat.clear_user_messages") {
					const QString alvo = e["target_user_id"].toString();
					QMetaObject::invokeMethod(ponte_, [this, alvo] { emit limpou("twitch", alvo); },
								  Qt::QueuedConnection);
				}
			} else if (tipo == "revocation") {
				erro = "A Twitch cancelou o acesso ao chat. Entre de novo na conta.";
				return false;
			}
			return true;
		}, {});
		(void)saiu;
		if (!trocar) {
			socket->fechar();
			if (erro.isEmpty() && ligado_)
				erro = "A conexão com o chat da Twitch caiu.";
			return false;
		}
		{
			QMutexLocker l(&trava_);
			ligacoes_["twitch"].socket = trocar;
		}
		socket->fechar();
		socket = trocar;
	}
}

void Chat::rodarTwitch()
{
	const int minha = geracao_;
	int pausa = 2000;
	while (ligado_ && geracao_ == minha) {
		mudar("twitch", Estado::Conectando);
		QString erro;
		const qint64 inicio = agora();
		twitchSessao(erro);
		if (!ligado_ || geracao_ != minha)
			break;
		if (agora() - inicio > 60000)
			pausa = 2000; // ficou um tempo no ar: volta a tentar rápido
		mudar("twitch", Estado::Erro, erro.isEmpty() ? QString() : erro + " Tentando de novo…");
		if (!dormir(pausa))
			break;
		pausa = qMin(pausa * 2, 60000);
	}
}

// ----------------------------------------------------------------- YouTube

static MensagemChat lerYoutube(const QJsonObject &item)
{
	const QJsonObject s = item["snippet"].toObject(), a = item["authorDetails"].toObject();
	MensagemChat m;
	m.plataforma = "youtube";
	m.id = item["id"].toString();
	m.autor = a["displayName"].toString();
	m.autorId = a["channelId"].toString();
	m.dono = a["isChatOwner"].toBool();
	m.moderador = a["isChatModerator"].toBool();
	m.apoiador = a["isChatSponsor"].toBool();
	m.texto = s["displayMessage"].toString();
	m.quando = QDateTime::fromString(s["publishedAt"].toString(), Qt::ISODateWithMs).toMSecsSinceEpoch();
	const QString tipo = s["type"].toString();
	if (tipo == "superChatEvent") {
		const QJsonObject d = s["superChatDetails"].toObject();
		m.destaque = d["amountDisplayString"].toString();
		m.texto = d["userComment"].toString();
	} else if (tipo == "superStickerEvent") {
		m.destaque = s["superStickerDetails"].toObject()["amountDisplayString"].toString();
		m.texto = "(figurinha)";
	}
	return m;
}

void Chat::youtubeItem(const QJsonObject &item, bool historico)
{
	const QJsonObject s = item["snippet"].toObject();
	const QString tipo = s["type"].toString();
	if (tipo == "messageDeletedEvent") {
		entregarSumiu("youtube", s["messageDeletedDetails"].toObject()["deletedMessageId"].toString());
	} else if (tipo == "tombstone") {
		entregarSumiu("youtube", item["id"].toString()); // a mensagem apagada vira "tombstone" com o mesmo id
	} else if (tipo == "userBannedEvent") {
		const QString alvo = s["userBannedDetails"].toObject()["bannedUserDetails"].toObject()["channelId"].toString();
		QMetaObject::invokeMethod(ponte_, [this, alvo] { emit limpou("youtube", alvo); }, Qt::QueuedConnection);
	} else if (tipo == "textMessageEvent" || tipo == "superChatEvent" || tipo == "superStickerEvent") {
		(void)historico;
		entregar(lerYoutube(item));
	}
}

// Leitura contínua (liveChatMessages.streamList): o corpo é um vetor JSON que chega aos pedaços,
// um objeto por lote de mensagens. O servidor fecha em uns 10 s; cada abertura custa 5 da cota.
bool Chat::youtubeLer(const QString &chatId, QString &pagina, bool &primeira, QString &erro)
{
	QString recusado;
	for (int vez = 0; vez < 2; vez++) {
		const QString token = contas_.tokenValido("youtube", recusado, erro);
		if (token.isEmpty())
			return false;
		QString url = QString(YT) + "liveChat/messages/stream?part=snippet,authorDetails&maxResults=200&liveChatId=" +
			      enc(chatId);
		if (!pagina.isEmpty())
			url += "&pageToken=" + enc(pagina);
		auto fluxo = std::make_shared<Http::Fluxo>();
		{
			QMutexLocker l(&trava_);
			ligacoes_["youtube"].fluxo = fluxo;
		}
		if (!ligado_)
			return false;
		// Separa os objetos do vetor contando chaves, fora de textos.
		QByteArray atual;
		int nivel = 0;
		bool emTexto = false, escape = false;
		bool fim = false;
		QByteArray erroCorpo;
		const int status = fluxo->pedir(
			url, {{"Authorization", "Bearer " + token}, {"Accept", "application/json"}},
			[&](const QByteArray &parte) {
				for (const char ch : parte) {
					if (nivel > 0)
						atual += ch;
					if (emTexto) {
						if (escape)
							escape = false;
						else if (ch == '\\')
							escape = true;
						else if (ch == '"')
							emTexto = false;
						continue;
					}
					if (ch == '"' && nivel > 0) {
						emTexto = true;
					} else if (ch == '{') {
						if (nivel++ == 0)
							atual = "{";
					} else if (ch == '}' && nivel > 0 && --nivel == 0) {
						const QJsonObject o = QJsonDocument::fromJson(atual).object();
						const QJsonArray itens = o["items"].toArray();
						for (qsizetype i = primeira ? qMax<qsizetype>(0, itens.size() - 10) : 0; i < itens.size(); i++)
							youtubeItem(itens[i].toObject(), primeira);
						primeira = false;
						if (const QString p = o["nextPageToken"].toString(); !p.isEmpty())
							pagina = p;
						if (!o["offlineAt"].toString().isEmpty())
							fim = true;
						atual.clear();
					}
				}
				return !fim && ligado_.load();
			},
			&erroCorpo);
		if (status == 401) {
			recusado = token;
			continue;
		}
		if (status >= 200 && status < 300)
			return !fim;
		Http::Resposta r;
		r.status = status;
		r.corpo = erroCorpo;
		const QString motivo = r.json()["error"].toObject()["errors"].toArray().first().toObject()["reason"].toString();
		if (motivo == "liveChatEnded" || motivo == "liveChatNotFound" || motivo == "liveChatDisabled" || status == 404) {
			erro.clear();
			return false; // a live acabou: volta a esperar a próxima
		}
		erro = motivo == "quotaExceeded" ? QString("A cota diária da API do YouTube acabou. Ela volta amanhã.")
		       : status		 ? QString("O YouTube recusou a leitura do chat (código %1).").arg(status)
					 : QString("Sem resposta do YouTube.");
		return false;
	}
	erro = "A conexão com o YouTube não é mais aceita. Conecte a conta de novo.";
	return false;
}

void Chat::rodarYoutube()
{
	const int minha = geracao_;
	const int minhaYt = geracaoYoutube_;
	const int INTERVALO = 10000; // mais rápido que isso o YouTube recusa e gasta cota à toa
	const auto vivo = [&] { return ligado_ && geracao_ == minha && geracaoYoutube_ == minhaYt; };
	while (vivo()) {
		QString erro;
		QString chatId;
		acordarYoutube_ = false;
		const auto r = contas_.api("youtube", "GET",
					   QString(YT) + "liveBroadcasts?part=snippet&broadcastStatus=active&broadcastType=all&maxResults=5",
					   erro);
		for (const QJsonValue v : r.json()["items"].toArray()) {
			chatId = v.toObject()["snippet"].toObject()["liveChatId"].toString();
			if (!chatId.isEmpty())
				break;
		}
		if (chatId.isEmpty()) {
			mudar("youtube", erro.isEmpty() ? Estado::Esperando : Estado::Erro,
			      erro.isEmpty() ? "Sem live no ar no YouTube. O chat conecta quando ela começar." : erro);
			// Procurar custa 1 da cota: sem live, olha a cada 5 minutos; a live do OnALL OBS começando acorda na hora.
			if (!dormir(erro.isEmpty() ? 300000 : 120000))
				break;
			continue;
		}
		{
			QMutexLocker l(&trava_);
			chatYoutube_ = chatId;
		}
		mudar("youtube", Estado::Conectado);
		QString pagina;
		bool primeira = true;
		int falhas = 0;
		while (vivo()) {
			const qint64 inicio = agora();
			if (youtubeLer(chatId, pagina, primeira, erro)) {
				falhas = 0;
				mudar("youtube", Estado::Conectado);
			} else if (erro.isEmpty()) {
				break; // live acabou
			} else {
				mudar("youtube", Estado::Erro, erro + " Tentando de novo…");
				if (!dormir(erro.contains("cota") ? 600000 : qMin(60000, 5000 << qMin(falhas++, 4))))
					return;
				continue;
			}
			if (!dormir(int(qMax<qint64>(0, INTERVALO - (agora() - inicio)))))
				return;
		}
		QMutexLocker l(&trava_);
		chatYoutube_.clear();
	}
}

// -------------------------------------------------------------------- Kick

// A leitura do chat do Kick não tem API oficial (só webhooks, que exigem um servidor na internet).
// Usamos o mesmo canal público que o site do Kick usa; o envio e a moderação são pela API oficial.
static const char *KICK_SITE = "https://kick.com/api/v2/channels/";
static const char *KICK_TEMPO_REAL = "https://web.kick.com/api/v1/realtime/channels/";
static const char *KICK_CHAVE_PADRAO = "34bf7a0ff419a2a775b9";

static MensagemChat lerKick(const QJsonObject &d)
{
	MensagemChat m;
	m.plataforma = "kick";
	m.id = d["id"].toString();
	const QJsonObject s = d["sender"].toObject(), ident = s["identity"].toObject();
	m.autor = s["username"].toString();
	m.autorId = QString::number(s["id"].toInteger());
	m.cor = ident["color"].toString();
	// Emotes chegam como [emote:ID:nome]: mostra só o nome.
	static const QRegularExpression emote(QStringLiteral("\\[emote:\\d+:([^\\]]+)\\]"));
	m.texto = d["content"].toString().replace(emote, "\\1");
	m.quando = agora();
	for (const QJsonValue b : ident["badges"].toArray()) {
		const QString t = b.toObject()["type"].toString();
		m.dono |= t == "broadcaster";
		m.moderador |= t == "moderator";
		m.apoiador |= t == "subscriber" || t == "founder" || t == "og";
	}
	return m;
}

bool Chat::kickSessao(QString &erro)
{
	QString sala, chave;
	{
		QMutexLocker l(&trava_);
		sala = salaKick_;
		chave = chaveKick_;
	}
	if (sala.isEmpty()) {
		// O id da sala do chat não vem na API oficial: pega o apelido do canal nela e pergunta ao site.
		const auto c = contas_.api("kick", "GET", QString(KICK) + "channels", erro);
		const QString apelido = c.json()["data"].toArray().first().toObject()["slug"].toString();
		if (apelido.isEmpty()) {
			if (erro.isEmpty())
				erro = "O Kick não informou o canal desta conta.";
			return false;
		}
		const auto r = Http::pedir("GET", KICK_SITE + enc(apelido), {{"Accept", "application/json"}});
		const QJsonObject canal = r.json();
		sala = QString::number(canal["chatroom"].toObject()["id"].toInteger());
		if (!r.ok() || sala == "0") {
			erro = r.status == 403 ? "O site do Kick bloqueou a busca do chat. Tentando de novo…"
					       : "Não achei a sala de chat do canal no Kick.";
			return false;
		}
		// A chave do canal público muda de vez em quando: pergunta a atual ao site.
		const QByteArray pedido = R"({"client":{"id":"onall","type":"web"},"capabilities":{"accepted_providers":[{"provider":"pusher"}]}})";
		const auto k = Http::pedir("POST", KICK_TEMPO_REAL + QString::number(canal["id"].toInteger()) + "/chat/connection",
					   {{"Content-Type", "application/json"}, {"Accept", "application/json"}}, pedido);
		for (const QJsonValue v : k.json()["data"].toObject()["connections"].toArray())
			if (v.toObject()["provider"].toString() == "pusher")
				chave = v.toObject()["credentials"].toObject()["app_key"].toString();
		if (chave.isEmpty())
			chave = KICK_CHAVE_PADRAO;
		QMutexLocker l(&trava_);
		salaKick_ = sala;
		chaveKick_ = chave;
	}
	auto socket = std::make_shared<WebSocket>();
	{
		QMutexLocker l(&trava_);
		ligacoes_["kick"].socket = socket;
	}
	if (!socket->abrir("wss://ws-us2.pusher.com/app/" + chave + "?protocol=7&client=js&version=8.4.0&flash=false", erro))
		return false;
	escutar(
		socket, 60000, 150000,
		[&](const QByteArray &texto) {
			const QJsonObject o = QJsonDocument::fromJson(texto).object();
			const QString evento = o["event"].toString();
			// "data" vem como texto JSON dentro do JSON.
			const QJsonObject d = o["data"].isString() ? QJsonDocument::fromJson(o["data"].toString().toUtf8()).object()
								  : o["data"].toObject();
			if (evento == "pusher:connection_established") {
				socket->enviar(compacto({{"event", "pusher:subscribe"},
							 {"data", QJsonObject{{"auth", ""}, {"channel", "chatrooms." + sala + ".v2"}}}}));
			} else if (evento == "pusher_internal:subscription_succeeded") {
				mudar("kick", Estado::Conectado);
			} else if (evento == "pusher:ping") {
				socket->enviar(R"({"event":"pusher:pong","data":{}})");
			} else if (evento == "pusher:error") {
				const int codigo = d["code"].toInt();
				erro = QString("O chat do Kick recusou a conexão (%1).").arg(codigo);
				if (codigo == 4001) {
					QMutexLocker l(&trava_);
					chaveKick_.clear(); // chave velha: busca de novo na próxima tentativa
					salaKick_.clear();
				}
				return false;
			} else if (evento == "App\\Events\\ChatMessageEvent") {
				entregar(lerKick(d));
			} else if (evento == "App\\Events\\MessageDeletedEvent") {
				entregarSumiu("kick", d["message"].toObject()["id"].toString());
			} else if (evento == "App\\Events\\UserBannedEvent") {
				const QString alvo = QString::number(d["user"].toObject()["id"].toInteger());
				QMetaObject::invokeMethod(ponte_, [this, alvo] { emit limpou("kick", alvo); }, Qt::QueuedConnection);
			}
			return true;
		},
		[socket] { socket->enviar(R"({"event":"pusher:ping","data":{}})"); });
	socket->fechar();
	if (erro.isEmpty() && ligado_)
		erro = "A conexão com o chat do Kick caiu.";
	return false;
}

void Chat::rodarKick()
{
	const int minha = geracao_;
	int pausa = 2000;
	while (ligado_ && geracao_ == minha) {
		mudar("kick", Estado::Conectando);
		QString erro;
		const qint64 inicio = agora();
		kickSessao(erro);
		if (!ligado_ || geracao_ != minha)
			break;
		if (agora() - inicio > 60000)
			pausa = 2000;
		mudar("kick", Estado::Erro, erro.isEmpty() ? QString() : erro + " Tentando de novo…");
		if (!dormir(pausa))
			break;
		pausa = qMin(pausa * 2, 60000);
	}
}

// ------------------------------------------------------------------- ações

void Chat::em(const QString &p, std::function<QString()> tarefa)
{
	QPointer<QObject> ponte = ponte_;
	QThreadPool::globalInstance()->start([this, p, tarefa, ponte] {
		const QString erro = tarefa();
		if (!erro.isEmpty())
			QMetaObject::invokeMethod(
				ponte_,
				[this, p, erro] { emit aviso(Plataformas::porId(p).nome + ": " + erro); },
				Qt::QueuedConnection);
	});
}

void Chat::enviar(const QString &texto, const QStringList &para)
{
	for (const QString &p : para) {
		em(p, [this, p, texto]() -> QString {
			const Conta c = contas_.conta(p);
			QString erro;
			if (p == "twitch") {
				const auto r = contas_.api("twitch", "POST", QString(TWITCH) + "chat/messages", erro,
							   compacto({{"broadcaster_id", c.usuario}, {"sender_id", c.usuario},
								     {"message", texto}}));
				const QJsonObject d = r.json()["data"].toArray().first().toObject();
				if (r.ok() && !d["is_sent"].toBool(true))
					return "a mensagem não foi enviada (" +
					       d["drop_reason"].toObject()["message"].toString("recusada pela Twitch") + ").";
			} else if (p == "youtube") {
				QString chatId;
				{
					QMutexLocker l(&trava_);
					chatId = chatYoutube_;
				}
				if (chatId.isEmpty())
					return "não há live no ar para mandar a mensagem.";
				contas_.api("youtube", "POST", QString(YT) + "liveChat/messages?part=snippet", erro,
					    compacto({{"snippet", QJsonObject{{"liveChatId", chatId},
									      {"type", "textMessageEvent"},
									      {"textMessageDetails",
									       QJsonObject{{"messageText", texto}}}}}}));
			} else if (p == "kick") {
				contas_.api("kick", "POST", QString(KICK) + "chat", erro,
					    compacto({{"type", "user"},
						      {"broadcaster_user_id", c.usuario.toLongLong()},
						      {"content", texto}}));
			}
			return erro;
		});
	}
}

bool Chat::podeModerar(const MensagemChat &m) const
{
	if (m.dono || m.autorId.isEmpty())
		return false;
	return temPermissao(m.plataforma) && contas_.conta(m.plataforma).usuario != m.autorId;
}

void Chat::apagar(const MensagemChat &m)
{
	em(m.plataforma, [this, m]() -> QString {
		const Conta c = contas_.conta(m.plataforma);
		QString erro;
		Http::Resposta r;
		if (m.plataforma == "twitch")
			r = contas_.api("twitch", "DELETE",
					QString(TWITCH) + "moderation/chat?broadcaster_id=" + c.usuario + "&moderator_id=" + c.usuario +
						"&message_id=" + enc(m.id),
					erro);
		else if (m.plataforma == "youtube")
			r = contas_.api("youtube", "DELETE", QString(YT) + "liveChat/messages?id=" + enc(m.id), erro);
		else
			r = contas_.api("kick", "DELETE", QString(KICK) + "chat/" + enc(m.id), erro);
		if (r.ok())
			entregarSumiu(m.plataforma, m.id);
		return erro;
	});
}

void Chat::silenciar(const MensagemChat &m, int segundos)
{
	em(m.plataforma, [this, m, segundos]() -> QString {
		const Conta c = contas_.conta(m.plataforma);
		QString erro;
		Http::Resposta r;
		if (m.plataforma == "twitch") {
			QJsonObject d{{"user_id", m.autorId}};
			if (segundos > 0)
				d["duration"] = segundos;
			r = contas_.api("twitch", "POST",
					QString(TWITCH) + "moderation/bans?broadcaster_id=" + c.usuario + "&moderator_id=" + c.usuario,
					erro, compacto({{"data", d}}));
		} else if (m.plataforma == "youtube") {
			QString chatId;
			{
				QMutexLocker l(&trava_);
				chatId = chatYoutube_;
			}
			QJsonObject s{{"liveChatId", chatId},
				      {"type", segundos > 0 ? "temporary" : "permanent"},
				      {"bannedUserDetails", QJsonObject{{"channelId", m.autorId}}}};
			if (segundos > 0)
				s["banDurationSeconds"] = segundos;
			r = contas_.api("youtube", "POST", QString(YT) + "liveChat/bans?part=snippet", erro, compacto({{"snippet", s}}));
		} else {
			QJsonObject b{{"broadcaster_user_id", c.usuario.toLongLong()}, {"user_id", m.autorId.toLongLong()}};
			if (segundos > 0)
				b["duration"] = qMax(1, segundos / 60); // o Kick conta em minutos
			r = contas_.api("kick", "POST", QString(KICK) + "moderation/bans", erro, compacto(b));
		}
		if (r.ok())
			QMetaObject::invokeMethod(ponte_, [this, m] { emit limpou(m.plataforma, m.autorId); }, Qt::QueuedConnection);
		return erro;
	});
}
