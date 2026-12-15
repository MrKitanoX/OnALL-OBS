#include "pagina_info.hpp"

#include "plataformas.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QCompleter>
#include <QFileDialog>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPointer>
#include <QPushButton>
#include <QStringListModel>
#include <QVBoxLayout>

static void escolher(QComboBox *c, const QString &v)
{
	const int i = c->findData(v);
	c->setCurrentIndex(i < 0 ? 0 : i);
}

PaginaInfo::PaginaInfo(Contas &contas, const InfoLive &info, QWidget *pai) : QWidget(pai), contas_(contas), base_(info)
{
	auto *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(0, 0, 0, 0);
	tudo->setSpacing(10);
	forma_ = new QFormLayout;
	forma_->setVerticalSpacing(9);
	tudo->addLayout(forma_);

	titulo_ = new QLineEdit;
	contagem_ = new QLabel;
	contagem_->setObjectName("mlSub");
	contagem_->setAlignment(Qt::AlignRight);
	connect(titulo_, &QLineEdit::textChanged, this, [this](const QString &t) {
		contagem_->setText(QString("%1 de %2").arg(t.size()).arg(Plataformas::limiteTitulo(plataforma_)));
	});
	auto *caixaTitulo = new QVBoxLayout;
	caixaTitulo->setSpacing(2);
	caixaTitulo->addWidget(titulo_);
	caixaTitulo->addWidget(contagem_);
	forma_->addRow("Título", caixaTitulo);

	descricao_ = new QPlainTextEdit;
	descricao_->setFixedHeight(84);
	descricao_->setTabChangesFocus(true);
	forma_->addRow("Descrição", descricao_);

	categoria_ = new QLineEdit;
	categoria_->setPlaceholderText("Digite para buscar");
	categoria_->setClearButtonEnabled(true);
	modelo_ = new QStringListModel(this);
	completar_ = new QCompleter(modelo_, this);
	completar_->setCompletionMode(QCompleter::UnfilteredPopupCompletion);
	completar_->setCaseSensitivity(Qt::CaseInsensitive);
	completar_->setMaxVisibleItems(10);
	categoria_->setCompleter(completar_);
	espera_.setSingleShot(true);
	espera_.setInterval(350);
	connect(&espera_, &QTimer::timeout, this, &PaginaInfo::buscar);
	connect(categoria_, &QLineEdit::textEdited, this, [this] { espera_.start(); });
	forma_->addRow("Categoria", categoria_);

	tags_ = new QLineEdit;
	tags_->setPlaceholderText("Separe por vírgula");
	forma_->addRow("Tags", tags_);

	idioma_ = new QComboBox;
	for (const auto &[nome, id] : QList<QPair<QString, QString>>{{"Não mudar", ""},
								      {"Português", "pt"},
								      {"Inglês", "en"},
								      {"Espanhol", "es"},
								      {"Francês", "fr"},
								      {"Alemão", "de"},
								      {"Italiano", "it"},
								      {"Japonês", "ja"},
								      {"Coreano", "ko"},
								      {"Outro", "other"}})
		idioma_->addItem(nome, id);
	forma_->addRow("Idioma", idioma_);

	classificacoes_ = new QWidget;
	auto *grade = new QGridLayout(classificacoes_);
	grade->setContentsMargins(0, 0, 0, 0);
	int n = 0;
	for (const auto &c : Plataformas::classificacoesTwitch()) {
		auto *k = new QCheckBox(c.second);
		k->setProperty("id", c.first);
		rotulos_.append(k);
		grade->addWidget(k, n / 2, n % 2);
		n++;
	}
	forma_->addRow("Avisos de conteúdo", classificacoes_);
	pago_ = new QCheckBox("Esta live tem patrocínio ou publicidade");
	forma_->addRow(QString(), pago_);

	privacidade_ = new QComboBox;
	privacidade_->addItem("Pública", "public");
	privacidade_->addItem("Não listada", "unlisted");
	privacidade_->addItem("Particular", "private");
	forma_->addRow("Quem pode ver", privacidade_);

	latencia_ = new QComboBox;
	latencia_->addItem("Normal (melhor qualidade)", "normal");
	latencia_->addItem("Baixa", "low");
	latencia_->addItem("Ultrabaixa (até 1080p)", "ultraLow");
	forma_->addRow("Atraso do chat", latencia_);

	linhaMiniatura_ = new QWidget;
	auto *lm = new QHBoxLayout(linhaMiniatura_);
	lm->setContentsMargins(0, 0, 0, 0);
	miniatura_ = new QLineEdit;
	miniatura_->setPlaceholderText("Opcional");
	miniatura_->setClearButtonEnabled(true);
	auto *procurar = new QPushButton("Escolher…");
	procurar->setAutoDefault(false);
	connect(procurar, &QPushButton::clicked, this, [this] {
		const QString f = QFileDialog::getOpenFileName(this, "Escolher miniatura", miniatura_->text(),
							       "Imagens (*.jpg *.jpeg *.png)");
		if (!f.isEmpty())
			miniatura_->setText(f);
	});
	lm->addWidget(miniatura_, 1);
	lm->addWidget(procurar);
	forma_->addRow("Miniatura", linhaMiniatura_);

	criancas_ = new QCheckBox("Conteúdo feito para crianças");
	dvr_ = new QCheckBox("Deixar o público voltar a live");
	sozinha_ = new QCheckBox("Encerrar no YouTube se o vídeo parar");
	sozinha_->setToolTip("O YouTube encerra a live cerca de um minuto depois de parar de receber vídeo.\n"
			     "Desligue se a sua internet costuma cair por mais tempo.");
	forma_->addRow(QString(), criancas_);
	forma_->addRow(QString(), dvr_);
	forma_->addRow(QString(), sozinha_);

	limite_ = new QLabel("O Kick só deixa programas mudarem título, categoria e tags.");
	limite_->setObjectName("mlSub");
	limite_->setWordWrap(true);
	tudo->addWidget(limite_);

	copiar_ = new QCheckBox("Usar este título e estas tags nas outras contas conectadas");
	tudo->addWidget(copiar_);
	ler_ = new QPushButton;
	ler_->setObjectName("mlSecundario");
	ler_->setAutoDefault(false);
	connect(ler_, &QPushButton::clicked, this, &PaginaInfo::lerDaPlataforma);
	tudo->addWidget(ler_, 0, Qt::AlignLeft);
	situacao_ = new QLabel;
	situacao_->setWordWrap(true);
	situacao_->setTextFormat(Qt::PlainText);
	situacao_->hide();
	tudo->addWidget(situacao_);
	tudo->addStretch();
	mostrar(info);
}

