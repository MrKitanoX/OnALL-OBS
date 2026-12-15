#pragma once
#include <QList>
#include <QPair>
#include <QString>
#include <QStringList>

struct Plataforma {
	QString id;
	QString nome;
	QString servico;        // nome no catálogo do OBS (rtmp_common); vazio = servidor manual
	QString servidorPadrao; // usado quando não há catálogo
	QString cor;
	QString paginaChave;
	QString aviso;
	int bitrateMax;         // recomendado, em kbps; 0 = sem referência
};

namespace Plataformas {
const QList<Plataforma> &todas();
const Plataforma &porId(const QString &id);
// Lista (nome, url) vinda do próprio OBS, sempre atualizada com ele.
QList<QPair<QString, QString>> servidores(const Plataforma &p);
// (id, nome) dos avisos de conteúdo que a Twitch deixa marcar.
const QList<QPair<QString, QString>> &classificacoesTwitch();
int limiteTitulo(const QString &plataforma);
QStringList ajustarTags(const QString &plataforma, const QStringList &tags);
}
