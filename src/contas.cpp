#include <QRegularExpression>
#include "contas.hpp"
#include "chat.hpp"

#include "plataformas.hpp"

#include <obs-module.h>

#include <QCryptographicHash>
#include <QDateTime>
#include <QDesktopServices>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QRandomGenerator>
#include <QTcpServer>
#include <QTcpSocket>
#include <QThread>
#include <QTimer>
#include <QUrl>
#include <QUrlQuery>

static const int PORTA = 17563;
static const char *YT = "https://www.googleapis.com/youtube/v3/";
static const char *KICK = "https://api.kick.com/public/";
static const char *TWITCH = "https://api.twitch.tv/helix/";

static QByteArray aleatorio(int bytes)
{
	QByteArray b(bytes, Qt::Uninitialized);
	for (char &c : b)
		c = (char)QRandomGenerator::system()->bounded(256);
	return b.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
}

static QString enc(const QString &s)
{
	return QString::fromLatin1(QUrl::toPercentEncoding(s));
}

static QByteArray compacto(const QJsonObject &o)
{
	return QJsonDocument(o).toJson(QJsonDocument::Compact);
}

static QString enderecoDeToken(const QString &p)
{
	if (p == "twitch")
		return "https://id.twitch.tv/oauth2/token";
	return p == "kick" ? "https://id.kick.com/oauth/token" : "https://oauth2.googleapis.com/token";
}

// Mensagem da plataforma, traduzida quando o motivo é conhecido.
static QString explicar(const QString &plataforma, const Http::Resposta &r)
{
	const QString nome = Plataformas::porId(plataforma).nome;
	if (!r.status)
		return "Não consegui falar com a plataforma " + nome + ". Confira a internet.";
	const QJsonObject o = r.json();
	QString msg = o["message"].toString(), motivo;
	if (o["error"].isObject()) {
		const QJsonObject e = o["error"].toObject();
		msg = e["message"].toString();
		motivo = e["errors"].toArray().first().toObject()["reason"].toString();
	} else if (msg.isEmpty()) {
		msg = o["error_description"].toString(o["error"].toString());
	}
	if (motivo == "quotaExceeded")
		return "A cota diária da API do YouTube acabou. Ela volta amanhã.";
	if (motivo == "liveStreamingNotEnabled")
		return "Sua conta do YouTube ainda não pode fazer lives. Ative as transmissões ao vivo no YouTube; "
		       "a liberação pode levar 24 horas.";
	if (motivo == "accessNotConfigured")
		return "Ative a \"YouTube Data API v3\" no seu projeto do Google Cloud.";
	if (msg.contains("140 character"))
		return "O título passou de 140 caracteres, o limite da Twitch.";
	if (r.status == 401)
		return "A conexão com " + nome + " não é mais aceita. Conecte a conta de novo.";
	if (r.status == 403)
		return nome + " não autorizou esta ação." + (msg.isEmpty() ? QString() : " Resposta: " + msg);
	if (r.status == 429)
		return nome + " pediu para esperar um pouco antes de tentar de novo.";
	if (r.status >= 500)
		return nome + " está com problema agora (erro " + QString::number(r.status) + "). Tente de novo em instantes.";
	return nome + " recusou o pedido" + (msg.isEmpty() ? QString(" (erro %1).").arg(r.status) : ": " + msg);
}

Contas::Contas(QObject *pai) : QObject(pai), contas_(Config::carregarContas()), limite_(new QTimer(this)), ponte_(new QObject)
{
	embutidos_ = Config::carregarApps();
	pool_.setMaxThreadCount(6);
	limite_->setSingleShot(true);
	limite_->setInterval(5 * 60 * 1000);
}

Contas::~Contas()
{
	saindo_ = true;
	tentativa_++;
	pool_.waitForDone();
	delete ponte_; // descarta respostas que ainda estavam na fila
}

template<typename R> void Contas::emFundo(QObject *dono, std::function<R()> tarefa, std::function<void(R)> cb)
{
	QPointer<QObject> vivo(dono);
	pool_.start([this, vivo, tarefa, cb] {
		R r = tarefa();
		QMetaObject::invokeMethod(
			ponte_,
			[vivo, cb, r] {
				if (vivo)
					cb(r);
			},
			Qt::QueuedConnection);
	});
}

bool Contas::suporta(const QString &p)
{
	return p == "twitch" || p == "youtube" || p == "kick";
}

bool Contas::pedeSegredo(const QString &p)
{
	return p != "twitch";
}

