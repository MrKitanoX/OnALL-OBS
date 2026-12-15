#pragma once
#include "chat.hpp"

#include <QHash>
#include <QList>
#include <QObject>
#include <QPointer>

class QTcpServer;
class QTcpSocket;

// Chat na tela: uma página em http://127.0.0.1:<porta>/chat para a fonte de navegador do OBS.
// As mensagens chegam na página por Server-Sent Events. Só atende este PC.
class Overlay : public QObject {
	Q_OBJECT
public:
	// 17565; os testes usam outra (ONALL_PORTA_TELA) para não esbarrar num OBS aberto.
	static int porta();

	Overlay(Chat &chat, QObject *pai = nullptr);
	~Overlay() override;

	bool ativo() const;
	QString endereco() const;
	// Cria (ou mostra) a fonte "Chat do OnALL" na cena atual. Devolve o erro, se houver.
	QString colocarNaCena();

private:
	void atender(QTcpSocket *s);
	void transmitir(const QByteArray &evento);

	Chat &chat_;
	QTcpServer *servidor_;
	QList<QPointer<QTcpSocket>> ouvintes_;
	QHash<QTcpSocket *, QByteArray> pedidos_;
};
