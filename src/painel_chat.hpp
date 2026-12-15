#pragma once
#include "chat.hpp"

#include <QHash>
#include <QWidget>

class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QToolButton;
class Contas;

// Painel "OnALL Chat": mensagens da Twitch, do YouTube e do Kick numa lista só,
// com resposta para uma ou todas as plataformas e moderação pelo menu de cada mensagem.
class PainelChat : public QWidget {
	Q_OBJECT
public:
	PainelChat(Chat &chat, Contas &contas, QWidget *pai = nullptr);

signals:
	void abrirConta(const QString &plataforma); // falta conectar ou dar permissão
	void colocarNaTela();

private:
	void adicionar(const MensagemChat &m);
	void atualizarEstados();
	void abrirMenu(const QPoint &onde);
	void mandar();
	void mostrarSom();
	MensagemChat mensagem(const QListWidgetItem *item) const;

	Chat &chat_;
	Contas &contas_;
	QListWidget *lista_;
	QLineEdit *caixa_;
	QPushButton *enviar_;
	QPushButton *ligar_;
	QToolButton *som_;
	QLabel *vazio_;
	QHash<QString, QToolButton *> destinos_; // para onde vai a resposta
	QHash<QString, QToolButton *> estados_;  // bolinha de cada plataforma no topo
	QHash<QString, MensagemChat> guardadas_;  // "plataforma|id" -> mensagem da lista
};
