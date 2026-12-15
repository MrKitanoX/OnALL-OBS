#include "transformar.hpp"

#include <algorithm>
#include <cmath>

namespace Transformar {

const float ALCAS[8][2] = {{0, 0}, {0.5f, 0}, {1, 0}, {1, 0.5f}, {1, 1}, {0.5f, 1}, {0, 1}, {0, 0.5f}};

static vec3 pontoDaCaixa(const matrix4 &m, float u, float v)
{
	vec3 p, r;
	vec3_set(&p, u, v, 0);
	vec3_transform(&r, &p, &m);
	return r;
}

static vec3 ponto(obs_sceneitem_t *item, float u, float v)
{
	obs_sceneitem_force_update_transform(item);
	matrix4 m;
	obs_sceneitem_get_box_transform(item, &m);
	return pontoDaCaixa(m, u, v);
}

// Faz a mudança e devolve o ponto (u, v) da caixa para onde estava antes, como o OBS faz ao girar e espelhar.
template<typename F> static void segurando(obs_sceneitem_t *item, float u, float v, F mudanca)
{
	const vec3 antes = ponto(item, u, v);
	mudanca();
	const vec3 depois = ponto(item, u, v);
	vec2 pos;
	obs_sceneitem_get_pos(item, &pos);
	pos.x += antes.x - depois.x;
	pos.y += antes.y - depois.y;
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_force_update_transform(item);
}

// Largura e altura da fonte depois do recorte, em pixels dela.
static vec2 base(obs_sceneitem_t *item, const obs_sceneitem_crop &c)
{
	obs_source_t *f = obs_sceneitem_get_source(item);
	vec2 b;
	vec2_set(&b, (float)std::max<int>(0, (int)obs_source_get_width(f) - c.left - c.right),
		 (float)std::max<int>(0, (int)obs_source_get_height(f) - c.top - c.bottom));
	return b;
}

Valores ler(obs_sceneitem_t *item)
{
	Valores v;
	obs_transform_info t = {};
	obs_sceneitem_get_info2(item, &t);
	obs_sceneitem_get_crop(item, &v.recorte);
	v.pos = t.pos;
	v.rot = t.rot;
	const vec2 b = base(item, v.recorte);
	vec2_set(&v.tamanho, b.x * std::fabs(t.scale.x), b.y * std::fabs(t.scale.y));
	v.alinhamento = t.alignment;
	v.caixa = t.bounds_type;
	v.alinhamentoCaixa = t.bounds_alignment;
	v.tamanhoCaixa = t.bounds;
	v.cortarNaCaixa = t.crop_to_bounds;
	return v;
}

void aplicar(obs_sceneitem_t *item, const Valores &v)
{
	obs_transform_info t = {};
	obs_sceneitem_get_info2(item, &t);
	obs_sceneitem_crop c = v.recorte;
	obs_source_t *f = obs_sceneitem_get_source(item);
	const int w = (int)obs_source_get_width(f), h = (int)obs_source_get_height(f);
	c.left = std::max(0, c.left);
	c.right = std::max(0, c.right);
	c.top = std::max(0, c.top);
	c.bottom = std::max(0, c.bottom);
	if (w > 0 && c.left + c.right >= w)
		c.right = std::max(0, w - c.left - 1);
	if (h > 0 && c.top + c.bottom >= h)
		c.bottom = std::max(0, h - c.top - 1);
	obs_sceneitem_set_crop(item, &c);

	t.pos = v.pos;
	t.rot = v.rot;
	t.alignment = v.alinhamento;
	t.bounds_type = v.caixa;
	t.bounds_alignment = v.alinhamentoCaixa;
	t.bounds = v.tamanhoCaixa;
	t.crop_to_bounds = v.cortarNaCaixa;
	// O tamanho vira escala; o sinal da escala (espelhado) continua.
	const vec2 b = base(item, c);
	if (b.x > 0 && v.tamanho.x > 0)
		t.scale.x = std::copysign(v.tamanho.x / b.x, t.scale.x == 0 ? 1.0f : t.scale.x);
	if (b.y > 0 && v.tamanho.y > 0)
		t.scale.y = std::copysign(v.tamanho.y / b.y, t.scale.y == 0 ? 1.0f : t.scale.y);
	obs_sceneitem_set_info2(item, &t);
	obs_sceneitem_force_update_transform(item);
}

void girar(obs_sceneitem_t *item, float graus)
{
	segurando(item, 0.5f, 0.5f, [&] {
		float r = std::fmod(obs_sceneitem_get_rot(item) + graus, 360.0f);
		if (r < 0)
			r += 360.0f;
		obs_sceneitem_set_rot(item, r);
	});
}

void espelhar(obs_sceneitem_t *item, bool horizontal)
{
	segurando(item, 0.5f, 0.5f, [&] {
		vec2 s;
		obs_sceneitem_get_scale(item, &s);
		if (horizontal)
			s.x = -s.x;
		else
			s.y = -s.y;
		obs_sceneitem_set_scale(item, &s);
	});
}

void redefinir(obs_sceneitem_t *item)
{
	obs_transform_info t = {};
	t.alignment = OBS_ALIGN_LEFT | OBS_ALIGN_TOP;
	vec2_set(&t.scale, 1, 1);
	t.bounds_type = OBS_BOUNDS_NONE;
	t.bounds_alignment = OBS_ALIGN_CENTER;
	obs_sceneitem_set_info2(item, &t);
	const obs_sceneitem_crop zero = {};
	obs_sceneitem_set_crop(item, &zero);
	obs_sceneitem_force_update_transform(item);
}

static bool g_temCopia = false;
static obs_transform_info g_copia = {};
static obs_sceneitem_crop g_recorteCopia = {};

void copiar(obs_sceneitem_t *item)
{
	obs_sceneitem_get_info2(item, &g_copia);
	obs_sceneitem_get_crop(item, &g_recorteCopia);
	g_temCopia = true;
}

bool temCopia()
{
	return g_temCopia;
}

void colar(obs_sceneitem_t *item)
{
	if (!g_temCopia)
		return;
	obs_sceneitem_set_info2(item, &g_copia);
	obs_sceneitem_set_crop(item, &g_recorteCopia);
	obs_sceneitem_force_update_transform(item);
}

void recortarPorAlca(obs_sceneitem_t *item, int alca, const matrix4 &caixa0, const vec2 &pos0,
		     const obs_sceneitem_crop &recorte0, const vec3 &p)
{
	if (alca < 0 || alca > 7)
		return;
	matrix4 inv;
	if (!matrix4_inv(&inv, &caixa0))
		return;
	vec3 uv;
	vec3_transform(&uv, &p, &inv);
	const float ax = ALCAS[alca][0], ay = ALCAS[alca][1];
	obs_source_t *f = obs_sceneitem_get_source(item);
	const int w = (int)obs_source_get_width(f), h = (int)obs_source_get_height(f);
	const vec2 b0 = base(item, recorte0);
	obs_sceneitem_crop c = recorte0;
	// A caixa de 0 a 1 é a parte visível da fonte: andar u na caixa é cortar u * largura visível.
	if (ax == 0)
		c.left = std::clamp((int)std::lround(recorte0.left + uv.x * b0.x), 0, std::max(0, w - c.right - 2));
	else if (ax == 1)
		c.right = std::clamp((int)std::lround(recorte0.right + (1 - uv.x) * b0.x), 0, std::max(0, w - c.left - 2));
	if (ay == 0)
		c.top = std::clamp((int)std::lround(recorte0.top + uv.y * b0.y), 0, std::max(0, h - c.bottom - 2));
	else if (ay == 1)
		c.bottom = std::clamp((int)std::lround(recorte0.bottom + (1 - uv.y) * b0.y), 0, std::max(0, h - c.top - 2));

	// O lado oposto à alça fica parado, então a imagem não anda: só some a parte cortada.
	const vec3 ancora = pontoDaCaixa(caixa0, 1 - ax, 1 - ay);
	obs_sceneitem_set_pos(item, &pos0);
	obs_sceneitem_set_crop(item, &c);
	const vec3 agora = ponto(item, 1 - ax, 1 - ay);
	vec2 pos;
	vec2_set(&pos, pos0.x + ancora.x - agora.x, pos0.y + ancora.y - agora.y);
	obs_sceneitem_set_pos(item, &pos);
	obs_sceneitem_force_update_transform(item);
}
}
