#pragma once

// Som curto de aviso de mensagem nova no chat (um "plim" de duas notas, gerado aqui mesmo).
namespace Som {
// Toca sem travar a interface. Nos testes (ONALL_API_TESTE) só conta, para não fazer barulho.
void tocarMensagem();
int tocados();
}
