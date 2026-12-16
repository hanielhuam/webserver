# Planejamento do webserv (arquiteto)

Aprovado em 2026-12-15 21:51. Registro da decisão em `solution_history.md`.

## Resumo

O plano é um servidor HTTP/1.1 em C++98 com um único laço `poll()`. Cada conexão é não bloqueante e funciona como máquina de estados (cada evento do `poll()` avança a conexão para a fase seguinte). As requisições passam por um parser incremental, que aceita os dados aos pedaços, e o CGI usa pipes no mesmo laço. A decisão de ordem mais importante é definir primeiro as estruturas de dados compartilhadas. Assim o parser de configuração, o laço de rede e o parser HTTP podem ser feitos em paralelo.

## Contexto e suposições

- **Código atual:** `src/main.cpp` é um servidor de exemplo bloqueante, com porta 8080 fixa, uma conexão por vez e resposta fixa. Ele será substituído. O `Makefile` já usa C++98 com `-Werror` e `-Iinclude`. O `test/nginx.conf` é mínimo (`listen`, `index`, `location` com `root`).
- **Suposições:**
  - É o webserv da 42, só a parte obrigatória. O desenho deixa espaço para o bônus.
  - A avaliação roda em Linux.
  - O CGI usa um interpretador, por exemplo `python3`.
  - A equipe tem de 1 a 3 pessoas.
- **Regras do enunciado que pesam na arquitetura.** Confira no PDF da sua versão, porque mudam entre versões:
  - Um único `poll()` (ou equivalente) para todo o I/O, incluindo os sockets de escuta.
  - Nunca ler ou escrever sem passar pelo `poll()`.
  - Não consultar `errno` depois de `read` ou `write`.
  - `fork` só para CGI.
  - O servidor nunca pode travar nem cair.

## Requisitos que guiam a decisão

1. **Disponibilidade:** nenhum cliente lento, corpo grande ou CGI travado pode bloquear os outros clientes ou derrubar o processo.
2. **Conformidade com o enunciado:** violar uma regra de I/O reprova o projeto.
3. **Correção HTTP/1.1** no que o navegador e o `curl` usam: GET, POST, DELETE, `chunked`, `keep-alive` e códigos de status.
4. **Simplicidade:** C++98 sem bibliotecas externas e o menor número de peças possível.
5. **Testabilidade:** os parsers de configuração e de HTTP devem ser testáveis sem rede.
6. **Segurança:** bloquear path traversal (`/../` para escapar do `root`), limitar tamanhos e restringir onde o upload grava.

## Alternativas consideradas

### Multiplexação de I/O

| Opção | A favor | Contra |
|---|---|---|
| `poll()` | Funciona em Linux e macOS, não tem limite de 1024 fds e a API é simples | Custo O(n) por iteração, irrelevante na escala da avaliação |
| `epoll` | Escala melhor | Só existe no Linux e a API é mais complexa (modos level e edge) |
| `select` | É a mais conhecida | Limite de 1024 fds (`FD_SETSIZE`) e os conjuntos precisam ser refeitos a cada chamada |

### Modelo da conexão

| Opção | A favor | Contra |
|---|---|---|
| Máquina de estados com parser incremental | Lida com dados que chegam aos pedaços, `chunked`, clientes lentos e `keep-alive` | Exige mais desenho inicial |
| Ler tudo e processar quando "parecer completo" | É mais rápido de começar | Quebra com corpo grande, `chunked` e clientes lentos, e precisa ser reescrito depois |

### CGI

| Opção | A favor | Contra |
|---|---|---|
| Pipes do CGI registrados no mesmo `poll()` | Não bloqueia e evita deadlock quando os dois lados do pipe enchem | Mais estados e um mapa de fd do CGI para a conexão dona |
| Ler a saída do CGI de forma bloqueante | É simples | Um script lento trava o servidor inteiro, o que viola o requisito 1 |
| Arquivo temporário como stdin e stdout | Simplifica corpos grandes | Só vale se o enunciado isentar arquivos regulares do `poll()`, e ainda é preciso esperar o processo sem bloquear |

## Decisão e justificativa

