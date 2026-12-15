#pragma once
#include <QObject>
#include <QString>

// Avisa quando há uma versão nova do OnALL OBS no GitHub. Consulta no máximo uma vez por dia
// e não envia nenhum dado da pessoa: é só um GET público na página de versões do projeto.
class Atualizacao : public QObject {
	Q_OBJECT
public:
	explicit Atualizacao(QObject *pai = nullptr);
	~Atualizacao() override;
	static Atualizacao *atual();

	// Em segundo plano. Com uma consulta de menos de 24 h, usa o resultado guardado.
	void verificar();
	QString versao() const { return versao_; }	// versão nova para mostrar, ou vazio
	QString endereco() const { return endereco_; } // página do release
	void ignorar(); // "agora não": some até sair outra versão

	static bool maisNova(const QString &candidata, const QString &atual);

signals:
	void mudou();

private:
	void aplicar(const QString &versao, const QString &endereco);
	QString versao_;
	QString endereco_;
};
