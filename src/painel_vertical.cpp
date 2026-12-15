#include "painel_vertical.hpp"

#include "encoders.hpp"
#include "estilo.hpp"
#include "janela_transformar.hpp"
#include "previa.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QVBoxLayout>

#include <algorithm>

static void ligado(QPushButton *b, bool sim)
{
	b->setProperty("ligado", sim);
	b->style()->unpolish(b);
	b->style()->polish(b);
}

static bool confirmar(QWidget *pai, const QString &titulo, const QString &texto, const QString &acao)
{
	QMessageBox q(QMessageBox::Question, titulo, texto, QMessageBox::NoButton, pai);
	QPushButton *sim = q.addButton(acao, QMessageBox::DestructiveRole);
	q.addButton("Cancelar", QMessageBox::RejectRole);
	q.exec();
	return q.clickedButton() == sim;
}

PainelVertical::PainelVertical(Gerente *g, QWidget *pai) : QWidget(pai), g_(g), v_(g->vertical())
{
	auto *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(10, 10, 10, 10);
	setStyleSheet(Estilo::folha());
	paginas_ = new QStackedWidget;
	paginas_->addWidget(criarBoasVindas());
	paginas_->addWidget(criarEditor());
	tudo->addWidget(paginas_);

	connect(&v_, &Vertical::mudou, this, &PainelVertical::remontar);
	connect(&v_, &Vertical::arquivosMudaram, this, &PainelVertical::atualizarArquivos);
	connect(&v_, &Vertical::aviso, this, &PainelVertical::mostrarAviso);

	// Fontes também mudam fora do painel (exclusão, renomeação, obs-websocket).
	connect(&conferir_, &QTimer::timeout, this, [this] {
		if (isVisible() && paginas_->currentIndex() == 1)
			remontarFontes();
	});
	conferir_.start(700);
	limparAviso_.setSingleShot(true);
	connect(&limparAviso_, &QTimer::timeout, this, [this] { aviso_->hide(); });
	remontar();
}

QWidget *PainelVertical::criarBoasVindas()
{
	auto *w = new QWidget;
	auto *l = new QVBoxLayout(w);
	auto *texto = new QLabel("A tela vertical é uma segunda tela, com cenas próprias, para TikTok, Shorts e "
				 "Reels. Ela fica salva na coleção de cenas do OBS e usa um pouco mais da GPU.");
	texto->setWordWrap(true);
	texto->setAlignment(Qt::AlignCenter);
	auto *figura = new QLabel;
	figura->setAlignment(Qt::AlignCenter);
	figura->setPixmap(Estilo::traco(Estilo::Traco::Celular, "#7D68FF", 72).pixmap(72, 72));
	auto *b = new QPushButton("Ativar tela vertical");
	b->setObjectName("mlPrincipal");
	b->setCursor(Qt::PointingHandCursor);
	connect(b, &QPushButton::clicked, this, [this] {
		if (!v_.ativar())
			QMessageBox::warning(this, "Tela vertical", "O OBS não conseguiu criar a tela vertical.");
	});
	l->setSpacing(14);
	l->addStretch();
	l->addWidget(figura);
	l->addWidget(texto);
	l->addWidget(b, 0, Qt::AlignCenter);
	l->addStretch();
	return w;
}

