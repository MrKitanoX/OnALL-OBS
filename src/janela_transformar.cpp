#include "janela_transformar.hpp"

#include "estilo.hpp"

#include <QCheckBox>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>

static const struct {
	const char *nome;
	uint32_t valor;
} ALINHAMENTOS[] = {
	{"Superior esquerdo", OBS_ALIGN_TOP | OBS_ALIGN_LEFT},
	{"Superior", OBS_ALIGN_TOP},
	{"Superior direito", OBS_ALIGN_TOP | OBS_ALIGN_RIGHT},
	{"Esquerdo", OBS_ALIGN_LEFT},
	{"Centro", OBS_ALIGN_CENTER},
	{"Direito", OBS_ALIGN_RIGHT},
	{"Inferior esquerdo", OBS_ALIGN_BOTTOM | OBS_ALIGN_LEFT},
	{"Inferior", OBS_ALIGN_BOTTOM},
	{"Inferior direito", OBS_ALIGN_BOTTOM | OBS_ALIGN_RIGHT},
};

static const struct {
	const char *nome;
	obs_bounds_type valor;
} CAIXAS[] = {
	{"Sem caixa delimitadora", OBS_BOUNDS_NONE},
	{"Esticar até a caixa", OBS_BOUNDS_STRETCH},
	{"Caber dentro da caixa", OBS_BOUNDS_SCALE_INNER},
	{"Cobrir a caixa", OBS_BOUNDS_SCALE_OUTER},
	{"Ajustar à largura da caixa", OBS_BOUNDS_SCALE_TO_WIDTH},
	{"Ajustar à altura da caixa", OBS_BOUNDS_SCALE_TO_HEIGHT},
	{"Só tamanho máximo", OBS_BOUNDS_MAX_ONLY},
};

static QDoubleSpinBox *numero(double min, double max, int casas, const QString &sufixo = " px")
{
	auto *s = new QDoubleSpinBox;
	s->setRange(min, max);
	s->setDecimals(casas);
	s->setSuffix(sufixo);
	s->setKeyboardTracking(false);
	s->setMinimumWidth(110);
	return s;
}

static QSpinBox *pixels()
{
	auto *s = new QSpinBox;
	s->setRange(0, 100000);
	s->setSuffix(" px");
	s->setKeyboardTracking(false);
	s->setMinimumWidth(90);
	return s;
}

static QWidget *par(QWidget *a, QWidget *b)
{
	auto *w = new QWidget;
	auto *l = new QHBoxLayout(w);
	l->setContentsMargins(0, 0, 0, 0);
	l->addWidget(a);
	l->addWidget(b);
	return w;
}

JanelaTransformar::JanelaTransformar(obs_sceneitem_t *item, QWidget *pai) : QDialog(pai), item_(item)
{
	obs_source_t *fonte = obs_sceneitem_get_source(item);
	setWindowTitle(QString("Editar transformação: ") + obs_source_get_name(fonte));
	setStyleSheet(Estilo::folha());
	obs_sceneitem_get_info2(item, &original_);
	obs_sceneitem_get_crop(item, &recorteOriginal_);

	auto *tudo = new QVBoxLayout(this);
	auto *f = new QFormLayout;
	f->setLabelAlignment(Qt::AlignRight);
	tudo->addLayout(f);

	x_ = numero(-90000, 90000, 1);
	y_ = numero(-90000, 90000, 1);
	f->addRow("Posição", par(x_, y_));
	rot_ = numero(-360, 360, 2, "°");
	f->addRow("Rotação", rot_);
	larg_ = numero(0, 90000, 1);
	alt_ = numero(0, 90000, 1);
	f->addRow("Tamanho", par(larg_, alt_));
	alinhamento_ = new QComboBox;
	for (const auto &a : ALINHAMENTOS)
		alinhamento_->addItem(a.nome, a.valor);
	f->addRow("Alinhamento da posição", alinhamento_);

	caixa_ = new QComboBox;
	for (const auto &c : CAIXAS)
		caixa_->addItem(c.nome, (int)c.valor);
	f->addRow("Caixa delimitadora", caixa_);
	alinhamentoCaixa_ = new QComboBox;
	for (const auto &a : ALINHAMENTOS)
		alinhamentoCaixa_->addItem(a.nome, a.valor);
	f->addRow("Alinhamento na caixa", alinhamentoCaixa_);
	caixaLarg_ = numero(0, 90000, 1);
	caixaAlt_ = numero(0, 90000, 1);
	f->addRow("Tamanho da caixa", par(caixaLarg_, caixaAlt_));
	cortarNaCaixa_ = new QCheckBox("Cortar o que passar da caixa");
	f->addRow(QString(), cortarNaCaixa_);

	esq_ = pixels();
	dir_ = pixels();
	cima_ = pixels();
	baixo_ = pixels();
	f->addRow("Recorte esquerda / direita", par(esq_, dir_));
	f->addRow("Recorte em cima / embaixo", par(cima_, baixo_));

	auto *dica = new QLabel("Dica: na prévia, Alt + arrastar uma alça recorta a fonte.");
	dica->setObjectName("mlSub");
	tudo->addWidget(dica);

	auto *botoes = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
	botoes->button(QDialogButtonBox::Cancel)->setText("Cancelar");
	auto *redefinir = botoes->addButton("Redefinir", QDialogButtonBox::ResetRole);
	connect(redefinir, &QPushButton::clicked, this, [this] {
		Transformar::redefinir(item_);
		preencher(Transformar::ler(item_));
	});
	connect(botoes, &QDialogButtonBox::accepted, this, &QDialog::accept);
	connect(botoes, &QDialogButtonBox::rejected, this, &QDialog::reject);
	tudo->addWidget(botoes);

	for (QDoubleSpinBox *s : {x_, y_, rot_, larg_, alt_, caixaLarg_, caixaAlt_})
		connect(s, &QDoubleSpinBox::valueChanged, this, &JanelaTransformar::aplicar);
	for (QSpinBox *s : {esq_, dir_, cima_, baixo_})
		connect(s, &QSpinBox::valueChanged, this, &JanelaTransformar::aplicar);
	for (QComboBox *c : {alinhamento_, alinhamentoCaixa_})
		connect(c, &QComboBox::currentIndexChanged, this, &JanelaTransformar::aplicar);
	connect(cortarNaCaixa_, &QCheckBox::toggled, this, &JanelaTransformar::aplicar);
	connect(caixa_, &QComboBox::currentIndexChanged, this, [this] {
		// Ao ligar a caixa, ela começa do tamanho que a fonte tem agora, como no OBS.
		if (caixa_->currentData().toInt() != OBS_BOUNDS_NONE && caixaLarg_->value() < 1 && caixaAlt_->value() < 1) {
			preenchendo_ = true;
			caixaLarg_->setValue(larg_->value());
			caixaAlt_->setValue(alt_->value());
			preenchendo_ = false;
		}
		aplicar();
	});

	preencher(Transformar::ler(item_));
}

