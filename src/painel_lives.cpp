#include "painel_lives.hpp"

#include "atualizacao.hpp"
#include "estilo.hpp"
#include "janela_destino.hpp"
#include "plataformas.hpp"

#include <QDesktopServices>
#include <QFrame>
#include <QUrl>
#include <QHBoxLayout>
#include <QLabel>
#include <QLocale>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSet>
#include <QStyle>
#include <QVBoxLayout>

using Estado = Transmissao::Estado;

static const char *VERDE = "#2ECC71", *AMARELO = "#F0AA28", *VERMELHO = "#FF6B6B", *CINZA = "#8A90A2";

static QString tempo(qint64 s)
{
	return QString("%1:%2:%3").arg(s / 3600).arg(s / 60 % 60, 2, 10, QChar('0')).arg(s % 60, 2, 10, QChar('0'));
}

static QString mega(double kbps)
{
	return QLocale(QLocale::Portuguese).toString(kbps / 1000.0, 'f', 1) + " Mbps";
}

static void marcar(QWidget *w, const char *propriedade, const QVariant &valor)
{
	if (w->property(propriedade) == valor)
		return;
	w->setProperty(propriedade, valor);
	w->style()->unpolish(w);
	w->style()->polish(w);
}

PainelLives::PainelLives(Gerente *g, QWidget *pai) : QWidget(pai), g_(g)
{
	setStyleSheet(Estilo::folha());
	setMinimumWidth(310);
	auto *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(10, 10, 10, 10);
	tudo->setSpacing(10);

	auto *topo = new QHBoxLayout;
	auto *textos = new QVBoxLayout;
	textos->setSpacing(1);
	titulo_ = new QLabel;
	titulo_->setObjectName("mlTitulo");
	titulo_->setTextFormat(Qt::RichText);
	resumo_ = new QLabel;
	resumo_->setObjectName("mlSub");
	resumo_->setWordWrap(true);
	textos->addWidget(titulo_);
	textos->addWidget(resumo_);
	topo->addLayout(textos, 1);
	auto *mais = Estilo::botaoIcone(Estilo::Traco::Mais, "Adicionar plataforma", this);
	connect(mais, &QPushButton::clicked, this, [this] { abrirCadastro({}); });
	topo->addWidget(mais, 0, Qt::AlignTop);
	tudo->addLayout(topo);

	// Versão nova no GitHub: um aviso com Baixar e um X para "agora não".
	aviso_ = new QFrame;
	aviso_->setObjectName("mlAviso");
	auto *av = new QHBoxLayout(aviso_);
	av->setContentsMargins(10, 8, 6, 8);
	av->setSpacing(8);
	avisoTexto_ = new QLabel;
	avisoTexto_->setWordWrap(true);
	auto *baixar = new QPushButton("Baixar");
	baixar->setObjectName("mlPrincipal");
	connect(baixar, &QPushButton::clicked, this, [] {
		if (Atualizacao *a = Atualizacao::atual(); a && !a->endereco().isEmpty())
			QDesktopServices::openUrl(QUrl(a->endereco()));
	});
	auto *fechar = new QPushButton("✕");
	fechar->setObjectName("mlAvisoFechar");
	fechar->setToolTip("Agora não (avisa de novo na próxima versão)");
	fechar->setCursor(Qt::PointingHandCursor);
	connect(fechar, &QPushButton::clicked, this, [] {
		if (Atualizacao *a = Atualizacao::atual())
			a->ignorar();
	});
	av->addWidget(avisoTexto_, 1);
	av->addWidget(baixar, 0, Qt::AlignVCenter);
	av->addWidget(fechar, 0, Qt::AlignTop);
	tudo->addWidget(aviso_);
	if (Atualizacao *a = Atualizacao::atual())
		connect(a, &Atualizacao::mudou, this, &PainelLives::mostrarAtualizacao);
	mostrarAtualizacao();

	auto *rolagem = new QScrollArea;
	rolagem->setObjectName("mlRolagem");
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	auto *miolo = new QWidget;
	miolo->setObjectName("mlMiolo");
	auto *caixa = new QVBoxLayout(miolo);
	caixa->setContentsMargins(0, 0, 0, 0);
	vazio_ = criarVazio();
	caixa->addWidget(vazio_);
	lista_ = new QVBoxLayout;
	lista_->setSpacing(8);
	caixa->addLayout(lista_);
	caixa->addStretch();
	rolagem->setWidget(miolo);
	tudo->addWidget(rolagem, 1);

	auto *botoes = new QHBoxLayout;
	botoes->setSpacing(8);
	auto *vertical = new QPushButton("Vertical");
	vertical->setObjectName("mlSecundario");
	vertical->setIcon(Estilo::traco(Estilo::Traco::Celular, Estilo::corTexto(this)));
	vertical->setToolTip("Abre o painel da tela vertical, para TikTok, Shorts e Reels");
	vertical->setCursor(Qt::PointingHandCursor);
	connect(vertical, &QPushButton::clicked, this, &PainelLives::abrirVertical);
	todas_ = new QPushButton;
	todas_->setObjectName("mlPrincipal");
	todas_->setCursor(Qt::PointingHandCursor);
	connect(todas_, &QPushButton::clicked, this, [this] {
		if (g_->ativas())
			g_->pararTodas();
		else
			g_->iniciarTodas();
	});
	botoes->addWidget(vertical);
	botoes->addWidget(todas_, 1);
	tudo->addLayout(botoes);

	connect(g_, &Gerente::listaMudou, this, &PainelLives::remontar);
	connect(g_, &Gerente::estadoMudou, this, [this](const QString &id) {
		atualizar(id);
		atualizarResumo();
	});
	connect(&relogio_, &QTimer::timeout, this, [this] {
		if (!g_->ativas())
			return;
		for (auto it = linhas_.cbegin(); it != linhas_.cend(); ++it)
			atualizar(it.key());
		atualizarResumo();
	});
	relogio_.start(1000);
	remontar();
}