void PaginaInfo::mostrar(const InfoLive &i)
{
	titulo_->setText(i.titulo);
	descricao_->setPlainText(i.descricao);
	categoria_->setText(i.categoria);
	base_.categoriaId = i.categoriaId;
	base_.categoria = i.categoria;
	tags_->setText(i.tags.join(", "));
	escolher(idioma_, i.idioma);
	for (QCheckBox *k : rotulos_)
		k->setChecked(i.classificacoes.contains(k->property("id").toString()));
	pago_->setChecked(i.conteudoPago);
	escolher(privacidade_, i.privacidade);
	escolher(latencia_, i.latencia);
	miniatura_->setText(i.miniatura);
	criancas_->setChecked(i.paraCriancas);
	dvr_->setChecked(i.dvr);
	sozinha_->setChecked(i.encerrarSozinha);
}

void PaginaInfo::trocarPlataforma(const QString &p)
{
	if (!plataforma_.isEmpty() && p != plataforma_) { // a categoria de uma não existe na outra
		categoria_->clear();
		base_.categoriaId.clear();
		base_.categoria.clear();
	}
	plataforma_ = p;
	busca_++;
	achadas_.clear();
	const bool yt = p == "youtube", tw = p == "twitch";
	forma_->setRowVisible(descricao_, yt);
	forma_->setRowVisible(idioma_, yt || tw);
	forma_->setRowVisible(classificacoes_, tw);
	forma_->setRowVisible(pago_, tw);
	forma_->setRowVisible(privacidade_, yt);
	forma_->setRowVisible(latencia_, yt);
	forma_->setRowVisible(linhaMiniatura_, yt);
	for (QCheckBox *k : {criancas_, dvr_, sozinha_})
		forma_->setRowVisible(k, yt);
	limite_->setVisible(p == "kick");
	tags_->setToolTip(tw ? "Até 10 tags de 25 letras, sem espaços nem símbolos."
			     : (yt ? "Até cerca de 480 letras no total." : "Até 10 tags."));
	titulo_->setMaxLength(Plataformas::limiteTitulo(p));
	emit titulo_->textChanged(titulo_->text());
	ler_->setText(yt ? QString("Copiar da última live") : QString (tw ? "Copiar o que está na Twitch" : "Copiar o que está no Kick"));
}

