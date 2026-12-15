#include "previa.hpp"

#include "transformar.hpp"
#include "vertical.hpp"

#include <obs-module.h>

#include <QKeyEvent>
#include <QMouseEvent>
#include <QWindow>

#include <algorithm>
#include <cmath>

#include <windows.h>

// As 8 alças em coordenadas da caixa do item: cantos e meios dos lados.
static const float ALCAS[8][2] = {{0, 0}, {0.5f, 0}, {1, 0}, {1, 0.5f}, {1, 1}, {0.5f, 1}, {0, 1}, {0, 0.5f}};

static vec3 pontoDaCaixa(const matrix4 &m, float u, float v)
{
	vec3 p, r;
	vec3_set(&p, u, v, 0);
	vec3_transform(&r, &p, &m);
	return r;
}

// ------------------------------------------------------------------- Cena

OBSSourceAutoRelease Cena::fonte()
{
	OBSCanvasAutoRelease c = Vertical::tela();
	return c ? obs_canvas_get_channel(c, 0) : nullptr;
}

QList<OBSSceneItem> Cena::itens()
{
	QList<OBSSceneItem> lista;
	OBSSourceAutoRelease f = fonte();
	if (obs_scene_t *cena = obs_scene_from_source(f))
		obs_scene_enum_items(
			cena,
			[](obs_scene_t *, obs_sceneitem_t *i, void *p) {
				static_cast<QList<OBSSceneItem> *>(p)->prepend(OBSSceneItem(i));
				return true;
			},
			&lista);
	return lista;
}

OBSSceneItem Cena::selecionado()
{
	for (const OBSSceneItem &i : itens())
		if (obs_sceneitem_selected(i))
			return i;
	return nullptr;
}

void Cena::selecionar(obs_sceneitem_t *item)
{
	for (const OBSSceneItem &i : itens()) {
		const bool alvo = i.Get() == item;
		if (obs_sceneitem_selected(i) != alvo)
			obs_sceneitem_select(i, alvo);
	}
}

void Cena::ajustar(obs_sceneitem_t *item, Ajuste a)
{
	OBSCanvasAutoRelease c = Vertical::tela();
	struct obs_video_info ovi;
	if (!item || !c || !obs_canvas_get_video_info(c, &ovi))
		return;
	const float w = (float)ovi.base_width, h = (float)ovi.base_height;

	if (a == Ajuste::Centralizar || a == Ajuste::CentralizarHorizontal || a == Ajuste::CentralizarVertical) {
		obs_sceneitem_force_update_transform(item);
		matrix4 m;
		obs_sceneitem_get_box_transform(item, &m);
		const vec3 meio = pontoDaCaixa(m, 0.5f, 0.5f);
		vec2 pos;
		obs_sceneitem_get_pos(item, &pos);
		if (a != Ajuste::CentralizarVertical)
			pos.x += w / 2 - meio.x;
		if (a != Ajuste::CentralizarHorizontal)
			pos.y += h / 2 - meio.y;
		obs_sceneitem_set_pos(item, &pos);
		return;
	}

	struct obs_transform_info t = {};
	obs_sceneitem_get_info2(item, &t);
	t.rot = 0;
	t.alignment = OBS_ALIGN_LEFT | OBS_ALIGN_TOP;
	vec2_set(&t.pos, 0, 0);
	vec2_set(&t.scale, 1, 1);
	t.bounds_alignment = OBS_ALIGN_CENTER;
	if (a == Ajuste::Original) {
		t.bounds_type = OBS_BOUNDS_NONE;
		t.crop_to_bounds = false;
	} else {
		t.bounds_type = a == Ajuste::Preencher ? OBS_BOUNDS_SCALE_OUTER
				: a == Ajuste::Esticar ? OBS_BOUNDS_STRETCH
						       : OBS_BOUNDS_SCALE_INNER;
		t.crop_to_bounds = a == Ajuste::Preencher;
		vec2_set(&t.bounds, w, h);
	}
	obs_sceneitem_set_info2(item, &t);
}

