#include "painel_chat.hpp"

#include "contas.hpp"
#include "estilo.hpp"
#include "plataformas.hpp"

#include <QAbstractTextDocumentLayout>
#include <QApplication>
#include <QClipboard>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTextDocument>
#include <QToolButton>
#include <QVBoxLayout>

namespace {
const int LIMITE = 500; // mensagens na lista; as mais velhas saem
const int CHAVE = Qt::UserRole;
const int HTML = Qt::UserRole + 1;
const int APAGADA = Qt::UserRole + 2;

QString escapar(const QString &t)
{
	return t.toHtmlEscaped();
}

// Cores muito escuras somem no tema escuro do OBS: clareia.
QString corLegivel(const QString &cor, const QString &plataforma)
{
	QColor c(cor);
	if (!c.isValid())
		c = QColor(plataforma == "youtube" ? "#FF6B6B" : plataforma == "kick" ? "#53FC18" : "#A58BFF");
	if (c.lightnessF() < 0.45)
		c = c.lighter(170);
	return c.name();
}

QString montar(const MensagemChat &m)
{
	QString selos;
	auto selo = [&](const char *texto, const char *fundo) {
		selos += QString("<span style='background:%1;color:#fff;font-size:8pt;font-weight:600'>&nbsp;%2&nbsp;</span> ")
				 .arg(fundo, texto);
	};
	if (m.dono)
		selo("DONO", "#B8860B");
	if (m.moderador)
		selo("MOD", "#1E9E5A");
	if (m.apoiador)
		selo(m.plataforma == "youtube" ? "MEMBRO" : "SUB", "#6C55F5");
	QString html = QString("<img src='logo:%1' width=14 height=14 style='vertical-align:middle'>&nbsp;%2"
			       "<b style='color:%3'>%4</b>")
			       .arg(m.plataforma, selos, corLegivel(m.cor, m.plataforma), escapar(m.autor));
	if (!m.destaque.isEmpty())
		html += QString(" <span style='background:#F0AA28;color:#111;font-weight:700'>&nbsp;%1&nbsp;</span>")
				.arg(escapar(m.destaque));
	return html + ": " + escapar(m.texto);
}

class Desenho : public QStyledItemDelegate {
public:
	using QStyledItemDelegate::QStyledItemDelegate;

	void paint(QPainter *p, const QStyleOptionViewItem &opcao, const QModelIndex &i) const override
	{
		QStyleOptionViewItem o = opcao;
		initStyleOption(&o, i);
		p->save();
		if (o.state & QStyle::State_Selected)
			p->fillRect(o.rect, o.palette.highlight().color().darker(160));
		else if (o.state & QStyle::State_MouseOver)
			p->fillRect(o.rect, QColor(255, 255, 255, 12));
		auto doc = documento(i, o.rect.width(), o.palette.color(QPalette::Text), o.widget);
		p->translate(o.rect.topLeft() + QPoint(6, 3));
		doc->drawContents(p);
		p->restore();
	}

	QSize sizeHint(const QStyleOptionViewItem &opcao, const QModelIndex &i) const override
	{
		const int largura = opcao.widget ? opcao.widget->width() - 24 : 300;
		auto doc = documento(i, largura, Qt::white, opcao.widget);
		return {largura, int(doc->size().height()) + 6};
	}

private:
	std::unique_ptr<QTextDocument> documento(const QModelIndex &i, int largura, const QColor &texto,
						 const QWidget *w) const
	{
		auto doc = std::make_unique<QTextDocument>();
		doc->setDocumentMargin(0);
		if (w)
			doc->setDefaultFont(w->font());
		const qreal dpr = w ? w->devicePixelRatioF() : 1.0;
		for (const QString &p : Chat::plataformas())
			doc->addResource(QTextDocument::ImageResource, QUrl("logo:" + p), Estilo::logo(p, 14, dpr));
		QString html = i.data(HTML).toString();
		if (i.data(APAGADA).toBool())
			html = "<span style='color:#7d8190'><s>" + html + "</s> (apagada)</span>";
		doc->setDefaultStyleSheet(QString("body{color:%1}").arg(texto.name()));
		doc->setHtml("<body>" + html + "</body>");
		doc->setTextWidth(qMax(80, largura - 12));
		return doc;
	}
};
}