- **`poll()`:** atende às regras e é portátil. O trade-off aceito é o custo O(n) por iteração, que não pesa no volume da avaliação.
- **Máquina de estados por conexão com parser incremental:** custa mais desenho no início, mas evita reescrever o núcleo quando chegarem `chunked`, upload e CGI.
- **CGI por pipes no `poll()`:** aceito a complexidade extra porque é a única opção que garante o requisito 1 sem depender de uma interpretação do enunciado.
- **Contratos antes da implementação:** as structs de configuração, `Request`, `Response` e os estados da conexão ficam definidos na etapa 1. Isso corrige o `planning/etapas.md` original, em que a rede dependia do parser de configuração pronto. O `keep-alive` e os timeouts também saem da etapa final e entram no núcleo, porque mexem no ciclo de vida da conexão.

## Riscos e pontos em aberto

- **Violar uma regra de I/O sem perceber**, por exemplo checar `errno` ou chamar `send` sem `POLLOUT`. Mitigação: revisar cada entrega com o agente `revisor`, procurando `errno` e chamadas de I/O fora do laço.
- **`SIGPIPE` derruba o processo** quando o cliente fecha a conexão no meio de um `send`. Mitigação: ignorar o sinal com `signal(SIGPIPE, SIG_IGN)`.
- **Vazamento de fds e processos zumbis** (filhos que terminaram mas não foram recolhidos com `waitpid`). Mitigação: um único ponto de fechamento por conexão e `waitpid` com `WNOHANG`.
- **Escopo da configuração crescer sem controle.** Mitigação: lista fechada de diretivas na etapa 2.
- **Em aberto (respostas que podem mudar o plano):**
  - Qual interpretador usar no CGI.
  - Se vocês vão fazer o bônus.
  - Se a sua versão do enunciado isenta arquivos regulares do `poll()`. Isso muda as etapas 7 e 9.
  - Quantas pessoas há na equipe. Isso define quanto paralelizar.
  - Valores e diretivas restritas de `fcntl` (só `F_SETFL`, `O_NONBLOCK` e `FD_CLOEXEC` em algumas versões). Confira no enunciado.

## Plano passo a passo

Ordem possível: depois da etapa 1, as etapas 2, 3 e 4 rodam em paralelo. Depois da 6, as etapas 7, 8 e 9 rodam em paralelo. Os testes crescem a cada etapa, em `test/`.

| # | Etapa | Depende de |
|---|---|---|
| 1 | Esqueleto e contratos | nada |
| 2 | Parser de configuração | 1 |
| 3 | Laço de eventos e conexões | 1 |
| 4 | Parser HTTP incremental | 1 |
| 5 | Integração e respostas | 3, 4 |
| 6 | Roteamento | 2, 5 |
| 7 | GET estático | 6 |
| 8 | POST (upload) e DELETE | 6 |
| 9 | CGI | 5, 6 |
| 10 | Robustez e estresse | 7, 8, 9 |
| 11 | Configuração de demonstração e README | 10 |

### 1. Esqueleto e contratos

- **Objetivo:** pastas `include/` e `src/{config,net,http,handlers,cgi}/`. Headers com `ServerConfig`, `LocationConfig`, `Request`, `Response` e o enum de estados da `Connection` (lendo cabeçalhos, lendo corpo, processando, aguardando CGI, escrevendo, fechando). O `Makefile` compila todos os `.cpp`. O `main` recebe o caminho da configuração por `argv[1]` e usa um padrão se ele faltar.
- **Pronto quando:** `make` compila sem avisos e um documento curto em `planning/` descreve os contratos.
- **Depende de:** nada.

### 2. Parser de configuração

- **Objetivo:** um tokenizer e um parser recursivo.
  - Diretivas de `server`: `listen` (com host e porta), `server_name`, `root`, `index`, `error_page` e `client_max_body_size`.
  - Diretivas de `location`: `root`, `index`, `allow_methods`, `autoindex`, `return`, `upload_store` e `cgi` (extensão para interpretador).
  - Valores padrão e herança de `server` para `location`.
- **Pronto quando:** arquivos válidos e inválidos em `test/conf/` funcionam como esperado. Um arquivo inválido sai com código diferente de 0 e mensagem com o número da linha.
- **Depende de:** 1.

### 3. Laço de eventos e conexões

- **Objetivo:**
  - Sockets de escuta não bloqueantes, um por par host:porta sem duplicatas, num único `poll()`.
  - Uma `Connection` com buffers de entrada e saída, que lê só com `POLLIN` e escreve só com `POLLOUT`.
  - Fechamento quando `recv` ou `send` retorna 0 ou -1, e timeout de inatividade.
  - `SIGPIPE` ignorado e encerramento limpo com `SIGINT`.
  - Resposta fixa provisória e configuração montada à mão se a etapa 2 não estiver pronta.
