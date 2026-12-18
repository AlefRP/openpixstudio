---
description: >-
  Comande o OpenPix Studio de um script ou de um agente de IA: um servidor JSON por linha, um
  servidor MCP por stdio, e uma ponte para a janela já aberta, cercada pelas pastas que você nomear.
---

# Automação e agentes de IA

Todo comando da interface tem um id, e tudo que se faz com o mouse se pede por esse id. Um
agente não comanda uma segunda versão, menor, do programa: ele passa pelo mesmo registro, pela
mesma validação e pelo mesmo histórico, então um comando que ele executa é **um passo de
desfazer** que a pessoa no teclado pode voltar.

## Três portas de entrada

| Porta | O que é | Boa para |
| --- | --- | --- |
| `run`, `batch` | Uma vez só: faça estes passos, relate, saia | Scripts, esteiras, CI |
| `serve` | Um pedido JSON por linha, em stdin e stdout | Um programa que mantém a sessão aberta |
| `mcp` | Um servidor MCP por stdio | Agentes de IA |

Qualquer uma das três aceita `--bridge` e trabalha na janela já aberta em vez de num documento
sem janela.

## Um pedido por linha

`serve` lê um objeto JSON por linha e responde com um por linha. O pedido é
`{"id", "method", "params"}`; a resposta é `{"id", "ok": true, "result"}` ou `{"id", "ok":
false, "error"}`.

| Método | O que faz |
| --- | --- |
| `info` | Versão, ABI, quantos comandos, a lista de ferramentas |
| `commands` | O catálogo — filtre por `text`, `group`, `enabled_only` |
| `describe` | Os parâmetros e as faixas de um comando |
| `run` | Um comando, por `id` e `params` |
| `batch` | Uma lista de passos, com `stop_on_error` |
| `inspect` | Documentos, cores, ferramenta, camadas, seleção, guias, canais, histórico |
| `preview` | Um PNG da tela em `png_base64`, `max_side` de 16 a 2048 |
| `quit` | Encerra o servidor |

Mandar cinco linhas devolve cinco:

```json
{"id":1,"ok":true,"result":{"app":"OpenPix Studio","version":"0.1.0","abi":12,"commands":199,…}}
{"id":2,"ok":true,"result":{"document":0,"changed":true}}
{"id":3,"ok":true,"result":{"documents":[{"index":0,"name":"Sem título-1","dirty":false,…}],…}}
{"id":4,"ok":true,"result":{"width":32,"height":24,"png_base64":"iVBORw0KGgo…"}}
{"id":5,"ok":true,"result":null}
```

Um comando que falha vira uma resposta de erro. Nunca encerra o servidor, e um pedido grande
demais para aceitar também não.

!!! note "O que volta não é traduzido"

    A camada de automação fica fora das traduções da interface de propósito, para que um id ou
    um nome nunca mude debaixo de um script. É por isso que um documento novo responde
    `Sem título-1` e uma camada de fundo responde `Fundo`, em qualquer idioma que a janela
    esteja. Trate isso como valor, não como texto para mostrar ao seu usuário.

## Para um agente de IA

`mcp` fala o Model Context Protocol por stdio — JSON-RPC 2.0, com as versões 2025-06-18,
2025-03-26 e 2024-11-05 aceitas.

Ele oferece **seis ferramentas**, não 199:

| Ferramenta | Recebe | Devolve |
| --- | --- | --- |
| `list_commands` | `text`, `group`, `enabled_only` | id, rótulo, grupo, se está habilitado agora |
| `describe_command` | `id` | Os parâmetros e um esquema de entrada |
| `run_command` | `id`, `params` | O resultado, `changed`, `status` |
| `run_batch` | `steps`, `stop_on_error` | Um relatório por passo |
| `inspect_document` | — | O estado inteiro da sessão |
| `preview_document` | `max_side` | Um PNG, como `image/png` |

É uma escolha de propósito. Pôr 199 ferramentas diante de um modelo encheria o contexto dele com
um catálogo antes de ele ter lido a tarefa; em vez disso ele pede ao `list_commands` o punhado de
que precisa e ao `describe_command` o que vai usar. As faixas que recebe são as do próprio
motor, então ele não trabalha com uma cópia velha.

Um comando que o motor recusa volta como `isError` com o motivo, que um agente lê e trata, em vez
de uma quebra sobre a qual teria de adivinhar.

Registrar num cliente fica assim:

```sh
claude mcp add openpixstudio -- openpixstudio-cli mcp --read-root ./assets --write-root ./saida
```

## Para dentro da janela aberta

Com `--bridge`, o `run`, o `serve` e o `mcp` editam o documento que a pessoa está vendo. A tela se
atualiza ao fim de cada pedido, e toda mudança entra no histórico da própria janela.

Isso vem **desligado**, e ligar é decisão da pessoa: *Editar › Preferências › Automação*, que
fica gravado, ou `OpenPixStudio --control` só naquela execução.

Ligado, a janela escuta só em `127.0.0.1`, numa porta que o sistema escolhe, e grava o necessário
para alcançá-la em `control.json` na pasta do usuário — no Windows
`%LOCALAPPDATA%\OpenPixStudio`, no macOS `~/Library/Application Support/OpenPixStudio`, no Linux
`$XDG_RUNTIME_DIR/openpixstudio` ou `~/.cache/OpenPixStudio` com permissão 0600.

A senha nesse arquivo tem 32 bytes aleatórios, nova a cada vez que o controle liga, e é comparada
em tempo constante. Uma errada fecha a conexão; oito erradas seguidas desligam o controle de vez.
No máximo quatro conexões ao mesmo tempo. Desligar, fechar a janela ou sair apaga o arquivo.

### A pessoa no teclado vem primeiro

Um `run` ou `batch` pela ponte é **recusado, com o motivo**, enquanto há diálogo modal aberto,
enquanto um botão do mouse está apertado, ou enquanto há transformação viva na tela. Um agente
não age no meio de um gesto.

`doc.close` não fecha documento com alterações não salvas — nem com `force`. Essa decisão fica
com a pessoa de quem é o trabalho.

## Cercar

`serve` e `mcp` recebem pedidos de outro programa, então leem só dentro das pastas dadas a
`--read-root` e gravam só dentro da `--write-root`, que também fica legível. As duas se repetem.

- Caminho relativo é resolvido dentro dessas pastas.
- Caminho absoluto precisa cair dentro delas **depois** de resolver as ligações, então `..` e
  atalhos não escapam.
- **Sem pasta nenhuma, nenhum arquivo é lido nem gravado.** O agente ainda edita o documento que
  tem, mas o sistema de arquivos simplesmente não está lá.
- Gravar só vale para extensões de imagem e de projeto.

`run`, `convert`, `info` e `batch` são o outro caso: você os executou, na sua máquina, então eles
aceitam os seus caminhos como estão.

## Os limites

| Limite | Valor |
| --- | --- |
| Um pedido | Até 1 MiB por linha; maior é recusado e o servidor continua |
| Um lote | Até 256 passos |
| Uma prévia | De 16 a 2048 px no maior lado |
| Uma lista de pontos | Até 100 mil |
| Um texto | Até 10 mil caracteres |

## Gravar em vez de escrever

O painel **Ações** grava o que você faz na janela e escreve no mesmo JSON que o `--script` lê.
Para a maioria das tarefas isso vence escrever passos à mão: faça uma vez com o mouse, salve, e
rode sobre uma pasta com o [`batch`](cli.md).