PainelChat::PainelChat(Chat &chat, Contas &contas, QWidget *pai) : QWidget(pai), chat_(chat), contas_(contas)
{
	setStyleSheet(Estilo::folha());
	setMinimumWidth(280);
	auto *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(10, 10, 10, 10);
	tudo->setSpacing(8);

	auto *topo = new QHBoxLayout;
	topo->setSpacing(4);
	for (const QString &p : Chat::plataformas()) {
		auto *b = new QToolButton;
		b->setObjectName("mlChip");
		b->setIcon(Estilo::iconeLogo(p, 18));
		b->setToolButtonStyle(Qt::ToolButtonIconOnly);
		b->setIconSize(QSize(18, 18));
		b->setCursor(Qt::PointingHandCursor);
		b->setAutoRaise(true);
		connect(b, &QToolButton::clicked, this, [this, p] {
			const auto e = chat_.estado(p);
			if (e == Chat::Estado::SemPermissao || !contas_.conectada(p))
				emit abrirConta(p);
			else
				QMessageBox::information(this, Plataformas::porId(p).nome, chat_.detalhe(p));
		});
		estados_.insert(p, b);
		topo->addWidget(b);
	}
	topo->addStretch();
	auto *tela = new QPushButton("Na tela");
	tela->setObjectName("mlSecundario");
	tela->setToolTip("Coloca o chat das plataformas na cena atual, como fonte de navegador");
	tela->setCursor(Qt::PointingHandCursor);
	connect(tela, &QPushButton::clicked, this, &PainelChat::colocarNaTela);
	ligar_ = new QPushButton;
	ligar_->setObjectName("mlSecundario");
	ligar_->setCursor(Qt::PointingHandCursor);
	connect(ligar_, &QPushButton::clicked, this, [this] {
		if (chat_.ligado())
			chat_.desligar();
		else
			chat_.ligar();
		atualizarEstados();
	});
	som_ = new QToolButton;
	som_->setObjectName("mlChip");
	som_->setCheckable(true);
	som_->setCursor(Qt::PointingHandCursor);
	som_->setAutoRaise(true);
	som_->setIconSize(QSize(18, 18));
	// Os botões de texto nunca ficam cortados: se faltar espaço, o painel pede mais largura.
	// A largura vem do texto em negrito (o cálculo do Qt ignora o negrito da folha de estilo);
	// o botão de ligar reserva o maior dos dois textos para não pular ao trocar.
	const auto reservar = [](QPushButton *b, const QStringList &textos) {
		b->setProperty("compacto", true);
		QFont f = b->font();
		f.setWeight(QFont::DemiBold);
		int maior = 0;
		for (const QString &t : textos)
			maior = std::max(maior, QFontMetrics(f).horizontalAdvance(t));
		b->setFixedWidth(maior + 2 * 10 + 2 + 12);
	};
	reservar(tela, {tela->text()});
	reservar(ligar_, {"Desligar", "Ligar chat"});
	connect(som_, &QToolButton::clicked, this, [this](bool ligado) { chat_.ligarSom(ligado); });
	connect(&chat_, &Chat::somMudou, this, &PainelChat::mostrarSom);
	mostrarSom();
	topo->addWidget(som_);
	topo->addWidget(tela);
	topo->addWidget(ligar_);
	tudo->addLayout(topo);

	lista_ = new QListWidget;
	lista_->setObjectName("mlChat");
	lista_->setItemDelegate(new Desenho(lista_));
	lista_->setWordWrap(true);
	lista_->setUniformItemSizes(false);
	lista_->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
	lista_->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	lista_->setSelectionMode(QAbstractItemView::SingleSelection);
	lista_->setMouseTracking(true);
	lista_->setContextMenuPolicy(Qt::CustomContextMenu);
	connect(lista_, &QListWidget::customContextMenuRequested, this, &PainelChat::abrirMenu);
	vazio_ = new QLabel;
	vazio_->setObjectName("mlSub");
	vazio_->setAlignment(Qt::AlignCenter);
	vazio_->setWordWrap(true);
	tudo->addWidget(vazio_);
	tudo->addWidget(lista_, 1);

	auto *baixo = new QHBoxLayout;
	baixo->setSpacing(4);
	for (const QString &p : Chat::plataformas()) {
		auto *b = new QToolButton;
		b->setObjectName("mlDestino");
		b->setCheckable(true);
		b->setChecked(true);
		b->setIcon(Estilo::iconeLogo(p, 18));
		b->setToolTip("Enviar para " + Plataformas::porId(p).nome);
		b->setAccessibleName(b->toolTip());
		b->setCursor(Qt::PointingHandCursor);
		destinos_.insert(p, b);
		baixo->addWidget(b);
	}
	caixa_ = new QLineEdit;
	caixa_->setPlaceholderText("Escreva no chat…");
	caixa_->setMaxLength(500);
	connect(caixa_, &QLineEdit::returnPressed, this, &PainelChat::mandar);
	enviar_ = new QPushButton("Enviar");
	enviar_->setObjectName("mlPrincipal");
	enviar_->setCursor(Qt::PointingHandCursor);
	connect(enviar_, &QPushButton::clicked, this, &PainelChat::mandar);
	baixo->addWidget(caixa_, 1);
	baixo->addWidget(enviar_);
	tudo->addLayout(baixo);

	connect(&chat_, &Chat::chegou, this, &PainelChat::adicionar);
	connect(&chat_, &Chat::sumiu, this, [this](const QString &p, const QString &id) {
		const QString chave = p + "|" + id;
		for (int i = lista_->count() - 1; i >= 0; i--)
			if (lista_->item(i)->data(CHAVE).toString() == chave) {
				lista_->item(i)->setData(APAGADA, true);
				break;
			}
	});
	connect(&chat_, &Chat::limpou, this, [this](const QString &p, const QString &autor) {
		for (int i = 0; i < lista_->count(); i++) {
			const MensagemChat m = mensagem(lista_->item(i));
			if (m.plataforma == p && m.autorId == autor)
				lista_->item(i)->setData(APAGADA, true);
		}
	});
	connect(&chat_, &Chat::estadoMudou, this, &PainelChat::atualizarEstados);
	connect(&chat_, &Chat::aviso, this, [this](const QString &t) {
		MensagemChat m;
		m.plataforma = "aviso";
		m.texto = t;
		adicionar(m);
	});
	connect(&contas_, &Contas::mudou, this, &PainelChat::atualizarEstados);
	for (const MensagemChat &m : chat_.recentes())
		adicionar(m);
	atualizarEstados();
}

