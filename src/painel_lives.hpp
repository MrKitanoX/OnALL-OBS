#pragma once
#include "gerente.hpp"

#include <QHash>
#include <QTimer>
#include <QWidget>

class QFrame;
class QLabel;
class QPushButton;
class QVBoxLayout;

// Painel "OnALL OBS": um cartão por plataforma, com logo, estado e medidas.
class PainelLives : public QWidget {
	Q_OBJECT
public:
	explicit PainelLives(Gerente *g, QWidget *pai = nullptr);

signals:
	void abrirVertical();

private:
	struct Linha {
		QFrame *cartao = nullptr;
		QLabel *estado = nullptr;
		QPushButton *botao = nullptr;
	};
	QWidget *criarVazio();
	void remontar();
	void atualizar(const QString &id);
	void atualizarResumo();
	void abrirCadastro(const QString &id);
	void abrirMenu(const QString &id, QWidget *origem);

	Gerente *g_;
	QVBoxLayout *lista_;
	QWidget *vazio_;
	QLabel *titulo_;
	QLabel *resumo_;
	QPushButton *todas_;
	QHash<QString, Linha> linhas_;
	QTimer relogio_;
	QFrame *aviso_ = nullptr; // versão nova disponível
	QLabel *avisoTexto_ = nullptr;
	void mostrarAtualizacao();
};
