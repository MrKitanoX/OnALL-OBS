#include "pagina_conta.hpp"

#include "chat.hpp"
#include "config.hpp"
#include "estilo.hpp"
#include "plataformas.hpp"

#include <QCheckBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QVBoxLayout>

static QString passosDe(const QString &p)
{
	const QString volta = "<b>" + Contas::enderecoDeRetorno(p) + "</b>";
	QString itens;
	if (p == "twitch")
		itens = "<li>Abra <a href='https://dev.twitch.tv/console/apps/create'>dev.twitch.tv</a> e entre na sua conta. "
			"A Twitch pede verificação em duas etapas ligada.</li>"
			"<li>Dê um nome qualquer ao app. Em URL de redirecionamento, cole " +
			volta +
			".</li>"
			"<li>Escolha a categoria <b>Broadcaster Suite</b> e o tipo de cliente <b>Público</b>, e crie.</li>"
			"<li>Copie o <b>ID do cliente</b> e cole aqui embaixo.</li>";
	else if (p == "kick")
		itens = "<li>Abra <a href='https://kick.com/settings/developer'>kick.com/settings/developer</a>. "
			"O Kick pede verificação em duas etapas ligada.</li>"
			"<li>Crie um app com qualquer nome. Em URL de redirecionamento, cole " +
			volta +
			".</li>"
			"<li>Marque as permissões de ler usuário, ler e alterar canal, ler a chave de transmissão e, para o chat, "
			"escrever no chat, banir usuários e apagar mensagens.</li>"
			"<li>Copie o <b>Client ID</b> e o <b>Client Secret</b> e cole aqui embaixo.</li>";
	else
		itens = "<li>Crie um projeto em <a href='https://console.cloud.google.com/projectcreate'>console.cloud.google.com</a>.</li>"
			"<li>Ative a <a href='https://console.cloud.google.com/apis/library/youtube.googleapis.com'>YouTube Data API v3</a>.</li>"
			"<li>Configure a <a href='https://console.cloud.google.com/auth/overview'>tela de consentimento</a> como Externo e "
			"publique o app. Em modo de teste, o Google desconecta a conta a cada 7 dias.</li>"
			"<li>Crie um <a href='https://console.cloud.google.com/auth/clients'>cliente OAuth</a> do tipo <b>App para computador</b> "
			"e cole o ID e a chave secreta aqui embaixo.</li>";
	return "<ol style='margin-left:-22px'>" + itens + "</ol>";
}

