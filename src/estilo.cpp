#include "estilo.hpp"

#include "plataformas.hpp"

#include <QColor>
#include <QGuiApplication>
#include <QHash>
#include <QPainter>
#include <QPainterPath>
#include <QPushButton>
#include <QSvgRenderer>
#include <QWidget>

// Logos em vetor, caixa de 24x24. As marcas pertencem às respectivas empresas e
// aparecem aqui só para identificar cada plataforma.
static QString desenhoLogo(const QString &id)
{
	static const QHash<QString, QString> caminhos = {
		{"twitch",
		 "M11.571 4.714h1.715v5.143H11.57zm4.715 0H18v5.143h-1.714zM6 0L1.714 4.286v15.428h5.143V24l4.286-4.286h3.428"
		 "L22.286 12V0zm14.571 11.143l-3.428 3.428h-3.429l-3 3v-3H6.857V1.714h13.714Z"},
		{"youtube",
		 "M23.498 6.186a3.016 3.016 0 0 0-2.122-2.136C19.505 3.545 12 3.545 12 3.545s-7.505 0-9.377.505A3.017 3.017 0 0 "
		 "0 .502 6.186C0 8.07 0 12 0 12s0 3.93.502 5.814a3.016 3.016 0 0 0 2.122 2.136c1.871.505 9.376.505 9.376.505s7.505 "
		 "0 9.377-.505a3.015 3.015 0 0 0 2.122-2.136C24 15.93 24 12 24 12s0-3.93-.502-5.814zM9.545 15.568V8.432L15.818 12"
		 "l-6.273 3.568z"},
		{"kick", "M1.333 0h8v5.333H12V2.667h2.667V0h8v8H20v2.667h-2.667v2.666H20V16h2.667v8h-8v-2.667H12v-2.666H9.333V24h-8Z"},
		{"tiktok",
		 "M12.525.02c1.31-.02 2.61-.01 3.91-.02.08 1.53.63 3.09 1.75 4.17 1.12 1.11 2.7 1.62 4.24 1.79v4.03c-1.44-.05-2.89"
		 "-.35-4.2-.97-.57-.26-1.1-.59-1.62-.93-.01 2.92.01 5.84-.02 8.75-.08 1.4-.54 2.79-1.35 3.94-1.31 1.92-3.58 3.17-5.91 "
		 "3.21-1.43.08-2.86-.31-4.08-1.03-2.02-1.19-3.44-3.37-3.65-5.71-.02-.5-.03-1-.01-1.49.18-1.9 1.12-3.72 2.58-4.96 "
		 "1.66-1.44 3.98-2.13 6.15-1.72.02 1.48-.04 2.96-.04 4.44-.99-.32-2.15-.23-3.02.37-.63.41-1.11 1.04-1.36 1.75-.21.51"
		 "-.15 1.07-.14 1.61.24 1.64 1.82 3.02 3.5 2.87 1.12-.01 2.19-.66 2.77-1.61.19-.33.4-.67.41-1.06.1-1.79.06-3.57.07"
		 "-5.36.01-4.03-.01-8.05.02-12.07z"},
		{"facebook",
		 "M15.83 24v-8.46h2.8l.53-3.47h-3.33V9.82c0-.95.47-1.87 1.96-1.87h1.51V5s-1.37-.24-2.68-.24c-2.74 0-4.54 1.66-4.54 "
		 "4.67v2.64H9.04v3.47h3.04V24z"},
		{"x",
		 "M18.901 1.153h3.68l-8.04 9.19L24 22.846h-7.406l-5.8-7.584-6.638 7.584H.474l8.6-9.83L0 1.154h7.594l5.243 6.932Z"
		 "M17.61 20.644h2.039L6.486 3.24H4.298Z"},
		{"steam",
		 "M11.979 0C5.678 0 .511 4.86.022 11.037l6.432 2.658c.545-.371 1.203-.59 1.912-.59.063 0 .125.004.188.006l2.861-4.142"
		 "V8.91c0-2.495 2.028-4.524 4.524-4.524 2.494 0 4.524 2.031 4.524 4.527s-2.03 4.525-4.524 4.525h-.105l-4.076 2.911c0 "
		 ".052.004.105.004.159 0 1.875-1.515 3.396-3.39 3.396-1.635 0-3.016-1.173-3.331-2.727L.436 15.27C1.862 20.307 6.486 24 "
		 "11.979 24c6.627 0 11.999-5.373 11.999-12S18.605 0 11.979 0zM7.54 18.21l-1.473-.61c.262.543.714.999 1.314 1.25 1.297"
		 ".539 2.793-.076 3.332-1.375.263-.63.264-1.319.005-1.949s-.75-1.121-1.377-1.383c-.624-.26-1.29-.249-1.878-.03l1.523"
		 ".63c.956.4 1.409 1.5 1.009 2.455-.397.957-1.497 1.41-2.454 1.012H7.54zm11.415-9.303c0-1.662-1.353-3.015-3.015-3.015"
		 "-1.665 0-3.015 1.353-3.015 3.015 0 1.665 1.35 3.015 3.015 3.015 1.663 0 3.015-1.35 3.015-3.015zm-5.273-.005c0-1.252 "
		 "1.013-2.266 2.265-2.266 1.249 0 2.266 1.014 2.266 2.266 0 1.251-1.017 2.265-2.266 2.265-1.253 0-2.265-1.014-2.265"
		 "-2.265z"},
		// Trovo: sinal de "play", sem reproduzir o logo oficial.
		{"trovo", "M4 2.5v19a1.5 1.5 0 0 0 2.3 1.27l15-9.5a1.5 1.5 0 0 0 0-2.54l-15-9.5A1.5 1.5 0 0 0 4 2.5z"},
	};
	if (id == "instagram")
		return "<g fill='none' stroke='%1' stroke-width='2.3'><rect x='1.3' y='1.3' width='21.4' height='21.4' rx='6.4'/>"
		       "<circle cx='12' cy='12' r='5'/></g><circle cx='18.3' cy='5.7' r='1.5' fill='%1'/>";
	if (caminhos.contains(id))
		return "<path fill='%1' fill-rule='evenodd' d='" + caminhos[id] + "'/>";
	// Servidor próprio: antena transmitindo.
	return "<g fill='none' stroke='%1' stroke-width='2.2' stroke-linecap='round'><path d='M5 19a10 10 0 0 1 0-14M19 5a10 10 0 0 "
	       "1 0 14M8.2 15.8a5.4 5.4 0 0 1 0-7.6M15.8 8.2a5.4 5.4 0 0 1 0 7.6'/></g><circle cx='12' cy='12' r='2' fill='%1'/>";
}

