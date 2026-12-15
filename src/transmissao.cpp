#include "transmissao.hpp"

#include "encoders.hpp"
#include "plataformas.hpp"
#include "vertical.hpp"

#include <obs-frontend-api.h>
#include <obs-module.h>

static QString motivo(int codigo, const QString &detalhe)
{
	QString texto;
	switch (codigo) {
	case OBS_OUTPUT_BAD_PATH:
		texto = "Endereço do servidor inválido.";
		break;
	case OBS_OUTPUT_CONNECT_FAILED:
		texto = "Não consegui conectar ao servidor. Confira o endereço e a internet.";
		break;
	case OBS_OUTPUT_INVALID_STREAM:
		texto = "A plataforma recusou a live. Confira a chave de transmissão.";
		break;
	case OBS_OUTPUT_DISCONNECTED:
		texto = "A conexão caiu e não voltou.";
		break;
	case OBS_OUTPUT_UNSUPPORTED:
		texto = "Esta plataforma não aceita o formato de vídeo escolhido.";
		break;
	case OBS_OUTPUT_ENCODE_ERROR:
		texto = "O encoder falhou. Tente outro encoder ou um bitrate menor.";
		break;
	case OBS_OUTPUT_HDR_DISABLED:
		texto = "Esta saída não aceita vídeo HDR.";
		break;
	default:
		texto = "Erro inesperado na transmissão.";
	}
	return detalhe.isEmpty() ? texto : texto + "\n" + detalhe;
}

Transmissao::~Transmissao()
{
	blockSignals(true);
	encerrarJa();
}

void Transmissao::mudar(Estado e, const QString &erro)
{
	estado_ = e;
	erro_ = erro;
	emit mudou();
}

bool Transmissao::falhar(const QString &erro)
{
	soltar();
	mudar(Estado::Erro, erro);
	return false;
}

void Transmissao::recusar(const QString &erro)
{
	if (!ativa())
		falhar(erro);
}

void Transmissao::soltar()
{
	sinais_.clear();
	saida_ = nullptr; // se ainda estiver ativa, o OBS encerra aqui
	servico_ = nullptr;
	video_ = nullptr;
	audio_ = nullptr;
	vod_ = nullptr;
	kbps_ = 0;
	bytesAntes_ = 0;
}

