#include "atualizacao.hpp"

#include "config.hpp"
#include "http.hpp"

#include <obs-module.h>

#include <QCoreApplication>
#include <QDateTime>
#include <QPointer>
#include <QThreadPool>
#include <QVersionNumber>

namespace {
const char *API = "https://api.github.com/repos/MrKitanoX/OnALL-OBS/releases/latest";
const char *PAGINA = "https://github.com/MrKitanoX/OnALL-OBS/releases/";
const qint64 UM_DIA = 24 * 60 * 60;
Atualizacao *g_atual = nullptr;
}

Atualizacao::Atualizacao(QObject *pai) : QObject(pai)
{
	g_atual = this;
}

Atualizacao::~Atualizacao()
{
	if (g_atual == this)
		g_atual = nullptr;
}

Atualizacao *Atualizacao::atual()
{
	return g_atual;
}

bool Atualizacao::maisNova(const QString &candidata, const QString &atual)
{
	const QVersionNumber c = QVersionNumber::fromString(candidata), a = QVersionNumber::fromString(atual);
	return !c.isNull() && QVersionNumber::compare(c, a) > 0;
}

void Atualizacao::verificar()
{
	const QJsonObject guardado = Config::lerAtualizacao();
	const qint64 agora = QDateTime::currentSecsSinceEpoch();
	if (agora - guardado["consultado"].toInteger() < UM_DIA) {
		aplicar(guardado["versao"].toString(), guardado["endereco"].toString());
		return;
	}
	QPointer<Atualizacao> eu(this);
	QThreadPool::globalInstance()->start([eu] {
		const auto r = Http::pedir("GET", API, {{"Accept", "application/vnd.github+json"}});
		if (!r.ok()) {
			// Sem internet ou GitHub fora: tenta de novo na próxima vez que o OBS abrir.
			blog(LOG_INFO, "[OnALL] não deu para ver se há versão nova (código %d)", r.status);
			return;
		}
		const QJsonObject j = r.json();
		QString versao = j["tag_name"].toString();
		if (versao.startsWith('v'))
			versao.remove(0, 1);
		QString endereco = j["html_url"].toString();
		if (!endereco.startsWith(PAGINA)) // só abre página do próprio projeto
			endereco = QString(PAGINA) + "latest";
		QMetaObject::invokeMethod(
			QCoreApplication::instance(), // volta para a thread da interface
			[eu, versao, endereco] {
				if (!eu)
					return;
				QJsonObject o = Config::lerAtualizacao();
				o["consultado"] = QDateTime::currentSecsSinceEpoch();
				o["versao"] = versao;
				o["endereco"] = endereco;
				Config::gravarAtualizacao(o);
				eu->aplicar(versao, endereco);
			},
			Qt::QueuedConnection);
	});
}

void Atualizacao::aplicar(const QString &versao, const QString &endereco)
{
	const bool mostrar = maisNova(versao, ONALL_VERSAO) && versao != Config::lerAtualizacao()["ignorada"].toString();
	const QString v = mostrar ? versao : QString();
	const QString e = mostrar ? endereco : QString();
	if (v == versao_ && e == endereco_)
		return;
	versao_ = v;
	endereco_ = e;
	if (mostrar)
		blog(LOG_INFO, "[OnALL] versão nova disponível: %s", versao.toUtf8().constData());
	emit mudou();
}

void Atualizacao::ignorar()
{
	if (versao_.isEmpty())
		return;
	QJsonObject o = Config::lerAtualizacao();
	o["ignorada"] = versao_;
	Config::gravarAtualizacao(o);
	versao_.clear();
	endereco_.clear();
	emit mudou();
}
