#pragma once
#include "config.hpp"
#include "http.hpp"

#include <QHash>
#include <QMutex>
#include <QObject>
#include <QPointer>
#include <QThreadPool>

#include <atomic>
#include <functional>

class QTcpServer;
class QTimer;

struct Categoria {
	QString id;
	QString nome;
};

// Contas conectadas (Twitch, YouTube e Kick): login, chave e informações da live.
// Os pedidos rodam em segundo plano e a resposta volta na thread da interface,
// só se o objeto "dono" ainda existir.
class Contas : public QObject {
	Q_OBJECT
public:
	struct Pronta {
		Destino destino;     // já com servidor e chave
		QString transmissao; // id da live criada (só YouTube)
		QString erro;        // impede a live de começar
		QString aviso;       // a live começa, mas algo não foi aplicado
	};

	explicit Contas(QObject *pai = nullptr);
	~Contas() override;

	static bool suporta(const QString &plataforma);
	static bool pedeSegredo(const QString &plataforma);
	static QString enderecoDeRetorno(const QString &plataforma);

	Conta conta(const QString &plataforma) const;
	bool conectada(const QString &plataforma) const;
	// App pronto para entrar com um clique: o que vem com o plugin (data/apps.json)
	// ou o que a pessoa já cadastrou. O Client ID fica vazio se não houver nenhum.
	Conta app(const QString &plataforma) const;
	void conectar(const QString &plataforma, const QString &clientId, const QString &segredo);
	void cancelar();
	void desconectar(const QString &plataforma);

	void buscarCategorias(const QString &plataforma, const QString &texto, QObject *dono,
			      std::function<void(QList<Categoria>, QString erro)> cb);
	void lerInfo(const QString &plataforma, QObject *dono, std::function<void(InfoLive, QString erro)> cb);
	// Pega a chave, aplica as informações e, no YouTube, cria a live.
	void preparar(const Destino &d, QObject *dono, std::function<void(Pronta)> cb);
	// Atualiza uma live que já está no ar.
	void aplicar(const Destino &d, const QString &transmissao, QObject *dono, std::function<void(QString erro)> cb);
	void encerrarTransmissao(const QString &transmissao);

	// Usadas pelo chat, em segundo plano: esperam a resposta e renovam o token sozinhas.
	Http::Resposta api(const QString &plataforma, const QString &metodo, const QString &url, QString &erro,
			   const QByteArray &corpo = {}, const QString &tipo = "application/json");
	QString tokenValido(const QString &plataforma, const QString &recusado, QString &erro);

signals:
	void mudou(const QString &plataforma);
	void andamento(const QString &plataforma, const QString &texto);
	void falhou(const QString &plataforma, const QString &erro);

private:
	// Daqui até o fim da seção: rodam em segundo plano e esperam a resposta.
	QString concluirLogin(const QString &plataforma, Conta c, const Http::Resposta &r);
	void esperarTwitch(Conta c, int tentativa);
	QString aplicarTwitch(const InfoLive &i);
	QString aplicarKick(const InfoLive &i);
	QString atualizarVideo(const QString &id, const InfoLive &i);
	QString enviarMiniatura(const QString &id, const QString &arquivo);
	void prepararYoutube(Pronta &p);
	InfoLive lerInfoAgora(const QString &plataforma, QString &erro);
	QList<Categoria> categoriasAgora(const QString &plataforma, const QString &texto, QString &erro);

	void guardar(const QString &plataforma, const Conta &c);
	void abrirNavegador(const QString &url);
	void esperarRetorno(const QString &plataforma, const Conta &c);
	void fecharRetorno();
	template<typename R> void emFundo(QObject *dono, std::function<R()> tarefa, std::function<void(R)> cb);

	mutable QMutex trava_;      // contas_
	QMutex travaRenovacao_;     // o token de renovação da Twitch só vale uma vez
	QHash<QString, Conta> contas_;
	QHash<QString, Conta> embutidos_;
	QMutex travaEdicao_;        // edições ao vivo vão uma por vez...
	QHash<QString, int> edicao_; // ...e só a mais recente de cada cadastro é enviada
	QList<Categoria> categoriasYoutube_;
	std::atomic<int> tentativa_{0}; // muda para cancelar o login em andamento
	std::atomic<bool> saindo_{false};

	QList<QTcpServer *> retorno_;
	QTimer *limite_;
	QObject *ponte_; // recebe as respostas; apagada antes de a DLL sair da memória
	QThreadPool pool_;
};
