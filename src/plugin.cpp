// OnALL OBS - multistream, tela vertical e chat unificado para o OBS Studio, em português.
// Licença: GPL-2.0-or-later
#include "atualizacao.hpp"
#include "chat.hpp"
#include "config.hpp"
#include "previa.hpp"
#include "som.hpp"
#include "transformar.hpp"
#include "encoders.hpp"
#include "overlay.hpp"
#include "painel_chat.hpp"
#include "gerente.hpp"
#include "painel_lives.hpp"
#include "painel_vertical.hpp"
#include "plataformas.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <obs-websocket-api.h>

#include <QDockWidget>
#include <QMainWindow>
#include <QMessageBox>
#include <QSet>
#include <QTimer>

OBS_DECLARE_MODULE()

static Gerente *g_gerente = nullptr;
static PainelVertical *g_vertical = nullptr;
static PainelLives *g_lives = nullptr;
static Chat *g_chat = nullptr;
static Atualizacao *g_atualizacao = nullptr;
static Overlay *g_overlay = nullptr;
static PainelChat *g_painelChat = nullptr;

static void mostrarPainel(QWidget *painel, bool primeiraVez)
{
	for (QWidget *w = painel; w; w = w->parentWidget()) {
		if (auto *dock = qobject_cast<QDockWidget *>(w)) {
			QList<QDockWidget *> larguras;
			if (primeiraVez) {
				auto *janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
				janela->addDockWidget(Qt::RightDockWidgetArea, dock);
				dock->setFloating(false);
				larguras = {dock};
				// A prévia vertical precisa de altura: abre ao lado do OnALL OBS, não embaixo.
				for (QWidget *l = painel == g_vertical ? g_lives : nullptr; l; l = l->parentWidget())
					if (auto *vizinho = qobject_cast<QDockWidget *>(l);
					    vizinho && vizinho->isVisible() && !vizinho->isFloating()) {
						janela->splitDockWidget(vizinho, dock, Qt::Horizontal);
						larguras.prepend(vizinho);
					}
			}
			dock->show();
			if (primeiraVez)
				static_cast<QMainWindow *>(obs_frontend_get_main_window())
					->resizeDocks(larguras, QList<int>(larguras.size(), 340), Qt::Horizontal);
			dock->raise();
			return;
		}
	}
}

MODULE_EXPORT const char *obs_module_name(void)
{
	return "OnALL OBS";
}

MODULE_EXPORT const char *obs_module_description(void)
{
	return "Transmite para várias plataformas ao mesmo tempo, com tela vertical.";
}

// ----------------------------------------------------------------- atalhos

struct Atalho {
	const char *nome;
	const char *descricao;
	void (*acao)();
	obs_hotkey_id id;
};

static Atalho g_atalhos[] = {
	{"OnALL.IniciarTodas", "OnALL OBS: iniciar todas as lives", [] { g_gerente->iniciarTodas(); },
	 OBS_INVALID_HOTKEY_ID},
	{"OnALL.PararTodas", "OnALL OBS: parar todas as lives", [] { g_gerente->pararTodas(); }, OBS_INVALID_HOTKEY_ID},
	{"OnALL.GravarVertical", "OnALL OBS: iniciar ou parar a gravação vertical",
	 [] {
		 QString erro;
		 if (g_gerente->vertical().gravando())
			 g_gerente->vertical().pararGravacao();
		 else if (!g_gerente->vertical().iniciarGravacao(erro))
			 emit g_gerente->vertical().aviso(erro, true);
	 },
	 OBS_INVALID_HOTKEY_ID},
	{"OnALL.SalvarClipe", "OnALL OBS: salvar clipe vertical", [] { g_gerente->vertical().salvarReplay(); },
	 OBS_INVALID_HOTKEY_ID},
};

static void registrarAtalhos()
{
	for (Atalho &a : g_atalhos)
		a.id = obs_hotkey_register_frontend(
			a.nome, a.descricao,
			[](void *p, obs_hotkey_id, obs_hotkey_t *, bool apertou) {
				if (!apertou)
					return;
				QMetaObject::invokeMethod(
					g_gerente,
					[p] {
						if (g_gerente)
							static_cast<Atalho *>(p)->acao();
					},
					Qt::QueuedConnection);
			},
			&a);
}