QWidget *PainelVertical::criarEditor()
{
	auto *w = new QWidget;
	auto *l = new QVBoxLayout(w);
	l->setContentsMargins(0, 0, 0, 0);

	auto *linhaCena = new QHBoxLayout;
	cenas_ = new QComboBox;
	cenas_->setAccessibleName("Cena vertical");
	connect(cenas_, &QComboBox::activated, this, [this](int i) { v_.trocarCena(cenas_->itemData(i).toString()); });
	auto *menuC = Estilo::botaoIcone(Estilo::Traco::Pontos, "Opções da cena vertical", this);
	connect(menuC, &QPushButton::clicked, this, &PainelVertical::menuCena);
	auto *cfg = Estilo::botaoIcone(Estilo::Traco::Engrenagem, "Configurar tela vertical", this);
	connect(cfg, &QPushButton::clicked, this, &PainelVertical::abrirConfig);
	linhaCena->addWidget(cenas_, 1);
	linhaCena->addWidget(menuC);
	linhaCena->addWidget(cfg);
	l->addLayout(linhaCena);

	auto *divisor = new QSplitter(Qt::Vertical);
	previa_ = new Previa;
	connect(previa_, &Previa::itemSelecionado, this, &PainelVertical::marcarSelecao);
	connect(previa_, &Previa::menuPedido, this, &PainelVertical::menuFonte);
	connect(previa_, &Previa::editarPedido, this, [this] { editarTransformacao(Cena::selecionado()); });
	divisor->addWidget(previa_);

	auto *baixo = new QWidget;
	auto *lb = new QVBoxLayout(baixo);
	lb->setContentsMargins(0, 0, 0, 0);
	fontes_ = new QListWidget;
	fontes_->setObjectName("mlFontes");
	fontes_->setAccessibleName("Fontes da cena vertical");
	fontes_->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(fontes_, &QListWidget::customContextMenuRequested, this,
		[this](const QPoint &p) { menuFonte(fontes_->viewport()->mapToGlobal(p)); });
	connect(fontes_, &QListWidget::currentRowChanged, this, [this](int linha) {
		if (montando_)
			return;
		const auto itens = Cena::itens();
		Cena::selecionar(linha >= 0 && linha < itens.size() ? itens[linha].Get() : nullptr);
	});
	connect(fontes_, &QListWidget::itemChanged, this, [this](QListWidgetItem *i) {
		if (montando_)
			return;
		const auto itens = Cena::itens();
		const int linha = fontes_->row(i);
		if (linha < itens.size())
			obs_sceneitem_set_visible(itens[linha], i->checkState() == Qt::Checked);
	});
	connect(fontes_, &QListWidget::itemDoubleClicked, this, [] {
		if (OBSSceneItem i = Cena::selecionado())
			obs_frontend_open_source_properties(obs_sceneitem_get_source(i));
	});
	lb->addWidget(fontes_, 1);

	auto *barra = new QHBoxLayout;
	auto *mais = Estilo::botaoIcone(Estilo::Traco::Mais, "Adicionar fonte", this);
	connect(mais, &QPushButton::clicked, this, &PainelVertical::menuAdicionarFonte);
	auto *menos = Estilo::botaoIcone(Estilo::Traco::Lixeira, "Remover fonte", this);
	connect(menos, &QPushButton::clicked, this, &PainelVertical::removerFonte);
	auto *sobe = Estilo::botaoIcone(Estilo::Traco::Cima, "Trazer para a frente", this);
	connect(sobe, &QPushButton::clicked, this, [this] { moverFonte(OBS_ORDER_MOVE_UP); });
	auto *desce = Estilo::botaoIcone(Estilo::Traco::Baixo, "Levar para trás", this);
	connect(desce, &QPushButton::clicked, this, [this] { moverFonte(OBS_ORDER_MOVE_DOWN); });
	for (QPushButton *b : {mais, menos, sobe, desce})
		barra->addWidget(b);
	barra->addStretch();
	lb->addLayout(barra);
	divisor->addWidget(baixo);
	divisor->setStretchFactor(0, 3);
	divisor->setStretchFactor(1, 1);
	divisor->setChildrenCollapsible(false);
	l->addWidget(divisor, 1);

	aviso_ = new QLabel;
	aviso_->setWordWrap(true);
	aviso_->hide();
	l->addWidget(aviso_);

	auto *arquivos = new QHBoxLayout;
	arquivos->setSpacing(6);
	gravar_ = new QPushButton;
	gravar_->setObjectName("mlSecundario");
	connect(gravar_, &QPushButton::clicked, this, [this] {
		QString erro;
		if (v_.gravando())
			v_.pararGravacao();
		else if (!v_.iniciarGravacao(erro))
			mostrarAviso(erro, true);
	});
	replay_ = new QPushButton;
	replay_->setObjectName("mlSecundario");
	connect(replay_, &QPushButton::clicked, this, [this] {
		QString erro;
		if (v_.replayAtivo())
			v_.pararReplay();
		else if (!v_.iniciarReplay(erro))
			mostrarAviso(erro, true);
	});
	clipe_ = new QPushButton("Clipe");
	clipe_->setObjectName("mlSecundario");
	clipe_->setIcon(Estilo::traco(Estilo::Traco::Clipe, Estilo::corTexto(this)));
	connect(clipe_, &QPushButton::clicked, this, [this] { v_.salvarReplay(); });
	arquivos->addWidget(gravar_);
	arquivos->addWidget(replay_);
	arquivos->addWidget(clipe_);
	l->addLayout(arquivos);
	atualizarArquivos();
	return w;
}