static void pintarSvg(QPainter &p, const QString &miolo, const QRectF &area)
{
	const QString svg = "<svg xmlns='http://www.w3.org/2000/svg' viewBox='0 0 24 24'>" + miolo + "</svg>";
	QSvgRenderer r(svg.toUtf8());
	r.render(&p, area);
}

QPixmap Estilo::logo(const QString &plataforma, int lado, qreal dpr)
{
	const Plataforma &p = Plataformas::porId(plataforma);
	QPixmap px(QSize(lado, lado) * dpr);
	px.setDevicePixelRatio(dpr);
	px.fill(Qt::transparent);
	QPainter pintor(&px);
	pintor.setRenderHint(QPainter::Antialiasing);
	const QRectF caixa(0, 0, lado, lado);
	QPainterPath forma;
	forma.addRoundedRect(caixa, lado * 0.26, lado * 0.26);
	if (plataforma == "instagram") {
		QLinearGradient g(0, lado, lado, 0);
		g.setColorAt(0, QColor("#FEDA75"));
		g.setColorAt(0.35, QColor("#FA7E1E"));
		g.setColorAt(0.6, QColor("#D62976"));
		g.setColorAt(1, QColor("#4F5BD5"));
		pintor.fillPath(forma, g);
	} else {
		pintor.fillPath(forma, QColor(p.cor));
	}
	if (plataforma == "tiktok" || plataforma == "x" || plataforma == "steam") {
		// Marcas de fundo preto precisam de contorno para aparecer no tema escuro.
		pintor.setPen(QPen(QColor(255, 255, 255, 60), 1));
		pintor.drawPath(forma);
	}

	const bool claro = plataforma == "kick" || plataforma == "trovo";
	const double m = lado * 0.24;
	const QRectF dentro = caixa.adjusted(m, m, -m, -m);
	const QString desenho = desenhoLogo(plataforma);
	if (plataforma == "tiktok") {
		// O logo do TikTok é a nota branca com sombras ciano e vermelha.
		const double d = lado * 0.022;
		pintarSvg(pintor, desenho.arg("#25F4EE"), dentro.translated(-d, -d));
		pintarSvg(pintor, desenho.arg("#FE2C55"), dentro.translated(d, d));
	}
	pintarSvg(pintor, QString(desenho).replace("%1", claro ? "#0B0E0B" : "#FFFFFF"), dentro);
	return px;
}

QIcon Estilo::iconeLogo(const QString &plataforma, int lado)
{
	QIcon i;
	i.addPixmap(logo(plataforma, lado, qGuiApp->devicePixelRatio()));
	return i;
}