// ------------------------------------------------------------ obs-websocket

// Controle por Stream Deck e afins: CallVendorRequest com vendorName "onall".
// As chamadas chegam em outra thread e esperam a interface responder.
template<typename F> static void naInterface(F &&f)
{
	if (g_gerente)
		QMetaObject::invokeMethod(g_gerente, std::forward<F>(f), Qt::BlockingQueuedConnection);
}

static const char *nomeDoEstado(Transmissao::Estado e)
{
	switch (e) {
	case Transmissao::Estado::Parada:
		return "parada";
	case Transmissao::Estado::Conectando:
		return "conectando";
	case Transmissao::Estado::AoVivo:
		return "ao_vivo";
	case Transmissao::Estado::Reconectando:
		return "reconectando";
	case Transmissao::Estado::Parando:
		return "parando";
	default:
		return "erro";
	}
}

static void pedidoEstado(obs_data_t *, obs_data_t *r, void *)
{
	naInterface([r] {
		OBSDataArrayAutoRelease lista = obs_data_array_create();
		for (const Destino &d : g_gerente->destinos()) {
			OBSDataAutoRelease o = obs_data_create();
			Transmissao *t = g_gerente->live(d.id);
			obs_data_set_string(o, "id", d.id.toUtf8().constData());
			obs_data_set_string(o, "nome", d.nome.toUtf8().constData());
			obs_data_set_string(o, "estado", nomeDoEstado(t ? t->estado() : Transmissao::Estado::Parada));
			if (t) {
				const auto m = t->medir();
				obs_data_set_string(o, "erro", t->erro().toUtf8().constData());
				obs_data_set_int(o, "kbps", m.kbps);
				obs_data_set_int(o, "quadros", m.quadros);
				obs_data_set_int(o, "perdidos", m.perdidos);
			}
			obs_data_set_bool(o, "preparando", g_gerente->preparando(d.id));
			obs_data_set_bool(o, "configurada", g_gerente->configurada(d));
			obs_data_set_string(o, "aviso", g_gerente->aviso(d.id).toUtf8().constData());
			obs_data_array_push_back(lista, o);
		}
		obs_data_set_array(r, "plataformas", lista);
		obs_data_set_int(r, "encoders_de_video", Encoders::ativos());
		obs_data_set_bool(r, "vertical_ativa", g_gerente->vertical().ativa());
		obs_data_set_bool(r, "vertical_gravando", g_gerente->vertical().gravando());
		obs_data_set_bool(r, "vertical_replay", g_gerente->vertical().replayAtivo());
		obs_data_set_string(r, "versao", ONALL_VERSAO);
		obs_data_set_string(r, "versao_nova", g_atualizacao ? g_atualizacao->versao().toUtf8().constData() : "");
		obs_data_set_string(r, "versao_nova_url", g_atualizacao ? g_atualizacao->endereco().toUtf8().constData() : "");
	});
}