// ----------------------------------------------------------------- Display

Previa::Previa(QWidget *pai) : QWidget(pai)
{
	setAttribute(Qt::WA_PaintOnScreen);
	setAttribute(Qt::WA_StaticContents);
	setAttribute(Qt::WA_NoSystemBackground);
	setAttribute(Qt::WA_OpaquePaintEvent);
	setAttribute(Qt::WA_DontCreateNativeAncestors);
	setAttribute(Qt::WA_NativeWindow);
	setMouseTracking(true);
	setFocusPolicy(Qt::ClickFocus);
	setMinimumSize(120, 160);

	connect(windowHandle(), &QWindow::visibleChanged, this, [this](bool visivel) {
		if (visivel)
			criarDisplay();
	});
	connect(windowHandle(), &QWindow::screenChanged, this, [this] { criarDisplay(); });
}

Previa::~Previa()
{
	soltarDisplay();
}

void Previa::soltarDisplay()
{
	if (display_)
		obs_display_remove_draw_callback(display_, desenhar, this);
	display_ = nullptr;
	item_ = nullptr;
}

void Previa::criarDisplay()
{
	const QSize px = size() * devicePixelRatioF();
	if (display_) {
		obs_display_resize(display_, px.width(), px.height());
		return;
	}
	if (!windowHandle() || !windowHandle()->isExposed() || px.isEmpty())
		return;
	gs_init_data info = {};
	info.cx = px.width();
	info.cy = px.height();
	info.format = GS_BGRA;
	info.zsformat = GS_ZS_NONE;
	info.window.hwnd = (HWND)windowHandle()->winId();
	display_ = obs_display_create(&info, 0xFF1E1E1E);
	if (display_)
		obs_display_add_draw_callback(display_, desenhar, this);
}

void Previa::paintEvent(QPaintEvent *)
{
	criarDisplay();
}

void Previa::resizeEvent(QResizeEvent *e)
{
	QWidget::resizeEvent(e);
	criarDisplay();
}

bool Previa::nativeEvent(const QByteArray &, void *msg, qintptr *)
{
	if (static_cast<MSG *>(msg)->message == WM_DISPLAYCHANGE && display_)
		obs_display_update_color_space(display_);
	return false;
}

Previa::Encaixe Previa::calcular(uint32_t cx, uint32_t cy)
{
	Encaixe e;
	OBSCanvasAutoRelease c = Vertical::tela();
	struct obs_video_info ovi;
	if (!c || !cx || !cy || !obs_canvas_get_video_info(c, &ovi) || !ovi.base_width || !ovi.base_height)
		return e;
	e.larg = (float)ovi.base_width;
	e.alt = (float)ovi.base_height;
	e.escala = std::min(cx / e.larg, cy / e.alt);
	e.x = (cx - e.larg * e.escala) / 2;
	e.y = (cy - e.alt * e.escala) / 2;
	return e;
}

static void linha(const vec3 &a, const vec3 &b, float esp)
{
	const float dx = b.x - a.x, dy = b.y - a.y;
	const float n = std::sqrt(dx * dx + dy * dy);
	if (n < 0.001f)
		return;
	const float ox = -dy / n * esp / 2, oy = dx / n * esp / 2;
	gs_render_start(true);
	gs_vertex2f(a.x + ox, a.y + oy);
	gs_vertex2f(a.x - ox, a.y - oy);
	gs_vertex2f(b.x + ox, b.y + oy);
	gs_vertex2f(b.x - ox, b.y - oy);
	gs_render_stop(GS_TRISTRIP);
}