PaginaConta::PaginaConta(Contas &contas, QWidget *pai) : QWidget(pai), contas_(contas)
{
	auto *tudo = new QVBoxLayout(this);
	tudo->setContentsMargins(0, 0, 0, 0);
	tudo->setSpacing(12);

	ligada_ = new QWidget;
	auto *l = new QVBoxLayout(ligada_);
	l->setContentsMargins(0, 0, 0, 0);
	l->setSpacing(10);
	nome_ = new QLabel;
	nome_->setObjectName("mlTitulo");
	nome_->setTextFormat(Qt::PlainText);
	auto *explica = new QLabel("A chave de transmissão vem da conta sozinha, e o que você preencher em \"Live\" é enviado "
				   "quando a live começa.");
	explica->setWordWrap(true);
	auto *sair = new QPushButton("Desconectar conta");
	sair->setObjectName("mlSecundario");
	connect(sair, &QPushButton::clicked, this, [this] {
		contas_.desconectar(plataforma_);
		atualizar();
		emit mudou();
	});
	chatYoutube_ = new QWidget;
	auto *cy = new QVBoxLayout(chatYoutube_);
	cy->setContentsMargins(0, 6, 0, 0);
	cy->setSpacing(4);
	lerChat_ = new QCheckBox("Mostrar o chat do YouTube no OnALL Chat");
	auto *custo = new QLabel("<span style='color:#A3A6B4'>Gasta a cota diária da API do YouTube: cerca de 1.800 unidades por "
				 "hora de live, e a cota padrão de 10.000 dá umas 5 horas. Quando acaba, só o chat para; a live "
				 "continua no ar.</span>");
	custo->setWordWrap(true);
	cy->addWidget(lerChat_);
	cy->addWidget(custo);
	connect(lerChat_, &QCheckBox::toggled, this, [](bool sim) {
		if (Chat *c = Chat::atual())
			c->ligarYoutube(sim);
		else
			Config::gravarChatDoYoutube(sim);
	});
	l->addWidget(nome_);
	l->addWidget(explica);
	l->addWidget(chatYoutube_);
	l->addWidget(sair, 0, Qt::AlignLeft);
	tudo->addWidget(ligada_);

	entrada_ = new QWidget;
	auto *e = new QVBoxLayout(entrada_);
	e->setContentsMargins(0, 0, 0, 0);
	e->setSpacing(10);
	intro_ = new QLabel;
	intro_->setWordWrap(true);
	cadastro_ = new QWidget;
	auto *k = new QVBoxLayout(cadastro_);
	k->setContentsMargins(0, 0, 0, 0);
	k->setSpacing(10);
	passos_ = new QLabel;
	passos_->setWordWrap(true);
	passos_->setOpenExternalLinks(true);
	passos_->setTextInteractionFlags(Qt::TextBrowserInteraction);
	cliente_ = new QLineEdit;
	segredo_ = new QLineEdit;
	segredo_->setEchoMode(QLineEdit::Password);
	rotuloSegredo_ = new QLabel("Client Secret");
	auto *forma = new QFormLayout;
	forma->addRow("Client ID", cliente_);
	forma->addRow(rotuloSegredo_, segredo_);
	conectar_ = new QPushButton;
	conectar_->setObjectName("mlPrincipal");
	conectar_->setAutoDefault(false);
	connect(conectar_, &QPushButton::clicked, this, [this] {
		if (esperando_) {
			contas_.cancelar();
			esperando_ = false;
			situacao({});
			atualizar();
			return;
		}
		const Conta pronto = contas_.app(plataforma_);
		if (!mostrarCadastro_ && !pronto.clientId.isEmpty()) {
			esperando_ = true;
			atualizar();
			contas_.conectar(plataforma_, pronto.clientId, pronto.segredo);
			return;
		}
		if (cliente_->text().trimmed().isEmpty() ||
		    (Contas::pedeSegredo(plataforma_) && segredo_->text().trimmed().isEmpty())) {
			situacao("Preencha os campos acima para conectar.", "#FF6B6B");
			return;
		}
		esperando_ = true;
		atualizar();
		contas_.conectar(plataforma_, cliente_->text(), segredo_->text());
	});
	outroApp_ = new QPushButton;
	outroApp_->setObjectName("mlLink");
	outroApp_->setAutoDefault(false);
	outroApp_->setCursor(Qt::PointingHandCursor);
	connect(outroApp_, &QPushButton::clicked, this, [this] {
		mostrarCadastro_ = !mostrarCadastro_;
		situacao({});
		atualizar();
	});
	conectar_->setIconSize(QSize(24, 24));
	conectar_->setCursor(Qt::PointingHandCursor);
	k->addWidget(passos_);
	k->addLayout(forma);
	e->addWidget(intro_);
	e->addWidget(cadastro_);
	e->addWidget(conectar_, 0, Qt::AlignLeft);
	e->addWidget(outroApp_, 0, Qt::AlignLeft);
	tudo->addWidget(entrada_);

	// O YouTube exige que quem usa a API dele mostre isto ao conectar a conta.
	avisoYoutube_ = new QLabel(
		"<span style='color:#A3A6B4'>O OnALL OBS usa os Serviços da API do YouTube. Ao conectar sua conta, você concorda com os "
		"<a href='https://www.youtube.com/t/terms'>Termos de Serviço do YouTube</a>. Veja a "
		"<a href='https://policies.google.com/privacy'>Política de Privacidade do Google</a> e a "
		"<a href='https://mrkitanox.github.io/OnALL-OBS/privacidade.html'>política de privacidade do OnALL OBS</a>. "
		"Para retirar o acesso, use Desconectar ou a "
		"<a href='https://security.google.com/settings/security/permissions'>página de permissões do Google</a>.</span>");
	avisoYoutube_->setWordWrap(true);
	avisoYoutube_->setOpenExternalLinks(true);
	avisoYoutube_->setTextInteractionFlags(Qt::TextBrowserInteraction);
	tudo->addWidget(avisoYoutube_);

	situacao_ = new QLabel;
	situacao_->setWordWrap(true);
	situacao_->setTextFormat(Qt::PlainText);
	situacao_->setTextInteractionFlags(Qt::TextSelectableByMouse);
	tudo->addWidget(situacao_);
	tudo->addStretch();

	connect(&contas_, &Contas::andamento, this, [this](const QString &p, const QString &texto) {
		if (p == plataforma_)
			situacao(texto);
	});
	connect(&contas_, &Contas::falhou, this, [this](const QString &p, const QString &erro) {
		if (p != plataforma_)
			return;
		esperando_ = false;
		situacao(erro, "#FF6B6B");
		atualizar();
	});
	connect(&contas_, &Contas::mudou, this, [this](const QString &p) {
		if (p != plataforma_)
			return;
		if (contas_.conectada(p)) {
			// A pessoa está no navegador: chama de volta para o OBS.
			if (esperando_) {
				window()->raise();
				window()->activateWindow();
			}
			esperando_ = false;
			mostrarCadastro_ = false;
			situacao({});
		}
		atualizar();
		emit mudou();
	});
}