static void registrarControleRemoto()
{
	obs_websocket_vendor v = obs_websocket_register_vendor("onall");
	if (!v)
		return;
	auto registrar = [v](const char *nome, obs_websocket_request_callback_function f) {
		obs_websocket_vendor_register_request(v, nome, f, nullptr);
	};
	registrar("estado", pedidoEstado);
	// Chat: estado e últimas mensagens; enviar para uma ou todas as plataformas.
	registrar("chat_estado", [](obs_data_t *, obs_data_t *r, void *) {
		naInterface([r] {
			if (!g_chat)
				return;
			obs_data_set_bool(r, "ligado", g_chat->ligado());
			obs_data_set_bool(r, "som", g_chat->som());
			obs_data_set_bool(r, "youtube", g_chat->youtube());
			obs_data_set_int(r, "sons_tocados", Som::tocados());
			OBSDataArrayAutoRelease plats = obs_data_array_create();
			for (const QString &p : Chat::plataformas()) {
				OBSDataAutoRelease o = obs_data_create();
				obs_data_set_string(o, "plataforma", p.toUtf8().constData());
				obs_data_set_int(o, "estado", (int)g_chat->estado(p));
				obs_data_set_string(o, "detalhe", g_chat->detalhe(p).toUtf8().constData());
				obs_data_array_push_back(plats, o);
			}
			obs_data_set_array(r, "plataformas", plats);
			OBSDataArrayAutoRelease msgs = obs_data_array_create();
			for (const MensagemChat &m : g_chat->recentes()) {
				OBSDataAutoRelease o = obs_data_create();
				obs_data_set_string(o, "plataforma", m.plataforma.toUtf8().constData());
				obs_data_set_string(o, "id", m.id.toUtf8().constData());
				obs_data_set_string(o, "autor", m.autor.toUtf8().constData());
				obs_data_set_string(o, "autor_id", m.autorId.toUtf8().constData());
				obs_data_set_string(o, "texto", m.texto.toUtf8().constData());
				obs_data_set_string(o, "destaque", m.destaque.toUtf8().constData());
				obs_data_set_bool(o, "moderador", m.moderador);
				obs_data_array_push_back(msgs, o);
			}
			obs_data_set_array(r, "mensagens", msgs);
		});
	});
	// Som de mensagem nova: "ligado" true/false; sem o campo, inverte.
	registrar("chat_som", [](obs_data_t *q, obs_data_t *, void *) {
		const bool tem = obs_data_has_user_value(q, "ligado");
		const bool ligado = obs_data_get_bool(q, "ligado");
		naInterface([=] { g_chat->ligarSom(tem ? ligado : !g_chat->som()); });
	});
	registrar("chat_youtube", [](obs_data_t *q, obs_data_t *, void *) {
		const bool tem = obs_data_has_user_value(q, "ligado");
		const bool ligado = obs_data_get_bool(q, "ligado");
		naInterface([=] { g_chat->ligarYoutube(tem ? ligado : !g_chat->youtube()); });
	});
	registrar("atualizacao_ignorar", [](obs_data_t *, obs_data_t *, void *) {
		naInterface([] {
			if (g_atualizacao)
				g_atualizacao->ignorar();
		});
	});
	registrar("chat_reiniciar", [](obs_data_t *, obs_data_t *, void *) {
		naInterface([] {
			g_chat->desligar();
			g_chat->ligar();
		});
	});
	registrar("chat_enviar", [](obs_data_t *q, obs_data_t *, void *) {
		const QString texto = QString::fromUtf8(obs_data_get_string(q, "texto"));
		const QString para = QString::fromUtf8(obs_data_get_string(q, "plataformas")); // vazio = todas conectadas
		naInterface([=] {
			QStringList lista = para.split(',', Qt::SkipEmptyParts);
			if (lista.isEmpty())
				for (const QString &p : Chat::plataformas())
					if (g_chat->estado(p) == Chat::Estado::Conectado)
						lista << p;
			g_chat->enviar(texto, lista);
		});
	});
	registrar("chat_moderar", [](obs_data_t *q, obs_data_t *, void *) {
		MensagemChat m;
		m.plataforma = QString::fromUtf8(obs_data_get_string(q, "plataforma"));
		m.id = QString::fromUtf8(obs_data_get_string(q, "id"));
		m.autorId = QString::fromUtf8(obs_data_get_string(q, "autor_id"));
		const QString acao = QString::fromUtf8(obs_data_get_string(q, "acao")); // apagar, silenciar, banir
		naInterface([=] {
			if (acao == "apagar")
				g_chat->apagar(m);
			else if (acao == "silenciar")
				g_chat->silenciar(m, 600);
			else if (acao == "banir")
				g_chat->silenciar(m, 0);
		});
	});
	registrar("iniciar_todas", [](obs_data_t *, obs_data_t *, void *) { naInterface([] { g_gerente->iniciarTodas(); }); });
	registrar("parar_todas", [](obs_data_t *, obs_data_t *, void *) { naInterface([] { g_gerente->pararTodas(); }); });
	registrar("iniciar", [](obs_data_t *q, obs_data_t *, void *) {
		const QString id = QString::fromUtf8(obs_data_get_string(q, "id"));
		naInterface([id] { g_gerente->iniciar(id); });
	});
	registrar("parar", [](obs_data_t *q, obs_data_t *, void *) {
		const QString id = QString::fromUtf8(obs_data_get_string(q, "id"));
		naInterface([id] { g_gerente->parar(id); });
	});
	// Muda título e tags pelo Stream Deck; com a live no ar, vale na hora.
	registrar("definir_info", [](obs_data_t *q, obs_data_t *, void *) {
		const QString id = QString::fromUtf8(obs_data_get_string(q, "id"));
		const QString titulo = QString::fromUtf8(obs_data_get_string(q, "titulo"));
		const bool todas = obs_data_get_bool(q, "todas");
		naInterface([=] {
			const Destino *atual = g_gerente->destino(id);
			if (!atual || titulo.isEmpty())
				return;
			Destino d = *atual;
			d.info.titulo = titulo.left(Plataformas::limiteTitulo(d.plataforma));
			g_gerente->gravar(d);
			if (todas)
				g_gerente->copiarInfo(d);
		});
	});
	registrar("ativar_vertical", [](obs_data_t *, obs_data_t *r, void *) {
		naInterface([r] { obs_data_set_bool(r, "ok", g_gerente->vertical().ativar()); });
	});
	registrar("copiar_cena", [](obs_data_t *q, obs_data_t *r, void *) {
		const QString nome = QString::fromUtf8(obs_data_get_string(q, "nome"));
		const bool preencher = obs_data_get_bool(q, "preencher");
		naInterface([=] {
			const QString uuid =
				g_gerente->vertical().copiarCenaDoObs(nome.isEmpty() ? "Vertical" : nome, preencher);
			obs_data_set_string(r, "uuid", uuid.toUtf8().constData());
		});
	});
	// Transformar uma fonte da cena vertical atual, pelo nome: girar, espelhar, centralizar, recortar...
	registrar("vertical_transformar", [](obs_data_t *q, obs_data_t *r, void *) {
		const QString nome = QString::fromUtf8(obs_data_get_string(q, "fonte"));
		const QString acao = QString::fromUtf8(obs_data_get_string(q, "acao"));
		obs_data_t *dados = q; // naInterface espera terminar, então o pedido continua válido
		naInterface([=] {
			OBSSceneItem item;
			for (const OBSSceneItem &i : Cena::itens())
				if (QString::fromUtf8(obs_source_get_name(obs_sceneitem_get_source(i))) == nome)
					item = i;
			if (!item) {
				obs_data_set_string(r, "erro", "fonte não está na cena vertical");
				return;
			}
			bool ok = true;
			if (acao == "girar_horario")
				Transformar::girar(item, 90);
			else if (acao == "girar_anti_horario")
				Transformar::girar(item, -90);
			else if (acao == "girar_180")
				Transformar::girar(item, 180);
			else if (acao == "espelhar_horizontal")
				Transformar::espelhar(item, true);
			else if (acao == "espelhar_vertical")
				Transformar::espelhar(item, false);
			else if (acao == "redefinir")
				Transformar::redefinir(item);
			else if (acao == "copiar")
				Transformar::copiar(item);
			else if (acao == "colar")
				Transformar::colar(item);
			else if (acao == "encaixar")
				Cena::ajustar(item, Cena::Ajuste::Encaixar);
			else if (acao == "esticar")
				Cena::ajustar(item, Cena::Ajuste::Esticar);
			else if (acao == "preencher")
				Cena::ajustar(item, Cena::Ajuste::Preencher);
			else if (acao == "original")
				Cena::ajustar(item, Cena::Ajuste::Original);
			else if (acao == "centralizar")
				Cena::ajustar(item, Cena::Ajuste::Centralizar);
			else if (acao == "centralizar_vertical")
				Cena::ajustar(item, Cena::Ajuste::CentralizarVertical);
			else if (acao == "centralizar_horizontal")
				Cena::ajustar(item, Cena::Ajuste::CentralizarHorizontal);
			else if (acao == "definir") {
				// Os mesmos campos da janela "Editar transformação"; o que não vier fica como está.
				Transformar::Valores v = Transformar::ler(item);
				auto num = [&](const char *k, float &alvo) {
					if (obs_data_has_user_value(dados, k))
						alvo = (float)obs_data_get_double(dados, k);
				};
				auto inteiro = [&](const char *k, int &alvo) {
					if (obs_data_has_user_value(dados, k))
						alvo = (int)obs_data_get_int(dados, k);
				};
				num("x", v.pos.x);
				num("y", v.pos.y);
				num("rotacao", v.rot);
				num("largura", v.tamanho.x);
				num("altura", v.tamanho.y);
				num("caixa_largura", v.tamanhoCaixa.x);
				num("caixa_altura", v.tamanhoCaixa.y);
				inteiro("recorte_esquerda", v.recorte.left);
				inteiro("recorte_direita", v.recorte.right);
				inteiro("recorte_cima", v.recorte.top);
				inteiro("recorte_baixo", v.recorte.bottom);
				if (obs_data_has_user_value(dados, "alinhamento"))
					v.alinhamento = (uint32_t)obs_data_get_int(dados, "alinhamento");
				if (obs_data_has_user_value(dados, "caixa"))
					v.caixa = (obs_bounds_type)obs_data_get_int(dados, "caixa");
				if (obs_data_has_user_value(dados, "caixa_alinhamento"))
					v.alinhamentoCaixa = (uint32_t)obs_data_get_int(dados, "caixa_alinhamento");
				if (obs_data_has_user_value(dados, "cortar_na_caixa"))
					v.cortarNaCaixa = obs_data_get_bool(dados, "cortar_na_caixa");
				Transformar::aplicar(item, v);
			} else if (acao == "recortar_alca") {
				// O mesmo que Alt + arrastar a alça "alca" da prévia até (x, y), em pixels da tela vertical.
				obs_sceneitem_force_update_transform(item);
				matrix4 caixa;
				obs_sceneitem_get_box_transform(item, &caixa);
				vec2 pos;
				obs_sceneitem_get_pos(item, &pos);
				obs_sceneitem_crop recorte;
				obs_sceneitem_get_crop(item, &recorte);
				vec3 ponto;
				vec3_set(&ponto, (float)obs_data_get_double(dados, "x"), (float)obs_data_get_double(dados, "y"), 0);
				Transformar::recortarPorAlca(item, (int)obs_data_get_int(dados, "alca"), caixa, pos, recorte, ponto);
			} else {
				ok = false;
				obs_data_set_string(r, "erro", "ação desconhecida");
			}
			obs_data_set_bool(r, "ok", ok);
		});
	});
	registrar("gravar_vertical", [](obs_data_t *q, obs_data_t *r, void *) {
		const bool ligar = obs_data_get_bool(q, "ligar");
		naInterface([=] {
			QString erro;
			if (ligar)
				g_gerente->vertical().iniciarGravacao(erro);
			else
				g_gerente->vertical().pararGravacao();
			obs_data_set_string(r, "erro", erro.toUtf8().constData());
		});
	});
	registrar("replay_vertical", [](obs_data_t *q, obs_data_t *r, void *) {
		const bool ligar = obs_data_get_bool(q, "ligar");
		naInterface([=] {
			QString erro;
			if (ligar)
				g_gerente->vertical().iniciarReplay(erro);
			else
				g_gerente->vertical().pararReplay();
			obs_data_set_string(r, "erro", erro.toUtf8().constData());
		});
	});
	registrar("salvar_clipe",
		  [](obs_data_t *, obs_data_t *, void *) { naInterface([] { g_gerente->vertical().salvarReplay(); }); });
}