bool Transmissao::iniciar(const Destino &d)
{
	if (ativa())
		return true;
	soltar();
	vertical_ = d.vertical;
	principal_ = d.usarPrincipal && !d.vertical;

	const Plataforma &p = Plataformas::porId(d.plataforma);
	const QString servidor = d.servidor.trimmed().isEmpty() ? p.servidorPadrao : d.servidor.trimmed();
	const QString chave = d.chave.trimmed();
	if (servidor.isEmpty())
		return falhar("Falta o endereço do servidor. Edite a plataforma e preencha.");
	if (chave.isEmpty() && d.plataforma != "outro")
		return falhar("Falta a chave de transmissão. Edite a plataforma e cole a chave.");

	const QByteArray nome = ("OnALL " + d.id).toUtf8();
	OBSDataAutoRelease cfg = obs_data_create();
	obs_data_set_string(cfg, "server", servidor.toUtf8().constData());
	obs_data_set_string(cfg, "key", chave.toUtf8().constData());
	if (!p.servico.isEmpty())
		obs_data_set_string(cfg, "service", p.servico.toUtf8().constData());
	servico_ = obs_service_create_private(p.servico.isEmpty() ? "rtmp_custom" : "rtmp_common", nome.constData(), cfg);
	if (!servico_)
		return falhar("O OBS não conseguiu criar o serviço de transmissão.");

	const QString protocolo = QString::fromUtf8(obs_service_get_protocol(servico_));
	const char *tipo = nullptr;
	if (protocolo.startsWith("RTMP"))
		tipo = "rtmp_output";
	else if (protocolo == "SRT" || protocolo == "RIST")
		tipo = "ffmpeg_mpegts_muxer";
	else
		return falhar("Endereço não reconhecido. Use rtmp://, rtmps:// ou srt://.");

	if (principal_) {
		OBSOutputAutoRelease live = obs_frontend_get_streaming_output();
		if (!live || !obs_output_active(live))
			return falhar("Esta plataforma usa o vídeo da live principal. Inicie a live no OBS primeiro "
				      "ou escolha \"Qualidade própria\" na edição.");
		video_ = obs_encoder_get_ref(obs_output_get_video_encoder(live));
		audio_ = obs_encoder_get_ref(obs_output_get_audio_encoder(live, 0));
	} else {
		OBSCanvasAutoRelease tela;
		video_t *origem = obs_get_video();
		if (d.vertical) {
			tela = Vertical::tela();
			origem = tela ? obs_canvas_get_video(tela) : nullptr;
			if (!origem)
				return falhar("A tela vertical está desativada. Ative no painel OnALL Vertical.");
		}
		video_ = Encoders::video(d.vertical ? "vertical" : "horizontal", origem, d);
		audio_ = Encoders::audio(d.faixaAudio, d.bitrateAudio);
		if (d.plataforma == "twitch" && d.faixaVod && d.faixaVod != d.faixaAudio)
			vod_ = Encoders::audio(d.faixaVod, d.bitrateAudio);
	}
	if (!video_ || !audio_)
		return falhar("Não consegui abrir o encoder de vídeo ou de áudio.");

	// A lista de codecs vem do OBS; sem lista, só o H.264 é aceito em todo lugar.
	const QString codec = QString::fromUtf8(obs_encoder_get_codec(video_));
	const char **aceitos = obs_service_get_supported_video_codecs(servico_);
	bool ok = codec == "h264" || (!aceitos && d.plataforma == "outro");
	for (const char **c = aceitos; c && *c && !ok; c++)
		ok = codec == *c;
	if (!ok)
		return falhar(p.nome + " não aceita vídeo em " + codec.toUpper() + ". Use um encoder H.264.");

	OBSDataAutoRelease ajustes = obs_data_create();
	obs_data_set_bool(ajustes, "dyn_bitrate", d.ajustarRede && !principal_);
	saida_ = obs_output_create(tipo, nome.constData(), ajustes, nullptr);
	if (!saida_)
		return falhar("O OBS não conseguiu criar a saída.");
	obs_output_set_video_encoder(saida_, video_);
	obs_output_set_audio_encoder(saida_, audio_, 0);
	if (vod_)
		obs_output_set_audio_encoder(saida_, vod_, 1);
	obs_output_set_service(saida_, servico_);
	obs_output_set_reconnect_settings(saida_, d.tentativas, 2);
	if (d.atraso > 0)
		obs_output_set_delay(saida_, (uint32_t)d.atraso, OBS_OUTPUT_DELAY_PRESERVE);
	conectarSinais();

	mudar(Estado::Conectando);
	if (!obs_output_start(saida_)) {
		QString detalhe = QString::fromUtf8(obs_output_get_last_error(saida_));
		if (detalhe.isEmpty())
			detalhe = QString::fromUtf8(obs_encoder_get_last_error(video_));
		return falhar("Não consegui iniciar a transmissão." + (detalhe.isEmpty() ? QString() : "\n" + detalhe));
	}
	blog(LOG_INFO, "[OnALL] '%s' iniciando (%s, tela %s, encoder %s)", d.nome.toUtf8().constData(),
	     p.nome.toUtf8().constData(), d.vertical ? "vertical" : "horizontal", obs_encoder_get_id(video_));
	return true;
}

void Transmissao::parar()
{
	if (!saida_ || !ativa())
		return;
	if (estado_ != Estado::AoVivo) {
		// Segundo clique em "parar", ou conexão que nem abriu: não há o que esperar.
		encerrarJa();
		return;
	}
	mudar(Estado::Parando);
	obs_output_stop(saida_);
}

void Transmissao::encerrarJa()
{
	if (!saida_)
		return;
	sinais_.clear();
	obs_output_force_stop(saida_);
	soltar();
	mudar(Estado::Parada);
}

