#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QMutex>
#include <QList>
#include <QPair>
#include <QString>

#include <atomic>
#include <functional>

// HTTPS pelo WinHTTP: o OBS não distribui o módulo TLS do Qt.
// As chamadas esperam a resposta; use fora da thread da interface.
namespace Http {
using Cabecalhos = QList<QPair<QString, QString>>;

struct Resposta {
	int status = 0; // 0 = nem chegou ao servidor
	QByteArray corpo;
	bool ok() const { return status >= 200 && status < 300; }
	QJsonObject json() const;
};

Resposta pedir(const QString &metodo, const QString &url, const Cabecalhos &cabecalhos = {}, const QByteArray &corpo = {},
	       bool seguirRedirecionamento = false);
QByteArray formulario(const QList<QPair<QString, QString>> &campos);

// Testes: ONALL_API_TESTE=<porta> troca "https://servidor/x" por "http://127.0.0.1:<porta>/servidor/x".
// Só aceita um número de porta, então nunca desvia nada para fora deste PC.
int portaDeTeste();

// Resposta que chega aos poucos e fica aberta (chat do YouTube). recebeu() volta false para parar;
// cancelar(), de outra thread, interrompe a espera. Devolve o status (0 = nem chegou ao servidor).
class Fluxo {
public:
	int pedir(const QString &url, const Cabecalhos &cabecalhos, const std::function<bool(const QByteArray &)> &recebeu,
		  QByteArray *corpoDeErro = nullptr);
	void cancelar();

private:
	QMutex trava_;
	void *alca_ = nullptr;
	std::atomic<bool> cancelado_{false};
};
}