void PainelVertical::pausar(bool sim)
{
	previa_->pausar(sim);
}

void PainelVertical::soltar()
{
	conferir_.stop();
	previa_->pausar(true);
	previa_->soltarDisplay();
}

void PainelVertical::mostrarAviso(const QString &texto, bool erro)
{
	aviso_->setText(texto);
	aviso_->setStyleSheet(erro ? "color:#F85149" : "color:#3FB950");
	aviso_->show();
	limparAviso_.start(erro ? 12000 : 6000);
}

void PainelVertical::atualizarArquivos()
{
	gravar_->setText(v_.gravando() ? "Parar" : "Gravar");
	gravar_->setIcon(Estilo::traco(v_.gravando() ? Estilo::Traco::Parar : Estilo::Traco::Gravar, "#FF5C6A"));
	gravar_->setToolTip(v_.gravando() ? "Parar a gravação vertical" : "Gravar a tela vertical em um arquivo");
	ligado(gravar_, v_.gravando());
	replay_->setText("Replay");
	replay_->setIcon(Estilo::traco(Estilo::Traco::Replay, Estilo::corTexto(this)));
	replay_->setToolTip(v_.replayAtivo() ? "Replay ligado. Clique para desligar."
					     : "Guarda os últimos segundos na memória para salvar clipes");
	ligado(replay_, v_.replayAtivo());
	clipe_->setEnabled(v_.replayAtivo());
	clipe_->setToolTip(QString("Salva os últimos %1 segundos").arg(v_.config().replaySegundos));
}

void PainelVertical::remontar()
{
	paginas_->setCurrentIndex(v_.ativa() ? 1 : 0);
	OBSSourceAutoRelease atual = v_.cenaAtual();
	const QString uuid = atual ? QString::fromUtf8(obs_source_get_uuid(atual)) : QString();
	cenas_->clear();
	for (const auto &c : v_.cenas()) {
		OBSSourceAutoRelease par = obs_get_source_by_uuid(v_.vinculo(c.first).toUtf8().constData());
		cenas_->addItem(par ? c.second + "  ↔ " + QString::fromUtf8(obs_source_get_name(par)) : c.second, c.first);
	}
	cenas_->setCurrentIndex(cenas_->findData(uuid));
	remontarFontes();
	atualizarArquivos();
}

void PainelVertical::remontarFontes()
{
	const auto itens = Cena::itens();
	QString nova;
	for (const OBSSceneItem &i : itens)
		nova += QString("%1|%2|%3|%4\n")
				.arg(obs_sceneitem_get_id(i))
				.arg(QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(i))))
				.arg(obs_sceneitem_visible(i))
				.arg(obs_sceneitem_locked(i));
	OBSSourceAutoRelease cena = Cena::fonte();
	nova += cena ? obs_source_get_uuid(cena) : "";
	if (nova != assinatura_) {
		assinatura_ = nova;
		montando_ = true;
		fontes_->clear();
		for (const OBSSceneItem &i : itens) {
			QString nome = QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(i)));
			if (obs_sceneitem_locked(i))
				nome += "  (travada)";
			auto *linha = new QListWidgetItem(nome, fontes_);
			linha->setFlags(linha->flags() | Qt::ItemIsUserCheckable);
			linha->setCheckState(obs_sceneitem_visible(i) ? Qt::Checked : Qt::Unchecked);
			linha->setToolTip("Caixa marcada = visível. Dois cliques abrem as propriedades.");
		}
		montando_ = false;
	}
	marcarSelecao();
}

