#pragma once
#include "config.hpp"

#include <QDialog>

class Gerente;
class PaginaConta;
class PaginaInfo;
class QCheckBox;
class QComboBox;
class QFormLayout;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QSpinBox;
class QStackedWidget;
class QWidget;

// Configuração de uma plataforma: primeiro a escolha, depois as páginas
// Conta, Live, Transmissão, Vídeo e Áudio.
class JanelaDestino : public QDialog {
	Q_OBJECT
public:
	JanelaDestino(const Destino &d, bool novo, Gerente *g, QWidget *pai);
	Destino resultado() const;
	bool copiarParaOutras() const;

private:
	enum Pagina { Conta, Live, Transmissao, Video, Audio };
	QWidget *criarEscolha();
	QWidget *criarConfiguracao();
	QWidget *criarTransmissao();
	QWidget *criarVideo();
	QWidget *criarAudio();
	void abrirPlataforma(const QString &id);
	void irPara(Pagina p);
	void atualizar();
	void montarOpcoesDoEncoder();
	void conferir();
	bool comConta() const;

	Gerente *g_;
	Destino base_;
	const bool novo_;
	const bool noAr_;
	bool nomeManual_ = false;

	QStackedWidget *etapas_;
	QWidget *rodape_;
	QLabel *logo_;
	QLabel *titulo_;
	QPushButton *trocar_;
	QListWidget *menu_;
	QStackedWidget *paginas_;
	PaginaConta *conta_;
	PaginaInfo *info_;
	QLabel *travado_;

	QFormLayout *formaEnvio_;
	QLineEdit *nome_;
	QCheckBox *usarConta_;
	QComboBox *servidor_;
	QWidget *linhaChave_;
	QLineEdit *chave_;
	QLabel *linkChave_;
	QLabel *aviso_;
	QCheckBox *comLive_;
	QSpinBox *atraso_;
	QSpinBox *tentativas_;
	QCheckBox *ajustarRede_;

	QComboBox *tela_;
	QComboBox *qualidade_;
	QWidget *propria_;
	QComboBox *encoder_;
	QSpinBox *bitrate_;
	QLabel *avisoBitrate_;
	QFormLayout *formaVideo_;
	QComboBox *resolucao_;
	QComboBox *fps_;
	QSpinBox *keyframe_;
	QFormLayout *formaExtra_;
	QWidget *extra_;
	QList<QWidget *> opcoes_;

	QFormLayout *formaAudio_;
	QWidget *audioProprio_;
	QLabel *audioDoObs_;
	QComboBox *bitrateAudio_;
	QComboBox *faixa_;
	QComboBox *vod_;
};
