#pragma once
#include <QByteArray>
#include <QMutex>
#include <QString>

#include <atomic>

// Cliente WebSocket pelo WinHTTP (o OBS não distribui o TLS do Qt).
// abrir(), receber() e enviar() esperam a rede: use numa thread própria.
// fechar() pode vir de qualquer thread e destrava um receber() em andamento.
// Nos testes, ONALL_API_TESTE desvia wss://servidor/x para ws://127.0.0.1:<porta>/servidor/x.
class WebSocket {
public:
	WebSocket() = default;
	~WebSocket();
	WebSocket(const WebSocket &) = delete;
	WebSocket &operator=(const WebSocket &) = delete;

	bool abrir(const QString &url, QString &erro);
	// Próxima mensagem de texto inteira. false quando a conexão caiu ou foi fechada.
	bool receber(QByteArray &texto);
	bool enviar(const QByteArray &texto);
	void fechar();
	bool fechado() const { return fechado_; }

private:
	void soltar();

	QMutex trava_; // alças e envio
	void *sessao_ = nullptr;
	void *conexao_ = nullptr;
	void *socket_ = nullptr;
	std::atomic<bool> fechado_{false};
};
