#include "janela_destino.hpp"

#include "encoders.hpp"
#include "estilo.hpp"
#include "gerente.hpp"
#include "pagina_conta.hpp"
#include "pagina_info.hpp"
#include "plataformas.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSpinBox>
#include <QStackedWidget>
#include <QToolButton>
#include <QUuid>
#include <QVBoxLayout>

static QComboBox *faixas(bool comNenhuma)
{
	auto *c = new QComboBox;
	if (comNenhuma)
		c->addItem("Desligada", 0);
	for (int i = 1; i <= 6; i++)
		c->addItem(QString("Faixa %1").arg(i), i);
	return c;
}

static void escolher(QComboBox *c, const QVariant &v)
{
	const int i = c->findData(v);
	c->setCurrentIndex(i < 0 ? 0 : i);
}

static QLabel *nota(const QString &texto = {})
{
	auto *l = new QLabel(texto);
	l->setObjectName("mlSub");
	l->setWordWrap(true);
	return l;
}

static QFormLayout *formulario(QWidget *dono)
{
	auto *f = new QFormLayout(dono);
	f->setContentsMargins(0, 0, 0, 0);
	f->setVerticalSpacing(9);
	return f;
}

// Formulários empilhados na mesma página ficam com os campos na mesma coluna.
static void alinhar(QFormLayout *f)
{
	for (int i = 0; i < f->rowCount(); i++)
		if (QLayoutItem *r = f->itemAt(i, QFormLayout::LabelRole); r && r->widget())
			r->widget()->setMinimumWidth(145);
}

JanelaDestino::JanelaDestino(const Destino &d, bool novo, Gerente *g, QWidget *pai)
	: QDialog(pai), g_(g), base_(d), novo_(novo), noAr_(!novo && g->ocupada(d.id))
{
	if (base_.id.isEmpty()) // a live do YouTube usa este número para achar a própria entrada de vídeo
		base_.id = QUuid::createUuid().toString(QUuid::WithoutBraces);
	setStyleSheet(Estilo::folha());
	auto *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(18, 16, 18, 16);
	tudo->setSpacing(14);
	etapas_ = new QStackedWidget;
	tudo->addWidget(etapas_, 1);

	rodape_ = new QWidget;
	auto *r = new QHBoxLayout(rodape_);
	r->setContentsMargins(0, 0, 0, 0);
	r->addStretch();
	auto *cancelar = new QPushButton("Cancelar");
	cancelar->setObjectName("mlSecundario");
	cancelar->setAutoDefault(false);
	connect(cancelar, &QPushButton::clicked, this, &QDialog::reject);
	auto *salvar = new QPushButton(novo ? "Adicionar" : (noAr_ ? "Salvar e atualizar a live" : "Salvar"));
	salvar->setObjectName("mlPrincipal");
	salvar->setDefault(true);
	connect(salvar, &QPushButton::clicked, this, &JanelaDestino::conferir);
	r->addWidget(cancelar);
	r->addWidget(salvar);
	tudo->addWidget(rodape_);

	etapas_->addWidget(criarEscolha());
	etapas_->addWidget(criarConfiguracao());
	if (novo) {
		setWindowTitle("Adicionar plataforma");
		rodape_->hide();
		setFixedSize(580, 252); // só a grade; a segunda etapa é bem mais alta
	} else {
		abrirPlataforma(d.plataforma);
	}
}

// ---------------------------------------------------------------- primeira etapa

QWidget *JanelaDestino::criarEscolha()
{
	auto *w = new QWidget;
	auto *v = new QVBoxLayout(w);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(14);
	auto *t = new QLabel("Onde você quer transmitir?");
	t->setObjectName("mlTitulo");
	v->addWidget(t);
	auto *grade = new QGridLayout;
	grade->setSpacing(8);
	int i = 0;
	for (const Plataforma &p : Plataformas::todas()) {
		auto *b = new QToolButton;
		b->setObjectName("mlPlataforma");
		b->setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
		b->setIcon(Estilo::iconeLogo(p.id, 36));
		b->setIconSize(QSize(36, 36));
		b->setText(p.id == "outro" ? QString("Outro") : p.nome);
		b->setToolTip(p.nome);
		b->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
		b->setMinimumHeight(78);
		b->setCursor(Qt::PointingHandCursor);
		connect(b, &QToolButton::clicked, this, [this, id = p.id] { abrirPlataforma(id); });
		grade->addWidget(b, i / 5, i % 5);
		i++;
	}
	v->addLayout(grade);
	v->addStretch();
	return w;
}