void PainelChat::adicionar(const MensagemChat &m)
{
	auto *barra = lista_->verticalScrollBar();
	const bool noFim = barra->value() >= barra->maximum() - 4;
	auto *item = new QListWidgetItem;
	if (m.plataforma == "aviso") {
		item->setData(HTML, "<i style='color:#F0AA28'>" + escapar(m.texto) + "</i>");
		item->setFlags(Qt::ItemIsEnabled);
	} else {
		const QString chave = m.plataforma + "|" + m.id;
		item->setData(CHAVE, chave);
		item->setData(HTML, montar(m));
		guardadas_.insert(chave, m);
	}
	lista_->addItem(item);
	while (lista_->count() > LIMITE) {
		std::unique_ptr<QListWidgetItem> velho(lista_->takeItem(0));
		guardadas_.remove(velho->data(CHAVE).toString());
	}
	vazio_->setVisible(false);
	if (noFim)
		lista_->scrollToBottom();
}

void PainelChat::mostrarSom()
{
	const bool ligado = chat_.som();
	som_->setChecked(ligado);
	som_->setIcon(ligado ? Estilo::traco(Estilo::Traco::Sino, "#8E7CFF")
			     : Estilo::traco(Estilo::Traco::SinoMudo, "#8A8F98"));
	som_->setToolTip(ligado ? "Som de mensagem nova: ligado (clique para desligar)"
				: "Som de mensagem nova: desligado (clique para ligar)");
	som_->setAccessibleName(som_->toolTip());
}