static bool desenharSelecao(obs_scene_t *, obs_sceneitem_t *item, void *p)
{
	if (!obs_sceneitem_selected(item) || !obs_sceneitem_visible(item))
		return true;
	const float px = *static_cast<float *>(p); // um pixel do monitor em unidades da tela
	matrix4 m;
	obs_sceneitem_get_box_transform(item, &m);
	const vec3 c[4] = {pontoDaCaixa(m, 0, 0), pontoDaCaixa(m, 1, 0), pontoDaCaixa(m, 1, 1), pontoDaCaixa(m, 0, 1)};
	for (int i = 0; i < 4; i++)
		linha(c[i], c[(i + 1) % 4], 2 * px);
	if (obs_sceneitem_locked(item))
		return true;
	for (const auto &a : ALCAS) {
		const vec3 q = pontoDaCaixa(m, a[0], a[1]);
		vec3 e, d;
		vec3_set(&e, q.x - 4 * px, q.y, 0);
		vec3_set(&d, q.x + 4 * px, q.y, 0);
		linha(e, d, 8 * px);
	}
	return true;
}

void Previa::desenhar(void *p, uint32_t cx, uint32_t cy)
{
	auto *self = static_cast<Previa *>(p);
	if (self->pausada_)
		return;
	const Encaixe e = calcular(cx, cy);
	OBSCanvasAutoRelease c = Vertical::tela();
	if (!c || e.escala <= 0)
		return;

	gs_viewport_push();
	gs_projection_push();
	gs_set_viewport((int)e.x, (int)e.y, (int)(e.larg * e.escala), (int)(e.alt * e.escala));
	gs_ortho(0, e.larg, 0, e.alt, -100, 100);
	obs_render_canvas_texture_src_color_only(c);

	// A seleção pode passar da borda, então é desenhada na área inteira do painel.
	gs_set_viewport(0, 0, cx, cy);
	gs_ortho(-e.x / e.escala, (cx - e.x) / e.escala, -e.y / e.escala, (cy - e.y) / e.escala, -100, 100);
	OBSSourceAutoRelease f = obs_canvas_get_channel(c, 0);
	if (obs_scene_t *cena = obs_scene_from_source(f)) {
		gs_effect_t *solido = obs_get_base_effect(OBS_EFFECT_SOLID);
		vec4 cor;
		vec4_set(&cor, 1.0f, 0.25f, 0.2f, 1.0f);
		gs_effect_set_vec4(gs_effect_get_param_by_name(solido, "color"), &cor);
		float px = 1.0f / e.escala;
		while (gs_effect_loop(solido, "Solid"))
			obs_scene_enum_items(cena, desenharSelecao, &px);
	}
	gs_projection_pop();
	gs_viewport_pop();
}

// ------------------------------------------------------------------- Mouse

bool Previa::paraTela(const QPointF &mouse, vec3 &ponto, Encaixe &e) const
{
	const qreal dpr = devicePixelRatioF();
	const QSize px = size() * dpr;
	e = calcular(px.width(), px.height());
	if (e.escala <= 0)
		return false;
	vec3_set(&ponto, (float)(mouse.x() * dpr - e.x) / e.escala, (float)(mouse.y() * dpr - e.y) / e.escala, 0);
	return true;
}

int Previa::alcaEm(obs_sceneitem_t *item, const vec3 &ponto, float raio) const
{
	if (!item || obs_sceneitem_locked(item))
		return -1;
	matrix4 m;
	obs_sceneitem_get_box_transform(item, &m);
	for (int i = 0; i < 8; i++) {
		const vec3 q = pontoDaCaixa(m, ALCAS[i][0], ALCAS[i][1]);
		if (std::hypot(q.x - ponto.x, q.y - ponto.y) <= raio)
			return i;
	}
	return -1;
}

static bool dentro(obs_sceneitem_t *item, const vec3 &ponto)
{
	matrix4 m, inv;
	obs_sceneitem_get_box_transform(item, &m);
	if (!matrix4_inv(&inv, &m))
		return false;
	vec3 r;
	vec3_transform(&r, &ponto, &inv);
	return r.x >= 0 && r.x <= 1 && r.y >= 0 && r.y <= 1;
}