// ----------------------------------------------------------------- eventos

static void aoSalvar(obs_data_t *dados, bool salvando, void *)
{
	if (!g_gerente)
		return;
	if (salvando) {
		OBSDataAutoRelease meu = obs_data_create();
		g_gerente->vertical().salvar(meu);
		OBSDataAutoRelease teclas = obs_data_create();
		for (const Atalho &a : g_atalhos) {
			OBSDataArrayAutoRelease t = obs_hotkey_save(a.id);
			obs_data_set_array(teclas, a.nome, t);
		}
		obs_data_set_obj(meu, "atalhos", teclas);
		obs_data_set_obj(dados, "onall", meu);
	} else {
		OBSDataAutoRelease meu = obs_data_get_obj(dados, "onall");
		if (!meu) // coleção salva quando o plugin se chamava MultiLive
			meu = obs_data_get_obj(dados, "multilive");
		if (!meu)
			meu = obs_data_create();
		g_gerente->vertical().carregar(meu);
		OBSDataAutoRelease teclas = obs_data_get_obj(meu, "atalhos");
		if (!teclas)
			return;
		for (const Atalho &a : g_atalhos) {
			OBSDataArrayAutoRelease t = obs_data_get_array(teclas, a.nome);
			if (!t) // atalho gravado com o nome antigo (MultiLive.*)
				t = obs_data_get_array(teclas, QString(a.nome).replace("OnALL.", "MultiLive.").toUtf8().constData());
			obs_hotkey_load(a.id, t);
		}
	}
}

