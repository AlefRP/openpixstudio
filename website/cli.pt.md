---
description: >-
  Use o OpenPix Studio sem janela: converta e exporte imagens por script, repita uma ação gravada numa pasta e comande a janela aberta por MCP.
---

# Linha de comando

O OpenPix Studio tem uma linha de comando sem janela, para scripts, pipelines e agentes de IA.

=== "Windows"

    ```powershell
    .\open-pix-studio-cli.cmd --help
    ```

=== "Linux e macOS"

    ```sh
    ./open-pix-studio-cli.sh --help
    ```

A partir das fontes é `python -m ui.cli`; dentro do pacote, `openpixstudio-cli`.

## Subcomandos

| Subcomando | O que faz |
| --- | --- |
| `commands` | Lista os comandos disponíveis |
| `describe` | Mostra os parâmetros de um comando |
| `info` | Tamanho, camadas, canais e guias de um arquivo, em JSON |
| `convert` | Abre um arquivo e exporta em outro formato |
| `run` | Abre ou cria um documento, executa comandos e grava |
| `batch` | Aplica os mesmos passos a cada imagem de uma pasta |
| `serve` | Servidor JSON por linha em stdin/stdout |
| `mcp` | Servidor MCP (stdio) para agentes de IA |

## Exemplos

Ler a estrutura de um arquivo:

```sh
./open-pix-studio-cli.sh info foto.opx
```

Converter entre formatos:

```sh
./open-pix-studio-cli.sh convert foto.psd --out foto.png
```

Executar uma sequência gravada e salvar o resultado:

```sh
./open-pix-studio-cli.sh run foto.opx --script passos.json --out export.png
```

Aplicar os mesmos passos a uma pasta:

```sh
./open-pix-studio-cli.sh batch ./fotos --script passos.json --format psd
```

O formato do roteiro é o mesmo JSON que o painel **Ações** grava: dá para gravar a sequência
na janela e repeti-la num terminal.

## Dirigir a janela aberta

Com `--bridge`, os subcomandos `run`, `serve` e `mcp` editam a janela que já está aberta em
vez de criar um documento sem janela. A janela precisa permitir antes: ligue
*Preferências › Automação* ou inicie o programa com `OpenPixStudio --control`.

## Para agentes de IA

`mcp` fala o Model Context Protocol por stdio, então um agente pode listar os comandos,
inspecionar um documento e editá-lo pelo mesmo caminho validado que a interface usa. `serve` é
a opção mais simples: um objeto JSON por linha na entrada, um por linha na saída.
