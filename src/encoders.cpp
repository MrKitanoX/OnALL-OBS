#include "encoders.hpp"

#include <obs-module.h>

#include <QHash>
#include <QStringList>

static QHash<QString, OBSWeakEncoder> g_pool;

static OBSEncoderAutoRelease reaproveitar(const QString &chave)
{
	auto it = g_pool.find(chave);
	if (it == g_pool.end())
		return nullptr;
	obs_encoder_t *vivo = obs_weak_encoder_get_encoder(it.value());
	if (!vivo)
		g_pool.erase(it);
	return vivo;
}

static void guardar(const QString &chave, obs_encoder_t *enc)
{
	OBSWeakEncoderAutoRelease fraco = obs_encoder_get_weak_encoder(enc);
	g_pool.insert(chave, OBSWeakEncoder(fraco.Get()));
}

QList<QPair<QString, QString>> Encoders::disponiveis(const QStringList &codecs)
{
	QList<QPair<QString, QString>> lista;
	const char *id;
	for (size_t i = 0; obs_enum_encoder_types(i, &id); i++) {
		if (obs_get_encoder_type(id) != OBS_ENCODER_VIDEO)
			continue;
		if (obs_get_encoder_caps(id) & (OBS_ENCODER_CAP_DEPRECATED | OBS_ENCODER_CAP_INTERNAL))
			continue;
		if (!codecs.contains(QString::fromUtf8(obs_get_encoder_codec(id))))
			continue;
		lista.append({QString::fromUtf8(id), QString::fromUtf8(obs_encoder_get_display_name(id))});
	}
	return lista;
}

QString Encoders::padrao()
{
	const auto lista = disponiveis({"h264"});
	for (const char *preferido : {"nvenc", "amf", "qsv", "x264"})
		for (const auto &e : lista)
			if (e.first.contains(preferido))
				return e.first;
	return lista.isEmpty() ? QString() : lista.first().first;
}

static const QList<QPair<const char *, const char *>> AJUSTES = {
	{"preset", "Preset"},    {"preset2", "Preset"},          {"tune", "Ajuste (tune)"}, {"tuning", "Ajuste (tune)"},
	{"target_usage", "Uso"}, {"multipass", "Múltiplas passagens"}, {"profile", "Perfil"},     {"bf", "B-frames"},
};

QList<Encoders::Opcao> Encoders::opcoes(const QString &pedido)
{
	const QByteArray id = (pedido.isEmpty() ? padrao() : pedido).toUtf8();
	QList<Opcao> lista;
	obs_properties_t *props = obs_get_encoder_properties(id.constData());
	if (!props)
		return lista;
	OBSDataAutoRelease padroes = obs_encoder_defaults(id.constData());
	for (const auto &a : AJUSTES) {
		obs_property_t *p = obs_properties_get(props, a.first);
		if (!p)
			continue;
		Opcao o;
		o.nome = a.first;
		o.rotulo = a.second;
		if (obs_property_get_type(p) == OBS_PROPERTY_LIST) {
			const bool texto = obs_property_list_format(p) == OBS_COMBO_FORMAT_STRING;
			if (!texto && obs_property_list_format(p) != OBS_COMBO_FORMAT_INT)
				continue;
			for (size_t i = 0; i < obs_property_list_item_count(p); i++) {
				if (obs_property_list_item_disabled(p, i))
					continue;
				const QString valor = texto ? QString::fromUtf8(obs_property_list_item_string(p, i))
							    : QString::number(obs_property_list_item_int(p, i));
				o.valores.append({valor, QString::fromUtf8(obs_property_list_item_name(p, i))});
			}
			o.padrao = texto ? QString::fromUtf8(obs_data_get_string(padroes, a.first))
					 : QString::number(obs_data_get_int(padroes, a.first));
			if (o.valores.isEmpty())
				continue;
			o.numero = !texto;
		} else if (obs_property_get_type(p) == OBS_PROPERTY_INT) {
			o.numero = true;
			o.min = obs_property_int_min(p);
			o.max = obs_property_int_max(p);
			o.padrao = QString::number(obs_data_get_int(padroes, a.first));
		} else {
			continue;
		}
		lista.append(o);
	}
	obs_properties_destroy(props);
	return lista;
}