MensagemChat PainelChat::mensagem(const QListWidgetItem *item) const
{
	return item ? guardadas_.value(item->data(CHAVE).toString()) : MensagemChat{};
}

void PainelChat::atualizarEstados()
{
	using E = Chat::Estado;
	int prontas = 0;
	for (const QString &p : Chat::plataformas()) {
		auto *b = estados_.value(p);
		const bool conta = contas_.conectada(p);
		b->setVisible(conta);
		const E e = chat_.estado(p);
		const char *cor = e == E::Conectado	? "#2ECC71"
				  : e == E::Erro || e == E::SemPermissao ? "#FF6B6B"
				  : e == E::Desligado			 ? "#8A90A2"
									 : "#F0AA28";
		const QString nome = Plataformas::porId(p).nome;
		// Só o logo, com uma borda na cor do estado (verde conectado, amarelo esperando, vermelho com problema).
		b->setStyleSheet(QString("QToolButton{border:2px solid %1;padding:2px}").arg(cor));
		b->setToolTip(nome + ": " + chat_.detalhe(p));
		b->setAccessibleName(b->toolTip());
		destinos_.value(p)->setVisible(conta && e == E::Conectado);
		if (conta && e == E::Conectado)
			prontas++;
	}
	ligar_->setText(chat_.ligado() ? "Desligar" : "Ligar chat");
	enviar_->setEnabled(prontas > 0);
	caixa_->setEnabled(prontas > 0);
	bool alguma = false;
	for (const QString &p : Chat::plataformas())
		alguma |= contas_.conectada(p);
	if (lista_->count() == 0) {
		vazio_->setText(!alguma ? "Conecte uma conta da Twitch, do YouTube ou do Kick em Configurar › Conta para ver o chat aqui."
				: !chat_.ligado() ? "O chat está desligado."
						  : "As mensagens das plataformas aparecem aqui.");
		vazio_->setVisible(true);
	}
}

void PainelChat::mandar()
{
	const QString texto = caixa_->text().trimmed();
	if (texto.isEmpty())
		return;
	QStringList para;
	for (auto it = destinos_.cbegin(); it != destinos_.cend(); ++it)
		if (it.value()->isVisible() && it.value()->isChecked())
			para << it.key();
	if (para.isEmpty()) {
		QMessageBox::information(this, "Chat", "Marque pelo menos uma plataforma, nos ícones ao lado da caixa de texto.");
		return;
	}
	chat_.enviar(texto, para);
	caixa_->clear();
}

void PainelChat::abrirMenu(const QPoint &onde)
{
	QListWidgetItem *item = lista_->itemAt(onde);
	const MensagemChat m = mensagem(item);
	if (m.id.isEmpty())
		return;
	QMenu menu(this);
	menu.addAction("Responder", this, [this, m] {
		for (auto it = destinos_.cbegin(); it != destinos_.cend(); ++it)
			it.value()->setChecked(it.key() == m.plataforma);
		caixa_->setText("@" + m.autor + " ");
		caixa_->setFocus();
	});
	menu.addAction("Copiar mensagem", this, [m] { QApplication::clipboard()->setText(m.texto); });
	if (chat_.podeModerar(m)) {
		menu.addSeparator();
		menu.addAction("Apagar mensagem", this, [this, m] { chat_.apagar(m); });
		menu.addAction("Silenciar por 10 minutos", this, [this, m] { chat_.silenciar(m, 600); });
		menu.addAction("Banir…", this, [this, m] {
			if (QMessageBox::question(this, "Banir",
						  QString("Banir %1 do chat de %2? Dá para desfazer só pelo site da plataforma.")
							  .arg(m.autor, Plataformas::porId(m.plataforma).nome)) ==
			    QMessageBox::Yes)
				chat_.silenciar(m, 0);
		});
	}
	menu.exec(lista_->viewport()->mapToGlobal(onde));
}