void PainelVertical::marcarSelecao()
{
	const auto itens = Cena::itens();
	int linha = -1;
	for (int i = 0; i < itens.size() && linha < 0; i++)
		if (obs_sceneitem_selected(itens[i]))
			linha = i;
	if (linha == fontes_->currentRow() || itens.size() != fontes_->count())
		return;
	montando_ = true;
	fontes_->setCurrentRow(linha);
	if (linha < 0)
		fontes_->clearSelection();
	montando_ = false;
}

QString PainelVertical::pedirNome(const QString &titulo, const QString &padrao)
{
	QInputDialog d(this);
	d.setWindowTitle(titulo);
	d.setLabelText("Nome:");
	d.setTextValue(padrao);
	d.setOkButtonText("Salvar");
	d.setCancelButtonText("Cancelar");
	return d.exec() == QDialog::Accepted ? d.textValue().trimmed() : QString();
}

void PainelVertical::menuCena()
{
	OBSSourceAutoRelease atual = v_.cenaAtual();
	OBSSourceAutoRelease doObs = obs_frontend_get_current_scene();
	const QString uuid = atual ? QString::fromUtf8(obs_source_get_uuid(atual)) : QString();
	const QString nomeObs = doObs ? QString::fromUtf8(obs_source_get_name(doObs)) : QString();

	QMenu m(this);
	QAction *nova = m.addAction("Nova cena vazia…");
	QMenu *copiar = m.addMenu("Copiar a cena \"" + nomeObs + "\" do OBS");
	QAction *preencher = copiar->addAction("Ocupar a tela toda (corta as laterais)");
	QAction *caber = copiar->addAction("Caber na largura (sobra em cima e embaixo)");
	copiar->setEnabled(doObs);
	m.addSeparator();
	QAction *vincular = m.addAction("Trocar junto com a cena \"" + nomeObs + "\"");
	vincular->setCheckable(true);
	vincular->setEnabled(doObs && atual);
	vincular->setChecked(doObs && v_.vinculo(uuid) == QString::fromUtf8(obs_source_get_uuid(doObs)));
	m.addSeparator();
	QAction *renomear = m.addAction("Renomear…");
	QAction *remover = m.addAction("Remover cena");
	remover->setEnabled(cenas_->count() > 1);

	QAction *a = m.exec(QCursor::pos());
	if (!a)
		return;
	if (a == nova) {
		const QString n = pedirNome("Nova cena vertical", "Vertical");
		if (!n.isEmpty())
			v_.criarCena(n);
	} else if (a == preencher || a == caber) {
		v_.copiarCenaDoObs(nomeObs + " (vertical)", a == preencher);
	} else if (a == vincular) {
		v_.vincular(uuid, vincular->isChecked() ? QString::fromUtf8(obs_source_get_uuid(doObs)) : QString());
	} else if (a == renomear && atual) {
		const QString n = pedirNome("Renomear cena", QString::fromUtf8(obs_source_get_name(atual)));
		if (!n.isEmpty()) {
			obs_source_set_name(atual, n.toUtf8().constData());
			remontar();
		}
	} else if (a == remover && atual) {
		if (confirmar(this, "Remover cena",
			      "Remover a cena vertical \"" + QString::fromUtf8(obs_source_get_name(atual)) +
				      "\"? As fontes continuam nas outras cenas.",
			      "Remover"))
			v_.removerCena(uuid);
	}
}