OBSEncoderAutoRelease Encoders::video(const QString &tela, video_t *origem, const Destino &d)
{
	if (!origem)
		return nullptr;
	QString id = d.encoder;
	const int bitrate = d.bitrate, menorLado = d.altura;
	// Encoder salvo que sumiu (troca de placa, por exemplo) cai no automático.
	if (id.isEmpty() || !obs_get_encoder_codec(id.toUtf8().constData()))
		id = padrao();
	if (id.isEmpty())
		return nullptr;

	const uint32_t w = video_output_get_width(origem);
	const uint32_t h = video_output_get_height(origem);
	uint32_t cw = 0, ch = 0;
	const uint32_t menor = qMin(w, h);
	if (menorLado > 0 && (uint32_t)menorLado < menor) {
		cw = (uint32_t)((uint64_t)w * menorLado / menor) & ~1u;
		ch = (uint32_t)((uint64_t)h * menorLado / menor) & ~1u;
	}

	QString chave = QString("v|%1|%2|%3|%4x%5|%6|%7")
				.arg(tela, id)
				.arg(bitrate)
				.arg(cw ? cw : w)
				.arg(ch ? ch : h)
				.arg(d.divisorFps)
				.arg(d.keyframe);
	for (auto it = d.encoderExtra.begin(); it != d.encoderExtra.end(); ++it)
		chave += "|" + it.key() + "=" + it.value();
	if (d.ajustarRede) // muda o bitrate no meio da live: dividir o encoder afetaria as outras
		chave += "|" + d.id;
	if (OBSEncoderAutoRelease vivo = reaproveitar(chave))
		return vivo;

	OBSDataAutoRelease cfg = obs_data_create();
	obs_data_set_string(cfg, "rate_control", id.contains("nvenc") ? "cbr" : "CBR");
	obs_data_set_int(cfg, "bitrate", bitrate);
	obs_data_set_int(cfg, "max_bitrate", bitrate);
	obs_data_set_int(cfg, "keyint_sec", d.keyframe);
	for (const Opcao &o : d.encoderExtra.isEmpty() ? QList<Opcao>() : opcoes(id)) {
		const auto it = d.encoderExtra.constFind(o.nome);
		if (it == d.encoderExtra.cend())
			continue;
		if (o.numero)
			obs_data_set_int(cfg, o.nome.toUtf8().constData(), it->toInt());
		else
			obs_data_set_string(cfg, o.nome.toUtf8().constData(), it->toUtf8().constData());
	}
	if (id == "obs_x264")
		obs_data_set_string(cfg, "x264opts", "scenecut=0");

	OBSEncoderAutoRelease enc = obs_video_encoder_create(id.toUtf8().constData(),
							     ("OnALL " + chave).toUtf8().constData(), cfg, nullptr);
	if (!enc)
		return nullptr;
	if (cw) {
		obs_encoder_set_scaled_size(enc, cw, ch);
		obs_encoder_set_gpu_scale_type(enc, OBS_SCALE_LANCZOS);
	}
	obs_encoder_set_video(enc, origem);
	if (d.divisorFps > 1)
		obs_encoder_set_frame_rate_divisor(enc, (uint32_t)d.divisorFps);
	guardar(chave, enc);
	return enc;
}

OBSEncoderAutoRelease Encoders::audio(int faixa, int bitrate)
{
	const QString chave = QString("a|%1|%2").arg(faixa).arg(bitrate);
	if (OBSEncoderAutoRelease vivo = reaproveitar(chave))
		return vivo;

	OBSDataAutoRelease cfg = obs_data_create();
	obs_data_set_int(cfg, "bitrate", bitrate);
	OBSEncoderAutoRelease enc = obs_audio_encoder_create(
		"ffmpeg_aac", ("OnALL " + chave).toUtf8().constData(), cfg, (size_t)(faixa - 1), nullptr);
	if (!enc)
		return nullptr;
	obs_encoder_set_audio(enc, obs_get_audio());
	guardar(chave, enc);
	return enc;
}

void Encoders::limpar()
{
	g_pool.clear();
}

int Encoders::ativos()
{
	int n = 0;
	for (auto it = g_pool.begin(); it != g_pool.end();) {
		OBSEncoderAutoRelease e = obs_weak_encoder_get_encoder(it.value());
		if (!e) {
			it = g_pool.erase(it);
			continue;
		}
		if (obs_encoder_get_type(e) == OBS_ENCODER_VIDEO && obs_encoder_active(e))
			n++;
		++it;
	}
	return n;
}