// ----------------------------------------------------------------- segunda etapa

QWidget *JanelaDestino::criarConfiguracao()
{
	auto *w = new QWidget;
	auto *v = new QVBoxLayout(w);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(14);

	auto *topo = new QHBoxLayout;
	topo->setSpacing(12);
	logo_ = new QLabel;
	titulo_ = new QLabel;
	titulo_->setObjectName("mlTitulo");
	trocar_ = new QPushButton("Trocar plataforma");
	trocar_->setObjectName("mlSecundario");
	trocar_->setAutoDefault(false);
	trocar_->setVisible(novo_);
	connect(trocar_, &QPushButton::clicked, this, [this] {
		etapas_->setCurrentIndex(0);
		rodape_->hide();
		setFixedSize(580, 252);
	});
	topo->addWidget(logo_);
	topo->addWidget(titulo_, 1);
	topo->addWidget(trocar_);
	v->addLayout(topo);

	auto *meio = new QHBoxLayout;
	meio->setSpacing(18);
	menu_ = new QListWidget;
	menu_->setObjectName("mlMenu");
	menu_->setFixedWidth(138);
	for (const char *nome : {"Conta", "Live", "Transmissão", "Vídeo", "Áudio"})
		menu_->addItem(nome);
	meio->addWidget(menu_);

	conta_ = new PaginaConta(g_->contas());
	info_ = new PaginaInfo(g_->contas(), base_.info);
	travado_ = nota("A live está no ar. Pare a live para mudar estas opções.");
	travado_->setVisible(noAr_);
	paginas_ = new QStackedWidget;
	for (QWidget *p : {(QWidget *)conta_, (QWidget *)info_, criarTransmissao(), criarVideo(), criarAudio()}) {
		auto *rolar = new QScrollArea;
		rolar->setObjectName("mlRolagem");
		rolar->setWidgetResizable(true);
		rolar->setFrameShape(QFrame::NoFrame);
		rolar->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
		auto *miolo = new QWidget;
		miolo->setObjectName("mlMiolo");
		auto *m = new QVBoxLayout(miolo);
		m->setContentsMargins(0, 0, 10, 0);
		m->addWidget(p);
		rolar->setWidget(miolo);
		if (noAr_ && paginas_->count() != Live)
			p->setEnabled(false);
		paginas_->addWidget(rolar);
	}
	auto *lado = new QVBoxLayout;
	lado->addWidget(travado_);
	lado->addWidget(paginas_, 1);
	meio->addLayout(lado, 1);
	v->addLayout(meio, 1);

	connect(menu_, &QListWidget::currentRowChanged, this, [this](int i) {
		paginas_->setCurrentIndex(i);
		travado_->setVisible(noAr_ && i != Live);
	});
	connect(conta_, &PaginaConta::mudou, this, [this] {
		const bool sim = g_->contas().conectada(base_.plataforma);
		if (sim)
			usarConta_->setChecked(true);
		atualizar();
		if (sim) {
			info_->contaMudou();
			irPara(Live);
		}
	});
	return w;
}

