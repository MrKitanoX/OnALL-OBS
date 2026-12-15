#include "config.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QUuid>

#include <windows.h>
#include <dpapi.h>

// As chaves ficam criptografadas com a conta do Windows (DPAPI): copiar o
// arquivo para outro PC ou outro usuário não revela a chave.
static QString proteger(const QString &texto)
{
	if (texto.isEmpty())
		return {};
	QByteArray claro = texto.toUtf8();
	DATA_BLOB entrada{(DWORD)claro.size(), (BYTE *)claro.data()};
	DATA_BLOB saida{};
	if (!CryptProtectData(&entrada, L"OnALL-OBS", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &saida))
		return {};
	QByteArray cifrado((const char *)saida.pbData, (qsizetype)saida.cbData);
	LocalFree(saida.pbData);
	return QString::fromLatin1(cifrado.toBase64());
}

static QString desproteger(const QString &base64)
{
	if (base64.isEmpty())
		return {};
	QByteArray cifrado = QByteArray::fromBase64(base64.toLatin1());
	DATA_BLOB entrada{(DWORD)cifrado.size(), (BYTE *)cifrado.data()};
	DATA_BLOB saida{};
	if (!CryptUnprotectData(&entrada, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &saida))
		return {};
	QString texto = QString::fromUtf8((const char *)saida.pbData, (qsizetype)saida.cbData);
	SecureZeroMemory(saida.pbData, saida.cbData);
	LocalFree(saida.pbData);
	return texto;
}

static QString caminhoPerfil()
{
	char *p = obs_frontend_get_current_profile_path();
	QString pasta = QString::fromUtf8(p);
	bfree(p);
	return pasta.isEmpty() ? QString() : pasta + "/onall.json";
}

// Antes de se chamar OnALL OBS, o plugin se chamava MultiLive: as plataformas de cada perfil
// ficavam em multilive.json. Lido só enquanto onall.json não existe; gravar já usa o nome novo.
static QString caminhoPerfilParaLer()
{
	const QString novo = caminhoPerfil();
	if (novo.isEmpty() || QFileInfo::exists(novo))
		return novo;
	const QString antigo = QFileInfo(novo).path() + "/multilive.json";
	return QFileInfo::exists(antigo) ? antigo : novo;
}

static QString caminhoGlobal(const char *arquivo)
{
	char *p = obs_module_config_path(arquivo);
	QString caminho = QString::fromUtf8(p);
	bfree(p);
	return caminho;
}

static QJsonObject ler(const QString &caminho)
{
	QFile f(caminho);
	if (caminho.isEmpty() || !f.open(QIODevice::ReadOnly))
		return {};
	return QJsonDocument::fromJson(f.readAll()).object();
}

static bool gravar(const QString &caminho, const QJsonObject &o)
{
	if (caminho.isEmpty())
		return false;
	QDir().mkpath(QFileInfo(caminho).absolutePath());
	QSaveFile f(caminho);
	if (!f.open(QIODevice::WriteOnly))
		return false;
	f.write(QJsonDocument(o).toJson());
	return f.commit();
}

static QJsonObject paraJson(const InfoLive &i)
{
	return {{"titulo", i.titulo},
		{"descricao", i.descricao},
		{"categoria_id", i.categoriaId},
		{"categoria", i.categoria},
		{"tags", QJsonArray::fromStringList(i.tags)},
		{"idioma", i.idioma},
		{"classificacoes", QJsonArray::fromStringList(i.classificacoes)},
		{"conteudo_pago", i.conteudoPago},
		{"privacidade", i.privacidade},
		{"latencia", i.latencia},
		{"miniatura", i.miniatura},
		{"para_criancas", i.paraCriancas},
		{"dvr", i.dvr},
		{"encerrar_sozinha", i.encerrarSozinha}};
}

static InfoLive infoDe(const QJsonObject &o)
{
	InfoLive i;
	i.titulo = o["titulo"].toString();
	i.descricao = o["descricao"].toString();
	i.categoriaId = o["categoria_id"].toString();
	i.categoria = o["categoria"].toString();
	for (const QJsonValue &v : o["tags"].toArray())
		i.tags << v.toString();
	i.idioma = o["idioma"].toString();
	for (const QJsonValue &v : o["classificacoes"].toArray())
		i.classificacoes << v.toString();
	i.conteudoPago = o["conteudo_pago"].toBool();
	i.privacidade = o["privacidade"].toString(i.privacidade);
	i.latencia = o["latencia"].toString(i.latencia);
	i.miniatura = o["miniatura"].toString();
	i.paraCriancas = o["para_criancas"].toBool();
	i.dvr = o["dvr"].toBool(i.dvr);
	i.encerrarSozinha = o["encerrar_sozinha"].toBool(i.encerrarSozinha);
	return i;
}