QWidget *PainelLives::criarVazio()
{
	auto *w = new QFrame;
	w->setObjectName("mlCartao");
	auto *l = new QVBoxLayout(w);
	l->setContentsMargins(16, 18, 16, 18);
	l->setSpacing(12);
	auto *texto = new QLabel("Transmita em várias plataformas ao mesmo tempo. Adicione a primeira para começar.");
	texto->setObjectName("mlSub");
	texto->setWordWrap(true);
	texto->setAlignment(Qt::AlignCenter);
	l->addWidget(texto);
	auto *b = new QPushButton("Adicionar plataforma");
	b->setObjectName("mlPrincipal");
	b->setCursor(Qt::PointingHandCursor);
	connect(b, &QPushButton::clicked, this, [this] { abrirCadastro({}); });
	l->addWidget(b);
	return w;
}

void PainelLives::remontar()
{
	linhas_.clear();
	while (QLayoutItem *i = lista_->takeAt(0)) {
		if (i->widget()) {
			i->widget()->hide();
			i->widget()->deleteLater();
		}
		delete i;
	}

	for (const Destino &d : g_->destinos()) {
		if (!g_->configurada(d))
			continue;
		const QString id = d.id;
		Linha l;
		l.cartao = new QFrame;
		l.cartao->setObjectName("mlCartao");
		auto *h = new QHBoxLayout(l.cartao);
		h->setContentsMargins(10, 10, 6, 10);
		h->setSpacing(10);

		auto *logo = new QLabel;
		logo->setPixmap(Estilo::logo(d.plataforma, 38, devicePixelRatioF()));
		logo->setToolTip(Plataformas::porId(d.plataforma).nome);
		h->addWidget(logo);

		auto *textos = new QVBoxLayout;
		textos->setSpacing(2);
		auto *linhaNome = new QHBoxLayout;
		linhaNome->setSpacing(6);
		auto *nome = new QLabel(d.nome);
		nome->setObjectName("mlNome");
		nome->setTextFormat(Qt::PlainText);
		nome->setToolTip(d.nome);
		nome->setMinimumWidth(30);
		linhaNome->addWidget(nome);
		if (d.vertical) {
			auto *etiqueta = new QLabel("9:16");
			etiqueta->setObjectName("mlEtiqueta");
			etiqueta->setToolTip("Usa a tela vertical");
			linhaNome->addWidget(etiqueta);
		}
		linhaNome->addStretch();
		textos->addLayout(linhaNome);
		l.estado = new QLabel;
		l.estado->setObjectName("mlSub");
		l.estado->setWordWrap(true);
		l.estado->setTextFormat(Qt::RichText);
		textos->addWidget(l.estado);
		h->addLayout(textos, 1);

		l.botao = new QPushButton;
		l.botao->setObjectName("mlAcao");
		l.botao->setCursor(Qt::PointingHandCursor);
		connect(l.botao, &QPushButton::clicked, this, [this, id] {
			if (g_->ocupada(id))
				g_->parar(id);
			else
				g_->iniciar(id);
		});
		h->addWidget(l.botao);

		auto *menu = Estilo::botaoIcone(Estilo::Traco::Pontos, "Opções de " + d.nome, this);
		menu->setFixedWidth(24);
		connect(menu, &QPushButton::clicked, this, [this, id, menu] { abrirMenu(id, menu); });
		h->addWidget(menu);

		lista_->addWidget(l.cartao);
		linhas_.insert(id, l);
		atualizar(id);
	}
	vazio_->setVisible(linhas_.isEmpty());
	atualizarResumo();
}

