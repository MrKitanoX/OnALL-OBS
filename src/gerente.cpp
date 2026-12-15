#include "gerente.hpp"

#include "plataformas.hpp"

#include <obs-module.h>

#include <QUuid>

Gerente::Gerente(QObject *pai) : QObject(pai), vertical_(new Vertical(this)), contas_(new Contas(this))
{
	connect(
		vertical_, &Vertical::telaVaiSumir, this,
		[this] { encerrarVertical(); }, Qt::DirectConnection);
	connect(contas_, &Contas::mudou, this, &Gerente::listaMudou);
}

const Destino *Gerente::destino(const QString &id) const
{
	for (const Destino &d : destinos_)
		if (d.id == id)
			return &d;
	return nullptr;
}

void Gerente::salvar()
{
	if (!Config::salvarDestinos(destinos_))
		blog(LOG_ERROR, "[OnALL] não foi possível salvar as plataformas");
}

bool Gerente::configurada(const Destino &d) const
{
	if (d.usarConta && Contas::suporta(d.plataforma))
		return contas_->conectada(d.plataforma);
	return !d.chave.isEmpty() || (d.plataforma == "outro" && !d.servidor.isEmpty());
}

bool Gerente::ocupada(const QString &id) const
{
	const Transmissao *t = lives_.value(id);
	return preparando(id) || (t && t->ativa());
}

void Gerente::carregarPerfil()
{
	preparando_.clear();
	avisos_.clear();
	transmissoes_.clear();
	qDeleteAll(lives_);
	lives_.clear();
	destinos_ = Config::carregarDestinos();
	emit listaMudou();
}

void Gerente::gravar(const Destino &novo)
{
	Destino d = novo;
	if (d.id.isEmpty())
		d.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	bool achou = false;
	for (Destino &atual : destinos_) {
		if (atual.id == d.id) {
			atual = d;
			achou = true;
		}
	}
	if (!achou)
		destinos_.append(d);
	salvar();
	emit listaMudou();
	if (d.usarConta && ocupada(d.id))
		mandarInfo(d);
}

static QString avisoDeEnvio(const QString &erro)
{
	return erro.isEmpty() ? erro : "As informações da live não foram enviadas. " + erro;
}

void Gerente::mandarInfo(const Destino &d)
{
	const QString id = d.id;
	contas_->aplicar(d, transmissoes_.value(id), this, [this, id](QString erro) {
		avisos_[id] = avisoDeEnvio(erro);
		emit estadoMudou(id);
	});
}

void Gerente::copiarInfo(const Destino &origem)
{
	for (Destino &d : destinos_) {
		if (d.id == origem.id || !d.usarConta || !Contas::suporta(d.plataforma))
			continue;
		// Cada plataforma tem o seu limite de título e de tags.
		d.info.titulo = origem.info.titulo.left(Plataformas::limiteTitulo(d.plataforma));
		d.info.tags = Plataformas::ajustarTags(d.plataforma, origem.info.tags);
		if (ocupada(d.id))
			mandarInfo(d);
	}
	salvar();
}

void Gerente::remover(const QString &id)
{
	preparando_.remove(id);
	avisos_.remove(id);
	delete lives_.take(id);
	destinos_.removeIf([&](const Destino &d) { return d.id == id; });
	salvar();
	emit listaMudou();
}

void Gerente::mover(const QString &id, int passo)
{
	for (int i = 0; i < destinos_.size(); i++) {
		if (destinos_[i].id != id)
			continue;
		const int alvo = i + passo;
		if (alvo < 0 || alvo >= destinos_.size())
			return;
		destinos_.swapItemsAt(i, alvo);
		salvar();
		emit listaMudou();
		return;
	}
}

void Gerente::iniciar(const QString &id)
{
	const Destino *d = destino(id);
	if (!d || ocupada(id))
		return;
	avisos_.remove(id);
	if (!d->usarConta || !Contas::suporta(d->plataforma)) {
		criarLive(id)->iniciar(*d);
		return;
	}

	const int pedido = ++pedido_;
	preparando_[id] = pedido;
	emit estadoMudou(id);
	contas_->preparar(*d, this, [this, id, pedido](Contas::Pronta p) {
		if (preparando_.value(id) != pedido) // a pessoa cancelou enquanto isso
			return;
		preparando_.remove(id);
		if (!p.erro.isEmpty()) {
			criarLive(id)->recusar(p.erro);
			return;
		}
		if (!p.transmissao.isEmpty())
			transmissoes_[id] = p.transmissao;
		// Guarda a última chave da Twitch e do Kick: se a API falhar amanhã, a live ainda começa.
		for (Destino &guardado : destinos_) {
			if (guardado.id == id && p.transmissao.isEmpty() && guardado.chave != p.destino.chave) {
				guardado.chave = p.destino.chave;
				guardado.servidor = p.destino.servidor;
				salvar();
			}
		}
		avisos_[id] = avisoDeEnvio(p.aviso);
		criarLive(id)->iniciar(p.destino);
	});
}

Transmissao *Gerente::criarLive(const QString &id)
{
	if (Transmissao *t = lives_.value(id))
		return t;
	auto *t = new Transmissao(this);
	lives_.insert(id, t);
	connect(t, &Transmissao::mudou, this, [this, id, t] {
		// Parou porque pediram: encerra a live também no YouTube. Se caiu, ela fica aberta.
		if (t->estado() == Transmissao::Estado::Parada && transmissoes_.contains(id))
			contas_->encerrarTransmissao(transmissoes_.take(id));
		emit estadoMudou(id);
	});
	return t;
}

void Gerente::parar(const QString &id)
{
	if (preparando_.remove(id))
		emit estadoMudou(id);
	if (Transmissao *t = lives_.value(id))
		t->parar();
}

void Gerente::iniciarTodas()
{
	for (const Destino &d : QList<Destino>(destinos_))
		if (configurada(d))
			iniciar(d.id);
}

void Gerente::pararTodas()
{
	for (const QString &id : preparando_.keys())
		parar(id);
	for (Transmissao *t : lives_.values())
		if (t->estado() != Transmissao::Estado::Parando)
			t->parar();
}

void Gerente::encerrarVertical()
{
	for (const Destino &d : destinos_)
		if (d.vertical)
			preparando_.remove(d.id);
	for (Transmissao *t : lives_.values())
		if (t->usandoVertical())
			t->encerrarJa();
	vertical_->encerrarArquivos();
}

void Gerente::encerrarTudo()
{
	preparando_.clear();
	for (Transmissao *t : lives_.values())
		t->encerrarJa();
	vertical_->encerrarArquivos();
}

int Gerente::ativas() const
{
	int n = (int)preparando_.size();
	for (Transmissao *t : lives_)
		n += t->ativa();
	return n;
}

void Gerente::liveDoObsComecou()
{
	for (const Destino &d : QList<Destino>(destinos_))
		if (d.comLive && configurada(d))
			iniciar(d.id);
}

void Gerente::liveDoObsParando()
{
	for (const Destino &d : QList<Destino>(destinos_)) {
		if (d.comLive && preparando(d.id))
			parar(d.id);
		Transmissao *t = lives_.value(d.id);
		// Quem usa o encoder da live principal não pode continuar sem ela.
		if (t && t->ativa() && t->estado() != Transmissao::Estado::Parando &&
		    (d.comLive || t->usandoPrincipal()))
			t->parar();
	}
}
