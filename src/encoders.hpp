#pragma once
#include "config.hpp"

#include <obs.hpp>

#include <QList>
#include <QPair>
#include <QString>

// Saídas com a mesma tela, encoder, bitrate e tamanho dividem um único encoder:
// o vídeo é codificado uma vez e enviado para todas.
namespace Encoders {
// (id, nome) dos encoders de vídeo disponíveis nos codecs pedidos.
QList<QPair<QString, QString>> disponiveis(const QStringList &codecs);
QString padrao();
// Opções que o próprio encoder oferece (preset, perfil, ajuste...), para montar a tela de edição.
struct Opcao {
	QString nome;
	QString rotulo;
	QList<QPair<QString, QString>> valores; // vazio = número entre min e max
	int min = 0, max = 0;
	QString padrao;
	bool numero = false;
};
QList<Opcao> opcoes(const QString &id);
OBSEncoderAutoRelease video(const QString &tela, video_t *origem, const Destino &d);
OBSEncoderAutoRelease audio(int faixa, int bitrate);
int ativos();
void limpar(); // ao descarregar o plugin
}
