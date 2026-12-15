#pragma once
#include "config.hpp"
#include "contas.hpp"
#include "transmissao.hpp"
#include "vertical.hpp"

#include <QHash>
#include <QObject>

// Estado do plugin: lista de destinos do perfil, lives em andamento e tela vertical.
class Gerente : public QObject {
	Q_OBJECT
public:
	explicit Gerente(QObject *pai = nullptr);

	const QList<Destino> &destinos() const { return destinos_; }
	const Destino *destino(const QString &id) const;
	Transmissao *live(const QString &id) const { return lives_.value(id); }
	Vertical &vertical() { return *vertical_; }
	Contas &contas() { return *contas_; }
	// Sem chave nem conta conectada não há como transmitir: fica fora do painel.
	bool configurada(const Destino &d) const;
	bool preparando(const QString &id) const { return preparando_.contains(id); }
	QString aviso(const QString &id) const { return avisos_.value(id); }
	bool ocupada(const QString &id) const; // preparando ou transmitindo

	void carregarPerfil();
	void gravar(const Destino &d); // cria ou atualiza; no ar, já manda as informações para a plataforma
	void copiarInfo(const Destino &origem); // título e tags nas outras contas conectadas
	void remover(const QString &id);
	void mover(const QString &id, int passo);

	void iniciar(const QString &id);
	void parar(const QString &id);
	void iniciarTodas();
	void pararTodas();
	void encerrarTudo();
	void encerrarVertical(); // lives, gravação e replay da tela vertical
	int ativas() const;

	void liveDoObsComecou();
	void liveDoObsParando();

signals:
	void listaMudou();
	void estadoMudou(const QString &id);

private:
	void salvar();
	Transmissao *criarLive(const QString &id);
	void mandarInfo(const Destino &d);
	QList<Destino> destinos_;
	QHash<QString, Transmissao *> lives_;
	Vertical *vertical_;
	Contas *contas_;
	QHash<QString, int> preparando_;        // id -> número do pedido
	QHash<QString, QString> avisos_;
	QHash<QString, QString> transmissoes_;  // id -> live criada no YouTube
	int pedido_ = 0;
};