void JanelaTransformar::preencher(const Transformar::Valores &v)
{
	preenchendo_ = true;
	x_->setValue(v.pos.x);
	y_->setValue(v.pos.y);
	rot_->setValue(v.rot);
	larg_->setValue(v.tamanho.x);
	alt_->setValue(v.tamanho.y);
	alinhamento_->setCurrentIndex(std::max(0, alinhamento_->findData(v.alinhamento)));
	caixa_->setCurrentIndex(std::max(0, caixa_->findData((int)v.caixa)));
	alinhamentoCaixa_->setCurrentIndex(std::max(0, alinhamentoCaixa_->findData(v.alinhamentoCaixa)));
	caixaLarg_->setValue(v.tamanhoCaixa.x);
	caixaAlt_->setValue(v.tamanhoCaixa.y);
	cortarNaCaixa_->setChecked(v.cortarNaCaixa);
	esq_->setValue(v.recorte.left);
	dir_->setValue(v.recorte.right);
	cima_->setValue(v.recorte.top);
	baixo_->setValue(v.recorte.bottom);
	preenchendo_ = false;
	atualizarCaixa();
}

void JanelaTransformar::atualizarCaixa()
{
	const bool comCaixa = caixa_->currentData().toInt() != OBS_BOUNDS_NONE;
	larg_->setEnabled(!comCaixa);
	alt_->setEnabled(!comCaixa);
	alinhamentoCaixa_->setEnabled(comCaixa);
	caixaLarg_->setEnabled(comCaixa);
	caixaAlt_->setEnabled(comCaixa);
	cortarNaCaixa_->setEnabled(comCaixa);
}

void JanelaTransformar::aplicar()
{
	if (preenchendo_ || !item_)
		return;
	Transformar::Valores v;
	vec2_set(&v.pos, (float)x_->value(), (float)y_->value());
	v.rot = (float)rot_->value();
	vec2_set(&v.tamanho, (float)larg_->value(), (float)alt_->value());
	v.alinhamento = alinhamento_->currentData().toUInt();
	v.caixa = (obs_bounds_type)caixa_->currentData().toInt();
	v.alinhamentoCaixa = alinhamentoCaixa_->currentData().toUInt();
	vec2_set(&v.tamanhoCaixa, (float)caixaLarg_->value(), (float)caixaAlt_->value());
	v.cortarNaCaixa = cortarNaCaixa_->isChecked();
	v.recorte = {esq_->value(), cima_->value(), dir_->value(), baixo_->value()};
	// Mexer no recorte mantém a escala (a fonte encolhe), como no OBS; o tamanho mostrado acompanha.
	if (QObject *s = sender(); s == esq_ || s == dir_ || s == cima_ || s == baixo_) {
		obs_source_t *f = obs_sceneitem_get_source(item_);
		vec2 escala;
		obs_sceneitem_get_scale(item_, &escala);
		vec2_set(&v.tamanho,
			 std::max(0, (int)obs_source_get_width(f) - v.recorte.left - v.recorte.right) * std::fabs(escala.x),
			 std::max(0, (int)obs_source_get_height(f) - v.recorte.top - v.recorte.bottom) * std::fabs(escala.y));
	}
	Transformar::aplicar(item_, v);
	atualizarCaixa();
	// Recorte e alinhamento mudam o tamanho e a posição mostrados: relê sem disparar de novo.
	const Transformar::Valores lido = Transformar::ler(item_);
	preenchendo_ = true;
	if (std::abs(lido.tamanho.x - larg_->value()) > 0.05)
		larg_->setValue(lido.tamanho.x);
	if (std::abs(lido.tamanho.y - alt_->value()) > 0.05)
		alt_->setValue(lido.tamanho.y);
	preenchendo_ = false;
}

void JanelaTransformar::reject()
{
	if (item_) {
		obs_sceneitem_set_info2(item_, &original_);
		obs_sceneitem_set_crop(item_, &recorteOriginal_);
	}
	QDialog::reject();
}