QWidget *JanelaDestino::criarTransmissao()
{
	auto *w = new QWidget;
	formaEnvio_ = formulario(w);
	nome_ = new QLineEdit(base_.nome);
	nomeManual_ = !base_.nome.isEmpty() && base_.nome != Plataformas::porId(base_.plataforma).nome;
	connect(nome_, &QLineEdit::textEdited, this, [this] { nomeManual_ = true; });
	formaEnvio_->addRow("Nome no painel", nome_);

	usarConta_ = new QCheckBox("Pegar servidor e chave da conta conectada");
	usarConta_->setChecked(novo_ || base_.usarConta);
	connect(usarConta_, &QCheckBox::toggled, this, &JanelaDestino::atualizar);
	formaEnvio_->addRow(QString(), usarConta_);

	servidor_ = new QComboBox;
	formaEnvio_->addRow("Servidor", servidor_);
	linhaChave_ = new QWidget;
	auto *lc = new QHBoxLayout(linhaChave_);
	lc->setContentsMargins(0, 0, 0, 0);
	chave_ = new QLineEdit(base_.chave);
	chave_->setEchoMode(QLineEdit::Password);
	auto *ver = new QPushButton("Mostrar");
	ver->setCheckable(true);
	ver->setAutoDefault(false);
	connect(ver, &QPushButton::toggled, this, [this, ver](bool sim) {
		chave_->setEchoMode(sim ? QLineEdit::Normal : QLineEdit::Password);
		ver->setText(sim ? "Ocultar" : "Mostrar");
	});
	lc->addWidget(chave_, 1);
	lc->addWidget(ver);
	formaEnvio_->addRow("Chave de transmissão", linhaChave_);
	linkChave_ = new QLabel;
	linkChave_->setOpenExternalLinks(true);
	formaEnvio_->addRow(QString(), linkChave_);
	aviso_ = nota();
	formaEnvio_->addRow(QString(), aviso_);

	comLive_ = new QCheckBox("Iniciar e parar junto com a live do OBS");
	comLive_->setChecked(base_.comLive);
	formaEnvio_->addRow(QString(), comLive_);

	atraso_ = new QSpinBox;
	atraso_->setRange(0, 900);
	atraso_->setSuffix(" s");
	atraso_->setSpecialValueText("Sem atraso");
	atraso_->setValue(base_.atraso);
	atraso_->setToolTip("Segura o vídeo por alguns segundos antes de enviar. Útil contra quem assiste para atrapalhar o jogo.");
	formaEnvio_->addRow("Atraso da live", atraso_);
	tentativas_ = new QSpinBox;
	tentativas_->setRange(0, 1000);
	tentativas_->setSpecialValueText("Não reconectar");
	tentativas_->setSuffix(" tentativas");
	tentativas_->setValue(base_.tentativas);
	formaEnvio_->addRow("Se a conexão cair", tentativas_);
	ajustarRede_ = new QCheckBox("Baixar o bitrate sozinho quando a internet apertar");
	ajustarRede_->setToolTip("Usa um encoder só para esta plataforma, para não baixar a qualidade das outras.");
	ajustarRede_->setChecked(base_.ajustarRede);
	formaEnvio_->addRow(QString(), ajustarRede_);
	return w;
}

QWidget *JanelaDestino::criarVideo()
{
	auto *w = new QWidget;
	auto *v = new QVBoxLayout(w);
	v->setContentsMargins(0, 0, 0, 0);
	v->setSpacing(9);
	auto *cima = new QWidget;
	auto *f = formulario(cima);
	tela_ = new QComboBox;
	tela_->addItem("Principal (horizontal)", false);
	tela_->addItem("Vertical", true);
	escolher(tela_, base_.vertical);
	f->addRow("Tela", tela_);
	qualidade_ = new QComboBox;
	qualidade_->addItem("Qualidade própria", false);
	qualidade_->addItem("Igual à live do OBS (não gasta GPU a mais)", true);
	escolher(qualidade_, base_.usarPrincipal);
	f->addRow("Qualidade", qualidade_);
	v->addWidget(cima);

	propria_ = new QWidget;
	formaVideo_ = formulario(propria_);
	encoder_ = new QComboBox;
	formaVideo_->addRow("Encoder", encoder_);
	bitrate_ = new QSpinBox;
	bitrate_->setRange(500, 51000);
	bitrate_->setSingleStep(500);
	bitrate_->setSuffix(" kbps");
	bitrate_->setValue(base_.bitrate);
	formaVideo_->addRow("Bitrate de vídeo", bitrate_);
	avisoBitrate_ = nota();
	formaVideo_->addRow(QString(), avisoBitrate_);
	resolucao_ = new QComboBox;
	resolucao_->addItem("Igual à tela", 0);
	for (int r : {1440, 1080, 936, 720, 480})
		resolucao_->addItem(QString("%1p").arg(r), r);
	escolher(resolucao_, base_.altura);
	formaVideo_->addRow("Resolução", resolucao_);
	fps_ = new QComboBox;
	fps_->addItem("Igual à tela", 1);
	fps_->addItem("Metade (60 vira 30)", 2);
	escolher(fps_, base_.divisorFps);
	formaVideo_->addRow("Quadros por segundo", fps_);
	keyframe_ = new QSpinBox;
	keyframe_->setRange(1, 10);
	keyframe_->setSuffix(" s");
	keyframe_->setValue(base_.keyframe);
	keyframe_->setToolTip("Twitch, YouTube, Kick e Facebook pedem 2 segundos.");
	formaVideo_->addRow("Intervalo de keyframe", keyframe_);
	extra_ = new QWidget;
	formaExtra_ = formulario(extra_);
	auto *dica = nota("Opções do encoder. Mude só se souber o efeito; o padrão serve para a maioria.");
	v->addWidget(propria_);
	v->addWidget(dica);
	v->addWidget(extra_);
	v->addStretch();
	connect(qualidade_, &QComboBox::currentIndexChanged, dica, [this, dica] { dica->setVisible(!qualidade_->currentData().toBool()); });
	dica->setVisible(!base_.usarPrincipal);

	alinhar(f);
	alinhar(formaVideo_);
	connect(tela_, &QComboBox::currentIndexChanged, this, &JanelaDestino::atualizar);
	connect(qualidade_, &QComboBox::currentIndexChanged, this, &JanelaDestino::atualizar);
	connect(bitrate_, &QSpinBox::valueChanged, this, &JanelaDestino::atualizar);
	connect(encoder_, &QComboBox::currentIndexChanged, this, &JanelaDestino::montarOpcoesDoEncoder);
	return w;
}