void PainelVertical::menuAdicionarFonte()
{
	OBSSourceAutoRelease cenaFonte = Cena::fonte();
	obs_scene_t *cena = obs_scene_from_source(cenaFonte);
	if (!cena)
		return;

	QMenu m(this);
	QMenu *existentes = m.addMenu("Usar uma fonte que já existe");
	QMenu *cenasObs = m.addMenu("Usar uma cena do OBS inteira");
	QMenu *novas = m.addMenu("Criar fonte nova");

	QMap<QString, QString> fontes; // nome -> uuid, em ordem alfabética
	obs_enum_sources(
		[](void *p, obs_source_t *s) {
			if (obs_source_get_type(s) == OBS_SOURCE_TYPE_INPUT &&
			    (obs_source_get_output_flags(s) & OBS_SOURCE_VIDEO))
				static_cast<QMap<QString, QString> *>(p)->insert(
					QString::fromUtf8(obs_source_get_name(s)),
					QString::fromUtf8(obs_source_get_uuid(s)));
			return true;
		},
		&fontes);
	for (auto it = fontes.cbegin(); it != fontes.cend(); ++it)
		existentes->addAction(it.key())->setData(it.value());
	existentes->setEnabled(!fontes.isEmpty());

	struct obs_frontend_source_list lista = {};
	obs_frontend_get_scenes(&lista);
	for (size_t i = 0; i < lista.sources.num; i++)
		cenasObs->addAction(QString::fromUtf8(obs_source_get_name(lista.sources.array[i])))
			->setData(QString::fromUtf8(obs_source_get_uuid(lista.sources.array[i])));
	obs_frontend_source_list_free(&lista);

	QMap<QString, QString> tipos;
	const char *id, *semVersao;
	for (size_t i = 0; obs_enum_input_types2(i, &id, &semVersao); i++) {
		const uint32_t f = obs_get_source_output_flags(id);
		if ((f & (OBS_SOURCE_CAP_DISABLED | OBS_SOURCE_DEPRECATED)) || !(f & OBS_SOURCE_VIDEO))
			continue;
		tipos.insert(QString::fromUtf8(obs_source_get_display_name(id)), QString::fromUtf8(id));
	}
	for (auto it = tipos.cbegin(); it != tipos.cend(); ++it)
		novas->addAction(it.key())->setData("tipo:" + it.value());

	QAction *a = m.exec(QCursor::pos());
	if (!a)
		return;
	const QString dado = a->data().toString();
	OBSSourceAutoRelease fonte;
	const bool nova = dado.startsWith("tipo:");
	if (nova) {
		QString nome = pedirNome("Criar fonte", a->text());
		if (nome.isEmpty())
			return;
		for (int n = 2;; n++) {
			OBSSourceAutoRelease repetida = obs_get_source_by_name(nome.toUtf8().constData());
			if (!repetida)
				break;
			nome = QString("%1 %2").arg(a->text()).arg(n);
		}
		fonte = obs_source_create(dado.mid(5).toUtf8().constData(), nome.toUtf8().constData(), nullptr, nullptr);
	} else {
		fonte = obs_get_source_by_uuid(dado.toUtf8().constData());
	}
	obs_sceneitem_t *item = fonte ? obs_scene_add(cena, fonte) : nullptr;
	if (!item) {
		mostrarAviso("Não foi possível adicionar essa fonte.", true);
		return;
	}
	if (obs_source_get_width(fonte) > 0)
		Cena::ajustar(item, Cena::Ajuste::Encaixar);
	Cena::selecionar(item);
	remontarFontes();
	if (nova && obs_source_configurable(fonte))
		obs_frontend_open_source_properties(fonte);
}

