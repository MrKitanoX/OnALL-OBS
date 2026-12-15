#pragma once
#include "transformar.hpp"

#include <QDialog>

class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QSpinBox;

// "Editar transformação" de uma fonte da tela vertical, como a janela do OBS. Cada mudança aparece
// na hora na prévia; Cancelar volta como estava.
class JanelaTransformar : public QDialog {
	Q_OBJECT
public:
	JanelaTransformar(obs_sceneitem_t *item, QWidget *pai = nullptr);
	void reject() override;

private:
	void preencher(const Transformar::Valores &v);
	void aplicar();
	void atualizarCaixa();

	OBSSceneItem item_;
	obs_transform_info original_{};
	obs_sceneitem_crop recorteOriginal_{};
	bool preenchendo_ = false;

	QDoubleSpinBox *x_, *y_, *rot_, *larg_, *alt_, *caixaLarg_, *caixaAlt_;
	QComboBox *alinhamento_, *caixa_, *alinhamentoCaixa_;
	QCheckBox *cortarNaCaixa_;
	QSpinBox *esq_, *dir_, *cima_, *baixo_;
};
