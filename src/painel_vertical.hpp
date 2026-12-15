#pragma once
#include "gerente.hpp"

#include <QTimer>
#include <QWidget>

class Previa;
class QComboBox;
class QLabel;
class QListWidget;
class QMenu;
class QPushButton;
class QStackedWidget;

// Painel "OnALL Vertical": prévia, cenas, fontes, gravação e replay.
class PainelVertical : public QWidget {
	Q_OBJECT
public:
	explicit PainelVertical(Gerente *g, QWidget *pai = nullptr);

	void pausar(bool sim);
	void soltar(); // antes de o OBS destruir a parte gráfica

private:
	QWidget *criarBoasVindas();
	QWidget *criarEditor();
	void remontar();
	void remontarFontes();
	void marcarSelecao();
	void atualizarArquivos();
	void mostrarAviso(const QString &texto, bool erro);

	void menuCena();
	void menuAdicionarFonte();
	void menuFonte(const QPoint &global);
	void moverFonte(int ordem);
	void editarTransformacao(obs_sceneitem_t *item);
	void removerFonte();
	void abrirConfig();
	void desativar();
	QString pedirNome(const QString &titulo, const QString &padrao);

	Gerente *g_;
	Vertical &v_;
	QStackedWidget *paginas_;
	Previa *previa_;
	QComboBox *cenas_;
	QListWidget *fontes_;
	QPushButton *gravar_, *replay_, *clipe_;
	QLabel *aviso_;
	QTimer conferir_, limparAviso_;
	QString assinatura_;
	bool montando_ = false;
};