void Transmissao::conectarSinais()
{
	signal_handler_t *sh = obs_output_get_signal_handler(saida_);
	sinais_.emplace_back(sh, "start", aoIniciar, this);
	sinais_.emplace_back(sh, "stop", aoParar, this);
	sinais_.emplace_back(sh, "reconnect", aoReconectar, this);
	sinais_.emplace_back(sh, "reconnect_success", aoVoltar, this);
}

// Os sinais chegam em threads do OBS; tudo é repassado para a thread da interface.
// O ponteiro da saída identifica a sessão e descarta avisos de uma live anterior.
void Transmissao::aoIniciar(void *p, calldata_t *cd)
{
	auto *t = static_cast<Transmissao *>(p);
	void *saida = calldata_ptr(cd, "output");
	QMetaObject::invokeMethod(
		t,
		[t, saida] {
			if (t->saida_.Get() != saida || !t->ativa() || t->estado_ == Estado::Parando)
				return;
			t->noAr_.start();
			t->janela_.start();
			t->bytesAntes_ = obs_output_get_total_bytes(t->saida_);
			t->mudar(Estado::AoVivo);
		},
		Qt::QueuedConnection);
}

void Transmissao::aoParar(void *p, calldata_t *cd)
{
	auto *t = static_cast<Transmissao *>(p);
	void *saida = calldata_ptr(cd, "output");
	const int codigo = (int)calldata_int(cd, "code");
	const QString detalhe = QString::fromUtf8(calldata_string(cd, "last_error"));
	QMetaObject::invokeMethod(
		t,
		[t, saida, codigo, detalhe] {
			if (t->saida_.Get() != saida)
				return;
			const bool pedido = t->estado_ == Estado::Parando;
			blog(LOG_INFO, "[OnALL] saída encerrada (código %d)", codigo);
			t->soltar();
			if (codigo == OBS_OUTPUT_SUCCESS || pedido)
				t->mudar(Estado::Parada);
			else
				t->mudar(Estado::Erro, motivo(codigo, detalhe));
		},
		Qt::QueuedConnection);
}

void Transmissao::aoReconectar(void *p, calldata_t *cd)
{
	auto *t = static_cast<Transmissao *>(p);
	void *saida = calldata_ptr(cd, "output");
	QMetaObject::invokeMethod(
		t,
		[t, saida] {
			if (t->saida_.Get() == saida && t->estado_ != Estado::Parando)
				t->mudar(Estado::Reconectando);
		},
		Qt::QueuedConnection);
}

void Transmissao::aoVoltar(void *p, calldata_t *cd)
{
	auto *t = static_cast<Transmissao *>(p);
	void *saida = calldata_ptr(cd, "output");
	QMetaObject::invokeMethod(
		t,
		[t, saida] {
			if (t->saida_.Get() != saida || t->estado_ == Estado::Parando)
				return;
			t->bytesAntes_ = obs_output_get_total_bytes(t->saida_);
			t->janela_.start();
			t->mudar(Estado::AoVivo);
		},
		Qt::QueuedConnection);
}

Transmissao::Medidas Transmissao::medir()
{
	Medidas m;
	if (!saida_ || !noAr_.isValid() || (estado_ != Estado::AoVivo && estado_ != Estado::Reconectando))
		return m;
	const uint64_t bytes = obs_output_get_total_bytes(saida_);
	const qint64 ms = janela_.elapsed();
	if (ms >= 900) {
		kbps_ = bytes >= bytesAntes_ ? (int)((bytes - bytesAntes_) * 8 / (uint64_t)ms) : 0;
		bytesAntes_ = bytes;
		janela_.start();
	}
	m.kbps = kbps_;
	m.quadros = obs_output_get_total_frames(saida_);
	m.perdidos = obs_output_get_frames_dropped(saida_);
	m.congestao = (int)(obs_output_get_congestion(saida_) * 100.0f);
	m.segundos = noAr_.elapsed() / 1000;
	return m;
}
