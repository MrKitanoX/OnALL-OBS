#include "plataformas.hpp"

#include <obs-module.h>
#include <obs.hpp>

const QList<Plataforma> &Plataformas::todas()
{
	static const QList<Plataforma> lista = {
		{"twitch", "Twitch", "Twitch", "", "#9146FF", "https://dashboard.twitch.tv/settings/stream", "", 6000},
		{"youtube", "YouTube", "YouTube - RTMPS", "", "#FF0033", "https://www.youtube.com/live_dashboard", "",
		 51000},
		{"kick", "Kick", "", "rtmps://fa723fc1b171.global-contribute.live-video.net:443/app", "#53FC18",
		 "https://kick.com/dashboard/settings/stream",
		 "Confira no painel do Kick se a URL é a mesma que está aqui.", 8000},
		{"tiktok", "TikTok", "", "", "#0A0A0A", "https://livecenter.tiktok.com/producer",
		 "Só funciona se a sua conta tiver a chave de transmissão liberada pelo TikTok.", 6000},
		{"instagram", "Instagram", "", "rtmps://live-upload.instagram.com:443/rtmp", "#E1306C",
		 "https://www.instagram.com/",
		 "A chave aparece no Live Producer do Instagram, no PC, e muda a cada live.", 6000},
		{"facebook", "Facebook", "Facebook Live", "", "#1877F2", "https://www.facebook.com/live/producer", "", 9000},
		{"x", "X (Twitter)", "Twitter", "", "#0A0A0A", "https://studio.x.com/producer/sources", "", 12000},
		{"trovo", "Trovo", "Trovo", "", "#19D66B", "https://studio.trovo.live/mychannel/stream", "", 9000},
		{"steam", "Steam", "Steam", "", "#1B2838", "https://steamcommunity.com/broadcast/settings", "", 7000},
		{"outro", "Outro servidor (RTMP/SRT)", "", "", "#5B6478", "", "", 0},
	};
	return lista;
}

const Plataforma &Plataformas::porId(const QString &id)
{
	for (const Plataforma &p : todas())
		if (p.id == id)
			return p;
	return todas().last();
}

QList<QPair<QString, QString>> Plataformas::servidores(const Plataforma &p)
{
	QList<QPair<QString, QString>> lista;
	if (p.servico.isEmpty())
		return lista;

	OBSDataAutoRelease cfg = obs_data_create();
	obs_data_set_string(cfg, "service", p.servico.toUtf8().constData());
	OBSServiceAutoRelease servico = obs_service_create_private("rtmp_common", "onall_consulta", cfg);
	if (!servico)
		return lista;

	obs_properties_t *props = obs_service_properties(servico);
	obs_property_modified(obs_properties_get(props, "service"), cfg);
	obs_property_t *srv = obs_properties_get(props, "server");
	for (size_t i = 0, n = srv ? obs_property_list_item_count(srv) : 0; i < n; i++) {
		QString url = QString::fromUtf8(obs_property_list_item_string(srv, i));
		QString nome = url == "auto" ? QStringLiteral("Automático (recomendado)")
					     : QString::fromUtf8(obs_property_list_item_name(srv, i));
		if (!url.isEmpty())
			lista.append({nome, url});
	}
	obs_properties_destroy(props);
	return lista;
}

const QList<QPair<QString, QString>> &Plataformas::classificacoesTwitch()
{
	static const QList<QPair<QString, QString>> lista = {
		{"DebatedSocialIssuesAndPolitics", "Política e temas sociais"},
		{"DrugsIntoxication", "Drogas, álcool ou tabaco"},
		{"Gambling", "Jogos de azar"},
		{"ProfanityVulgarity", "Linguagem imprópria"},
		{"SexualThemes", "Temas sexuais"},
		{"ViolentGraphic", "Violência explícita"},
	};
	return lista;
}

int Plataformas::limiteTitulo(const QString &plataforma)
{
	return plataforma == "youtube" ? 100 : 140;
}

QStringList Plataformas::ajustarTags(const QString &plataforma, const QStringList &tags)
{
	QStringList r;
	int letras = 0;
	for (QString t : tags) {
		t = t.trimmed();
		if (plataforma == "twitch") { // só letras e números, até 25
			t.removeIf([](QChar c) { return !c.isLetterOrNumber(); });
			t = t.left(25);
		}
		letras += (int)t.size() + 1;
		if (t.isEmpty() || r.contains(t, Qt::CaseInsensitive) || (plataforma == "youtube" && letras > 480))
			continue;
		r << t;
		if (plataforma != "youtube" && r.size() == 10)
			break;
	}
	return r;
}
