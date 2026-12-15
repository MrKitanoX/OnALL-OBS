#include "vertical.hpp"

#include "encoders.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>
#include <util/platform.h>

#include <QDateTime>
#include <QDir>
#include <QFileInfo>

#include <algorithm>

Vertical::Vertical(QObject *pai) : QObject(pai), cfg_(Config::carregarVertical())
{
	// O OBS recria a tela sem vídeo ao abrir a coleção. O tamanho precisa voltar
	// antes de as cenas serem lidas, senão as posições são calculadas sobre zero.
	criado_.Connect(obs_get_signal_handler(), "canvas_create", aoCriarCanvas, this);
	removido_.Connect(obs_get_signal_handler(), "canvas_remove", aoRemoverCanvas, this);
}

Vertical::~Vertical()
{
	criado_.Disconnect();
	removido_.Disconnect();
	blockSignals(true);
	encerrarArquivos();
}

struct obs_video_info Vertical::info() const
{
	struct obs_video_info ovi = {};
	obs_get_video_info(&ovi);
	ovi.base_width = ovi.output_width = (uint32_t)cfg_.largura;
	ovi.base_height = ovi.output_height = (uint32_t)cfg_.altura;
	return ovi;
}

void Vertical::aoCriarCanvas(void *p, calldata_t *cd)
{
	auto *canvas = static_cast<obs_canvas_t *>(calldata_ptr(cd, "canvas"));
	// Coleção salva quando o plugin se chamava MultiLive: a tela vertical ganha o nome novo, com as cenas.
	if (canvas && strcmp(obs_canvas_get_name(canvas), "MultiLive Vertical") == 0)
		obs_canvas_set_name(canvas, NOME);
	if (!canvas || strcmp(obs_canvas_get_name(canvas), NOME) != 0 || obs_canvas_has_video(canvas))
		return;
	struct obs_video_info ovi = static_cast<Vertical *>(p)->info();
	if (!obs_canvas_reset_video(canvas, &ovi))
		blog(LOG_ERROR, "[OnALL] não foi possível ligar o vídeo da tela vertical");
}

// Destruir a tela com um encoder ligado a ela trava o OBS. A remoção acontece na
// thread da interface, então dá para parar tudo aqui mesmo, de forma síncrona.
void Vertical::aoRemoverCanvas(void *p, calldata_t *cd)
{
	auto *canvas = static_cast<obs_canvas_t *>(calldata_ptr(cd, "canvas"));
	if (!canvas || strcmp(obs_canvas_get_name(canvas), NOME) != 0)
		return;
	auto *v = static_cast<Vertical *>(p);
	v->encerrarArquivos();
	emit v->telaVaiSumir();
}

OBSCanvasAutoRelease Vertical::tela()
{
	obs_canvas_t *c = obs_get_canvas_by_name(NOME);
	if (c && obs_canvas_removed(c)) {
		obs_canvas_release(c);
		return nullptr;
	}
	return c;
}

bool Vertical::ativa() const
{
	OBSCanvasAutoRelease c = tela();
	return c.Get() != nullptr;
}

bool Vertical::ativar()
{
	if (ativa())
		return true;
	struct obs_video_info ovi = info();
	OBSCanvasAutoRelease c = obs_frontend_add_canvas(NOME, &ovi, PROGRAM);
	if (!c)
		return false;
	criarCena("Vertical");
	blog(LOG_INFO, "[OnALL] tela vertical ativada em %dx%d", cfg_.largura, cfg_.altura);
	emit mudou();
	return true;
}

void Vertical::desativar()
{
	encerrarArquivos();
	{
		OBSCanvasAutoRelease c = tela();
		if (!c)
			return;
		obs_canvas_set_channel(c, 0, nullptr);
		obs_frontend_remove_canvas(c);
	}
	vinculos_.clear();
	emit mudou();
}