void PainelLives::atualizar(const QString &id)
{
	const auto it = linhas_.constFind(id);
	const Destino *d = g_->destino(id);
	if (it == linhas_.cend() || !d)
		return;
	Transmissao *t = g_->live(id);
	const Estado e = t ? t->estado() : Estado::Parada;
	QString texto, cor = CINZA, dica, borda;
	switch (e) {
	case Estado::Parada:
		texto = d->usarPrincipal ? "Pronta · igual à live do OBS" : "Pronta · " + mega(d->bitrate);
		break;
	case Estado::Conectando:
		texto = "Conectando…";
		cor = AMARELO;
		borda = "atencao";
		break;
	case Estado::Reconectando:
		texto = "Caiu. Reconectando…";
		cor = AMARELO;
		borda = "atencao";
		break;
	case Estado::Parando:
		texto = "Encerrando…";
		cor = AMARELO;
		borda = "atencao";
		break;
	case Estado::Erro:
		texto = t->erro().section('\n', 0, 0).toHtmlEscaped();
		dica = t->erro();
		cor = VERMELHO;
		borda = "erro";
		break;
	case Estado::AoVivo: {
		const auto m = t->medir();
		const double perda = m.quadros ? 100.0 * m.perdidos / m.quadros : 0;
		const bool ruim = perda > 5 || m.congestao > 60;
		texto = QString("Ao vivo · %1 · %2").arg(tempo(m.segundos), mega(m.kbps));
		if (m.perdidos)
			texto += QString(" · %1% perdidos").arg(QLocale(QLocale::Portuguese).toString(perda, 'f', 1));
		cor = ruim ? AMARELO : VERDE;
		borda = ruim ? "atencao" : "aovivo";
		dica = QString("Quadros perdidos pela rede: %1 de %2\nCongestionamento: %3%")
			       .arg(m.perdidos)
			       .arg(m.quadros)
			       .arg(m.congestao);
		break;
	}
	}
	if (g_->preparando(id)) {
		texto = d->plataforma == "youtube" ? "Criando a live no YouTube…" : "Preparando a live…";
		cor = AMARELO;
		borda = "atencao";
		dica.clear();
	} else if (const QString aviso = g_->aviso(id); !aviso.isEmpty() && e != Estado::Erro) {
		texto += "<br>" + aviso.section('\n', 0, 0).toHtmlEscaped();
		dica = aviso;
		borda = "atencao";
	}
	it->estado->setText(QString("<span style='color:%1'>●</span> %2").arg(cor, texto));
	it->estado->setToolTip(dica);
	marcar(it->cartao, "estado", borda);
	const bool ativa = g_->ocupada(id);
	it->botao->setText(!ativa ? "Iniciar" : (e == Estado::AoVivo ? "Parar" : "Cancelar"));
	it->botao->setAccessibleName(it->botao->text() + " " + d->nome);
	marcar(it->botao, "parar", ativa);
}

