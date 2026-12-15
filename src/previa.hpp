#pragma once
#include <obs.hpp>
#include <graphics/matrix4.h>

#include <QWidget>

#include <atomic>

// Prévia da tela vertical: mostra o canvas e permite mover e redimensionar fontes.
class Previa : public QWidget {
	Q_OBJECT
public:
	explicit Previa(QWidget *pai = nullptr);
	~Previa() override;

	// Desliga o desenho enquanto o OBS troca de coleção e destrói a tela.
	void pausar(bool sim) { pausada_ = sim; }
	void soltarDisplay();

signals:
	void itemSelecionado();
	void menuPedido(const QPoint &global);
	void editarPedido(); // Ctrl+E: abrir "Editar transformação"

protected:
	QPaintEngine *paintEngine() const override { return nullptr; }
	void paintEvent(QPaintEvent *e) override;
	void resizeEvent(QResizeEvent *e) override;
	bool nativeEvent(const QByteArray &tipo, void *msg, qintptr *r) override;
	void mousePressEvent(QMouseEvent *e) override;
	void mouseMoveEvent(QMouseEvent *e) override;
	void mouseReleaseEvent(QMouseEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;

private:
	struct Encaixe {
		float escala = 0, x = 0, y = 0;
		float larg = 0, alt = 0;
	};
	void criarDisplay();
	static void desenhar(void *p, uint32_t cx, uint32_t cy);
	static Encaixe calcular(uint32_t cx, uint32_t cy);
	bool paraTela(const QPointF &mouse, vec3 &ponto, Encaixe &e) const;
	int alcaEm(obs_sceneitem_t *item, const vec3 &ponto, float raio) const;
	void arrastar(const vec3 &ponto, const Encaixe &e, bool livre);
	void redimensionar(const vec3 &ponto, bool livre);

	OBSDisplay display_;
	std::atomic<bool> pausada_{false};

	OBSSceneItem item_;
	int alca_ = -1; // -1 = mover
	bool movendo_ = false;
	vec3 inicio_{};
	vec2 pos0_{}, escala0_{}, caixa0_{};
	matrix4 matriz0_{};
	obs_bounds_type limite0_ = OBS_BOUNDS_NONE;
	obs_sceneitem_crop recorte0_{};
	bool recortando_ = false; // Alt + arrastar uma alça corta a fonte
};

namespace Cena {
// Cena vertical atual e item selecionado nela.
OBSSourceAutoRelease fonte();
OBSSceneItem selecionado();
void selecionar(obs_sceneitem_t *item);
QList<OBSSceneItem> itens(); // de cima para baixo
enum class Ajuste { Encaixar, Preencher, Esticar, Centralizar, CentralizarHorizontal, CentralizarVertical, Original };
void ajustar(obs_sceneitem_t *item, Ajuste a);
}
