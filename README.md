# OnALL OBS

Plugin gratuito e em português para o OBS Studio: transmita em várias plataformas ao mesmo tempo, com tela vertical para TikTok, Shorts e Reels e o chat de todas elas num painel só. Feito para o OBS 33 no Windows.

Site: [mrkitanox.github.io/OnALL-OBS](https://mrkitanox.github.io/OnALL-OBS/) · [Política de privacidade](https://mrkitanox.github.io/OnALL-OBS/privacidade.html) · [Termos de uso](https://mrkitanox.github.io/OnALL-OBS/termos.html)

| Lives | Chat unificado |
| --- | --- |
| ![Painel OnALL OBS](imagens/painel.png) | ![Painel OnALL Chat](imagens/chat.png) |

## Baixar

Baixe o instalador em [Releases](https://github.com/MrKitanoX/OnALL-OBS/releases/latest), feche o OBS e rode o arquivo.

Quando sai uma versão nova, o painel **OnALL OBS** mostra um aviso com o botão **Baixar**. O plugin consulta a página de versões do GitHub no máximo uma vez por dia, sem enviar nenhum dado seu. O **X** esconde o aviso até a versão seguinte.

Já usava o **MultiLive**, o nome antigo deste plugin? O instalador remove o MultiLive e o OnALL OBS traz sozinho as contas, plataformas, tela vertical e ajustes.

## Começar

1. Abra o OBS. O painel **OnALL OBS** aparece à direita. Depois, ele fica no menu **Painéis**.
2. Clique em **Adicionar plataforma** e escolha onde transmitir.

O painel mostra só o que você configurou.

## Conectar a conta (Twitch, YouTube e Kick)

Com a conta conectada, a chave vem sozinha e a live é configurada pelo OBS. Título, categoria e tags também mudam com a live no ar.

| Plataforma | O que dá para configurar |
| --- | --- |
| Twitch | título, categoria, tags, idioma, avisos de conteúdo, patrocínio |
| YouTube | título, descrição, categoria, tags, idioma, privacidade, atraso do chat, miniatura, conteúdo infantil, voltar a live. A live é criada e encerrada sozinha |
| Kick | título, categoria e tags |

Em **Configurar › Conta**, clique em **Entrar com…** e autorize no navegador.

![Entrar com a conta](imagens/entrar.png)

O botão depende de um app cadastrado na plataforma, uma única vez. O instalador já vem com o app da Twitch. Para YouTube e Kick, o plugin mostra o passo a passo do cadastro na primeira vez.

Quem compila o próprio instalador pode embutir os apps no arquivo `apps.json`, na pasta do projeto:

```json
{"twitch": {"client_id": "…"}, "youtube": {"client_id": "…", "client_secret": "…"}, "kick": {"client_id": "…", "client_secret": "…"}}
```

O que estiver no `apps.json` pode ser lido por quem receber o instalador, então só inclua o segredo do Kick se for para uso próprio. No YouTube, publique o app na tela de consentimento: em modo de teste, o Google desconecta a conta a cada 7 dias.

Quem preferir pode só colar a chave em **Transmissão**.

TikTok, Instagram, X e Steam funcionam com a chave colada. Facebook e Trovo também, por enquanto. Nesses, título e categoria continuam no site ou no app.

## Tela vertical

O botão **Vertical** abre uma segunda tela, com cenas próprias. Dá para copiar uma cena do OBS, arrastar e redimensionar as fontes, gravar em MP4 e salvar clipes dos últimos segundos.

Clique com o botão direito numa fonte da prévia vertical para o menu **Transformar**, com as mesmas opções do OBS: editar posição, rotação, tamanho, caixa delimitadora e recorte (Ctrl+E), copiar e colar a transformação (Ctrl+Shift+C / Ctrl+Shift+V), redefinir (Ctrl+R), girar 90° para os dois lados ou 180°, espelhar, encaixar, esticar ou preencher a tela e centralizar. Também dá para trocar a escala de filtragem e recortar a fonte com Alt + arrastar uma alça.

## Chat

O painel **OnALL Chat** junta numa lista só as mensagens da Twitch, do YouTube e do Kick das contas conectadas. Se ele não aparecer, abra pelo menu **Painéis**.

- **Responder:** escreva na caixa de baixo. Os ícones ao lado dela escolhem para quais plataformas a mensagem vai.
- **Som:** o sino no topo do painel liga e desliga um som curto a cada mensagem nova. Suas próprias mensagens não tocam, e numa enxurrada toca no máximo uma vez a cada 0,8 segundo. A escolha fica guardada.
- **Moderar:** clique com o botão direito numa mensagem para responder, apagar, silenciar por 10 minutos ou banir.
- **Chat na tela:** o botão **Na tela** põe a fonte "Chat do OnALL" na cena atual. O endereço é `http://127.0.0.1:17565/chat`. Com `?segundos=20`, cada mensagem some depois de 20 segundos. Com `?max=10`, mostra no máximo 10.
- **Contas conectadas antes da versão 0.2.0:** o chat pede mais permissões. Desconecte e entre de novo em **Configurar › Conta**.
- **YouTube:** o chat do YouTube vem **desligado**, porque gasta a cota diária da API: cerca de 1.800 unidades por hora de live, de um total de 10.000. Para ligar, marque **Mostrar o chat do YouTube no OnALL Chat** em **Configurar › YouTube › Conta**. Com ele ligado, o chat aparece quando a live está no ar. Enviar uma mensagem gasta 20 unidades, e banir gasta 200. Quando a cota acaba, só o chat para; a live continua.
- **Kick:** enviar e moderar usam a API oficial. Para ler, o Kick não oferece API sem servidor na internet, então o plugin usa o mesmo canal público que o site do Kick usa. Se o Kick mudar esse canal, a leitura pode parar até uma atualização do plugin.

## Bom saber

- Plataformas com a mesma tela e a mesma qualidade dividem um encoder, então pesam pouco a mais na placa de vídeo.
- O upload soma: três lives de 6 Mbps precisam de 18 Mbps, além da live do OBS.
- Se a internet cair, cada live tenta reconectar sozinha sem derrubar as outras.
- Trocar de coleção de cenas encerra as lives verticais. As horizontais continuam.
- Há atalhos em **Configurações › Teclas de atalho**, com o nome OnALL OBS.
- Chaves e contas ficam criptografadas com o seu usuário do Windows. Em outro PC, é preciso colar a chave e conectar de novo.

## Stream Deck e programas externos

Pelo obs-websocket, use `CallVendorRequest` com `vendorName: "onall"`. Pedidos: `estado`, `iniciar_todas`, `parar_todas`, `iniciar` e `parar` (com `id`), `definir_info` (`id`, `titulo`, `todas`), `ativar_vertical`, `copiar_cena`, `vertical_transformar` (`fonte` e `acao`: `girar_horario`, `girar_anti_horario`, `girar_180`, `espelhar_horizontal`, `espelhar_vertical`, `encaixar`, `esticar`, `preencher`, `original`, `centralizar`, `centralizar_vertical`, `centralizar_horizontal`, `redefinir`, `copiar`, `colar` ou `definir`, com `x`, `y`, `rotacao`, `largura`, `altura`, `recorte_esquerda`, `recorte_direita`, `recorte_cima`, `recorte_baixo`), `gravar_vertical`, `replay_vertical`, `salvar_clipe`. Chat: `chat_estado` (estado e últimas mensagens), `chat_enviar` (`texto`, e `plataformas` separadas por vírgula, vazio para todas), `chat_som` (`ligado`: true ou false; sem o campo, inverte), `chat_youtube` (liga ou desliga o chat do YouTube, do mesmo jeito), `atualizacao_ignorar` (esconde o aviso de versão nova), `chat_moderar` (`plataforma`, `id`, `autor_id`, `acao`: `apagar`, `silenciar` ou `banir`) e `chat_reiniciar`.

## Licença

GPL-2.0 ou posterior, como o OBS. Quem distribuir o plugin precisa oferecer também o código-fonte. Os logos pertencem às respectivas empresas e servem só para identificar cada plataforma.

## Compilar

Precisa do Visual Studio 2022 (C++) e de uma pasta `.deps` com:

- `cmake/` — CMake 3.28 ou mais novo;
- `obs-src/` — código-fonte do OBS 33.0.3;
- `deps/` e `qt6/` — dependências do OBS para Windows (`windows-deps` e `windows-deps-qt6` do [obs-deps](https://github.com/obsproject/obs-deps));
- `gen/obsconfig.h` — gerado pela configuração do OBS;
- `implib/` — `obs.lib` e `obs-frontend-api.lib`, criadas a partir das DLLs do OBS instalado.

Depois, `compilar.ps1` gera `build\Release\onall-obs.dll`, e `ISCC instalador.iss` ([Inno Setup 6](https://jrsoftware.org/isinfo.php)) gera o instalador em `dist`. Os testes em `testes/` abrem um OBS portátil isolado contra servidores falsos das plataformas.
