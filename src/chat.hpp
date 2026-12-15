#pragma once
#include <QJsonObject>
#include <QHash>
#include <QList>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QStringList>

#include <functional>

#include <atomic>
#include <condition_variable>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

class Contas;
class WebSocket;
namespace Http {
class Fluxo;
}

struct MensagemChat {
	QString plataforma;
	QString id;       // id da mensagem na plataforma (para apagar)
	QString autor;    // nome que aparece
	QString autorId;  // id de quem escreveu (para silenciar e banir)
	QString cor;      // cor do nome, quando a plataforma manda
	QString texto;
	QString destaque; // Super Chat, bits etc.: "R$ 10,00"
	bool dono = false;
	bool moderador = false;
	bool apoiador = false; // inscrito, membro
	qint64 quando = 0;     // ms desde 1970
};

// Chat das contas conectadas, numa lista só. Cada plataforma tem uma thread
// que conecta, lê e reconecta sozinha; as mensagens chegam na thread da interface.
class Chat : public QObject {
	Q_OBJECT
public:
	enum class Estado { Desligado, SemPermissao, Conectando, Esperando, Conectado, Erro };

	explicit Chat(Contas &contas, QObject *pai = nullptr);
	~Chat() override;

	static const QStringList &plataformas(); // twitch, youtube, kick
	// Permissões que o chat precisa além das da live; entram no login.
	static QStringList escopos(const QString &plataforma);
	bool temPermissao(const QString &plataforma) const;

	void ligar();
	void desligar();
	bool ligado() const { return ligado_; }
	// Som a cada mensagem nova (fica guardado entre aberturas do OBS).
	bool som() const { return som_; }
	void ligarSom(bool ligado);
	bool youtube() const { return youtube_; } // ler o chat do YouTube (gasta cota da API)
	void ligarYoutube(bool ligado);
	static Chat *atual(); // o chat do plugin, para as telas de configuração
	Estado estado(const QString &plataforma) const;
	QString detalhe(const QString &plataforma) const;

	void enviar(const QString &texto, const QStringList &plataformas);
	void apagar(const MensagemChat &m);
	// segundos = 0 bane de vez.
	void silenciar(const MensagemChat &m, int segundos);
	bool podeModerar(const MensagemChat &m) const;
	QList<MensagemChat> recentes() const;

	// A live do OBS começou: o YouTube procura o chat da transmissão na hora.
	void liveComecou();

signals:
	void somMudou(bool ligado);
	void youtubeMudou(bool ligado);
	void chegou(const MensagemChat &m);
	void sumiu(const QString &plataforma, const QString &id);
	void limpou(const QString &plataforma, const QString &autorId); // mensagens de quem foi silenciado
	void estadoMudou(const QString &plataforma);
	void aviso(const QString &texto);

private:
	struct Ligacao {
		std::thread linha;
		std::shared_ptr<WebSocket> socket;
		std::shared_ptr<Http::Fluxo> fluxo; // leitura contínua do YouTube
		Estado estado = Estado::Desligado;
		QString detalhe;
	};

	void rodarTwitch();
	void iniciar(const QString &p, int minha);
	void pararYoutube();
	void rodarYoutube();
	void rodarKick();
	bool twitchSessao(QString &erro);
	bool kickSessao(QString &erro);
	bool youtubeLer(const QString &chatId, QString &pagina, bool &primeira, QString &erro);
	void youtubeItem(const QJsonObject &item, bool historico);
	// Lê mensagens de um WebSocket até cair. ocioso() roda quando passa "silencio" ms sem nada;
	// sem resposta em "limite" ms, a conexão é dada como morta.
	bool escutar(const std::shared_ptr<WebSocket> &s, int silencio, int limite,
		     const std::function<bool(const QByteArray &)> &tratar, const std::function<void()> &ocioso);
	// Espera até o tempo acabar, o chat desligar ou alguém acordar a thread. true = continuar.
	bool dormir(int ms);
	void mudar(const QString &plataforma, Estado e, const QString &detalhe = {});
	void entregar(const MensagemChat &m);
	void entregarSumiu(const QString &plataforma, const QString &id);
	void em(const QString &plataforma, std::function<QString()> tarefa); // ação em segundo plano

	Contas &contas_;
	mutable QMutex trava_;
	std::map<QString, Ligacao> ligacoes_; // Ligacao não copia (thread)
	QList<MensagemChat> recentes_;
	bool som_ = false;
	bool youtube_ = false;
	qint64 ultimoSom_ = 0;
	QHash<QString, QString> assinatura_; // conta e permissão de cada plataforma
	QString chatYoutube_;      // liveChatId da transmissão ativa
	QString salaKick_;         // chatroom do canal no Kick
	QString chaveKick_;        // chave do Pusher usada pelo site do Kick
	std::atomic<bool> ligado_{false};
	std::atomic<int> geracao_{0}; // muda a cada desligar: threads velhas param
	std::atomic<int> geracaoYoutube_{0}; // muda ao desligar só o chat do YouTube
	std::mutex esperaTrava_;
	std::condition_variable espera_;
	std::atomic<bool> acordarYoutube_{false};
	QObject *ponte_; // entrega na thread da interface; apagada antes de a DLL sair
};