QWidget *JanelaDestino::criarAudio()
{
	auto *w = new QWidget;
	auto *v = new QVBoxLayout(w);
	v->setContentsMargins(0, 0, 0, 0);
	audioDoObs_ = nota("Esta plataforma usa a live do OBS, então o áudio também é o mesmo. "
			   "Para escolher outro, use \"Qualidade própria\" em Vídeo.");
	v->addWidget(audioDoObs_);
	audioProprio_ = new QWidget;
	formaAudio_ = formulario(audioProprio_);
	bitrateAudio_ = new QComboBox;
	for (int b : {96, 128, 160, 192, 256, 320})
		bitrateAudio_->addItem(QString("%1 kbps").arg(b), b);
	escolher(bitrateAudio_, base_.bitrateAudio);
	formaAudio_->addRow("Bitrate de áudio", bitrateAudio_);
	faixa_ = faixas(false);
	escolher(faixa_, base_.faixaAudio);
	formaAudio_->addRow("Faixa de áudio", faixa_);
	vod_ = faixas(true);
	vod_->setToolTip("Áudio que fica gravado no VOD. Use para deixar a música fora do VOD.");
	escolher(vod_, base_.faixaVod);
	formaAudio_->addRow("Faixa do VOD", vod_);
	formaAudio_->addRow(nota("Escolha o que entra em cada faixa no mixer do OBS, em Propriedades de áudio avançadas."));
	v->addWidget(audioProprio_);
	v->addStretch();
	return w;
}

// ------------------------------------------------------------------ comportamento

