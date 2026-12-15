#pragma once
#include "config.hpp"

#include <obs.hpp>

#include <QHash>
#include <QList>
#include <QObject>
#include <QPair>
#include <QString>

#include <vector>

// Tela vertical: um canvas nativo do OBS, salvo junto com a coleção de cenas.
class Vertical : public QObject {
	Q_OBJECT
public:
	static constexpr const char *NOME = "OnALL Vertical";

	explicit Vertical(QObject *pai = nullptr);
	~Vertical() override;

	static OBSCanvasAutoRelease tela(); // nulo quando desativada
	bool ativa() const;
	bool ativar();
	void desativar();

	const ConfigVertical &config() const { return cfg_; }
	// Falha se a tela estiver sendo transmitida ou gravada.
	bool aplicarConfig(const ConfigVertical &c);

	QList<QPair<QString, QString>> cenas() const; // (uuid, nome)
	OBSSourceAutoRelease cenaAtual() const;
	void trocarCena(const QString &uuid);
	QString criarCena(const QString &nome);
	// Copia a cena atual do OBS. preencher = ocupa a altura e corta as laterais.
	QString copiarCenaDoObs(const QString &nome, bool preencher);
	void removerCena(const QString &uuid);

	QString vinculo(const QString &uuidVertical) const { return vinculos_.value(uuidVertical); }
	void vincular(const QString &uuidVertical, const QString &uuidObs);
	void cenaDoObsMudou();

	bool gravando() const { return gravacao_.Get() != nullptr; }
	bool replayAtivo() const { return replay_.Get() != nullptr; }
	bool iniciarGravacao(QString &erro);
	void pararGravacao();
	bool iniciarReplay(QString &erro);
	void pararReplay();
	void salvarReplay();

	void salvar(obs_data_t *dados);
	void carregar(obs_data_t *dados);
	void colecaoPronta();
	void encerrarArquivos();

signals:
	void telaVaiSumir();    // ainda existe: última chance de parar quem usa o vídeo dela
	void mudou();           // ativação, lista de cenas ou cena atual
	void arquivosMudaram(); // gravação ou replay
	void aviso(const QString &texto, bool erro);

private:
	struct obs_video_info info() const;
	static void aoCriarCanvas(void *p, calldata_t *cd);
	static void aoRemoverCanvas(void *p, calldata_t *cd);
	static void aoPararArquivo(void *p, calldata_t *cd);
	static void aoSalvarReplay(void *p, calldata_t *cd);
	OBSOutputAutoRelease criarSaida(const char *tipo, obs_data_t *cfg, QString &erro, OBSEncoderAutoRelease &v,
					OBSEncoderAutoRelease &a);

	ConfigVertical cfg_;
	OBSSignal criado_, removido_;
	QHash<QString, QString> vinculos_;
	QString cenaSalva_;

	OBSEncoderAutoRelease gravV_, gravA_, repV_, repA_;
	OBSOutputAutoRelease gravacao_, replay_;
	std::vector<OBSSignal> sinaisGrav_, sinaisRep_;
};