void PaginaInfo::contaMudou()
{
	if (contas_.conectada(plataforma_) && titulo_->text().isEmpty() && tags_->text().isEmpty())
		lerDaPlataforma();
}

void PaginaInfo::lerDaPlataforma()
{
	ler_->setEnabled(false);
	const QString p = plataforma_;
	contas_.lerInfo(p, this, [this, p](InfoLive i, QString erro) {
		ler_->setEnabled(true);
		if (p != plataforma_)
			return;
		situacao_->setVisible(!erro.isEmpty());
		situacao_->setText(erro);
		if (!erro.isEmpty())
			return;
		i.miniatura = miniatura_->text();
		i.encerrarSozinha = sozinha_->isChecked();
		mostrar(i);
	});
}

void PaginaInfo::buscar()
{
	const QString texto = categoria_->text().trimmed();
	if (texto.size() < (plataforma_ == "kick" ? 3 : 2))
		return;
	const int vez = ++busca_;
	contas_.buscarCategorias(plataforma_, texto, this, [this, vez](QList<Categoria> lista, QString erro) {
		if (vez != busca_)
			return;
		achadas_ = lista;
		QStringList nomes;
		for (const Categoria &c : lista)
			nomes << c.nome;
		modelo_->setStringList(nomes);
		situacao_->setVisible(!erro.isEmpty());
		situacao_->setText(erro);
		if (!nomes.isEmpty() && categoria_->hasFocus())
			completar_->complete();
	});
}

InfoLive PaginaInfo::info() const
{
	InfoLive i = base_;
	i.titulo = titulo_->text().trimmed();
	i.descricao = descricao_->toPlainText().trimmed();
	const QString nome = categoria_->text().trimmed();
	if (nome.compare(base_.categoria, Qt::CaseInsensitive)) {
		i.categoriaId.clear();
		i.categoria = nome;
		for (const Categoria &c : achadas_) {
			if (!c.nome.compare(nome, Qt::CaseInsensitive)) {
				i.categoriaId = c.id;
				i.categoria = c.nome;
				break;
			}
		}
	}
	i.tags = Plataformas::ajustarTags(plataforma_, tags_->text().split(','));
	i.idioma = idioma_->currentData().toString();
	i.classificacoes.clear();
	for (QCheckBox *k : rotulos_)
		if (k->isChecked())
			i.classificacoes << k->property("id").toString();
	i.conteudoPago = pago_->isChecked();
	i.privacidade = privacidade_->currentData().toString();
	i.latencia = latencia_->currentData().toString();
	i.miniatura = miniatura_->text().trimmed();
	i.paraCriancas = criancas_->isChecked();
	i.dvr = dvr_->isChecked();
	i.encerrarSozinha = sozinha_->isChecked();
	return i;
}

bool PaginaInfo::copiarParaOutras() const
{
	return copiar_->isChecked();
}

QString PaginaInfo::problema() const
{
	const InfoLive i = info();
	if (plataforma_ == "youtube" && i.titulo.isEmpty())
		return "O YouTube exige um título para a live.";
	if (!i.categoria.isEmpty() && i.categoriaId.isEmpty())
		return "Não encontrei a categoria \"" + i.categoria + "\". Escolha uma da lista que aparece ao digitar.";
	if (i.titulo.contains('<') || i.titulo.contains('>') || i.descricao.contains('<') || i.descricao.contains('>'))
		return plataforma_ == "youtube" ? QString("O YouTube não aceita os sinais < e > no título nem na descrição.") : QString();
	return {};
}