void JanelaDestino::abrirPlataforma(const QString &id)
{
	// Cadastro que ficou sem chave não aparece no painel; adicionar de novo aproveita o que já existe.
	if (novo_)
		for (const Destino &d : g_->destinos())
			if (d.plataforma == id && !g_->configurada(d)) {
				const QString nome = d.nome;
				base_ = d;
				nome_->setText(nome);
				escolher(tela_, d.vertical);
				bitrate_->setValue(d.bitrate);
				break;
			}
	base_.plataforma = id;
	const Plataforma &p = Plataformas::porId(id);
	const QString guardado = base_.servidor;
	logo_->setPixmap(Estilo::logo(id, 40, devicePixelRatioF()));
	titulo_->setText(p.nome);
	setWindowTitle(novo_ ? "Adicionar " + p.nome : "Configurar " + p.nome);
	if (!nomeManual_)
		nome_->setText(p.nome);

	const auto lista = Plataformas::servidores(p);
	servidor_->clear();
	servidor_->setEditable(lista.isEmpty());
	for (const auto &s : lista)
		servidor_->addItem(s.first, s.second);
	if (lista.isEmpty()) {
		servidor_->setEditText(guardado.isEmpty() ? p.servidorPadrao : guardado);
		servidor_->lineEdit()->setPlaceholderText("rtmp://, rtmps:// ou srt://");
	} else {
		// Servidor que não está na lista do OBS (ou saiu dela) continua valendo.
		if (!guardado.isEmpty() && servidor_->findData(guardado) < 0)
			servidor_->addItem("Salvo: " + guardado, guardado);
		escolher(servidor_, guardado);
	}
	linkChave_->setText(QString("<a href=\"%1\">Abrir a página da chave (%2)</a>").arg(p.paginaChave, p.nome));
	QStringList textos;
	if (!p.aviso.isEmpty())
		textos << p.aviso;
	if (!Contas::suporta(id) && id != "outro")
		textos << p.nome + (id == "facebook" || id == "trovo"
					    ? " ainda não tem conexão de conta aqui. Título e categoria continuam no site."
					    : " não oferece um jeito de mudar título e categoria por fora. Isso continua no site ou no app.");
	aviso_->setText(textos.join(" "));

	QStringList codecs = {"h264"};
	if (id == "youtube" || id == "outro")
		codecs << "hevc" << "av1";
	encoder_->blockSignals(true);
	encoder_->clear();
	encoder_->addItem("Automático (recomendado)", "");
	for (const auto &e : Encoders::disponiveis(codecs))
		encoder_->addItem(e.second, e.first);
	escolher(encoder_, base_.encoder);
	encoder_->blockSignals(false);
	if (novo_ && (id == "tiktok" || id == "instagram"))
		escolher(tela_, true);

	const bool api = Contas::suporta(id);
	menu_->item(Conta)->setHidden(!api);
	menu_->item(Live)->setHidden(!api);
	conta_->trocarPlataforma(id);
	info_->trocarPlataforma(id);
	montarOpcoesDoEncoder();
	atualizar();

	setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
	setMinimumSize(720, 540);
	resize(760, 600);
	etapas_->setCurrentIndex(1);
	rodape_->show();
	irPara(!api ? Transmissao : (g_->contas().conectada(id) ? Live : (novo_ || base_.chave.isEmpty() ? Conta : Transmissao)));
	if (g_->contas().conectada(id) && comConta())
		info_->contaMudou();
	menu_->setFocus();
}

void JanelaDestino::irPara(Pagina p)
{
	menu_->setCurrentRow(p);
}

bool JanelaDestino::comConta() const
{
	return Contas::suporta(base_.plataforma) && g_->contas().conectada(base_.plataforma) && usarConta_->isChecked();
}

void JanelaDestino::atualizar()
{
	const Plataforma &p = Plataformas::porId(base_.plataforma);
	const bool conta = comConta();
	formaEnvio_->setRowVisible(usarConta_, Contas::suporta(p.id) && g_->contas().conectada(p.id));
	formaEnvio_->setRowVisible(servidor_, !conta);
	formaEnvio_->setRowVisible(linhaChave_, !conta);
	formaEnvio_->setRowVisible(linkChave_, !conta && !p.paginaChave.isEmpty());
	formaEnvio_->setRowVisible(aviso_, !conta && !aviso_->text().isEmpty());
	// Sem conta não há para onde mandar título e categoria.
	QListWidgetItem *live = menu_->item(Live);
	live->setFlags(conta ? Qt::ItemIsEnabled | Qt::ItemIsSelectable : Qt::NoItemFlags);
	live->setToolTip(conta ? QString() : "Conecte a conta para configurar a live por aqui.");

	const bool vertical = tela_->currentData().toBool();
	if (vertical)
		qualidade_->setCurrentIndex(0); // a live do OBS é sempre a tela principal
	qualidade_->setEnabled(!vertical);
	const bool propria = !qualidade_->currentData().toBool();
	propria_->setVisible(propria);
	extra_->setVisible(propria);
	audioProprio_->setVisible(propria);
	audioDoObs_->setVisible(!propria);
	ajustarRede_->setEnabled(propria);
	formaAudio_->setRowVisible(vod_, p.id == "twitch");

	const bool alto = p.bitrateMax > 0 && bitrate_->value() > p.bitrateMax;
	formaVideo_->setRowVisible(avisoBitrate_, alto);
	avisoBitrate_->setText(QString("%1 recomenda até %2 kbps. Acima disso a live pode travar ou ser recusada.")
				       .arg(p.nome)
				       .arg(p.bitrateMax));
}

