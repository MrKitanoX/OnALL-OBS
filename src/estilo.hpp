#pragma once
#include <QIcon>
#include <QPixmap>
#include <QString>

class QPushButton;
class QWidget;

namespace Estilo {
// Aplicada só aos painéis do OnALL OBS; o tema do OBS continua valendo no resto.
QString folha();

// Logo branco (ou preto, em cor clara) sobre um quadrado arredondado na cor da marca.
QPixmap logo(const QString &plataforma, int lado, qreal dpr);
QIcon iconeLogo(const QString &plataforma, int lado);

// Desenhos de linha da interface, na cor pedida.
enum class Traco { Mais, Celular, Engrenagem, Pontos, Lixeira, Cima, Baixo, Gravar, Parar, Replay, Clipe, Transmitir, Sino, SinoMudo };
QIcon traco(Traco t, const QString &cor, int lado = 18);

// Botão quadrado só com ícone, com dica e nome para leitores de tela.
QPushButton *botaoIcone(Traco t, const QString &dica, QWidget *usarCorDe);
QString corTexto(const QWidget *w);
}