QHash<QString, Conta> Config::carregarContas()
{
	QHash<QString, Conta> contas;
	const QJsonObject tudo = ler(caminhoGlobal("contas.json"));
	for (auto it = tudo.begin(); it != tudo.end(); ++it) {
		const QJsonObject o = it.value().toObject();
		Conta c;
		c.clientId = o["client_id"].toString();
		c.segredo = desproteger(o["segredo"].toString());
		c.acesso = desproteger(o["acesso"].toString());
		c.renovacao = desproteger(o["renovacao"].toString());
		c.nome = o["nome"].toString();
		c.usuario = o["usuario"].toString();
		c.login = o["login"].toString();
		c.escopos = o["escopos"].toVariant().toStringList();
		c.vence = o["vence"].toInteger();
		contas.insert(it.key(), c);
	}
	return contas;
}

QHash<QString, Conta> Config::carregarApps()
{
	QHash<QString, Conta> apps;
	char *p = obs_module_file("apps.json"); // nulo quando o arquivo não existe
	const QJsonObject tudo = ler(QString::fromUtf8(p));
	bfree(p);
	for (auto it = tudo.begin(); it != tudo.end(); ++it) {
		const QJsonObject o = it.value().toObject();
		Conta c;
		c.clientId = o["client_id"].toString().trimmed();
		c.segredo = o["client_secret"].toString().trimmed();
		if (!c.clientId.isEmpty())
			apps.insert(it.key(), c);
	}
	return apps;
}

bool Config::salvarContas(const QHash<QString, Conta> &contas)
{
	QJsonObject tudo;
	for (auto it = contas.begin(); it != contas.end(); ++it)
		tudo[it.key()] = QJsonObject{{"client_id", it->clientId},
					     {"segredo", proteger(it->segredo)},
					     {"acesso", proteger(it->acesso)},
					     {"renovacao", proteger(it->renovacao)},
					     {"nome", it->nome},
					     {"usuario", it->usuario},
					     {"login", it->login},
					     {"escopos", QJsonArray::fromStringList(it->escopos)},
					     {"vence", it->vence}};
	return gravar(caminhoGlobal("contas.json"), tudo);
}

QList<Destino> Config::carregarDestinos()
{
	QList<Destino> lista;
	const QJsonArray itens = ler(caminhoPerfilParaLer())["destinos"].toArray();
	for (const QJsonValue &v : itens) {
		const QJsonObject o = v.toObject();
		Destino d;
		d.id = o["id"].toString();
		if (d.id.isEmpty())
			d.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
		d.nome = o["nome"].toString();
		d.plataforma = o["plataforma"].toString(d.plataforma);
		d.servidor = o["servidor"].toString();
		d.chave = desproteger(o["chave"].toString());
		d.comLive = o["com_live"].toBool(d.comLive);
		d.vertical = o["vertical"].toBool(d.vertical);
		d.usarPrincipal = o["usar_principal"].toBool(d.usarPrincipal);
		d.encoder = o["encoder"].toString();
		d.bitrate = o["bitrate"].toInt(d.bitrate);
		d.altura = o["altura"].toInt(d.altura);
		d.bitrateAudio = o["bitrate_audio"].toInt(d.bitrateAudio);
		d.faixaAudio = qBound(1, o["faixa_audio"].toInt(d.faixaAudio), 6);
		d.faixaVod = qBound(0, o["faixa_vod"].toInt(d.faixaVod), 6);
		d.divisorFps = qBound(1, o["divisor_fps"].toInt(d.divisorFps), 2);
		d.keyframe = qBound(1, o["keyframe"].toInt(d.keyframe), 10);
		const QJsonObject extra = o["encoder_extra"].toObject();
		for (auto it = extra.begin(); it != extra.end(); ++it)
			d.encoderExtra.insert(it.key(), it.value().toString());
		d.atraso = qBound(0, o["atraso"].toInt(), 900);
		d.tentativas = qBound(0, o["tentativas"].toInt(d.tentativas), 1000);
		d.ajustarRede = o["ajustar_rede"].toBool();
		d.usarConta = o["usar_conta"].toBool();
		d.info = infoDe(o["info"].toObject());
		lista.append(d);
	}
	return lista;
}