void Previa::mousePressEvent(QMouseEvent *e)
{
	vec3 ponto;
	Encaixe enc;
	if (!paraTela(e->position(), ponto, enc))
		return;

	OBSSceneItem alvo = Cena::selecionado();
	alca_ = e->button() == Qt::LeftButton ? alcaEm(alvo, ponto, 9.0f / enc.escala) : -1;
	if (alca_ < 0) {
		alvo = nullptr;
		for (const OBSSceneItem &i : Cena::itens()) {
			if (obs_sceneitem_visible(i) && !obs_sceneitem_locked(i) && dentro(i, ponto)) {
				alvo = i;
				break;
			}
		}
		Cena::selecionar(alvo);
		emit itemSelecionado();
	}

	if (e->button() == Qt::RightButton) {
		emit menuPedido(e->globalPosition().toPoint());
		return;
	}
	if (e->button() != Qt::LeftButton || !alvo)
		return;

	item_ = alvo;
	movendo_ = true;
	inicio_ = ponto;
	limite0_ = obs_sceneitem_get_bounds_type(item_);
	obs_sceneitem_get_pos(item_, &pos0_);
	obs_sceneitem_get_scale(item_, &escala0_);
	obs_sceneitem_get_bounds(item_, &caixa0_);
	obs_sceneitem_get_box_transform(item_, &matriz0_);
	obs_sceneitem_get_crop(item_, &recorte0_);
	recortando_ = alca_ >= 0 && (e->modifiers() & Qt::AltModifier);
}

void Previa::mouseMoveEvent(QMouseEvent *e)
{
	vec3 ponto;
	Encaixe enc;
	if (!paraTela(e->position(), ponto, enc))
		return;
	if (movendo_ && item_) {
		const bool livre = e->modifiers() & Qt::ControlModifier;
		if (alca_ < 0)
			arrastar(ponto, enc, livre);
		else if (recortando_)
			Transformar::recortarPorAlca(item_, alca_, matriz0_, pos0_, recorte0_, ponto);
		else
			redimensionar(ponto, e->modifiers() & Qt::ShiftModifier);
		return;
	}
	static const Qt::CursorShape formas[8] = {Qt::SizeFDiagCursor, Qt::SizeVerCursor, Qt::SizeBDiagCursor,
						  Qt::SizeHorCursor,   Qt::SizeFDiagCursor, Qt::SizeVerCursor,
						  Qt::SizeBDiagCursor, Qt::SizeHorCursor};
	const int a = alcaEm(Cena::selecionado(), ponto, 9.0f / enc.escala);
	setCursor(a >= 0 ? formas[a] : Qt::ArrowCursor);
}

void Previa::mouseReleaseEvent(QMouseEvent *)
{
	movendo_ = false;
	recortando_ = false;
	item_ = nullptr;
}

void Previa::arrastar(const vec3 &ponto, const Encaixe &e, bool livre)
{
	float dx = ponto.x - inicio_.x, dy = ponto.y - inicio_.y;
	if (!livre) {
		// Ímã nas bordas e no centro. Ctrl solta.
		float minX = 1e9f, maxX = -1e9f, minY = 1e9f, maxY = -1e9f;
		for (const auto &a : ALCAS) {
			const vec3 q = pontoDaCaixa(matriz0_, a[0], a[1]);
			minX = std::min(minX, q.x);
			maxX = std::max(maxX, q.x);
			minY = std::min(minY, q.y);
			maxY = std::max(maxY, q.y);
		}
		const float ima = 10.0f / e.escala;
		auto puxar = [ima](float a, float b, float tam, float &d) {
			float melhor = ima;
			float ajuste = 0;
			for (const float falta : {-(a + d), tam - (b + d), tam / 2 - ((a + b) / 2 + d)}) {
				if (std::fabs(falta) < melhor) {
					melhor = std::fabs(falta);
					ajuste = falta;
				}
			}
			d += ajuste;
		};
		puxar(minX, maxX, e.larg, dx);
		puxar(minY, maxY, e.alt, dy);
	}
	vec2 pos;
	vec2_set(&pos, pos0_.x + dx, pos0_.y + dy);
	obs_sceneitem_set_pos(item_, &pos);
}

