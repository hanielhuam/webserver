# Planejamento do webserv

## Etapas

| # | Tarefa | Depende de |
|---|---|---|
| 1 | **Arquitetura e interfaces** (classes `Config`, `Server`, `Connection`, `Request`, `Response`, `Router`, `CGI`), estrutura de pastas e regras do Makefile | nada |
| 2 | **Parser de configuração** (estilo nginx: `listen`, `server_name`, `root`, `index`, `error_page`, `client_max_body_size`, `location`, métodos permitidos, `autoindex`, `return`). Usar `test/nginx.conf` como exemplo | 1 |
| 3 | **Núcleo de rede com `poll()`**: vários sockets de escuta, `accept` não bloqueante, buffers de leitura e escrita por conexão, fechamento limpo | 1, 2 |
| 4 | **Parser de requisição HTTP/1.1**: linha de requisição, cabeçalhos, corpo com `Content-Length` e `chunked`, limites de tamanho, erros 400/413/414 | 3 |
| 5 | **Roteamento**: escolher o `server` por porta e `Host`, e o `location` pelo prefixo mais longo | 2, 4 |
| 6 | **Respostas e GET estático**: tipos MIME, códigos de status, páginas de erro padrão e personalizadas, `autoindex`, redirecionamentos | 5 |
| 7 | **POST e DELETE**: upload de arquivos, remoção, checagem de métodos permitidos (405) | 4, 5, 6 |
| 8 | **CGI**: `fork`, `execve`, `pipe` integrado ao `poll()`, variáveis de ambiente, timeout | 4, 5, 6 |
| 9 | **Robustez**: timeouts, conexões lentas ou abruptas, sem vazamento de descritores, `Connection: keep-alive`, sinais | 3 a 8 |
| 10 | **Testes**: comparar com nginx, `curl`, teste de carga (`siege`), `valgrind` | acompanha cada etapa |

## Observações

- As etapas 6, 7 e 8 podem andar em paralelo depois da 5.
- As etapas 1 e 2 são o gargalo, porque as outras partem das decisões delas.
- Restrições do projeto: C++98, um único `poll()` para todo o I/O, sem threads, `fork` apenas para CGI.