PaginaConta::~PaginaConta()
{
	if (esperando_)
		contas_.cancelar();
}

void PaginaConta::situacao(const QString &texto, const char *cor)
{
	situacao_->setText(texto);
	situacao_->setStyleSheet(cor ? QString("color: %1;").arg(cor) : QString());
	situacao_->setVisible(!texto.isEmpty());
}

void PaginaConta::trocarPlataforma(const QString &p)
{
	if (esperando_)
		contas_.cancelar();
	esperando_ = false;
	plataforma_ = p;
	mostrarCadastro_ = false;
	situacao({});
	if (!Contas::suporta(p))
		return;
	const Conta c = contas_.conta(p);
	passos_->setText(passosDe(p));
	cliente_->setText(c.clientId);
	segredo_->setText(c.segredo);
	rotuloSegredo_->setVisible(Contas::pedeSegredo(p));
	avisoYoutube_->setVisible(p == "youtube");
	segredo_->setVisible(Contas::pedeSegredo(p));
	atualizar();
}

void PaginaConta::atualizar()
{
	const bool sim = contas_.conectada(plataforma_);
	ligada_->setVisible(sim);
	entrada_->setVisible(!sim);
	nome_->setText("Conectado como " + contas_.conta(plataforma_).nome);
	chatYoutube_->setVisible(plataforma_ == "youtube");
	{
		const Chat *c = Chat::atual();
		QSignalBlocker b(lerChat_);
		lerChat_->setChecked(c ? c->youtube() : Config::chatDoYoutube());
	}
	const QString nome = Plataformas::porId(plataforma_).nome;
	const bool pronto = !contas_.app(plataforma_).clientId.isEmpty();
	const bool cadastro = !pronto || mostrarCadastro_;
	intro_->setText(cadastro ? "Na primeira vez, " + nome +
					   " exige cadastrar um app gratuito. Depois disso, entrar é só clicar e autorizar."
				 : "Clique, autorize no navegador e pronto. A chave vem sozinha e a live é configurada por aqui.");
	cadastro_->setVisible(cadastro);
	outroApp_->setVisible(pronto && !esperando_);
	outroApp_->setText(mostrarCadastro_ ? "Voltar" : "Usar outro app");
	conectar_->setText(esperando_ ? "Cancelar" : " Entrar com " + nome);
	conectar_->setIcon(esperando_ ? QIcon() : Estilo::iconeLogo(plataforma_, 24));
	cliente_->setEnabled(!esperando_);
	segredo_->setEnabled(!esperando_);
}