static void aoEvento(enum obs_frontend_event e, void *)
{
	if (!g_gerente)
		return;
	switch (e) {
	case OBS_FRONTEND_EVENT_FINISHED_LOADING:
		g_gerente->carregarPerfil();
		g_chat->ligar();
		// Versão nova no GitHub: olha uns segundos depois de abrir, para não atrasar o OBS.
		QTimer::singleShot(5000, g_atualizacao, [] { g_atualizacao->verificar(); });
		// O OBS deixa painéis de plugins escondidos; na primeira vez, mostra o nosso.
		if (ConfigVertical c = g_gerente->vertical().config(); !c.apresentado) {
			c.apresentado = true;
			g_gerente->vertical().aplicarConfig(c);
			// Depois que o OBS terminar de carregar: encaixar o painel aqui atrasaria os avisos dele.
			QTimer::singleShot(0, g_lives, [] { mostrarPainel(g_lives, true); });
		}
		// Chat: na primeira vez, aparece embaixo do painel OnALL OBS.
		if (ConfigVertical c = g_gerente->vertical().config(); !c.apresentadoChat) {
			c.apresentadoChat = true;
			g_gerente->vertical().aplicarConfig(c);
			QTimer::singleShot(0, g_painelChat, [] {
				auto doca = [](QWidget *w) -> QDockWidget * {
					for (; w; w = w->parentWidget())
						if (auto *d = qobject_cast<QDockWidget *>(w))
							return d;
					return nullptr;
				};
				QDockWidget *chat = doca(g_painelChat), *lives = doca(g_lives);
				auto *janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
				if (!chat)
					return;
				janela->addDockWidget(Qt::RightDockWidgetArea, chat);
				chat->setFloating(false);
				chat->show();
				if (lives && lives->isVisible() && !lives->isFloating()) {
					janela->splitDockWidget(lives, chat, Qt::Vertical);
					// O chat precisa de altura; o painel das lives cabe em pouco espaço.
					janela->resizeDocks({lives, chat}, {2, 3}, Qt::Vertical);
				}
			});
		}
		[[fallthrough]];
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED:
		g_gerente->vertical().colecaoPronta();
		if (g_vertical)
			g_vertical->pausar(false);
		break;
	case OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGING:
		// A troca de coleção destrói a tela vertical: nada pode estar usando ela.
		// As lives da tela principal seguem no ar, como a do próprio OBS.
		if (g_vertical)
			g_vertical->pausar(true);
		g_gerente->encerrarVertical();
		break;
	case OBS_FRONTEND_EVENT_PROFILE_CHANGING:
		g_gerente->encerrarTudo();
		break;
	case OBS_FRONTEND_EVENT_PROFILE_CHANGED:
		g_gerente->carregarPerfil();
		break;
	case OBS_FRONTEND_EVENT_SCENE_CHANGED:
		g_gerente->vertical().cenaDoObsMudou();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STARTED:
		g_gerente->liveDoObsComecou();
		break;
	case OBS_FRONTEND_EVENT_STREAMING_STOPPING:
	case OBS_FRONTEND_EVENT_STREAMING_STOPPED:
		g_gerente->liveDoObsParando();
		break;
	case OBS_FRONTEND_EVENT_SCRIPTING_SHUTDOWN: // fechando: cenas e telas ainda existem
	case OBS_FRONTEND_EVENT_EXIT:
		if (g_vertical)
			g_vertical->soltar();
		g_vertical = nullptr; // a janela do OBS apaga os painéis logo depois
		g_lives = nullptr;
		g_painelChat = nullptr;
		if (g_chat)
			g_chat->desligar();
		g_gerente->encerrarTudo();
		break;
	default:
		break;
	}
}