bool Vertical::aplicarConfig(const ConfigVertical &nova)
{
	const ConfigVertical antes = cfg_;
	cfg_ = nova;
	OBSCanvasAutoRelease c = tela();
	if (c && (nova.largura != antes.largura || nova.altura != antes.altura)) {
		struct obs_video_info ovi = info();
		if (!obs_canvas_reset_video(c, &ovi)) {
			cfg_ = antes;
			return false;
		}
	}
	Config::salvarVertical(cfg_);
	emit mudou();
	return true;
}

using ListaCenas = QList<QPair<QString, QString>>;

ListaCenas Vertical::cenas() const
{
	ListaCenas lista;
	OBSCanvasAutoRelease c = tela();
	if (!c)
		return lista;
	obs_canvas_enum_scenes(
		c,
		[](void *p, obs_source_t *s) {
			if (!obs_source_removed(s) && !obs_source_is_group(s))
				static_cast<ListaCenas *>(p)->append({QString::fromUtf8(obs_source_get_uuid(s)),
								      QString::fromUtf8(obs_source_get_name(s))});
			return true;
		},
		&lista);
	std::sort(lista.begin(), lista.end(),
		  [](const auto &a, const auto &b) { return a.second.localeAwareCompare(b.second) < 0; });
	return lista;
}

OBSSourceAutoRelease Vertical::cenaAtual() const
{
	OBSCanvasAutoRelease c = tela();
	return c ? obs_canvas_get_channel(c, 0) : nullptr;
}

void Vertical::trocarCena(const QString &uuid)
{
	OBSCanvasAutoRelease c = tela();
	OBSSourceAutoRelease s = obs_get_source_by_uuid(uuid.toUtf8().constData());
	if (!c || !s)
		return;
	OBSCanvasAutoRelease dona = obs_source_get_canvas(s);
	if (dona.Get() != c.Get())
		return;
	obs_canvas_set_channel(c, 0, s);
	emit mudou();
}

static QString nomeLivre(obs_canvas_t *c, const QString &base)
{
	QString nome = base;
	for (int i = 2;; i++) {
		OBSSourceAutoRelease s = obs_canvas_get_source_by_name(c, nome.toUtf8().constData());
		if (!s)
			return nome;
		nome = QString("%1 %2").arg(base).arg(i);
	}
}

QString Vertical::criarCena(const QString &nome)
{
	OBSCanvasAutoRelease c = tela();
	if (!c)
		return {};
	// A tela guarda a própria referência da cena (SCENE_REF); a nossa é solta no fim.
	OBSSceneAutoRelease cena = obs_canvas_scene_create(c, nomeLivre(c, nome).toUtf8().constData());
	obs_source_t *fonte = obs_scene_get_source(cena);
	const QString uuid = QString::fromUtf8(obs_source_get_uuid(fonte));
	obs_canvas_set_channel(c, 0, fonte);
	emit mudou();
	return uuid;
}

QString Vertical::copiarCenaDoObs(const QString &nome, bool preencher)
{
	OBSSourceAutoRelease origemFonte = obs_frontend_get_current_scene();
	obs_scene_t *origem = obs_scene_from_source(origemFonte);
	const QString uuid = criarCena(nome);
	OBSSourceAutoRelease destinoFonte = obs_get_source_by_uuid(uuid.toUtf8().constData());
	obs_scene_t *destino = obs_scene_from_source(destinoFonte);
	if (!origem || !destino)
		return uuid;

	const float ow = (float)obs_source_get_width(origemFonte), oh = (float)obs_source_get_height(origemFonte);
	const float dw = (float)cfg_.largura, dh = (float)cfg_.altura;
	if (ow <= 0 || oh <= 0)
		return uuid;
	struct Ctx {
		obs_scene_t *destino;
		float f, dx, dy;
	} ctx;
	ctx.destino = destino;
	ctx.f = preencher ? std::max(dw / ow, dh / oh) : std::min(dw / ow, dh / oh);
	ctx.dx = (dw - ow * ctx.f) / 2;
	ctx.dy = (dh - oh * ctx.f) / 2;

	obs_scene_enum_items(
		origem,
		[](obs_scene_t *, obs_sceneitem_t *item, void *p) {
			auto *x = static_cast<Ctx *>(p);
			// Grupos pertencem à cena de origem e não podem ser compartilhados.
			if (obs_sceneitem_is_group(item))
				return true;
			obs_sceneitem_t *novo = obs_scene_add(x->destino, obs_sceneitem_get_source(item));
			if (!novo)
				return true;
			struct obs_transform_info t;
			struct obs_sceneitem_crop corte;
			obs_sceneitem_get_info2(item, &t);
			obs_sceneitem_get_crop(item, &corte);
			t.pos.x = t.pos.x * x->f + x->dx;
			t.pos.y = t.pos.y * x->f + x->dy;
			if (t.bounds_type == OBS_BOUNDS_NONE) {
				t.scale.x *= x->f;
				t.scale.y *= x->f;
			} else {
				t.bounds.x *= x->f;
				t.bounds.y *= x->f;
			}
			obs_sceneitem_set_info2(novo, &t);
			obs_sceneitem_set_crop(novo, &corte);
			obs_sceneitem_set_visible(novo, obs_sceneitem_visible(item));
			return true;
		},
		&ctx);
	emit mudou();
	return uuid;
}