void PainelVertical::menuFonte(const QPoint &global)
{
	OBSSceneItem item = Cena::selecionado();
	QMenu m(this);
	if (!item) {
		connect(m.addAction("Adicionar fonte…"), &QAction::triggered, this, &PainelVertical::menuAdicionarFonte,
			Qt::QueuedConnection);
		m.exec(global);
		return;
	}
	obs_source_t *fonte = obs_sceneitem_get_source(item);
	const bool travada = obs_sceneitem_locked(item);
	// Transformar: as mesmas opções do OBS, para a tela vertical.
	QMenu *tr = m.addMenu("Transformar");
	tr->setEnabled(!travada);
	auto opcao = [&](QMenu *menu, const QString &texto, const QString &atalho, auto acao) {
		QAction *a = menu->addAction(texto);
		if (!atalho.isEmpty())
			a->setShortcut(QKeySequence(atalho)); // só para mostrar; quem trata o teclado é a prévia
		connect(a, &QAction::triggered, this, [item, acao] { acao(item); });
		return a;
	};
	opcao(tr, "Editar transformação…", "Ctrl+E", [this](obs_sceneitem_t *i) { editarTransformacao(i); });
	opcao(tr, "Copiar transformação", "Ctrl+Shift+C", [](obs_sceneitem_t *i) { Transformar::copiar(i); });
	opcao(tr, "Colar transformação", "Ctrl+Shift+V", [](obs_sceneitem_t *i) { Transformar::colar(i); })
		->setEnabled(Transformar::temCopia());
	opcao(tr, "Redefinir transformação", "Ctrl+R", [](obs_sceneitem_t *i) { Transformar::redefinir(i); });
	tr->addSeparator();
	opcao(tr, "Girar 90° no sentido horário", {}, [](obs_sceneitem_t *i) { Transformar::girar(i, 90); });
	opcao(tr, "Girar 90° no sentido anti-horário", {}, [](obs_sceneitem_t *i) { Transformar::girar(i, -90); });
	opcao(tr, "Girar 180°", {}, [](obs_sceneitem_t *i) { Transformar::girar(i, 180); });
	tr->addSeparator();
	opcao(tr, "Espelhar na horizontal", {}, [](obs_sceneitem_t *i) { Transformar::espelhar(i, true); });
	opcao(tr, "Espelhar na vertical", {}, [](obs_sceneitem_t *i) { Transformar::espelhar(i, false); });
	tr->addSeparator();
	auto ajuste = [&](const QString &texto, Cena::Ajuste a) {
		opcao(tr, texto, {}, [a](obs_sceneitem_t *i) { Cena::ajustar(i, a); });
	};
	ajuste("Encaixar na tela", Cena::Ajuste::Encaixar);
	ajuste("Esticar na tela", Cena::Ajuste::Esticar);
	ajuste("Preencher a tela (corta o que sobra)", Cena::Ajuste::Preencher);
	ajuste("Tamanho original", Cena::Ajuste::Original);
	tr->addSeparator();
	ajuste("Centralizar na tela", Cena::Ajuste::Centralizar);
	ajuste("Centralizar na vertical", Cena::Ajuste::CentralizarVertical);
	ajuste("Centralizar na horizontal", Cena::Ajuste::CentralizarHorizontal);

	// Escala de filtragem: como a fonte fica ao ser aumentada ou reduzida.
	QMenu *filtro = m.addMenu("Escala de filtragem");
	const enum obs_scale_type atual = obs_sceneitem_get_scale_filter(item);
	const QList<QPair<QString, enum obs_scale_type>> filtros = {
		{"Desativada", OBS_SCALE_DISABLE}, {"Ponto", OBS_SCALE_POINT},     {"Bicúbica", OBS_SCALE_BICUBIC},
		{"Bilinear", OBS_SCALE_BILINEAR},  {"Lanczos", OBS_SCALE_LANCZOS}, {"Área", OBS_SCALE_AREA}};
	for (const auto &fi : filtros) {
		QAction *a = filtro->addAction(fi.first);
		a->setCheckable(true);
		a->setChecked(fi.second == atual);
		const enum obs_scale_type tipo = fi.second;
		connect(a, &QAction::triggered, this, [item, tipo] { obs_sceneitem_set_scale_filter(item, tipo); });
	}
	m.addSeparator();
	connect(m.addAction(travada ? "Destravar" : "Travar posição"), &QAction::triggered, this,
		[item, travada] { obs_sceneitem_set_locked(item, !travada); });
	connect(m.addAction("Filtros"), &QAction::triggered, this, [fonte] { obs_frontend_open_source_filters(fonte); });
	QAction *props = m.addAction("Propriedades");
	props->setEnabled(obs_source_configurable(fonte));
	connect(props, &QAction::triggered, this, [fonte] { obs_frontend_open_source_properties(fonte); });
	m.addSeparator();
	connect(m.addAction("Remover desta cena"), &QAction::triggered, this, &PainelVertical::removerFonte);
	m.exec(global);
	remontarFontes();
}

