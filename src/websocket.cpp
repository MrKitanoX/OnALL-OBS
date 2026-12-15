#include "websocket.hpp"
#include "http.hpp"

#include <QUrl>

#include <windows.h>
#include <winhttp.h>

WebSocket::~WebSocket()
{
	fechar();
}

bool WebSocket::abrir(const QString &endereco, QString &erro)
{
	QUrl url(endereco);
	const bool seguro = url.scheme() == "wss";
	QString host = url.host();
	int porta = url.port(seguro ? 443 : 80);
	QString alvo = QString::fromLatin1(url.toEncoded(QUrl::RemoveScheme | QUrl::RemoveAuthority | QUrl::RemoveFragment));
	if (alvo.isEmpty())
		alvo = "/";
	bool tls = seguro;
	if (const int teste = Http::portaDeTeste(); teste && host != "127.0.0.1" && host != "localhost") {
		alvo = "/" + host + alvo;
		host = "127.0.0.1";
		porta = teste;
		tls = false;
	}

	QMutexLocker l(&trava_);
	if (fechado_) {
		erro = "Conexão cancelada.";
		return false;
	}
	sessao_ = WinHttpOpen(L"OnALL-OBS", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY, nullptr, nullptr, 0);
	if (!sessao_) {
		erro = "Não foi possível iniciar a conexão.";
		return false;
	}
	WinHttpSetTimeouts(sessao_, 5000, 8000, 10000, 10000);
	conexao_ = WinHttpConnect(sessao_, host.toStdWString().c_str(), (INTERNET_PORT)porta, 0);
	HINTERNET pedido = conexao_ ? WinHttpOpenRequest(conexao_, L"GET", alvo.toStdWString().c_str(), nullptr, nullptr,
							   nullptr, tls ? WINHTTP_FLAG_SECURE : 0)
				    : nullptr;
	if (!pedido) {
		erro = "Não foi possível abrir a conexão com o chat.";
		return false;
	}
	// O pedido de upgrade demora a rede inteira: solta a trava para fechar() poder cancelar.
	l.unlock();
	bool ok = WinHttpSetOption(pedido, WINHTTP_OPTION_UPGRADE_TO_WEB_SOCKET, nullptr, 0) &&
		  WinHttpSendRequest(pedido, WINHTTP_NO_ADDITIONAL_HEADERS, 0, nullptr, 0, 0, 0) &&
		  WinHttpReceiveResponse(pedido, nullptr);
	DWORD status = 0, tamanho = sizeof(status);
	if (ok)
		WinHttpQueryHeaders(pedido, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER, nullptr, &status, &tamanho,
				    nullptr);
	HINTERNET socket = ok && status == 101 ? WinHttpWebSocketCompleteUpgrade(pedido, 0) : nullptr;
	WinHttpCloseHandle(pedido);
	l.relock();
	if (!socket || fechado_) {
		if (socket)
			WinHttpCloseHandle(socket);
		erro = fechado_ ? QString("Conexão cancelada.")
			 : status ? QString("O chat recusou a conexão (código %1).").arg(status)
				  : QString("Sem resposta do servidor do chat.");
		return false;
	}
	socket_ = socket;
	return true;
}

bool WebSocket::receber(QByteArray &texto)
{
	texto.clear();
	HINTERNET socket;
	{
		QMutexLocker l(&trava_);
		socket = socket_;
	}
	if (!socket)
		return false;
	QByteArray pedaco(16384, Qt::Uninitialized);
	for (;;) {
		DWORD lidos = 0;
		WINHTTP_WEB_SOCKET_BUFFER_TYPE tipo;
		// Se fechar() soltar a alça durante a espera, a chamada volta com erro.
		if (fechado_ || WinHttpWebSocketReceive(socket, pedaco.data(), (DWORD)pedaco.size(), &lidos, &tipo) != NO_ERROR ||
		    fechado_)
			return false;
		if (tipo == WINHTTP_WEB_SOCKET_CLOSE_BUFFER_TYPE)
			return false;
		texto.append(pedaco.constData(), (qsizetype)lidos);
		if (texto.size() > 4 * 1024 * 1024)
			return false;
		if (tipo == WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE)
			return true;
		if (tipo == WINHTTP_WEB_SOCKET_BINARY_MESSAGE_BUFFER_TYPE)
			texto.clear(); // nenhum chat usa mensagem binária
	}
}

bool WebSocket::enviar(const QByteArray &texto)
{
	QMutexLocker l(&trava_);
	if (!socket_ || fechado_)
		return false;
	return WinHttpWebSocketSend(socket_, WINHTTP_WEB_SOCKET_UTF8_MESSAGE_BUFFER_TYPE, (void *)texto.constData(),
				    (DWORD)texto.size()) == NO_ERROR;
}

void WebSocket::fechar()
{
	QMutexLocker l(&trava_);
	if (fechado_.exchange(true) && !socket_ && !conexao_ && !sessao_)
		return;
	soltar();
}

void WebSocket::soltar()
{
	// Fechar a sessão cancela o upgrade em andamento; fechar o socket destrava receber().
	for (void **h : {&socket_, &conexao_, &sessao_})
		if (*h) {
			WinHttpCloseHandle(*h);
			*h = nullptr;
		}
}
