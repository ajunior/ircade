# IRCade

O IRCade é um cliente de IRC rápido e seguro para desktop, com suporte a
scripts compatíveis com mIRC (mSL), TLS por padrão, autenticação SASL e
interface flat limpa.

## Conectando a uma rede

Abra **Redes** (**Ctrl+E**) ou clique no ícone de servidores no rail esquerdo
para conectar a uma rede salva ou adicionar uma nova:

- **TLS vem ativado por padrão** na porta `6697` com verificação completa de
  certificado. Conexões sem criptografia (`6667`) exigem escolha explícita e
  nunca enviam senhas SASL.
- **SASL** autentica antes de entrar nos canais, evitando enviar senhas em
  mensagens comuns para o `NickServ`. Quando há chaveiro do sistema
  (`secret-tool`), a senha fica guardada nele em vez de no disco.
- **Proxy SOCKS5** encaminha tanto a conexão quanto a resolução DNS pelo
  proxy (por exemplo, Tor em `127.0.0.1:9050`).

## Canais e conversas

- Use **Lista de canais** (**Ctrl+L**) ou `/list` para buscar e filtrar canais
  na rede ativa e clique em **Entrar**.
- Pressione **Ctrl+T** (ou clique em **Ir para…**) para alternar entre canais,
  mensagens privadas ou executar ações rápidas pelo teclado.
- Clique duas vezes no tópico do canal no cabeçalho para editá-lo.
- Clique em um nick no chat ou na lista de membros para inseri-lo no campo de
  mensagem; clique com o botão direito na lista de membros para abrir conversa
  privada, Whois, Op/Voice, Expulsar, Ignorar ou ações definidas em scripts.
- Pressione **Tab** / **Shift+Tab** no campo de entrada para autocompletar
  nicks, canais e `/comandos`, e **Seta para cima / baixo** para navegar no
  histórico.

## Comandos mais usados

| Comando | Ação |
|---|---|
| `/join #canal [senha]` | Entrar em um canal |
| `/part [motivo]` | Sair do canal atual |
| `/query nick [mensagem]` | Abrir conversa privada |
| `/msg destino texto` | Enviar mensagem sem trocar de janela |
| `/me ação` | Enviar linha de ação |
| `/nick novonick` | Trocar seu nick |
| `/topic [texto]` | Ver ou alterar o tópico do canal |
| `/whois nick` | Consultar informações de um usuário |
| `/list` | Solicitar lista de canais do servidor |
| `/ignore máscara` / `/unignore máscara` | Silenciar ou reativar uma máscara |
| `/notify nick` / `/unnotify nick` | Monitorar presença via `MONITOR` |
| `/away [motivo]` / `/back` | Marcar ausência ou retorno |
| `/dcc send nick /caminho/arquivo` | Enviar arquivo via DCC |
| `/dcc chat nick` | Iniciar chat direto ponto a ponto |

## Formatação e data/hora

- Use **Ctrl+B** (negrito), **Ctrl+I** (itálico), **Ctrl+U** (sublinhado),
  **Ctrl+K** (cor) e **Ctrl+O** (limpar) — ou os botões **B / I / U / K** no
  campo de mensagem — para inserir códigos de formatação mIRC.
- Em **Configurações** (**Ctrl+,**), escolha o formato de data e hora que
  preferir (`2026-12-29 00:34`, `29/12 00:34`, hora com separadores de dia,
  apenas hora ou oculto) e, se desejar, ative a coluna de nicks alinhada nos
  canais.

## Links, DCC e scripts

- **Links capturados** (**Ctrl+U**) reúne localmente os endereços vistos no
  chat. O IRCade nunca carrega prévias de links em segundo plano; apenas URLs
  `http://` e `https://` são abertas quando você clica.
- **DCC** (**Ctrl+D**) nunca aceita nada automaticamente. Ofertas de arquivo
  ou chat direto aparecem em uma faixa de aviso no topo da conversa lembrando
  que conexões diretas expõem seu endereço IP. Os nomes de arquivo são
  sanitizados e restritos à pasta de downloads.
- **Scripts mSL** (**Ctrl+R**) permitem criar comandos `alias`, eventos
  `on <EVENTO>` e itens no menu de contexto da lista de membros. Carregue
  apenas scripts confiáveis; loops infinitos e recursão profunda são
  interrompidos automaticamente, e conexões de rede por scripts (`/sockopen`)
  ficam desligadas por padrão em **Configurações**.

## Atalhos

| Atalho | Ação |
|---|---|
| Ctrl+T | Seletor rápido (canais e ações) |
| Ctrl+E | Redes |
| Ctrl+L | Lista de canais |
| Ctrl+U | Links capturados |
| Ctrl+D | Transferências de arquivos (DCC) |
| Ctrl+R | Gerenciador de scripts mSL |
| Ctrl+, | Configurações |
| Alt+Cima / Alt+Baixo | Janela anterior / próxima |
| Ctrl+W | Fechar canal ou conversa atual |
| F1 | Abrir esta página de ajuda |