- **Pronto quando:** atende duas portas ao mesmo tempo e um cliente parado (`nc` sem enviar nada) não bloqueia os outros. Os fds abertos em `/proc/<pid>/fd` não crescem depois de 100 conexões.
- **Depende de:** 1.

### 4. Parser HTTP incremental

- **Objetivo:** uma classe `RequestParser` sem dependência de socket. Ela recebe bytes e devolve incompleto, completo ou erro. Trata a linha de requisição, os cabeçalhos sem diferenciar maiúsculas, `Host` obrigatório, `Content-Length` e `chunked`.
- **Códigos de erro:** 400 para requisição malformada, 414 e 431 para linha ou cabeçalhos grandes demais, 413 para corpo acima do limite e 501 para método não implementado.
- **Pronto quando:** os testes unitários passam com a requisição entregue byte a byte e em blocos.
- **Depende de:** 1.

### 5. Integração e respostas

- **Objetivo:** ligar parser, conexão e um montador de `Response` (linha de status, `Content-Length`, `Date` e `Connection`). Tratar `keep-alive` e `close` e gerar páginas de erro padrão.
- **Pronto quando:** `curl` com várias URLs na mesma conexão recebe todas as respostas, e um erro do parser vira o status correto.
- **Depende de:** 3 e 4.

### 6. Roteamento

- **Objetivo:** escolher o `server` por host:porta mais o cabeçalho `Host` (o primeiro `server` é o padrão). Escolher a `location` pelo prefixo mais longo. Resolver o caminho em disco normalizado, recusando qualquer caminho que escape do `root`. Validar o método com 405 e cabeçalho `Allow`.
- **Pronto quando:** os testes unitários de resolução de caminho passam, incluindo `/../`.
- **Depende de:** 2 e 5.

### 7. GET estático

- **Objetivo:** arquivos, `index`, `autoindex`, tipos MIME, `return` (301 e 302) e `error_page` personalizada.
- **Pronto quando:** o site em `test/` navega no browser e os status batem com o nginx usando a mesma configuração.
- **Depende de:** 6.

### 8. POST (upload) e DELETE

- **Objetivo:** gravar em `upload_store` o corpo bruto e o `multipart/form-data`, respondendo 201. DELETE responde 204, 404 ou 403.
- **Pronto quando:** `curl -F`, `curl -X DELETE` e um upload `chunked` funcionam, e um corpo acima do limite recebe 413.
- **Depende de:** 6.

### 9. CGI

- **Objetivo:**
  - Escolher o interpretador pela extensão definida na `location`.
  - `fork` e `execve` com as variáveis CGI/1.1 (`REQUEST_METHOD`, `QUERY_STRING`, `CONTENT_LENGTH`, `CONTENT_TYPE`, `SCRIPT_FILENAME`, `PATH_INFO`, `SERVER_PROTOCOL`).
  - Pipes não bloqueantes no `poll()`. O corpo vai para o stdin já sem o formato `chunked`, e o EOF marca o fim da saída.
  - Interpretar os cabeçalhos `Status` e `Content-Type` da saída do script.
  - Timeout com `kill` e resposta 504, e `waitpid` com `WNOHANG`.
- **Pronto quando:** um script Python responde a GET e POST. Um script com laço infinito devolve 504 sem travar o servidor, e `ps` não mostra zumbis.
- **Depende de:** 5 e 6.

### 10. Robustez e estresse

- **Objetivo:** testar com `siege -b`, desconexões no meio da transferência, cliente lento, arquivo grande e `valgrind`.
- **Pronto quando:** a disponibilidade no `siege` atinge a meta da ficha de avaliação (confira o valor) e o `valgrind` não mostra leaks nem fds abertos.
- **Depende de:** 7, 8 e 9.

### 11. Configuração de demonstração e README

- **Objetivo:** uma configuração com várias portas, `server_name`, upload e CGI, mais instruções de uso.
- **Pronto quando:** outra pessoa consegue rodar e testar seguindo só o README.
- **Depende de:** 10.

## Modelo recomendado

- Etapa 1 e depuração de problemas difíceis (`poll()`, CGI): o modelo mais forte disponível.
- Etapas 2 a 11: Sonnet basta e gasta menos créditos.