void Vertical::removerCena(const QString &uuid)
{
	const auto lista = cenas();
	if (lista.size() <= 1)
		return; // a tela sempre tem pelo menos uma cena
	OBSSourceAutoRelease atual = cenaAtual();
	if (atual && uuid == QString::fromUtf8(obs_source_get_uuid(atual))) {
		for (const auto &c : lista) {
			if (c.first != uuid) {
				trocarCena(c.first);
				break;
			}
		}
	}
	OBSSourceAutoRelease s = obs_get_source_by_uuid(uuid.toUtf8().constData());
	if (s)
		obs_source_remove(s);
	vinculos_.remove(uuid);
	emit mudou();
}

void Vertical::vincular(const QString &uuidVertical, const QString &uuidObs)
{
	if (uuidObs.isEmpty()) {
		vinculos_.remove(uuidVertical);
	} else {
		// Cada cena do OBS chama uma única cena vertical.
		const QString anterior = vinculos_.key(uuidObs);
		if (!anterior.isEmpty())
			vinculos_.remove(anterior);
		vinculos_.insert(uuidVertical, uuidObs);
	}
	emit mudou();
}

void Vertical::cenaDoObsMudou()
{
	if (vinculos_.isEmpty())
		return;
	OBSSourceAutoRelease s = obs_frontend_get_current_scene();
	if (!s)
		return;
	const QString alvo = vinculos_.key(QString::fromUtf8(obs_source_get_uuid(s)));
	if (!alvo.isEmpty())
		trocarCena(alvo);
}

void Vertical::salvar(obs_data_t *dados)
{
	OBSSourceAutoRelease atual = cenaAtual();
	obs_data_set_string(dados, "cena_vertical", atual ? obs_source_get_uuid(atual) : "");
	OBSDataAutoRelease v = obs_data_create();
	for (auto it = vinculos_.begin(); it != vinculos_.end(); ++it)
		obs_data_set_string(v, it.key().toUtf8().constData(), it.value().toUtf8().constData());
	obs_data_set_obj(dados, "vinculos", v);
}

void Vertical::carregar(obs_data_t *dados)
{
	cenaSalva_ = QString::fromUtf8(obs_data_get_string(dados, "cena_vertical"));
	vinculos_.clear();
	OBSDataAutoRelease v = obs_data_get_obj(dados, "vinculos");
	for (obs_data_item_t *i = v ? obs_data_first(v) : nullptr; i; obs_data_item_next(&i))
		vinculos_.insert(QString::fromUtf8(obs_data_item_get_name(i)),
				 QString::fromUtf8(obs_data_item_get_string(i)));
}