void PainelLives::atualizarResumo()
{
	int noAr = 0, kbps = 0, previsto = 0;
	QSet<QString> videos; // combinações distintas = quantos vídeos a placa codifica
	for (const Destino &d : g_->destinos()) {
		if (!g_->configurada(d))
			continue;
		Transmissao *t = g_->live(d.id);
		if (t && t->estado() == Estado::AoVivo) {
			noAr++;
			kbps += t->medir().kbps;
		}
		if (!d.usarPrincipal) {
			previsto += d.bitrate + d.bitrateAudio;
			videos.insert(QString("%1|%2|%3|%4").arg(d.vertical).arg(d.encoder).arg(d.bitrate).arg(d.altura));
		}
	}
	const int total = (int)linhas_.size();
	const int ativas = g_->ativas();
	if (noAr) {
		titulo_->setText(QString("<span style='color:%1'>●</span> Ao vivo em %2 %3")
					 .arg(VERDE)
					 .arg(noAr)
					 .arg(noAr == 1 ? "plataforma" : "plataformas"));
		resumo_->setVisible(true);
		resumo_->setText("Enviando " + mega(kbps) + ", sem contar a live do OBS");
	} else {
		titulo_->setText("OnALL OBS");
		resumo_->setText(total ? QString("%1 %2 · precisa de %3 de upload")
						 .arg(total)
						 .arg(total == 1 ? "plataforma" : "plataformas", mega(previsto))
				       : QString());
		resumo_->setVisible(total > 0);
	}
	resumo_->setToolTip(QString("Vídeos codificados ao mesmo tempo: %1\n"
				    "Plataformas com a mesma tela, encoder, bitrate e resolução dividem o mesmo encoder.\n"
				    "O upload da live normal do OBS é somado à parte.")
				    .arg(videos.size()));
	todas_->setVisible(total > 0);
	todas_->setText(ativas ? "Parar todas" : "Iniciar todas");
	todas_->setIcon(Estilo::traco(ativas ? Estilo::Traco::Parar : Estilo::Traco::Transmitir, "#FFFFFF"));
	marcar(todas_, "parar", ativas > 0);
}

void PainelLives::abrirCadastro(const QString &id)
{
	const Destino *atual = id.isEmpty() ? nullptr : g_->destino(id);
	JanelaDestino j(atual ? *atual : Destino{}, !atual, g_, this);
	if (j.exec() != QDialog::Accepted)
		return;
	const Destino d = j.resultado();
	g_->gravar(d);
	if (j.copiarParaOutras())
		g_->copiarInfo(d);
}

void PainelLives::abrirMenu(const QString &id, QWidget *origem)
{
	const bool ativa = g_->ocupada(id);
	QMenu m(this);
	QAction *editar = m.addAction("Configurar");
	QAction *duplicar = m.addAction("Duplicar");
	m.addSeparator();
	QAction *cima = m.addAction("Mover para cima");
	QAction *baixo = m.addAction("Mover para baixo");
	m.addSeparator();
	QAction *remover = m.addAction("Remover");
	remover->setEnabled(!ativa);

	QAction *a = m.exec(origem->mapToGlobal(QPoint(0, origem->height())));
	const Destino *d = g_->destino(id);
	if (!a || !d)
		return;
	if (a == editar) {
		abrirCadastro(id);
	} else if (a == duplicar) {
		Destino copia = *d;
		copia.id.clear();
		copia.nome += " (cópia)";
		g_->gravar(copia);
	} else if (a == cima) {
		g_->mover(id, -1);
	} else if (a == baixo) {
		g_->mover(id, 1);
	} else if (a == remover) {
		QMessageBox q(QMessageBox::Question, "Remover plataforma",
			      "Remover \"" + d->nome + "\"? A chave salva também será apagada.", QMessageBox::NoButton, this);
		QPushButton *sim = q.addButton("Remover", QMessageBox::DestructiveRole);
		q.addButton("Cancelar", QMessageBox::RejectRole);
		q.exec();
		if (q.clickedButton() == sim)
			g_->remover(id);
	}
}

void PainelLives::mostrarAtualizacao()
{
	const Atualizacao *a = Atualizacao::atual();
	const QString v = a ? a->versao() : QString();
	aviso_->setVisible(!v.isEmpty());
	avisoTexto_->setText("<b>OnALL OBS " + v.toHtmlEscaped() +
			     " disponível.</b><br>Feche o OBS e rode o instalador novo. Suas contas e ajustes continuam.");
}