bool obs_module_load(void)
{
	Config::trazerDoMultiLive();
	// Sem pai: o módulo é quem cria e apaga, antes de a DLL sair da memória.
	g_gerente = new Gerente;
	auto *janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	g_atualizacao = new Atualizacao;
	g_lives = new PainelLives(g_gerente, janela);
	g_vertical = new PainelVertical(g_gerente, janela);
	obs_frontend_add_dock_by_id("onall-lives", "OnALL OBS", g_lives);
	obs_frontend_add_dock_by_id("onall-vertical", "OnALL Vertical", g_vertical);
	g_chat = new Chat(g_gerente->contas());
	g_overlay = new Overlay(*g_chat);
	g_painelChat = new PainelChat(*g_chat, g_gerente->contas(), janela);
	obs_frontend_add_dock_by_id("onall-chat", "OnALL Chat", g_painelChat);
	QObject::connect(g_painelChat, &PainelChat::abrirConta, g_painelChat, [](const QString &p) {
		const QString nome = Plataformas::porId(p).nome;
		QMessageBox::information(g_painelChat, "Chat do " + nome,
					 g_gerente->contas().conectada(p)
						 ? "Para liberar o chat, entre de novo na conta: no painel OnALL OBS, abra o menu ⋮ do " +
							   nome + ", vá em Configurar › Conta, clique em Desconectar e depois em Entrar com " +
							   nome + ". A plataforma vai pedir as permissões de chat."
						 : "Conecte a conta " + nome + " no painel OnALL OBS, em Configurar › Conta.");
	});
	QObject::connect(g_painelChat, &PainelChat::colocarNaTela, g_painelChat, [] {
		if (const QString erro = g_overlay->colocarNaCena(); !erro.isEmpty())
			QMessageBox::warning(g_painelChat, "Chat na tela", erro);
		else
			QMessageBox::information(g_painelChat, "Chat na tela",
						 "A fonte \"Chat do OnALL\" está na cena atual. Arraste e redimensione como quiser.\n\n"
						 "Endereço, para usar em outro lugar: " + g_overlay->endereco());
	});
	// Live do YouTube no ar: o chat procura a transmissão na hora, sem esperar a próxima checagem.
	QObject::connect(g_gerente, &Gerente::estadoMudou, g_chat, [](const QString &id) {
		static QSet<QString> noAr;
		const Destino *d = g_gerente->destino(id);
		const Transmissao *t = g_gerente->live(id);
		const bool aoVivo = d && d->plataforma == "youtube" && t && t->estado() == Transmissao::Estado::AoVivo;
		if (aoVivo && !noAr.contains(id)) {
			g_chat->liveComecou();
			QTimer::singleShot(20000, g_chat, [] { g_chat->liveComecou(); }); // o YouTube demora a marcar como ativa
		}
		if (aoVivo)
			noAr.insert(id);
		else
			noAr.remove(id);
	});
	QObject::connect(g_lives, &PainelLives::abrirVertical, g_vertical, [] {
		ConfigVertical c = g_gerente->vertical().config();
		mostrarPainel(g_vertical, !c.apresentadoVertical);
		if (!c.apresentadoVertical) {
			c.apresentadoVertical = true;
			g_gerente->vertical().aplicarConfig(c);
		}
	});
	registrarAtalhos();
	obs_frontend_add_save_callback(aoSalvar, nullptr);
	obs_frontend_add_event_callback(aoEvento, nullptr);
	blog(LOG_INFO, "[OnALL] versão %s carregada", ONALL_VERSAO);
	return true;
}

void obs_module_post_load(void)
{
	registrarControleRemoto();
}

void obs_module_unload(void)
{
	obs_frontend_remove_event_callback(aoEvento, nullptr);
	obs_frontend_remove_save_callback(aoSalvar, nullptr);
	for (Atalho &a : g_atalhos)
		obs_hotkey_unregister(a.id);
	// Os painéis pertencem à janela do OBS, que já foi destruída a esta altura.
	g_vertical = nullptr;
	g_lives = nullptr;
	g_painelChat = nullptr;
	delete g_overlay;
	g_overlay = nullptr;
	delete g_atualizacao;
	g_atualizacao = nullptr;
	delete g_chat; // usa as contas do gerente
	g_chat = nullptr;
	delete g_gerente;
	g_gerente = nullptr;
	Encoders::limpar();
}