void Vertical::colecaoPronta()
{
	OBSCanvasAutoRelease c = tela();
	if (c) {
		if (!obs_canvas_has_video(c)) {
			struct obs_video_info ovi = info();
			obs_canvas_reset_video(c, &ovi);
		}
		trocarCena(cenaSalva_);
		OBSSourceAutoRelease atual = cenaAtual();
		if (!atual) {
			const auto lista = cenas();
			if (lista.isEmpty())
				criarCena("Vertical");
			else
				trocarCena(lista.first().first);
		}
	}
	emit mudou();
}

// ---------------------------------------------------------------- arquivos

static QString pastaGravacao()
{
	char *p = obs_frontend_get_current_record_output_path();
	QString pasta = QString::fromUtf8(p);
	bfree(p);
	return QDir::fromNativeSeparators(pasta);
}

OBSOutputAutoRelease Vertical::criarSaida(const char *tipo, obs_data_t *cfg, QString &erro, OBSEncoderAutoRelease &v,
					  OBSEncoderAutoRelease &a)
{
	OBSCanvasAutoRelease c = tela();
	video_t *origem = c ? obs_canvas_get_video(c) : nullptr;
	if (!origem) {
		erro = "Ative a tela vertical primeiro.";
		return nullptr;
	}
	Destino arquivo;
	arquivo.encoder = cfg_.encoder;
	arquivo.bitrate = cfg_.bitrateGravacao;
	v = Encoders::video("vertical", origem, arquivo);
	a = Encoders::audio(1, 192);
	OBSOutputAutoRelease s = obs_output_create(tipo, (QString("OnALL ") + tipo).toUtf8().constData(), cfg, nullptr);
	if (!v || !a || !s) {
		erro = "Não consegui abrir o encoder da gravação.";
		return nullptr;
	}
	obs_output_set_video_encoder(s, v);
	obs_output_set_audio_encoder(s, a, 0);
	return s;
}

bool Vertical::iniciarGravacao(QString &erro)
{
	if (gravando())
		return true;
	const QString pasta = pastaGravacao();
	if (pasta.isEmpty() || !QDir().mkpath(pasta)) {
		erro = "A pasta de gravações do OBS não existe. Confira em Configurações > Saída.";
		return false;
	}
	const QString arquivo =
		pasta + "/Vertical " + QDateTime::currentDateTime().toString("yyyy-MM-dd HH-mm-ss") + ".mp4";
	OBSDataAutoRelease cfg = obs_data_create();
	obs_data_set_string(cfg, "path", arquivo.toUtf8().constData());
	gravacao_ = criarSaida("mp4_output", cfg, erro, gravV_, gravA_);
	if (gravacao_) {
		sinaisGrav_.emplace_back(obs_output_get_signal_handler(gravacao_), "stop", aoPararArquivo, this);
		if (obs_output_start(gravacao_)) {
			emit arquivosMudaram();
			return true;
		}
		erro = "Não consegui iniciar a gravação. " + QString::fromUtf8(obs_output_get_last_error(gravacao_));
	}
	sinaisGrav_.clear();
	gravacao_ = nullptr;
	gravV_ = nullptr;
	gravA_ = nullptr;
	return false;
}

void Vertical::pararGravacao()
{
	if (gravacao_)
		obs_output_stop(gravacao_);
}

