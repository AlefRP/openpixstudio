---
description: >-
  Use o OpenPix Studio sem janela: leia um arquivo, converta, execute uma sequência gravada,
  repita numa pasta e comande a janela aberta a partir de um script ou de um agente de IA.
---

# Linha de comando

Tudo o que a janela faz é um comando, e todo comando se executa sem a janela. É para isso que
ela serve: converter e exportar a partir de um script, repetir uma sequência gravada sobre uma
pasta, e deixar um agente de IA editar um documento pelo mesmo caminho validado que a interface
usa.

=== "Windows"

    ```powershell
    .\open-pix-studio-cli.cmd --help
    ```

=== "Linux e macOS"

    ```sh
    ./open-pix-studio-cli.sh --help
    ```

A partir das fontes é `python -m ui.cli`; dentro de um pacote é `openpixstudio-cli`, que é o
nome usado nos exemplos abaixo.

| Subcomando | O que faz |
| --- | --- |
| `commands` | Lista todos os comandos, por grupo |
| `describe` | Os ajustes de um comando, com as faixas |
| `info` | Tamanho, camadas, canais e guias de um arquivo, em JSON |
| `convert` | Lê um arquivo e grava em outro formato |
| `run` | Abre ou cria um documento, executa comandos, grava o resultado |
| `batch` | Aplica os mesmos passos a cada imagem de uma pasta |
| `serve` | Um pedido JSON por linha, em stdin e stdout |
| `mcp` | Um servidor MCP por stdio, para agentes de IA |

## Achar o caminho

`commands` imprime os 199 comandos agrupados como os menus — ajuste, camada, canais, cor,
documento, editar, exibir, ferramenta, filtro, guias, histórico, imagem, seleção:

```sh
openpixstudio-cli commands
```

`describe` então diz o que um deles aceita. As faixas são as do próprio motor, então esta é a
resposta sempre atual:

```sh
openpixstudio-cli describe effect.levels
```

Ele responde com o nome e o grupo do comando, e depois uma linha por ajuste: a chave que você
passa, o tipo, se é opcional, e a faixa ou a lista de valores que aceita. Para os níveis, isso é
o canal, os três pontos de entrada e saída e a gama. Acrescente `--json` para receber a mesma
coisa como esquema, que é o que um script quer.

## Olhar um arquivo

`info` lê um arquivo e relata a estrutura dele em JSON — o tamanho, a resolução, e cada camada
com seu tipo, limites, modo de mistura, opacidade, máscara e se está recortada:

```sh
openpixstudio-cli info foto.psd
```

## Converter um arquivo

`convert` recebe uma entrada e uma saída; o formato segue a extensão da saída:

```sh
openpixstudio-cli convert foto.psd foto.png
```

Ele redimensiona e recodifica no caminho:

| Opção | O que faz |
| --- | --- |
| `--quality 1-100` | Qualidade do JPEG |
| `--width`, `--height` | Tamanho final; dar um só mantém a proporção |
| `--resample` | `bicubic` (o padrão), `bilinear` ou `nearest` |
| `--opaque` | Achata sobre branco, para um formato sem alfa |
| `--depth 8` ou `16` | Bits por canal no arquivo (16 para `.png`, `.tif`, `.psd`) |

```sh
openpixstudio-cli convert foto.psd web.jpg --quality 85 --width 1600
```

## Executar passos num documento

`run` abre um arquivo — ou cria um com `--new` —, aplica comandos em ordem e grava o que sai.
`--cmd` recebe o comando e os ajustes dele como `chave=valor`, e se repete:

```sh
openpixstudio-cli run foto.png --cmd effect.gaussian_blur radius=4 --out suave.png
```

```sh
openpixstudio-cli run --new 1024x768:transparent --cmd effect.clouds --out ceu.png
```

O fundo de um documento novo é `white`, `black`, `transparent`, `foreground` ou `background`.

| Opção | O que faz |
| --- | --- |
| `--script` | Um arquivo JSON de passos, em vez de repetir `--cmd` |
| `--out` | Exporta o resultado como imagem |
| `--save` | Salva o projeto em `.opx`, com as camadas inteiras |
| `--keep-going` | Segue depois de um passo que falha |
| `--quiet` | Sem relatório JSON; o código de saída é a resposta |
| `--bridge` | Edita a janela que já está aberta |

O script é uma lista de passos, e é o mesmo JSON que o painel **Ações** grava — então você pode
gravar uma sequência na janela e repeti-la de um terminal:

```json
[
  {"id": "effect.levels", "params": {"in_black": 12, "gamma": 1.1}},
  {"id": "effect.unsharp_mask", "params": {"amount": 60, "radius": 1.2}}
]
```

## Uma pasta de cada vez

`batch` executa o mesmo script sobre cada imagem de uma pasta. As pastas de entrada e de saída
são nomeadas, e a de saída é criada se não existir:

```sh
openpixstudio-cli batch --script passos.json --in ./fotos --out ./prontas --format jpg
```

| Opção | O que faz |
| --- | --- |
| `--format` | Formato de saída; sem ele, cada arquivo mantém o seu |
| `--suffix` | Acrescentado ao nome. Escreva `--suffix=-web` quando começar com traço |
| `--in-place` | Permite que `--out` seja a mesma pasta que `--in` |

Ele relata uma linha por arquivo, então uma falha diz qual era a imagem e deixa as outras em paz.

## O que o código de saída diz

`0` é sucesso, `1` é um passo ou um arquivo que falhou, e `2` é um pedido errado antes de
qualquer leitura — um comando desconhecido, um ajuste fora da faixa, uma pasta que não está lá.
Com `--quiet`, o código de saída é a resposta inteira.

## Comandar a janela aberta

Com `--bridge`, o `run`, o `serve` e o `mcp` editam o documento da janela que já está aberta em
vez de começar um documento sem janela. Toda mudança entra no histórico, então se desfaz como
qualquer outra.

A janela precisa permitir antes: ligue *Editar › Preferências › Automação*, ou inicie o programa
com `OpenPixStudio --control`.

## Para agentes de IA

`mcp` fala o Model Context Protocol por stdio, então um agente pode listar os comandos, ler um
documento e editá-lo — pela mesma validação por onde passa a interface, que é o que impede um
pedido errado de corromper um documento. `serve` é a versão simples da mesma coisa: um objeto
JSON por linha na entrada, um por linha na saída.

Os dois aceitam `--read-root` e `--write-root`, cada um repetível, que limitam o agente às
pastas que você nomear:

```sh
openpixstudio-cli mcp --read-root ./assets --write-root ./saida
```

Uma pasta dada a `--write-root` também fica legível. Sem raiz nenhuma, o servidor trabalha onde
o processo alcançar, então nomeá-las é a diferença entre um assistente e uma mão solta.
