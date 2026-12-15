#include "overlay.hpp"

#include "estilo.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

#include <QBuffer>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTcpServer>
#include <QTcpSocket>

namespace {
const char *PAGINA = R"(<!DOCTYPE html>
<html lang="pt-BR"><head><meta charset="utf-8"><title>Chat do OnALL</title>
<style>
html,body{margin:0;height:100%;overflow:hidden;background:transparent;font:600 22px/1.35 "Segoe UI",system-ui,sans-serif;color:#fff}
#lista{position:absolute;left:0;right:0;bottom:0;padding:12px;display:flex;flex-direction:column;gap:8px}
.m{background:rgba(18,19,26,.72);border-radius:12px;padding:8px 12px;animation:entra .25s ease-out;text-shadow:0 1px 2px #000;overflow-wrap:anywhere}
.m.sai{transition:opacity .6s;opacity:0}
.m img{width:22px;height:22px;vertical-align:-4px;margin-right:6px;border-radius:5px}
.n{font-weight:700;margin-right:6px}
.d{background:#F0AA28;color:#111;border-radius:6px;padding:0 6px;margin-right:6px;text-shadow:none}
.t{font-weight:500}
@keyframes entra{from{transform:translateY(10px);opacity:0}to{transform:none;opacity:1}}
</style></head><body><div id="lista"></div>
<script>
const p=new URLSearchParams(location.search),dura=+(p.get('segundos')||0),max=+(p.get('max')||30);
const lista=document.getElementById('lista');
function sai(el){el.classList.add('sai');setTimeout(()=>el.remove(),650)}
function nova(m){
  const el=document.createElement('div');el.className='m';el.dataset.k=m.plataforma+'|'+m.id;el.dataset.a=m.plataforma+'|'+m.autorId;
  const img=document.createElement('img');img.src='/logo/'+m.plataforma+'.png';el.appendChild(img);
  const n=document.createElement('span');n.className='n';n.style.color=m.cor||({youtube:'#FF6B6B',kick:'#53FC18',twitch:'#A58BFF'})[m.plataforma];n.textContent=m.autor;el.appendChild(n);
  if(m.destaque){const d=document.createElement('span');d.className='d';d.textContent=m.destaque;el.appendChild(d)}
  const t=document.createElement('span');t.className='t';t.textContent=m.texto;el.appendChild(t);
  lista.appendChild(el);
  while(lista.children.length>max)lista.firstChild.remove();
  if(dura>0)setTimeout(()=>sai(el),dura*1000);
}
const fonte=new EventSource('/eventos');
fonte.addEventListener('msg',e=>nova(JSON.parse(e.data)));
fonte.addEventListener('apagar',e=>{const k=JSON.parse(e.data);document.querySelectorAll('.m').forEach(el=>{if(el.dataset.k===k.chave||el.dataset.a===k.autor)sai(el)})});
</script></body></html>)";

QJsonObject paraJson(const MensagemChat &m)
{
	return {{"plataforma", m.plataforma}, {"id", m.id},	     {"autor", m.autor},
		{"autorId", m.autorId},	      {"cor", m.cor},	     {"texto", m.texto},
		{"destaque", m.destaque},     {"dono", m.dono},	     {"moderador", m.moderador}};
}

QByteArray resposta(const QByteArray &status, const QByteArray &tipo, const QByteArray &corpo)
{
	return "HTTP/1.1 " + status + "\r\nContent-Type: " + tipo + "\r\nContent-Length: " + QByteArray::number(corpo.size()) +
	       "\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n" + corpo;
}
}

int Overlay::porta()
{
	static const int p = qEnvironmentVariableIntValue("ONALL_PORTA_TELA") > 0 ? qEnvironmentVariableIntValue("ONALL_PORTA_TELA") : 17565;
	return p;
}

Overlay::Overlay(Chat &chat, QObject *pai) : QObject(pai), chat_(chat), servidor_(new QTcpServer(this))
{
	if (!servidor_->listen(QHostAddress::LocalHost, porta()))
		blog(LOG_WARNING, "[OnALL] chat na tela: a porta %d está ocupada", porta());
	connect(servidor_, &QTcpServer::newConnection, this, [this] {
		while (QTcpSocket *s = servidor_->nextPendingConnection()) {
			connect(s, &QTcpSocket::disconnected, s, &QObject::deleteLater);
			connect(s, &QObject::destroyed, this, [this, s] { pedidos_.remove(s); });
			connect(s, &QTcpSocket::readyRead, this, [this, s] { atender(s); });
		}
	});
	connect(&chat_, &Chat::chegou, this, [this](const MensagemChat &m) {
		transmitir("event: msg\ndata: " + QJsonDocument(paraJson(m)).toJson(QJsonDocument::Compact) + "\n\n");
	});
	connect(&chat_, &Chat::sumiu, this, [this](const QString &p, const QString &id) {
		transmitir("event: apagar\ndata: " +
			   QJsonDocument(QJsonObject{{"chave", p + "|" + id}}).toJson(QJsonDocument::Compact) + "\n\n");
	});
	connect(&chat_, &Chat::limpou, this, [this](const QString &p, const QString &autor) {
		transmitir("event: apagar\ndata: " +
			   QJsonDocument(QJsonObject{{"autor", p + "|" + autor}}).toJson(QJsonDocument::Compact) + "\n\n");
	});
}

Overlay::~Overlay()
{
	for (const auto &s : ouvintes_)
		if (s)
			s->abort();
}

bool Overlay::ativo() const
{
	return servidor_->isListening();
}

QString Overlay::endereco() const
{
	return QString("http://127.0.0.1:%1/chat").arg(porta());
}

void Overlay::atender(QTcpSocket *s)
{
	QByteArray &pedido = pedidos_[s];
	pedido += s->readAll();
	if (pedido.size() > 16384) {
		s->abort();
		return;
	}
	if (!pedido.contains("\r\n\r\n"))
		return;
	const QList<QByteArray> linha = pedido.left(pedido.indexOf("\r\n")).split(' ');
	pedidos_.remove(s);
	disconnect(s, &QTcpSocket::readyRead, this, nullptr);
	if (linha.size() < 2 || linha[0] != "GET") {
		s->write(resposta("405 Method Not Allowed", "text/plain", "metodo"));
		s->disconnectFromHost();
		return;
	}
	const QByteArray caminho = linha[1].split('?').first();
	if (caminho == "/" || caminho == "/chat") {
		s->write(resposta("200 OK", "text/html; charset=utf-8", PAGINA));
	} else if (caminho == "/eventos") {
		s->write("HTTP/1.1 200 OK\r\nContent-Type: text/event-stream\r\nCache-Control: no-store\r\n\r\nretry: 2000\n\n");
		// Quem abre a página agora vê as últimas mensagens.
		const auto ultimas = chat_.recentes();
		for (qsizetype i = qMax<qsizetype>(0, ultimas.size() - 15); i < ultimas.size(); i++)
			s->write("event: msg\ndata: " + QJsonDocument(paraJson(ultimas[i])).toJson(QJsonDocument::Compact) + "\n\n");
		ouvintes_.append(s);
		return;
	} else if (caminho.startsWith("/logo/") && caminho.endsWith(".png")) {
		const QString p = QString::fromLatin1(caminho.mid(6, caminho.size() - 10));
		if (!Chat::plataformas().contains(p)) {
			s->write(resposta("404 Not Found", "text/plain", "logo"));
		} else {
			QByteArray png;
			QBuffer b(&png);
			b.open(QIODevice::WriteOnly);
			Estilo::logo(p, 44, 1.0).save(&b, "PNG");
			s->write(resposta("200 OK", "image/png", png));
		}
	} else {
		s->write(resposta("404 Not Found", "text/plain", "nada aqui"));
	}
	s->disconnectFromHost();
}

void Overlay::transmitir(const QByteArray &evento)
{
	ouvintes_.removeIf([](const QPointer<QTcpSocket> &s) { return !s || s->state() != QAbstractSocket::ConnectedState; });
	for (const auto &s : ouvintes_)
		s->write(evento);
}

QString Overlay::colocarNaCena()
{
	if (!ativo())
		return QString("A porta %1 está ocupada por outro programa, então o chat na tela não pode abrir.").arg(porta());
	obs_source_t *cena = obs_frontend_preview_program_mode_active() ? obs_frontend_get_current_preview_scene()
								      : obs_frontend_get_current_scene();
	if (!cena)
		return "Nenhuma cena aberta no OBS.";
	obs_scene_t *s = obs_scene_from_source(cena);
	const char *NOME = "Chat do OnALL";
	obs_source_t *fonte = obs_get_source_by_name(NOME);
	if (!fonte) {
		obs_data_t *c = obs_data_create();
		obs_data_set_string(c, "url", (endereco() + "?segundos=0").toUtf8().constData());
		obs_data_set_int(c, "width", 500);
		obs_data_set_int(c, "height", 700);
		obs_data_set_bool(c, "reroute_audio", false);
		fonte = obs_source_create("browser_source", NOME, c, nullptr);
		obs_data_release(c);
	}
	QString erro;
	if (!fonte) {
		erro = "O OBS não conseguiu criar a fonte de navegador. Ela vem com o OBS: confira se o OBS está completo.";
	} else if (!obs_scene_find_source(s, NOME)) {
		obs_sceneitem_t *item = obs_scene_add(s, fonte);
		if (item) {
			struct vec2 pos = {40.0f, 40.0f};
			obs_sceneitem_set_pos(item, &pos);
		}
	}
	obs_source_release(fonte);
	obs_source_release(cena);
	return erro;
}
