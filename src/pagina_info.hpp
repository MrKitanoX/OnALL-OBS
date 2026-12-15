#pragma once
#include "contas.hpp"

#include <QTimer>
#include <QWidget>

class QCheckBox;
class QComboBox;
class QCompleter;
class QFormLayout;
class QLabel;
class QLineEdit;
class QPlainTextEdit;
class QPushButton;
class QStringListModel;

// Página "Live": o que aparece para o público. Mostra só o que cada plataforma aceita.
class PaginaInfo : public QWidget {
	Q_OBJECT
public:
	PaginaInfo(Contas &contas, const InfoLive &info, QWidget *pai = nullptr);
	void trocarPlataforma(const QString &plataforma);
	void contaMudou(); // traz o que já está na plataforma, se a página estiver em branco
	InfoLive info() const;
	bool copiarParaOutras() const;
	QString problema() const; // vazio = pode salvar

private:
	void mostrar(const InfoLive &i);
	void buscar();
	void lerDaPlataforma();

	Contas &contas_;
	QString plataforma_;
	InfoLive base_;
	QList<Categoria> achadas_;
	QTimer espera_;
	int busca_ = 0;

	QFormLayout *forma_;
	QLineEdit *titulo_;
	QLabel *contagem_;
	QPlainTextEdit *descricao_;
	QLineEdit *categoria_;
	QCompleter *completar_;
	QStringListModel *modelo_;
	QLineEdit *tags_;
	QComboBox *idioma_;
	QWidget *classificacoes_;
	QList<QCheckBox *> rotulos_;
	QCheckBox *pago_;
	QComboBox *privacidade_;
	QComboBox *latencia_;
	QWidget *linhaMiniatura_;
	QLineEdit *miniatura_;
	QCheckBox *criancas_;
	QCheckBox *dvr_;
	QCheckBox *sozinha_;
	QCheckBox *copiar_;
	QPushButton *ler_;
	QLabel *situacao_;
	QLabel *limite_;
};
