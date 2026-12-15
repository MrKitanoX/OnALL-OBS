#pragma once
#include "config.hpp"

#include <obs.hpp>

#include <QElapsedTimer>
#include <QObject>

#include <vector>

// Uma saída de live: dona do output, do serviço e das referências aos encoders.
class Transmissao : public QObject {
	Q_OBJECT
public:
	enum class Estado { Parada, Conectando, AoVivo, Reconectando, Parando, Erro };
	Q_ENUM(Estado)

	struct Medidas {
		int kbps = 0;
		int quadros = 0;
		int perdidos = 0;
		int congestao = 0; // 0 a 100
		qint64 segundos = 0;
	};

	explicit Transmissao(QObject *pai = nullptr) : QObject(pai) {}
	~Transmissao() override;

	bool iniciar(const Destino &d);
	void parar();
	void recusar(const QString &erro); // não chegou a começar
	void encerrarJa(); // síncrono: fechar o OBS, trocar de perfil ou de coleção

	Estado estado() const { return estado_; }
	bool ativa() const { return estado_ != Estado::Parada && estado_ != Estado::Erro; }
	bool usandoPrincipal() const { return principal_; }
	bool usandoVertical() const { return vertical_; }
	QString erro() const { return erro_; }
	Medidas medir();

signals:
	void mudou();

private:
	void mudar(Estado e, const QString &erro = {});
	bool falhar(const QString &erro);
	void soltar();
	void conectarSinais();

	static void aoIniciar(void *p, calldata_t *cd);
	static void aoParar(void *p, calldata_t *cd);
	static void aoReconectar(void *p, calldata_t *cd);
	static void aoVoltar(void *p, calldata_t *cd);

	Estado estado_ = Estado::Parada;
	QString erro_;
	bool principal_ = false;
	bool vertical_ = false;

	OBSServiceAutoRelease servico_;
	OBSEncoderAutoRelease video_, audio_, vod_;
	OBSOutputAutoRelease saida_;
	std::vector<OBSSignal> sinais_;

	QElapsedTimer noAr_, janela_;
	uint64_t bytesAntes_ = 0;
	int kbps_ = 0;
};
