#pragma once
#include "contas.hpp"

#include <QWidget>

class QCheckBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPushButton;

// Página "Conta" da configuração: cadastro do app, login e desconexão.
class PaginaConta : public QWidget {
	Q_OBJECT
public:
	PaginaConta(Contas &contas, QWidget *pai = nullptr);
	~PaginaConta() override;
	void trocarPlataforma(const QString &plataforma);

signals:
	void mudou();

private:
	void atualizar();
	void situacao(const QString &texto, const char *cor = nullptr);

	Contas &contas_;
	QString plataforma_;
	QWidget *entrada_;
	QWidget *ligada_;
	QWidget *cadastro_; // passo a passo e campos, só quando falta um app
	QLabel *intro_;
	QPushButton *outroApp_;
	QLabel *passos_;
	QLabel *avisoYoutube_;
	QWidget *chatYoutube_; // caixa para ler o chat do YouTube, com a explicação da cota
	QCheckBox *lerChat_;
	QLabel *nome_;
	QLabel *rotuloSegredo_;
	QLineEdit *cliente_;
	QLineEdit *segredo_;
	QPushButton *conectar_;
	QLabel *situacao_;
	bool esperando_ = false;
	bool mostrarCadastro_ = false;
};
