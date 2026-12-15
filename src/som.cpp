#include "som.hpp"

#include <QByteArray>
#include <QFile>
#include <QString>
#include <QtGlobal>

#include <atomic>
#include <cmath>
#include <cstdint>

#include <windows.h>
#include <mmsystem.h>

namespace {
std::atomic<int> contador{0};

// WAV de 16 bits, mono, 44,1 kHz: duas notas (Mi e Si) com fim suave, a ~35% do volume.
const QByteArray &plim()
{
	static const QByteArray wav = [] {
		const int taxa = 44100;
		const double notas[2][3] = {{1318.5, 0.0, 0.16}, {1975.5, 0.09, 0.30}}; // frequência, início, fim (s)
		const int total = int(taxa * 0.34);
		QByteArray dados(total * 2, '\0');
		auto *amostras = reinterpret_cast<int16_t *>(dados.data());
		for (int i = 0; i < total; i++) {
			const double t = double(i) / taxa;
			double v = 0;
			for (const auto &n : notas) {
				if (t < n[1] || t > n[2])
					continue;
				const double dt = t - n[1];
				const double ataque = std::min(1.0, dt / 0.004);
				const double queda = std::exp(-dt * 14.0) * std::min(1.0, (n[2] - t) / 0.02);
				v += std::sin(6.283185307179586 * n[0] * dt) * ataque * queda;
			}
			amostras[i] = int16_t(qBound(-1.0, v * 0.35, 1.0) * 32767);
		}
		QByteArray w;
		auto u32 = [&w](uint32_t x) { w.append(reinterpret_cast<const char *>(&x), 4); };
		auto u16 = [&w](uint16_t x) { w.append(reinterpret_cast<const char *>(&x), 2); };
		w.append("RIFF");
		u32(36 + dados.size());
		w.append("WAVEfmt ");
		u32(16);
		u16(1);
		u16(1);
		u32(taxa);
		u32(taxa * 2);
		u16(2);
		u16(16);
		w.append("data");
		u32(dados.size());
		w.append(dados);
		return w;
	}();
	return wav;
}
}

void Som::tocarMensagem()
{
	contador++;
	if (qEnvironmentVariableIsSet("ONALL_API_TESTE")) {
		// Nos testes, guarda o som num arquivo para conferir o formato, sem tocar.
		if (const QString destino = qEnvironmentVariable("ONALL_SOM_SALVAR"); !destino.isEmpty()) {
			QFile f(destino);
			if (f.open(QIODevice::WriteOnly))
				f.write(plim());
		}
		return;
	}
	PlaySoundW(reinterpret_cast<LPCWSTR>(plim().constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

int Som::tocados()
{
	return contador;
}
