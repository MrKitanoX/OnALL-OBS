#pragma once
#include <obs.hpp>
#include <graphics/matrix4.h>

// As opções de "Transformar" do OBS para as fontes da tela vertical: girar, espelhar, centralizar,
// copiar e colar, redefinir, editar valores e recortar pelas alças (Alt + arrastar).
namespace Transformar {

struct Valores {
	vec2 pos{};
	float rot = 0;
	vec2 tamanho{}; // largura e altura na tela, sem a caixa delimitadora
	uint32_t alinhamento = 0;
	obs_bounds_type caixa = OBS_BOUNDS_NONE;
	uint32_t alinhamentoCaixa = 0;
	vec2 tamanhoCaixa{};
	bool cortarNaCaixa = false;
	obs_sceneitem_crop recorte{};
};

Valores ler(obs_sceneitem_t *item);
void aplicar(obs_sceneitem_t *item, const Valores &v);

void girar(obs_sceneitem_t *item, float graus); // em volta do centro
void espelhar(obs_sceneitem_t *item, bool horizontal);
void redefinir(obs_sceneitem_t *item);

void copiar(obs_sceneitem_t *item);
bool temCopia();
void colar(obs_sceneitem_t *item);

// Recorte pelas alças. "alca" segue a ordem das alças da prévia (0 = canto superior esquerdo, sentido horário);
// "caixa0", "pos0" e "recorte0" são do começo do arraste, e "ponto" é o mouse em pixels da tela vertical.
void recortarPorAlca(obs_sceneitem_t *item, int alca, const matrix4 &caixa0, const vec2 &pos0,
		     const obs_sceneitem_crop &recorte0, const vec3 &ponto);

extern const float ALCAS[8][2];
}
