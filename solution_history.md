# Histórico da solução

## 2026-12-15 21:51 - Arquitetura base do webserv


- **O que mudou:** definição da arquitetura e do plano em 11 etapas para substituir o servidor de exemplo bloqueante de `src/main.cpp`.
- **O que faz:** servidor HTTP/1.1 em C++98 com um único laço `poll()`, conexões não bloqueantes como máquina de estados, parser HTTP incremental (com `chunked` e `keep-alive`), roteamento por `server`/`location`, GET/POST/DELETE e CGI com pipes no mesmo `poll()`. Módulos em `src/{config,net,http,handlers,cgi}/`.
- **Por que:** `poll()` atende às regras do enunciado e é portátil (aceito o custo O(n) por iteração). Máquina de estados e CGI no `poll()` garantem que nenhum cliente ou script trave o servidor, ao custo de mais estados por conexão. Contratos (structs de config, `Request`, `Response`, estados) vêm primeiro para permitir paralelizar config, rede e parser HTTP.
