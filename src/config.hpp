#pragma once
#include <QHash>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QString>
#include <QStringList>

// O que o público vê na plataforma. Só vale para quem tem conta conectada.
struct InfoLive {
	QString titulo;
	QString descricao;          // YouTube
	QString categoriaId;
	QString categoria;
	QStringList tags;
	QString idioma;             // vazio = não mexer
	QStringList classificacoes; // Twitch
	bool conteudoPago = false;  // Twitch
	// YouTube
	QString privacidade = "public";
	QString latencia = "low";
	QString miniatura;
	bool paraCriancas = false;
	bool dvr = true;
	bool encerrarSozinha = true;
};

struct Conta {
	QString clientId;
	QString segredo;
	QString acesso;
	QString renovacao;
	QString nome;
	QString usuario;
	QString login;     // nome curto do canal (Twitch e Kick), usado no chat
	QStringList escopos; // o que a pessoa autorizou; o chat pede mais que a live
	qint64 vence = 0;
};

struct Destino {
	QString id;
	QString nome;
	QString plataforma = "twitch";
	QString servidor;
	QString chave;
	bool comLive = true;            // inicia e para junto com a live do OBS
	bool vertical = false;          // usa a tela vertical
	bool usarPrincipal = false;     // reaproveita o vídeo já codificado da live do OBS
	QString encoder;                // vazio = automático
	int bitrate = 6000;
	int altura = 0;                 // menor lado em pixels; 0 = tamanho da tela
	int bitrateAudio = 160;
	int faixaAudio = 1;
	int faixaVod = 0;               // só Twitch; 0 = desligada
	// Ajuste fino
	int divisorFps = 1;             // 2 = metade dos quadros da tela
	int keyframe = 2;               // segundos
	QMap<QString, QString> encoderExtra; // preset, perfil etc., com os nomes do próprio encoder
	int atraso = 0;                 // segundos
	int tentativas = 25;            // reconexões
	bool ajustarRede = false;       // baixa o bitrate sozinho quando a internet aperta
	// Conta conectada
	bool usarConta = false;
	InfoLive info;
};

struct ConfigVertical {
	int largura = 1080;
	int altura = 1920;
	QString encoder;
	int bitrateGravacao = 12000;
	int replaySegundos = 30;
	bool apresentado = false;         // o painel já foi mostrado uma vez
	bool apresentadoVertical = false;
	bool apresentadoChat = false;
};

namespace Config {
// Copia contas e ajustes da pasta do MultiLive (nome antigo do plugin), sem apagar nada lá.
void trazerDoMultiLive();
QList<Destino> carregarDestinos();
bool salvarDestinos(const QList<Destino> &destinos);
// Escolhas do painel de chat (chat.json, valem para todos os perfis).
bool somDoChat();
void gravarSomDoChat(bool ligado);
// O chat do YouTube gasta a cota diária da API (cerca de 1.800 unidades por hora de live): vem desligado.
bool chatDoYoutube();
// Aviso de versão nova: última consulta ao GitHub e a versão que a pessoa mandou ignorar.
QJsonObject lerAtualizacao();
void gravarAtualizacao(const QJsonObject &o);
void gravarChatDoYoutube(bool ligado);
ConfigVertical carregarVertical();
bool salvarVertical(const ConfigVertical &c);
QHash<QString, Conta> carregarContas();
QHash<QString, Conta> carregarApps(); // só clientId e segredo, de data/apps.json
bool salvarContas(const QHash<QString, Conta> &contas);
}