void Previa::redimensionar(const vec3 &ponto, bool deformar)
{
	matrix4 inv;
	if (!matrix4_inv(&inv, &matriz0_))
		return;
	vec3 uv;
	vec3_transform(&uv, &ponto, &inv);
	const float ax = ALCAS[alca_][0], ay = ALCAS[alca_][1];
	float fx = ax == 0.5f ? 1.0f : (ax == 1.0f ? uv.x : 1.0f - uv.x);
	float fy = ay == 0.5f ? 1.0f : (ay == 1.0f ? uv.y : 1.0f - uv.y);
	fx = std::max(fx, 0.02f);
	fy = std::max(fy, 0.02f);
	// Nos cantos a proporção é mantida; Shift deforma. Os lados esticam um eixo só.
	if (ax != 0.5f && ay != 0.5f && !deformar)
		fx = fy = std::max(fx, fy);

	vec2 novo;
	if (limite0_ == OBS_BOUNDS_NONE) {
		vec2_set(&novo, escala0_.x * fx, escala0_.y * fy);
		obs_sceneitem_set_scale(item_, &novo);
	} else {
		vec2_set(&novo, caixa0_.x * fx, caixa0_.y * fy);
		obs_sceneitem_set_bounds(item_, &novo);
	}

	// Mantém parado o ponto oposto à alça. A caixa cresce a partir do alinhamento do
	// item, então a nova posição sai do vetor (posição - âncora) escalado na caixa.
	const vec3 ancora = pontoDaCaixa(matriz0_, 1 - ax, 1 - ay);
	vec3 p0, l0;
	vec3_set(&p0, pos0_.x, pos0_.y, 0);
	vec3_transform(&l0, &p0, &inv);
	const vec3 p1 = pontoDaCaixa(matriz0_, (1 - ax) + (l0.x - (1 - ax)) * fx, (1 - ay) + (l0.y - (1 - ay)) * fy);
	vec2 pos;
	if (ax == 0.5f || ay == 0.5f)
		vec2_set(&pos, p1.x, p1.y);
	else
		vec2_set(&pos, ancora.x + (p1.x - ancora.x), ancora.y + (p1.y - ancora.y));
	obs_sceneitem_set_pos(item_, &pos);
}

void Previa::keyPressEvent(QKeyEvent *e)
{
	OBSSceneItem item = Cena::selecionado();
	if (!item || obs_sceneitem_locked(item)) {
		QWidget::keyPressEvent(e);
		return;
	}
	// Os mesmos atalhos do OBS: Ctrl+E editar, Ctrl+R redefinir, Ctrl+Shift+C/V copiar e colar a transformação.
	const auto mods = e->modifiers() & (Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier);
	if (mods == Qt::ControlModifier && e->key() == Qt::Key_E) {
		emit editarPedido();
		return;
	}
	if (mods == Qt::ControlModifier && e->key() == Qt::Key_R) {
		Transformar::redefinir(item);
		return;
	}
	if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && e->key() == Qt::Key_C) {
		Transformar::copiar(item);
		return;
	}
	if (mods == (Qt::ControlModifier | Qt::ShiftModifier) && e->key() == Qt::Key_V) {
		Transformar::colar(item);
		return;
	}
	vec2 pos;
	obs_sceneitem_get_pos(item, &pos);
	const float passo = e->modifiers() & Qt::ShiftModifier ? 10.0f : 1.0f;
	switch (e->key()) {
	case Qt::Key_Left:
		pos.x -= passo;
		break;
	case Qt::Key_Right:
		pos.x += passo;
		break;
	case Qt::Key_Up:
		pos.y -= passo;
		break;
	case Qt::Key_Down:
		pos.y += passo;
		break;
	default:
		QWidget::keyPressEvent(e);
		return;
	}
	obs_sceneitem_set_pos(item, &pos);
}