QIcon Estilo::traco(Traco t, const QString &cor, int lado)
{
	QString d;
	bool cheio = false;
	switch (t) {
	case Traco::Mais:
		d = "<path d='M12 5v14M5 12h14'/>";
		break;
	case Traco::Celular:
		d = "<rect x='6.5' y='2.5' width='11' height='19' rx='2.5'/><path d='M11 18.5h2'/>";
		break;
	case Traco::Engrenagem:
		d = "<path d='M4 7h9M17 7h3M4 17h3M11 17h9'/><circle cx='15' cy='7' r='2'/><circle cx='9' cy='17' r='2'/>";
		break;
	case Traco::Pontos:
		d = "<g fill='%1' stroke='none'><circle cx='12' cy='5.5' r='1.7'/><circle cx='12' cy='12' r='1.7'/>"
		    "<circle cx='12' cy='18.5' r='1.7'/></g>";
		break;
	case Traco::Lixeira:
		d = "<path d='M4.5 7h15M9.5 7V4.5h5V7M6.5 7l1 12.5h9l1-12.5M10.5 11v5M13.5 11v5'/>";
		break;
	case Traco::Cima:
		d = "<path d='M6 14.5l6-6 6 6'/>";
		break;
	case Traco::Baixo:
		d = "<path d='M6 9.5l6 6 6-6'/>";
		break;
	case Traco::Gravar:
		d = "<circle cx='12' cy='12' r='6'/>";
		cheio = true;
		break;
	case Traco::Parar:
		d = "<rect x='6.5' y='6.5' width='11' height='11' rx='2'/>";
		cheio = true;
		break;
	case Traco::Replay:
		d = "<path d='M5 12a7 7 0 1 1 2.2 5.1M5 18v-4.5h4.5'/>";
		break;
	case Traco::Clipe:
		d = "<path d='M12 4v10.5M7.5 10.5L12 15l4.5-4.5M5 19.5h14'/>";
		break;
	case Traco::Sino:
	case Traco::SinoMudo:
		d = "<path d='M6.5 16.5V11a5.5 5.5 0 0 1 11 0v5.5l1.5 1.5h-14zM10 20.5a2.2 2.2 0 0 0 4 0'/>";
		if (t == Traco::SinoMudo)
			d += "<path d='M4 4l16 16'/>";
		break;
	case Traco::Transmitir:
		d = "<path d='M6.2 17.8a8.2 8.2 0 0 1 0-11.6M17.8 6.2a8.2 8.2 0 0 1 0 11.6M9 15a4.2 4.2 0 0 1 0-6M15 9a4.2 4.2 0 0 1 0 6'/>"
		    "<circle cx='12' cy='12' r='1.2'/>";
		break;
	}
	const QString grupo = cheio ? "<g fill='%1'>" : "<g fill='none' stroke='%1' stroke-width='1.9' stroke-linecap='round' "
							"stroke-linejoin='round'>";
	const qreal dpr = qGuiApp->devicePixelRatio();
	QPixmap px(QSize(lado, lado) * dpr);
	px.setDevicePixelRatio(dpr);
	px.fill(Qt::transparent);
	{
		QPainter p(&px);
		p.setRenderHint(QPainter::Antialiasing);
		pintarSvg(p, QString(grupo + d + "</g>").replace("%1", cor), QRectF(0, 0, lado, lado));
	}
	return QIcon(px);
}

QString Estilo::corTexto(const QWidget *w)
{
	return w->palette().color(QPalette::WindowText).name();
}

QPushButton *Estilo::botaoIcone(Traco t, const QString &dica, QWidget *usarCorDe)
{
	auto *b = new QPushButton;
	b->setObjectName("mlIcone");
	b->setIcon(traco(t, corTexto(usarCorDe)));
	b->setIconSize(QSize(18, 18));
	b->setFixedSize(30, 30);
	b->setToolTip(dica);
	b->setAccessibleName(dica);
	b->setCursor(Qt::PointingHandCursor);
	return b;
}

QString Estilo::folha()
{
	// Cinzas translúcidos funcionam sobre os temas claros e escuros do OBS.
	return QStringLiteral(R"(
#mlCartao { background: rgba(130,140,170,0.13); border: 1px solid rgba(130,140,170,0.16); border-radius: 12px; }
#mlCartao:hover { background: rgba(130,140,170,0.20); }
#mlCartao[estado="aovivo"] { border: 1px solid rgba(46,204,113,0.55); }
#mlCartao[estado="atencao"] { border: 1px solid rgba(240,170,40,0.60); }
#mlCartao[estado="erro"] { border: 1px solid rgba(255,90,90,0.60); }
#mlTitulo { font-size: 15px; font-weight: 700; background: transparent; }
#mlNome { font-size: 13px; font-weight: 600; background: transparent; }
#mlSub { font-size: 11px; background: transparent; }
#mlEtiqueta { font-size: 10px; font-weight: 700; color: white; background: #6C55F5;
	border-radius: 7px; padding: 1px 6px; }
#mlRolagem, #mlMiolo { background: transparent; border: none; }
#mlAviso { background: rgba(108,85,245,0.16); border: 1px solid rgba(142,124,255,0.55); border-radius: 10px; }
#mlAviso QLabel { background: transparent; font-size: 12px; }
QPushButton#mlAvisoFechar { background: transparent; border: none; color: #A3A6B4; font-size: 13px; padding: 2px 6px; }
QPushButton#mlAvisoFechar:hover { color: white; }

QPushButton#mlPrincipal { background: #6C55F5; color: white; border: none; border-radius: 10px; padding: 9px 14px;
	font-weight: 700; min-height: 18px; }