void PainelVertical::editarTransformacao(obs_sceneitem_t *item)
{
	if (!item || obs_sceneitem_locked(item))
		return;
	JanelaTransformar j(item, this);
	j.exec();
	remontarFontes();
}

void PainelVertical::moverFonte(int ordem)
{
	if (OBSSceneItem i = Cena::selecionado()) {
		obs_sceneitem_set_order(i, (enum obs_order_movement)ordem);
		remontarFontes();
	}
}

void PainelVertical::removerFonte()
{
	if (OBSSceneItem i = Cena::selecionado()) {
		obs_sceneitem_remove(i);
		remontarFontes();
	}
}

void PainelVertical::abrirConfig()
{
	ConfigVertical c = v_.config();
	QDialog d(this);
	d.setWindowTitle("Configurar tela vertical");
	auto *f = new QFormLayout(&d);

	auto *tamanho = new QComboBox;
	tamanho->addItem("1080 × 1920 (recomendado)", QSize(1080, 1920));
	tamanho->addItem("720 × 1280", QSize(720, 1280));
	tamanho->addItem("1440 × 2560", QSize(1440, 2560));
	tamanho->addItem("1080 × 1350 (4:5)", QSize(1080, 1350));
	tamanho->addItem("1080 × 1080 (quadrado)", QSize(1080, 1080));
	tamanho->setCurrentIndex(std::max(0, tamanho->findData(QSize(c.largura, c.altura))));
	f->addRow("Tamanho", tamanho);

	auto *enc = new QComboBox;
	enc->addItem("Automático (recomendado)", "");
	for (const auto &e : Encoders::disponiveis({"h264", "hevc", "av1"}))
		enc->addItem(e.second, e.first);
	enc->setCurrentIndex(std::max(0, enc->findData(c.encoder)));
	f->addRow("Encoder da gravação", enc);

	auto *bit = new QSpinBox;
	bit->setRange(1000, 100000);
	bit->setSingleStep(1000);
	bit->setSuffix(" kbps");
	bit->setValue(c.bitrateGravacao);
	f->addRow("Bitrate da gravação", bit);

	auto *seg = new QSpinBox;
	seg->setRange(5, 600);
	seg->setSuffix(" s");
	seg->setValue(c.replaySegundos);
	f->addRow("Duração do clipe", seg);

	auto *desligar = new QPushButton("Desativar tela vertical…");
	f->addRow("", desligar);
	bool querDesativar = false;
	connect(desligar, &QPushButton::clicked, &d, [&] {
		querDesativar = true;
		d.reject();
	});

	auto *b = new QDialogButtonBox;
	b->addButton("Salvar", QDialogButtonBox::AcceptRole);
	b->addButton("Cancelar", QDialogButtonBox::RejectRole);
	connect(b, &QDialogButtonBox::accepted, &d, &QDialog::accept);
	connect(b, &QDialogButtonBox::rejected, &d, &QDialog::reject);
	f->addRow(b);

	const bool salvar = d.exec() == QDialog::Accepted;
	if (querDesativar) {
		desativar();
		return;
	}
	if (!salvar)
		return;
	const QSize s = tamanho->currentData().toSize();
	c.largura = s.width();
	c.altura = s.height();
	c.encoder = enc->currentData().toString();
	c.bitrateGravacao = bit->value();
	c.replaySegundos = seg->value();
	if (!v_.aplicarConfig(c))
		mostrarAviso("Pare as lives, a gravação e o replay vertical antes de mudar o tamanho.", true);
}

void PainelVertical::desativar()
{
	for (const Destino &d : g_->destinos()) {
		Transmissao *t = g_->live(d.id);
		if (d.vertical && t && t->ativa()) {
			mostrarAviso("Pare as lives verticais antes de desativar a tela.", true);
			return;
		}
	}
	if (confirmar(this, "Desativar tela vertical",
		      "As cenas verticais desta coleção serão apagadas. Suas cenas normais do OBS não mudam.\n\n"
		      "Isso não pode ser desfeito.",
		      "Apagar e desativar"))
		v_.desativar();
}