// Cada encoder tem as suas opções; a lista vem do próprio OBS.
void JanelaDestino::montarOpcoesDoEncoder()
{
	while (formaExtra_->rowCount())
		formaExtra_->removeRow(0);
	opcoes_.clear();
	const QString id = encoder_->currentData().toString();
	for (const Encoders::Opcao &o : Encoders::opcoes(id)) {
		// Valores salvos só valem para o encoder em que foram escolhidos.
		const QString valor = id == base_.encoder ? base_.encoderExtra.value(o.nome, o.padrao) : o.padrao;
		QWidget *campo;
		if (o.valores.isEmpty()) {
			auto *n = new QSpinBox;
			n->setRange(o.min, o.max);
			n->setValue(valor.toInt());
			campo = n;
		} else {
			auto *c = new QComboBox;
			for (const auto &v : o.valores)
				c->addItem(v.second, v.first);
			escolher(c, valor);
			campo = c;
		}
		campo->setProperty("nome", o.nome);
		campo->setProperty("padrao", o.padrao);
		formaExtra_->addRow(o.rotulo, campo);
		opcoes_.append(campo);
	}
	alinhar(formaExtra_);
}

void JanelaDestino::conferir()
{
	const Destino d = resultado();
	auto reclamar = [this](Pagina p, const QString &texto) {
		irPara(p);
		QMessageBox::warning(this, windowTitle(), texto);
	};
	if (comConta()) {
		if (const QString erro = info_->problema(); !erro.isEmpty())
			return reclamar(Live, erro);
	} else if (d.servidor.isEmpty()) {
		return reclamar(Transmissao, "Preencha o endereço do servidor.");
	} else if (d.chave.isEmpty() && d.plataforma != "outro") {
		return reclamar(Transmissao, Contas::suporta(d.plataforma)
						     ? "Conecte a conta em \"Conta\" ou cole a chave de transmissão aqui."
						     : "Cole a chave de transmissão da plataforma.");
	}
	accept();
}

bool JanelaDestino::copiarParaOutras() const
{
	return comConta() && info_->copiarParaOutras();
}

Destino JanelaDestino::resultado() const
{
	Destino d = base_;
	d.nome = nome_->text().trimmed();
	if (d.nome.isEmpty())
		d.nome = Plataformas::porId(d.plataforma).nome;
	d.servidor = (servidor_->isEditable() ? servidor_->currentText() : servidor_->currentData().toString()).trimmed();
	d.chave = chave_->text().trimmed();
	d.usarConta = comConta();
	if (d.usarConta)
		d.info = info_->info();
	d.comLive = comLive_->isChecked();
	d.atraso = atraso_->value();
	d.tentativas = tentativas_->value();
	d.ajustarRede = ajustarRede_->isChecked();
	d.vertical = tela_->currentData().toBool();
	d.usarPrincipal = !d.vertical && qualidade_->currentData().toBool();
	d.encoder = encoder_->currentData().toString();
	d.bitrate = bitrate_->value();
	d.altura = resolucao_->currentData().toInt();
	d.divisorFps = fps_->currentData().toInt();
	d.keyframe = keyframe_->value();
	d.encoderExtra.clear();
	for (QWidget *w : opcoes_) {
		auto *c = qobject_cast<QComboBox *>(w);
		const QString v = c ? c->currentData().toString() : QString::number(static_cast<QSpinBox *>(w)->value());
		if (v != w->property("padrao").toString())
			d.encoderExtra.insert(w->property("nome").toString(), v);
	}
	d.bitrateAudio = bitrateAudio_->currentData().toInt();
	d.faixaAudio = faixa_->currentData().toInt();
	d.faixaVod = d.plataforma == "twitch" ? vod_->currentData().toInt() : 0;
	return d;
}