QPushButton#mlPrincipal:hover { background: #7D68FF; }
QPushButton#mlPrincipal:pressed { background: #5A44DE; }
QPushButton#mlPrincipal:disabled { background: rgba(130,140,170,0.20); color: rgba(150,155,170,0.9); }
QPushButton#mlPrincipal[parar="true"] { background: #D93A49; }
QPushButton#mlPrincipal[parar="true"]:hover { background: #E94F5D; }

QPushButton#mlSecundario { background: rgba(130,140,170,0.16); border: 1px solid rgba(130,140,170,0.22);
	border-radius: 10px; padding: 8px 10px; font-weight: 600; min-height: 18px; }
QPushButton#mlSecundario:hover { background: rgba(130,140,170,0.28); }
QPushButton#mlSecundario:disabled { color: rgba(150,155,170,0.6); }
QPushButton#mlSecundario[ligado="true"] { background: rgba(217,58,73,0.22); border: 1px solid rgba(217,58,73,0.60); }

QPushButton#mlAcao { background: rgba(108,85,245,0.24); border: none; border-radius: 13px; padding: 4px 13px;
	font-size: 12px; font-weight: 600; min-height: 18px; }
QPushButton#mlAcao:hover { background: rgba(108,85,245,0.45); }
QPushButton#mlAcao[parar="true"] { background: rgba(217,58,73,0.26); }
QPushButton#mlAcao[parar="true"]:hover { background: rgba(217,58,73,0.48); }

QPushButton#mlIcone { background: transparent; border: none; border-radius: 8px; padding: 0; min-width: 0; min-height: 0; }
QPushButton#mlIcone:hover { background: rgba(130,140,170,0.26); }
QPushButton#mlIcone:focus, QPushButton#mlAcao:focus, QPushButton#mlSecundario:focus, QPushButton#mlPrincipal:focus {
	border: 2px solid #9C8BFF; }

QToolButton#mlPlataforma { background: rgba(130,140,170,0.12); border: 2px solid transparent; border-radius: 12px;
	padding: 8px 2px 6px 2px; font-size: 11px; }
QToolButton#mlPlataforma:hover { background: rgba(130,140,170,0.24); }
QToolButton#mlPlataforma:checked { background: rgba(108,85,245,0.22); border: 2px solid #7D68FF; font-weight: 700; }
QToolButton#mlPlataforma:focus { border: 2px solid #9C8BFF; }

QToolButton#mlDestino { border: 2px solid transparent; border-radius: 8px; padding: 2px; background: transparent; }
QToolButton#mlDestino:checked { border-color: #8E7CFF; background: rgba(142, 124, 255, 0.18); }
QToolButton#mlDestino:!checked { background: rgba(0, 0, 0, 0.25); }
QPushButton#mlSecundario[compacto="true"] { padding: 6px 9px; }
QToolButton#mlChip { border-radius: 8px; padding: 3px 4px; background: rgba(255, 255, 255, 0.06); }
QToolButton#mlChip:hover { background: rgba(255, 255, 255, 0.12); }
QListWidget#mlChat { border-radius: 10px; padding: 4px 0; }

QPushButton#mlLink { background: transparent; border: none; padding: 2px 0; color: #8E7CFF; min-height: 18px; }
QPushButton#mlLink:hover { text-decoration: underline; }
QPushButton#mlLink:focus { text-decoration: underline; }

QListWidget#mlMenu { background: transparent; border: none; outline: none; }
QListWidget#mlMenu::item { border-radius: 9px; padding: 9px 10px; margin-bottom: 3px; }
QListWidget#mlMenu::item:hover { background: rgba(130,140,170,0.18); }
QListWidget#mlMenu::item:selected { background: rgba(108,85,245,0.40); }
QListWidget#mlMenu::item:disabled { color: rgba(140,145,160,0.65); background: transparent; }

QListWidget#mlFontes { background: rgba(130,140,170,0.10); border: 1px solid rgba(130,140,170,0.16); border-radius: 10px;
	padding: 4px; }
QListWidget#mlFontes::item { border-radius: 7px; padding: 5px 6px; }
QListWidget#mlFontes::item:selected { background: rgba(108,85,245,0.45); }
)");
}
