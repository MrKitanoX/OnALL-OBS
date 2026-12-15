#include "http.hpp"

#include <QJsonDocument>
#include <QUrl>

#include <windows.h>
#include <winhttp.h>

#include <memory>

namespace {
struct Fechar {
	void operator()(void *h) const { WinHttpCloseHandle(h); }
};
using Alca = std::unique_ptr<void, Fechar>;
}

int Http::portaDeTeste()
{
	static const int porta = qEnvironmentVariableIntValue("ONALL_API_TESTE");
	return porta > 0 && porta < 65536 ? porta : 0;
}

QJsonObject Http::Resposta::json() const
{
	return QJsonDocument::fromJson(corpo).object();
}

QByteArray Http::formulario(const QList<QPair<QString, QString>> &campos)
{
	QByteArray r;
	for (const auto &c : campos) {
		if (!r.isEmpty())
			r += '&';
		r += QUrl::toPercentEncoding(c.first) + '=' + QUrl::toPercentEncoding(c.second);
	}
	return r;
}

Http::Resposta Http::pedir(const QString &metodo, const QString &endereco, const Cabecalhos &cabecalhos,
			   const QByteArray &corpo, bool seguir)
{
	Resposta r;
	QUrl url(endereco);
	if (const int porta = portaDeTeste(); porta && url.host() != "127.0.0.1" && url.host() != "localhost")
		url = QUrl(QString("http://127.0.0.1:%1/%2%3")
				   .arg(porta)
				   .arg(url.host(), endereco.section(url.host(), 1)));

	Alca sessao(WinHttpOpen(L"OnALL-OBS", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
	if (!sessao)
		return r;
	WinHttpSetTimeouts(sessao.get(), 5000, 5000, 10000, 12000);
	// HTTP/2 quando o servidor aceitar: o site do Kick recusa parte dos pedidos em HTTP/1.1.
	DWORD protocolo = WINHTTP_PROTOCOL_FLAG_HTTP2;
	WinHttpSetOption(sessao.get(), WINHTTP_OPTION_ENABLE_HTTP_PROTOCOL, &protocolo, sizeof(protocolo));
	const bool tls = url.scheme() == "https";
	Alca conexao(WinHttpConnect(sessao.get(), url.host().toStdWString().c_str(), (INTERNET_PORT)url.port(tls ? 443 : 80), 0));
	if (!conexao)
		return r;
	const QString alvo = QString::fromLatin1(url.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority | QUrl::RemoveFragment));
	Alca pedido(WinHttpOpenRequest(conexao.get(), metodo.toStdWString().c_str(),
				       (alvo.isEmpty() ? QString("/") : alvo).toStdWString().c_str(), nullptr, nullptr, nullptr,
				       tls ? WINHTTP_FLAG_SECURE : 0));
	if (!pedido)
		return r;
	DWORD desligar = WINHTTP_DISABLE_COOKIES | (seguir ? 0 : WINHTTP_DISABLE_REDIRECTS);
	WinHttpSetOption(pedido.get(), WINHTTP_OPTION_DISABLE_FEATURE, &desligar, sizeof(desligar));
	for (const auto &c : cabecalhos) {
		// Quebra de linha num valor criaria outro cabeçalho.
		const QString linha = c.first + ": " + QString(c.second).remove('\r').remove('\n');
		WinHttpAddRequestHeaders(pedido.get(), linha.toStdWString().c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
	}
	if (!WinHttpSendRequest(pedido.get(), nullptr, 0, corpo.isEmpty() ? nullptr : (void *)corpo.constData(),
				(DWORD)corpo.size(), (DWORD)corpo.size(), 0) ||
	    !WinHttpReceiveResponse(pedido.get(), nullptr))
		return r;

	DWORD status = 0, tamanho = sizeof(status);
	WinHttpQueryHeaders(pedido.get(), WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &tamanho,
			    nullptr);
	QByteArray pedaco(32768, Qt::Uninitialized);
	DWORD lidos = 0;
	while (WinHttpReadData(pedido.get(), pedaco.data(), (DWORD)pedaco.size(), &lidos) && lidos) {
		r.corpo.append(pedaco.constData(), (qsizetype)lidos);
		if (r.corpo.size() > 16 * 1024 * 1024) // nenhuma resposta legítima chega perto disso
			return {};
	}
	r.status = (int)status;
	return r;
}

int Http::Fluxo::pedir(const QString &endereco, const Cabecalhos &cabecalhos,
		       const std::function<bool(const QByteArray &)> &recebeu, QByteArray *corpoDeErro)
{
	QUrl url(endereco);
	if (const int porta = portaDeTeste(); porta && url.host() != "127.0.0.1" && url.host() != "localhost")
		url = QUrl(QString("http://127.0.0.1:%1/%2%3").arg(porta).arg(url.host(), endereco.section(url.host(), 1)));
	Alca sessao(WinHttpOpen(L"OnALL-OBS", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0));
	if (!sessao || cancelado_)
		return 0;
	// O servidor fecha o fluxo sozinho em uns 10 s; 40 s sem nada é queda.
	WinHttpSetTimeouts(sessao.get(), 5000, 5000, 10000, 40000);
	const bool tls = url.scheme() == "https";
	Alca conexao(WinHttpConnect(sessao.get(), url.host().toStdWString().c_str(), (INTERNET_PORT)url.port(tls ? 443 : 80), 0));
	if (!conexao)
		return 0;
	const QString alvo = QString::fromLatin1(url.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority | QUrl::RemoveFragment));
	HINTERNET pedido = WinHttpOpenRequest(conexao.get(), L"GET", alvo.toStdWString().c_str(), nullptr, nullptr, nullptr,
					      tls ? WINHTTP_FLAG_SECURE : 0);
	if (!pedido)
		return 0;
	{
		QMutexLocker l(&trava_);
		if (cancelado_) {
			WinHttpCloseHandle(pedido);
			return 0;
		}
		alca_ = pedido;
	}
	for (const auto &c : cabecalhos) {
		const QString linha = c.first + ": " + QString(c.second).remove('\r').remove('\n');
		WinHttpAddRequestHeaders(pedido, linha.toStdWString().c_str(), (DWORD)-1, WINHTTP_ADDREQ_FLAG_ADD);
	}
	int status = 0;
	if (WinHttpSendRequest(pedido, nullptr, 0, nullptr, 0, 0, 0) && WinHttpReceiveResponse(pedido, nullptr)) {
		DWORD s = 0, tamanho = sizeof(s);
		WinHttpQueryHeaders(pedido, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &s, &tamanho, nullptr);
		status = (int)s;
		QByteArray pedaco(16384, Qt::Uninitialized);
		DWORD lidos = 0;
		while (!cancelado_ && WinHttpReadData(pedido, pedaco.data(), (DWORD)pedaco.size(), &lidos) && lidos) {
			const QByteArray parte(pedaco.constData(), (qsizetype)lidos);
			if (status < 200 || status >= 300) {
				if (corpoDeErro && corpoDeErro->size() < 65536)
					corpoDeErro->append(parte);
			} else if (!recebeu(parte)) {
				break;
			}
		}
	}
	QMutexLocker l(&trava_);
	if (alca_)
		WinHttpCloseHandle(alca_);
	alca_ = nullptr;
	return cancelado_ ? 0 : status;
}

void Http::Fluxo::cancelar()
{
	QMutexLocker l(&trava_);
	cancelado_ = true;
	if (alca_)
		WinHttpCloseHandle(alca_); // destrava a leitura em andamento
	alca_ = nullptr;
}