bool Config::salvarDestinos(const QList<Destino> &destinos)
{
	QJsonArray itens;
	for (const Destino &d : destinos) {
		QJsonObject extra;
		for (auto it = d.encoderExtra.begin(); it != d.encoderExtra.end(); ++it)
			extra[it.key()] = it.value();
		itens.append(QJsonObject{
			{"id", d.id},
			{"nome", d.nome},
			{"plataforma", d.plataforma},
			{"servidor", d.servidor},
			{"chave", proteger(d.chave)},
			{"com_live", d.comLive},
			{"vertical", d.vertical},
			{"usar_principal", d.usarPrincipal},
			{"encoder", d.encoder},
			{"bitrate", d.bitrate},
			{"altura", d.altura},
			{"bitrate_audio", d.bitrateAudio},
			{"faixa_audio", d.faixaAudio},
			{"faixa_vod", d.faixaVod},
			{"divisor_fps", d.divisorFps},
			{"keyframe", d.keyframe},
			{"encoder_extra", extra},
			{"atraso", d.atraso},
			{"tentativas", d.tentativas},
			{"ajustar_rede", d.ajustarRede},
			{"usar_conta", d.usarConta},
			{"info", paraJson(d.info)},
		});
	}
	return gravar(caminhoPerfil(), {{"versao", 1}, {"destinos", itens}});
}

void Config::trazerDoMultiLive()
{
	const QString novo = caminhoGlobal("");
	if (novo.isEmpty())
		return;
	QDir pastaNova(novo);
	QDir antiga(QFileInfo(pastaNova.absolutePath()).path() + "/multilive");
	if (!antiga.exists())
		return;
	pastaNova.mkpath(".");
	bool trouxe = false;
	for (const QFileInfo &f : antiga.entryInfoList(QDir::Files)) {
		const QString destino = pastaNova.filePath(f.fileName());
		if (!QFileInfo::exists(destino) && QFile::copy(f.absoluteFilePath(), destino))
			trouxe = true;
	}
	if (!trouxe)
		return;
	// Os painéis ganharam nomes novos no OBS: aparecem de novo na primeira vez.
	ConfigVertical c = carregarVertical();
	c.apresentado = c.apresentadoVertical = c.apresentadoChat = false;
	salvarVertical(c);
	blog(LOG_INFO, "[OnALL] contas e ajustes trazidos do MultiLive");
}

bool Config::somDoChat()
{
	return ler(caminhoGlobal("chat.json"))["som"].toBool(false);
}

void Config::gravarSomDoChat(bool ligado)
{
	QJsonObject o = ler(caminhoGlobal("chat.json"));
	o["som"] = ligado;
	gravar(caminhoGlobal("chat.json"), o);
}

QJsonObject Config::lerAtualizacao()
{
	return ler(caminhoGlobal("atualizacao.json"));
}

void Config::gravarAtualizacao(const QJsonObject &o)
{
	gravar(caminhoGlobal("atualizacao.json"), o);
}

bool Config::chatDoYoutube()
{
	return ler(caminhoGlobal("chat.json"))["youtube"].toBool(false);
}

void Config::gravarChatDoYoutube(bool ligado)
{
	QJsonObject o = ler(caminhoGlobal("chat.json"));
	o["youtube"] = ligado;
	gravar(caminhoGlobal("chat.json"), o);
}

ConfigVertical Config::carregarVertical()
{
	const QJsonObject o = ler(caminhoGlobal("vertical.json"));
	ConfigVertical c;
	c.largura = qBound(240, o["largura"].toInt(c.largura), 4320) & ~1;
	c.altura = qBound(240, o["altura"].toInt(c.altura), 7680) & ~1;
	c.encoder = o["encoder"].toString();
	c.bitrateGravacao = qBound(1000, o["bitrate_gravacao"].toInt(c.bitrateGravacao), 100000);
	c.replaySegundos = qBound(5, o["replay_segundos"].toInt(c.replaySegundos), 600);
	c.apresentado = o["apresentado"].toBool();
	c.apresentadoVertical = o["apresentado_vertical"].toBool();
	c.apresentadoChat = o["apresentado_chat"].toBool();
	return c;
}

bool Config::salvarVertical(const ConfigVertical &c)
{
	return gravar(caminhoGlobal("vertical.json"), {{"largura", c.largura},
					{"altura", c.altura},
					{"encoder", c.encoder},
					{"bitrate_gravacao", c.bitrateGravacao},
					{"replay_segundos", c.replaySegundos},
					{"apresentado", c.apresentado},
					{"apresentado_vertical", c.apresentadoVertical},
					{"apresentado_chat", c.apresentadoChat}});
}