bool Vertical::iniciarReplay(QString &erro)
{
	if (replayAtivo())
		return true;
	const QString pasta = pastaGravacao();
	if (pasta.isEmpty() || !QDir().mkpath(pasta)) {
		erro = "A pasta de gravações do OBS não existe. Confira em Configurações > Saída.";
		return false;
	}
	OBSDataAutoRelease cfg = obs_data_create();
	obs_data_set_string(cfg, "directory", pasta.toUtf8().constData());
	obs_data_set_string(cfg, "format", "Clipe vertical %CCYY-%MM-%DD %hh-%mm-%ss");
	obs_data_set_string(cfg, "extension", "mp4");
	obs_data_set_bool(cfg, "allow_spaces", true);
	obs_data_set_int(cfg, "max_time_sec", cfg_.replaySegundos);
	// Folga de 50% sobre o bitrate para o limite de tempo mandar, e não o de memória.
	obs_data_set_int(cfg, "max_size_mb",
			 (int64_t)(cfg_.bitrateGravacao + 192) * cfg_.replaySegundos * 3 / 16000 + 32);
	replay_ = criarSaida("replay_buffer", cfg, erro, repV_, repA_);
	if (replay_) {
		signal_handler_t *sh = obs_output_get_signal_handler(replay_);
		sinaisRep_.emplace_back(sh, "stop", aoPararArquivo, this);
		sinaisRep_.emplace_back(sh, "saved", aoSalvarReplay, this);
		if (obs_output_start(replay_)) {
			emit arquivosMudaram();
			return true;
		}
		erro = "Não consegui iniciar o replay. " + QString::fromUtf8(obs_output_get_last_error(replay_));
	}
	sinaisRep_.clear();
	replay_ = nullptr;
	repV_ = nullptr;
	repA_ = nullptr;
	return false;
}

void Vertical::pararReplay()
{
	if (replay_)
		obs_output_stop(replay_);
}

void Vertical::salvarReplay()
{
	if (!replay_) {
		emit aviso("Ligue o replay vertical antes de salvar um clipe.", true);
		return;
	}
	calldata_t cd = {};
	proc_handler_call(obs_output_get_proc_handler(replay_), "save", &cd);
	calldata_free(&cd);
}

void Vertical::aoSalvarReplay(void *p, calldata_t *)
{
	auto *v = static_cast<Vertical *>(p);
	QMetaObject::invokeMethod(
		v,
		[v] {
			if (!v->replay_)
				return;
			calldata_t cd = {};
			proc_handler_call(obs_output_get_proc_handler(v->replay_), "get_last_replay", &cd);
			const QString arquivo = QString::fromUtf8(calldata_string(&cd, "path"));
			calldata_free(&cd);
			emit v->aviso("Clipe salvo: " + QFileInfo(arquivo).fileName(), false);
		},
		Qt::QueuedConnection);
}

void Vertical::aoPararArquivo(void *p, calldata_t *cd)
{
	auto *v = static_cast<Vertical *>(p);
	void *saida = calldata_ptr(cd, "output");
	const int codigo = (int)calldata_int(cd, "code");
	QMetaObject::invokeMethod(
		v,
		[v, saida, codigo] {
			if (saida && v->gravacao_.Get() == saida) {
				v->sinaisGrav_.clear();
				v->gravacao_ = nullptr;
				v->gravV_ = nullptr;
				v->gravA_ = nullptr;
				if (codigo == OBS_OUTPUT_SUCCESS)
					emit v->aviso("Gravação vertical salva na pasta de gravações.", false);
			} else if (saida && v->replay_.Get() == saida) {
				v->sinaisRep_.clear();
				v->replay_ = nullptr;
				v->repV_ = nullptr;
				v->repA_ = nullptr;
			} else {
				return;
			}
			if (codigo == OBS_OUTPUT_NO_SPACE)
				emit v->aviso("A gravação parou: o disco está cheio.", true);
			else if (codigo != OBS_OUTPUT_SUCCESS)
				emit v->aviso("A gravação vertical parou por um erro.", true);
			emit v->arquivosMudaram();
		},
		Qt::QueuedConnection);
}

void Vertical::encerrarArquivos()
{
	if (!gravacao_ && !replay_)
		return;
	sinaisGrav_.clear();
	sinaisRep_.clear();
	for (OBSOutputAutoRelease *s : {&gravacao_, &replay_}) {
		if (!*s)
			continue;
		// Parada normal fecha o MP4 direito; a forçada só entra se ela travar.
		obs_output_stop(*s);
		for (int i = 0; i < 300 && obs_output_active(*s); i++)
			os_sleep_ms(10);
		if (obs_output_active(*s))
			obs_output_force_stop(*s);
		*s = nullptr;
	}
	gravV_ = nullptr;
	gravA_ = nullptr;
	repV_ = nullptr;
	repA_ = nullptr;
	emit arquivosMudaram();
}