QString Contas::enderecoDeRetorno(const QString &p)
{
	return QString(p == "youtube" ? "http://127.0.0.1:%1" : "http://localhost:%1/callback").arg(PORTA);
}

Conta Contas::conta(const QString &p) const
{
	QMutexLocker l(&trava_);
	return contas_.value(p);
}

Conta Contas::app(const QString &p) const
{
	const Conta minha = conta(p);
	const bool completa = !minha.clientId.isEmpty() && (!pedeSegredo(p) || !minha.segredo.isEmpty());
	return completa ? minha : embutidos_.value(p);
}

bool Contas::conectada(const QString &p) const
{
	return !conta(p).renovacao.isEmpty();
}

void Contas::guardar(const QString &p, const Conta &c)
{
	{
		QMutexLocker l(&trava_);
		contas_[p] = c;
		if (!Config::salvarContas(contas_))
			blog(LOG_ERROR, "[OnALL] não foi possível salvar as contas");
	}
	QMetaObject::invokeMethod(this, [this, p] { emit mudou(p); }, Qt::QueuedConnection);
}

// ------------------------------------------------------------------- login

void Contas::abrirNavegador(const QString &url)
{
	if (Http::portaDeTeste())
		pool_.start([url] { Http::pedir("GET", url, {}, {}, true); });
	else
		QDesktopServices::openUrl(QUrl(url));
}

void Contas::cancelar()
{
	tentativa_++;
	fecharRetorno();
}

void Contas::fecharRetorno()
{
	limite_->stop();
	limite_->disconnect();
	for (QTcpServer *s : retorno_) {
		s->close();
		s->deleteLater();
	}
	retorno_.clear();
}

void Contas::conectar(const QString &p, const QString &clientId, const QString &segredo)
{
	cancelar();
	Conta c;
	// Copiado do site, o texto pode vir quebrado em duas linhas; ID e chave nunca têm espaços.
	static const QRegularExpression espacos(QStringLiteral("\\s+"));
	c.clientId = QString(clientId).remove(espacos);
	c.segredo = QString(segredo).remove(espacos);
	const int vez = tentativa_;
	if (p != "twitch") {
		esperarRetorno(p, c);
		return;
	}

	emit andamento(p, "Falando com a Twitch…");
	emFundo<Http::Resposta>(
		this,
		[c] {
			return Http::pedir("POST", "https://id.twitch.tv/oauth2/device",
					   {{"Content-Type", "application/x-www-form-urlencoded"}},
					   Http::formulario({{"client_id", c.clientId},
							     {"scopes", "channel:manage:broadcast channel:read:stream_key " + Chat::escopos("twitch").join(' ')}}));
		},
		[this, c, vez, p](Http::Resposta r) {
			if (vez != tentativa_)
				return;
			const QJsonObject o = r.json();
			const QString pagina = o["verification_uri"].toString();
			const QUrl u(pagina);
			if (!r.ok() || !(u.scheme() == "https" && (u.host() == "twitch.tv" || u.host().endsWith(".twitch.tv")))) {
				emit falhou(p, r.status == 400 || r.status == 403
						       ? QString("A Twitch não aceitou o Client ID. Confira se o app foi criado "
								 "com o tipo de cliente Público.")
						       : explicar(p, r));
				return;
			}
			emit andamento(p, "Autorize no navegador. O código é " + o["user_code"].toString() + ".");
			abrirNavegador(pagina);
			Conta pendente = c;
			pendente.acesso = o["device_code"].toString(); // guarda o código enquanto espera
			pendente.vence = QDateTime::currentSecsSinceEpoch() + qBound(60, o["expires_in"].toInt(1800), 1800);
			const int intervalo = qBound(1, o["interval"].toInt(5), 30);
			emFundo<QString>(
				this,
				[this, pendente, vez, intervalo, p]() -> QString {
					while (QDateTime::currentSecsSinceEpoch() < pendente.vence) {
						for (int i = 0; i < intervalo * 5; i++) {
							if (vez != tentativa_ || saindo_)
								return {};
							QThread::msleep(200);
						}
						const auto t = Http::pedir(
							"POST", enderecoDeToken(p),
							{{"Content-Type", "application/x-www-form-urlencoded"}},
							Http::formulario(
								{{"client_id", pendente.clientId},
								 {"scopes", "channel:manage:broadcast channel:read:stream_key " + Chat::escopos("twitch").join(' ')},
								 {"device_code", pendente.acesso},
								 {"grant_type", "urn:ietf:params:oauth:grant-type:device_code"}}));
						if (t.ok())
							return vez == tentativa_ ? concluirLogin(p, pendente, t) : QString();
						const QString m = t.json()["message"].toString();
						if (t.status && m != "authorization_pending" && m != "slow_down")
							return "A autorização na Twitch não foi concluída. Tente de novo.";
					}
					return "O código da Twitch venceu. Clique em Conectar de novo.";
				},
				[this, vez, p](QString erro) {
					if (vez == tentativa_ && !erro.isEmpty())
						emit falhou(p, erro);
				});
		});
}

// Kick e YouTube devolvem a autorização para este PC, num endereço que só ele acessa.
void Contas::esperarRetorno(const QString &p, const Conta &c)
{
	const QString estado = QString::fromLatin1(aleatorio(24));
	const QString verificador = QString::fromLatin1(aleatorio(48));
	const QString desafio = QString::fromLatin1(
		QCryptographicHash::hash(verificador.toLatin1(), QCryptographicHash::Sha256)
			.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
	const QString volta = enderecoDeRetorno(p);
	const int vez = tentativa_;

	for (const QHostAddress &onde : {QHostAddress(QHostAddress::LocalHost), QHostAddress(QHostAddress::LocalHostIPv6)}) {
		auto *s = new QTcpServer(this);
		if (!s->listen(onde, PORTA)) {
			delete s;
			continue;
		}
		retorno_.append(s);
		connect(s, &QTcpServer::newConnection, this, [this, s, p, c, estado, verificador, volta, vez] {
			while (QTcpSocket *k = s->nextPendingConnection()) {
				connect(k, &QTcpSocket::disconnected, k, &QObject::deleteLater);
				connect(k, &QTcpSocket::readyRead, this, [this, k, p, c, estado, verificador, volta, vez] {
					if (!k->canReadLine()) {
						if (k->bytesAvailable() > 16384)
							k->abort();
						return;
					}
					const QList<QByteArray> linha = k->readLine(16384).split(' ');
					k->readAll();
					const QUrlQuery q(QUrl::fromEncoded(linha.value(1)).query(QUrl::FullyEncoded));
					const QString codigo = q.queryItemValue("code", QUrl::FullyDecoded);
					const bool nosso = q.queryItemValue("state", QUrl::FullyDecoded) == estado;
					const bool certo = nosso && !codigo.isEmpty();
					const QByteArray pagina =
						QString("<!doctype html><html lang='pt-BR'><meta charset='utf-8'><title>OnALL OBS</title>"
							"<body style='font-family:Segoe UI,sans-serif;background:#15171f;color:#fff;"
							"display:grid;place-items:center;height:95vh;font-size:20px'><p>%1</p></body></html>")
							.arg(certo ? "Autorização recebida. Pode fechar esta aba e voltar ao OBS."
								   : "A conta não foi autorizada. Volte ao OBS e tente de novo.")
							.toUtf8();
					k->write("HTTP/1.1 200 OK\r\nContent-Type: text/html; charset=utf-8\r\n"
						 "Connection: close\r\nContent-Length: " +
						 QByteArray::number(pagina.size()) + "\r\n\r\n" + pagina);
					k->disconnectFromHost();
					if (!nosso || vez != tentativa_) // favicon e pedidos de outros sites
						return;
					fecharRetorno();
					if (!certo) {
						emit falhou(p, "A autorização foi recusada no navegador.");
						return;
					}
					emit andamento(p, "Concluindo…");
					emFundo<QString>(
						this,
						[this, p, c, codigo, verificador, volta, vez]() -> QString {
							QList<QPair<QString, QString>> campos = {
								{"grant_type", "authorization_code"},
								{"code", codigo},
								{"client_id", c.clientId},
								{"redirect_uri", volta},
								{"code_verifier", verificador}};
							if (!c.segredo.isEmpty())
								campos.append({"client_secret", c.segredo});
							const auto r = Http::pedir(
								"POST", enderecoDeToken(p),
								{{"Content-Type", "application/x-www-form-urlencoded"}},
								Http::formulario(campos));
							if (vez != tentativa_)
								return {};
							if (!r.ok())
								return r.status == 400 || r.status == 401
									       ? QString("O Client ID ou o Client Secret não confere.")
									       : explicar(p, r);
							return concluirLogin(p, c, r);
						},
						[this, vez, p](QString erro) {
							if (vez == tentativa_ && !erro.isEmpty())
								emit falhou(p, erro);
						});
				});
			}
		});
	}
	if (retorno_.isEmpty()) {
		emit falhou(p, QString("A porta %1 está ocupada por outro programa.").arg(PORTA));
		return;
	}
	connect(limite_, &QTimer::timeout, this, [this, p] {
		cancelar();
		emit falhou(p, "O tempo para autorizar acabou. Clique em Conectar de novo.");
	});
	limite_->start();

	const QString escopos = p == "kick" ? "user:read channel:read channel:write streamkey:read " + Chat::escopos("kick").join(' ')
					    : "https://www.googleapis.com/auth/youtube";
	emit andamento(p, "Autorize no navegador que acabou de abrir.");
	abrirNavegador((p == "kick" ? QString("https://id.kick.com/oauth/authorize")
				    : QString("https://accounts.google.com/o/oauth2/v2/auth")) +
		       "?response_type=code&client_id=" + enc(c.clientId) + "&redirect_uri=" + enc(volta) + "&scope=" + enc(escopos) +
		       "&state=" + enc(estado) + "&code_challenge=" + enc(desafio) + "&code_challenge_method=S256");
}

static void receberTokens(Conta &c, const QJsonObject &o)
{
	c.acesso = o["access_token"].toString();
	if (const QString r = o["refresh_token"].toString(); !r.isEmpty())
		c.renovacao = r; // o Google só manda na primeira vez
	// Twitch manda uma lista; Google e Kick, um texto separado por espaços. Na renovação pode faltar.
	const QJsonValue e = o["scope"];
	const QStringList escopos = e.isArray() ? e.toVariant().toStringList() : e.toString().split(' ', Qt::SkipEmptyParts);
	if (!escopos.isEmpty())
		c.escopos = escopos;
	// O Kick não documenta se o número vem como texto.
	c.vence = QDateTime::currentSecsSinceEpoch() + qMax(60, o["expires_in"].toVariant().toInt());
}

QString Contas::concluirLogin(const QString &p, Conta c, const Http::Resposta &r)
{
	receberTokens(c, r.json());
	if (c.acesso.isEmpty() || c.renovacao.isEmpty())
		return "A plataforma não devolveu a autorização completa. Tente de novo.";

	Http::Cabecalhos cab = {{"Authorization", "Bearer " + c.acesso}};
	QString url = QString(TWITCH) + "users";
	if (p == "twitch")
		cab.append({"Client-Id", c.clientId});
	else if (p == "kick")
		url = QString(KICK) + "v1/users";
	else
		url = QString(YT) + "channels?part=snippet&mine=true";
	const auto u = Http::pedir("GET", url, cab);
	if (!u.ok())
		return explicar(p, u);
	if (p == "youtube") {
		const QJsonObject i = u.json()["items"].toArray().first().toObject();
		c.usuario = i["id"].toString();
		c.nome = i["snippet"].toObject()["title"].toString();
		if (c.usuario.isEmpty())
			return "Esta conta do Google não tem um canal no YouTube.";
	} else {
		const QJsonObject i = u.json()["data"].toArray().first().toObject();
		c.usuario = p == "twitch" ? i["id"].toString() : QString::number(i["user_id"].toInteger());
		c.nome = p == "twitch" ? i["display_name"].toString() : i["name"].toString();
		c.login = p == "twitch" ? i["login"].toString() : i["name"].toString().toLower();
	}
	guardar(p, c);
	blog(LOG_INFO, "[OnALL] conta %s conectada", p.toUtf8().constData());
	return {};
}

void Contas::desconectar(const QString &p)
{
	cancelar();
	Conta c = conta(p);
	const QString token = c.renovacao, acesso = c.acesso, cliente = c.clientId;
	c.acesso.clear();
	c.renovacao.clear();
	c.nome.clear();
	c.usuario.clear();
	c.login.clear();
	c.escopos.clear();
	guardar(p, c); // Client ID e segredo ficam para reconectar sem digitar
	if (token.isEmpty())
		return;
	pool_.start([=] {
		const Http::Cabecalhos f = {{"Content-Type", "application/x-www-form-urlencoded"}};
		if (p == "twitch")
			Http::pedir("POST", "https://id.twitch.tv/oauth2/revoke", f,
				    Http::formulario({{"client_id", cliente}, {"token", acesso}}));
		else if (p == "youtube")
			Http::pedir("POST", "https://oauth2.googleapis.com/revoke", f, Http::formulario({{"token", token}}));
		else
			Http::pedir("POST", "https://id.kick.com/oauth/revoke?token=" + enc(token) + "&token_hint_type=refresh_token",
				    f);
	});
}

// ------------------------------------------------------------------ pedidos

// "recusado" é o token que acabou de levar 401; vazio na primeira tentativa.
QString Contas::tokenValido(const QString &p, const QString &recusado, QString &erro)
{
	QMutexLocker uma(&travaRenovacao_);
	Conta c = conta(p);
	if (c.renovacao.isEmpty()) {
		erro = "Conecte a conta " + Plataformas::porId(p).nome + " em Editar › Conta.";
		return {};
	}
	const bool vencido = c.vence < QDateTime::currentSecsSinceEpoch() + 60;
	if (!vencido && c.acesso != recusado)
		return c.acesso;

	QList<QPair<QString, QString>> campos = {
		{"grant_type", "refresh_token"}, {"refresh_token", c.renovacao}, {"client_id", c.clientId}};
	if (!c.segredo.isEmpty())
		campos.append({"client_secret", c.segredo});
	const auto r = Http::pedir("POST", enderecoDeToken(p), {{"Content-Type", "application/x-www-form-urlencoded"}},
				   Http::formulario(campos));
	if (r.status == 400 || r.status == 401) {
		c.acesso.clear();
		c.renovacao.clear();
		guardar(p, c);
		erro = "A autorização da conta " + Plataformas::porId(p).nome + " venceu. Conecte de novo em Editar › Conta.";
		return {};
	}
	if (!r.ok()) {
		erro = explicar(p, r);
		return {};
	}
	receberTokens(c, r.json());
	guardar(p, c);
	return c.acesso;
}

Http::Resposta Contas::api(const QString &p, const QString &metodo, const QString &url, QString &erro, const QByteArray &corpo,
			   const QString &tipo)
{
	QString recusado;
	Http::Resposta r;
	for (int vez = 0; vez < 2; vez++) {
		const QString token = tokenValido(p, recusado, erro);
		if (token.isEmpty())
			return {};
		Http::Cabecalhos cab = {{"Authorization", "Bearer " + token}, {"Accept", "application/json"}};
		if (p == "twitch")
			cab.append({"Client-Id", conta(p).clientId});
		if (!corpo.isEmpty())
			cab.append({"Content-Type", tipo});
		r = Http::pedir(metodo, url, cab, corpo);
		if (r.status != 401)
			break;
		recusado = token;
	}
	if (!r.ok())
		erro = explicar(p, r);
	return r;
}

QList<Categoria> Contas::categoriasAgora(const QString &p, const QString &texto, QString &erro)
{
	QList<Categoria> lista;
	if (p == "youtube") {
		{
			QMutexLocker l(&trava_);
			lista = categoriasYoutube_;
		}
		if (lista.isEmpty()) {
			const auto r = api(p, "GET", QString(YT) + "videoCategories?part=snippet&regionCode=BR&hl=pt_BR", erro);
			for (const QJsonValue &v : r.json()["items"].toArray()) {
				const QJsonObject s = v["snippet"].toObject();
				if (s["assignable"].toBool())
					lista.append({v["id"].toString(), s["title"].toString()});
			}
			QMutexLocker l(&trava_);
			categoriasYoutube_ = lista;
		}
		lista.removeIf([&](const Categoria &c) { return !c.nome.contains(texto, Qt::CaseInsensitive); });
		return lista;
	}
	if (p == "twitch") {
		const auto r = api(p, "GET", QString(TWITCH) + "search/categories?first=20&query=" + enc(texto), erro);
		for (const QJsonValue &v : r.json()["data"].toArray())
			lista.append({v["id"].toString(), v["name"].toString()});
		return lista;
	}
	auto ler = [&](const QString &url) {
		const auto r = api(p, "GET", url, erro);
		for (const QJsonValue &v : r.json()["data"].toArray())
			lista.append({QString::number(v["id"].toInteger()), v["name"].toString()});
	};
	ler(QString(KICK) + "v2/categories?limit=25&name=" + enc(texto));
	if (lista.isEmpty() && erro.isEmpty()) // a v2 não documenta se aceita parte do nome; a v1 aceita
		ler(QString(KICK) + "v1/categories?q=" + enc(texto));
	return lista;
}

void Contas::buscarCategorias(const QString &p, const QString &texto, QObject *dono,
			      std::function<void(QList<Categoria>, QString)> cb)
{
	using R = QPair<QList<Categoria>, QString>;
	emFundo<R>(
		dono,
		[this, p, texto] {
			R r;
			r.first = categoriasAgora(p, texto, r.second);
			return r;
		},
		[cb](R r) { cb(r.first, r.second); });
}

static QStringList textos(const QJsonValue &v)
{
	QStringList l;
	for (const QJsonValue &i : v.toArray())
		l << i.toString();
	return l;
}

InfoLive Contas::lerInfoAgora(const QString &p, QString &erro)
{
	InfoLive i;
	if (p == "twitch") {
		const auto r = api(p, "GET", QString(TWITCH) + "channels?broadcaster_id=" + conta(p).usuario, erro);
		const QJsonObject o = r.json()["data"].toArray().first().toObject();
		i.titulo = o["title"].toString();
		i.categoriaId = o["game_id"].toString();
		i.categoria = o["game_name"].toString();
		i.idioma = o["broadcaster_language"].toString();
		i.tags = textos(o["tags"]);
		i.classificacoes = textos(o["content_classification_labels"]);
		i.conteudoPago = o["is_branded_content"].toBool();
	} else if (p == "kick") {
		const auto r = api(p, "GET", QString(KICK) + "v1/channels", erro);
		const QJsonObject o = r.json()["data"].toArray().first().toObject();
		const QJsonObject c = o["category"].toObject();
		i.titulo = o["stream_title"].toString();
		if (c["id"].toInteger() > 0)
			i.categoriaId = QString::number(c["id"].toInteger());
		i.categoria = c["name"].toString();
		i.tags = textos(o["stream"].toObject()["custom_tags"]);
	} else {
		const auto r = api(p, "GET",
				   QString(YT) + "liveBroadcasts?part=snippet,status,contentDetails&mine=true&maxResults=1", erro);
		const QJsonObject o = r.json()["items"].toArray().first().toObject();
		if (o.isEmpty())
			return i;
		const QJsonObject c = o["contentDetails"].toObject();
		i.titulo = o["snippet"].toObject()["title"].toString();
		i.descricao = o["snippet"].toObject()["description"].toString();
		i.privacidade = o["status"].toObject()["privacyStatus"].toString(i.privacidade);
		i.paraCriancas = o["status"].toObject()["selfDeclaredMadeForKids"].toBool();
		i.latencia = c["latencyPreference"].toString(i.latencia);
		i.dvr = c["enableDvr"].toBool(i.dvr);
		const auto v = api(p, "GET", QString(YT) + "videos?part=snippet&id=" + enc(o["id"].toString()), erro);
		const QJsonObject s = v.json()["items"].toArray().first().toObject()["snippet"].toObject();
		i.categoriaId = s["categoryId"].toString();
		i.tags = textos(s["tags"]);
		QString ignorar;
		for (const Categoria &k : categoriasAgora(p, {}, ignorar))
			if (k.id == i.categoriaId)
				i.categoria = k.nome;
	}
	return i;
}

void Contas::lerInfo(const QString &p, QObject *dono, std::function<void(InfoLive, QString)> cb)
{
	using R = QPair<InfoLive, QString>;
	emFundo<R>(
		dono,
		[this, p] {
			R r;
			r.first = lerInfoAgora(p, r.second);
			return r;
		},
		[cb](R r) { cb(r.first, r.second); });
}

QString Contas::aplicarTwitch(const InfoLive &i)
{
	QJsonObject o{{"tags", QJsonArray::fromStringList(i.tags)}, {"is_branded_content", i.conteudoPago}};
	if (!i.titulo.isEmpty())
		o["title"] = i.titulo;
	if (!i.categoriaId.isEmpty())
		o["game_id"] = i.categoriaId;
	if (!i.idioma.isEmpty())
		o["broadcaster_language"] = i.idioma;
	QJsonArray rotulos;
	for (const auto &c : Plataformas::classificacoesTwitch())
		rotulos.append(QJsonObject{{"id", c.first}, {"is_enabled", i.classificacoes.contains(c.first)}});
	o["content_classification_labels"] = rotulos;
	QString erro;
	api("twitch", "PATCH", QString(TWITCH) + "channels?broadcaster_id=" + conta("twitch").usuario, erro, compacto(o));
	return erro;
}

QString Contas::aplicarKick(const InfoLive &i)
{
	QJsonObject o{{"custom_tags", QJsonArray::fromStringList(i.tags)}};
	if (!i.titulo.isEmpty())
		o["stream_title"] = i.titulo;
	if (!i.categoriaId.isEmpty())
		o["category_id"] = i.categoriaId.toLongLong();
	QString erro;
	api("kick", "PATCH", QString(KICK) + "v1/channels", erro, compacto(o));
	return erro;
}

// O videos.update apaga o que não for enviado, então parte do que já existe lá.
QString Contas::atualizarVideo(const QString &id, const InfoLive &i)
{
	QString erro;
	const auto r = api("youtube", "GET", QString(YT) + "videos?part=snippet,status&id=" + enc(id), erro);
	if (!erro.isEmpty())
		return erro;
	const QJsonObject v = r.json()["items"].toArray().first().toObject();
	if (v.isEmpty())
		return "O YouTube ainda não encontrou a live criada.";
	const QJsonObject s0 = v["snippet"].toObject(), e0 = v["status"].toObject();
	QJsonObject s{{"title", i.titulo.isEmpty() ? s0["title"].toString() : i.titulo},
		      {"description", i.descricao},
		      {"tags", QJsonArray::fromStringList(i.tags)},
		      {"categoryId", i.categoriaId.isEmpty() ? s0["categoryId"].toString() : i.categoriaId}};
	for (const char *campo : {"defaultLanguage", "defaultAudioLanguage"})
		if (s0.contains(campo))
			s[campo] = s0[campo];
	if (!i.idioma.isEmpty() && i.idioma != "other")
		s["defaultLanguage"] = s["defaultAudioLanguage"] = i.idioma == "pt" ? QString("pt-BR") : i.idioma;
	QJsonObject e{{"privacyStatus", i.privacidade}};
	for (const char *campo : {"embeddable", "license", "publicStatsViewable", "selfDeclaredMadeForKids"})
		if (e0.contains(campo))
			e[campo] = e0[campo];
	api("youtube", "PUT", QString(YT) + "videos?part=snippet,status", erro,
	    compacto({{"id", id}, {"snippet", s}, {"status", e}}));
	return erro;
}

QString Contas::enviarMiniatura(const QString &id, const QString &arquivo)
{
	QFile f(arquivo);
	if (!f.open(QIODevice::ReadOnly))
		return "Não achei a imagem da miniatura: " + arquivo;
	if (f.size() > 50ll * 1024 * 1024)
		return "A miniatura passa de 50 MB, o limite do YouTube.";
	QString erro;
	api("youtube", "POST", "https://www.googleapis.com/upload/youtube/v3/thumbnails/set?videoId=" + enc(id), erro, f.readAll(),
	    QFileInfo(arquivo).suffix().compare("png", Qt::CaseInsensitive) ? "image/jpeg" : "image/png");
	return erro;
}

void Contas::prepararYoutube(Pronta &p)
{
	const InfoLive &i = p.destino.info;
	// Entrada de vídeo reutilizável, uma por plataforma cadastrada (horizontal e vertical não se misturam).
	const QString titulo = "OnALL " + p.destino.id.left(8);
	const auto l = api("youtube", "GET", QString(YT) + "liveStreams?part=id,snippet,cdn&mine=true&maxResults=50", p.erro);
	if (!p.erro.isEmpty())
		return;
	QJsonObject entrada;
	for (const QJsonValue &v : l.json()["items"].toArray())
		if (const QString t = v["snippet"].toObject()["title"].toString();
		    t == titulo || t == "MultiLive " + p.destino.id.left(8)) // nome antigo do plugin
			entrada = v.toObject();
	if (entrada.isEmpty()) {
		const QJsonObject novo{
			{"snippet", QJsonObject{{"title", titulo}}},
			{"cdn", QJsonObject{{"ingestionType", "rtmp"}, {"resolution", "variable"}, {"frameRate", "variable"}}},
			{"contentDetails", QJsonObject{{"isReusable", true}}}};
		entrada = api("youtube", "POST", QString(YT) + "liveStreams?part=id,snippet,cdn,contentDetails", p.erro, compacto(novo))
				  .json();
		if (!p.erro.isEmpty())
			return;
	}
	const QJsonObject ing = entrada["cdn"].toObject()["ingestionInfo"].toObject();
	p.destino.servidor = ing["rtmpsIngestionAddress"].toString(ing["ingestionAddress"].toString());
	p.destino.chave = ing["streamName"].toString();

	const QJsonObject live{
		{"snippet", QJsonObject{{"title", i.titulo.isEmpty() ? QString("Ao vivo") : i.titulo},
					{"description", i.descricao},
					{"scheduledStartTime", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}}},
		{"status", QJsonObject{{"privacyStatus", i.privacidade}, {"selfDeclaredMadeForKids", i.paraCriancas}}},
		{"contentDetails", QJsonObject{{"enableAutoStart", true},
					       {"enableAutoStop", i.encerrarSozinha},
					       {"enableDvr", i.dvr},
					       {"latencyPreference", i.latencia},
					       {"monitorStream", QJsonObject{{"enableMonitorStream", false}}}}}};
	const auto r = api("youtube", "POST", QString(YT) + "liveBroadcasts?part=id,snippet,status,contentDetails", p.erro,
			   compacto(live));
	if (!p.erro.isEmpty())
		return;
	p.transmissao = r.json()["id"].toString();
	api("youtube", "POST",
	    QString(YT) + "liveBroadcasts/bind?part=id&id=" + enc(p.transmissao) + "&streamId=" + enc(entrada["id"].toString()),
	    p.erro);
	if (!p.erro.isEmpty())
		return;
	QStringList avisos;
	if (!i.categoriaId.isEmpty() || !i.tags.isEmpty() || !i.idioma.isEmpty())
		avisos << atualizarVideo(p.transmissao, i);
	if (!i.miniatura.isEmpty())
		avisos << enviarMiniatura(p.transmissao, i.miniatura);
	avisos.removeAll(QString());
	p.aviso = avisos.join("\n");
}

// O painel do Kick mostra o endereço sem a porta e sem o "/app" que o OBS precisa.
static QString enderecoKick(QString url)
{
	if (url.isEmpty())
		return {};
	if (!url.contains("://"))
		url.prepend("rtmps://");
	const QUrl u(url);
	return u.path().size() > 1 ? url : QString("%1://%2:%3/app").arg(u.scheme(), u.host()).arg(u.port(443));
}

void Contas::preparar(const Destino &d, QObject *dono, std::function<void(Pronta)> cb)
{
	emFundo<Pronta>(
		dono,
		[this, d] {
			Pronta p;
			p.destino = d;
			if (d.plataforma == "youtube") {
				prepararYoutube(p);
				return p;
			}
			QString erro;
			if (d.plataforma == "twitch") {
				const auto r = api("twitch", "GET",
						   QString(TWITCH) + "streams/key?broadcaster_id=" + conta("twitch").usuario, erro);
				const QString k = r.json()["data"].toArray().first().toObject()["stream_key"].toString();
				if (!k.isEmpty())
					p.destino.chave = k;
				if (p.destino.servidor.isEmpty())
					p.destino.servidor = "auto";
			} else {
				const auto r = api("kick", "GET", QString(KICK) + "v1/channels", erro);
				const QJsonObject s =
					r.json()["data"].toArray().first().toObject()["stream"].toObject();
				if (const QString k = s["key"].toString(); !k.isEmpty())
					p.destino.chave = k;
				if (const QString u = enderecoKick(s["url"].toString()); !u.isEmpty())
					p.destino.servidor = u;
			}
			// Sem resposta agora, a última chave conhecida ainda serve.
			if (p.destino.chave.isEmpty()) {
				p.erro = erro.isEmpty() ? QString("A plataforma não informou a chave de transmissão.") : erro;
				return p;
			}
			p.aviso = !erro.isEmpty() ? erro
				  : d.plataforma == "twitch" ? aplicarTwitch(d.info)
							     : aplicarKick(d.info);
			return p;
		},
		cb);
}

void Contas::aplicar(const Destino &d, const QString &transmissao, QObject *dono, std::function<void(QString)> cb)
{
	int vez;
	{
		QMutexLocker l(&trava_);
		vez = ++edicao_[d.id];
	}
	emFundo<QString>(
		dono,
		[this, d, transmissao, vez]() -> QString {
			QMutexLocker uma(&travaEdicao_);
			{
				QMutexLocker l(&trava_);
				if (edicao_.value(d.id) != vez)
					return {};
			}
			if (d.plataforma == "twitch")
				return aplicarTwitch(d.info);
			if (d.plataforma == "kick")
				return aplicarKick(d.info);
			if (transmissao.isEmpty())
				return {}; // o YouTube recebe tudo quando a live for criada
			const QString erro = atualizarVideo(transmissao, d.info);
			return erro.isEmpty() && !d.info.miniatura.isEmpty() ? enviarMiniatura(transmissao, d.info.miniatura) : erro;
		},
		cb);
}

void Contas::encerrarTransmissao(const QString &id)
{
	pool_.start([this, id] {
		QString erro;
		api("youtube", "POST", QString(YT) + "liveBroadcasts/transition?broadcastStatus=complete&part=id&id=" + enc(id), erro);
		if (!erro.isEmpty()) // sem consequência: o YouTube encerra sozinho quando o vídeo para
			blog(LOG_INFO, "[OnALL] fim da live no YouTube: %s", erro.toUtf8().constData());
	});
}
