# 20 — Automação, linha de comando e servidores para agentes

O motor do OpenPix Studio sem janela, comandado por id. É a base para scripts, lotes e para a geração
por IA: um agente (ou um módulo futuro dentro do próprio programa) pede comandos, recebe o estado e
devolve imagens como camadas. Tudo passa pelo mesmo registro de comandos e pelo mesmo histórico da
interface: um comando que muda o documento vira **um** estado (`history.undo` desfaz).

**Procedência.** Conhecimento público **[P]** e decisões próprias **[A]**; não há item **[E]**.
Fontes públicas: especificação do Model Context Protocol (JSON-RPC 2.0 por stdio, métodos
`initialize`, `ping`, `tools/list`, `tools/call`, conteúdo `text`/`image`); JSON-RPC 2.0 (códigos
−32700, −32600, −32601, −32602); manuais públicos de automação do PhotoCraft (projeto de código
aberto, Apache-2.0/MIT), lidos só para a forma geral dos subcomandos e das pastas autorizadas
(consulta C-0033). Nenhum código foi copiado; nomes de ferramentas, protocolo `serve`, limites e
mensagens são deste projeto.

## Camadas **[A]**

| Peça | Papel |
| --- | --- |
| `ui/automation/schema.py` | parâmetros descritos e conferidos antes do motor: tipo, faixa, número finito, chave desconhecida, lista de pontos (até 100 mil), texto (até 10 mil caracteres) |
| `ui/automation/session.py` | `AutomationSession`: a sessão (motor, execução, lote, prévia PNG e pastas autorizadas); monta o catálogo com `ui/automation/commands.build` |
| `ui/automation/commands/` | catálogo por família, um módulo por assunto (`document`, `edit`, `selection`, `layers`, `tool`, `document_aids`, `effects`), cada um com `build(session)`; `common.py` guarda os valores fixos e o atalho `native_command`. São ≈ 140 comandos: documento, editar, seleção, camada, ferramenta, cor, imagem, guias, canais, exibir e todos os efeitos do catálogo do motor |
| `ui/automation/protocol.py` | transportes `serve` (JSON por linha) e `mcp` (JSON-RPC por stdio) |
| `ui/automation/cli.py` | subcomandos e códigos de saída |
| `ui/automation/bridge.py` | `RemoteSession`: com `--bridge`, a CLI fala com a janela aberta em vez de um motor próprio |
| `ui/features/control.py` | lado da janela: servidor local com senha, ligado em Preferências › Automação ou `--control` |
| `ui/cli.py` | entrada: `python -m ui.cli`; no pacote, `openpixstudio-cli.exe` ao lado de `OpenPixStudio.exe` |
| `open-pix-studio-cli.cmd`, `./open-pix-studio-cli.sh` | mesma CLI a partir das fontes (recompila o motor antes, como `open-pix-studio.cmd` e `./open-pix-studio.sh`) |

A sessão mantém o zoom em 100% e o encaixe desligado: um ponto pedido em pixels do documento é o
ponto usado pelas ferramentas. Na janela aberta (`--bridge`) isso vale só durante cada gesto: a
vista e o encaixe do usuário voltam como estavam. Ferramentas são acionadas com os mesmos eventos de ponteiro da
janela (`tool.stroke`, `tool.click`, `tool.key`), então pincéis, seleções e retoque se comportam
igual nos dois caminhos.

## Identificadores **[A]**

Todo valor que um comando aceita é um identificador estável: não muda com o idioma
da interface nem com o idioma em que o rótulo da tela foi escrito. O mesmo script
roda igual em qualquer máquina.

Modo de mesclagem é o id do motor (`normal`, `multiply`, `color-burn`), o mesmo que
o `.opx` grava. `describe` lista os 27 em `choices`, para quem lê o catálogo não
precisar de uma segunda chamada, e `doc.inspect` devolve tanto a lista
(`blend_modes`) quanto o blend de cada camada nesse formato, pronto para voltar
em `layer.set blend=`. Tipo de
degradê é `linear|radial|angular|reflected|diamond`. Variante de estilo segue a
mesma regra (`edge|center`, `inner|outer|emboss|pillow`, `outside|inside|center`).

Antes dos ids, `blend` e `gradient` casavam pelo rótulo em português. Esses nomes
(`Multiplicar`, `refletido`, `losango`) continuam aceitos como apelido, para não
quebrar script nem ação gravada, e ficam fora de `choices`: quem lê o catálogo
encontra só os ids. O rótulo traduzido que o painel mostra nunca foi valor de
comando e não é aceito — "Multiply" é recusado, e o erro ensina `multiply`.

## Subcomandos **[A]**

| Subcomando | Faz |
| --- | --- |
| `commands [TEXTO] [--group G] [--json]` | lista os comandos (id, rótulo, grupo) |
| `describe ID [--json]` | parâmetros, faixas, padrões e esquema JSON |
| `info ARQUIVO` | JSON com tamanho, resolução, camadas, canais e guias |
| `convert ENTRADA SAÍDA [--quality] [--width] [--height] [--resample] [--opaque]` | abre e exporta (ou salva `.opx`); `.psd` grava com camadas (ficha 28); PCX, WBMP e PNM/PAM/PFM pelas extensões `.pcx`, `.wbmp`, `.pbm`, `.pgm`, `.ppm`, `.pnm`, `.pam` e `.pfm`; Radiance HDR (`.hdr`, `.pic`), Pixar (`.pxr`) e Cineon/DPX (`.cin`, `.dpx`) (ficha 05) |
| `run [ARQUIVO \| --new LxA[:fundo]] [--cmd ID chave=valor …]… [--script passos.json] [--out IMG] [--save PROJ.opx] [--keep-going] [--quiet] [--bridge]` | passos em ordem, relatório JSON |
| `batch --script passos.json --in PASTA --out PASTA [--format] [--suffix=…] [--in-place]` | os mesmos passos em cada imagem da pasta (não recursivo) |
| `serve [--read-root P]… [--write-root P] [--bridge]` | JSON por linha em stdin/stdout |
| `mcp [--read-root P]… [--write-root P] [--bridge]` | servidor MCP por stdio |

- `--cmd ID` aceita pares `chave=valor` (o valor é JSON quando der: `4`, `true`, `[[0,0],[9,9]]`,
  `#ff0000` fica texto) ou um objeto JSON inteiro. Valor que começa com `-` vai com `=`
  (`--suffix=-web`).
- Arquivo de passos: lista `[{"id": ..., "params": {...}}]` ou `{"steps": [...]}`.
- Saída: JSON em UTF-8 na saída padrão; erros em stderr. Código **0** deu certo, **1** algum passo
  falhou (o relatório diz qual e por quê), **2** uso incorreto (opção desconhecida, `chave=valor`
  malformado, formato de saída não suportado, `--out` igual a `--in` sem `--in-place`).
- `run`, `convert`, `info` e `batch` são locais e confiáveis: aceitam os caminhos do usuário.
- `batch` grava `<nome><sufixo>.<formato>`; sem `--format`, mantém o formato de entrada quando o
  OpenPix Studio o grava (inclusive PCX, WBMP, a família PNM/PAM/PFM, Radiance HDR, Pixar e Cineon/DPX),
  senão PNG. Um arquivo que falha não interrompe os outros.

## Servidores **[A]**

**Pastas autorizadas.** `serve` e `mcp` recebem pedidos de outro programa. Só leem dentro das
`--read-root` e gravam dentro da `--write-root` (que também fica legível); caminho relativo é
resolvido dentro delas, caminho absoluto precisa cair dentro delas depois de resolver ligações
(`..` e atalhos não escapam). Sem pasta, nenhum arquivo é lido nem gravado. Gravação só com
extensões de imagem e de projeto.

**Limites.** Pedido de até 1 MiB por linha (o maior é recusado e o servidor continua), lote de até
256 passos, prévia de 16 a 2048 px no maior lado. Erro de um comando vira resposta de erro, nunca
fim do servidor.

**`serve`.** Pedido `{"id": …, "method": …, "params": {…}}`, resposta `{"id": …, "ok": true,
"result": …}` ou `{"id": …, "ok": false, "error": "…"}`. Métodos: `info`, `commands`
(`text`, `group`, `enabled_only`), `describe` (`id`), `run` (`id`, `params`), `batch` (`steps`,
`stop_on_error`), `inspect`, `preview` (`max_side` → `png_base64`), `quit`.

**`mcp`.** Versões aceitas 2025-06-18, 2025-03-26 e 2024-11-05 (responde a pedida quando conhece,
senão a mais nova). Notificações não têm resposta; método desconhecido → −32601; parâmetros
inválidos ou ferramenta desconhecida → −32602; JSON quebrado → −32700. Ferramentas genéricas, para o
catálogo não pesar no contexto do agente:

| Ferramenta | Entrada | Saída |
| --- | --- | --- |
| `list_commands` | `text`, `group`, `enabled_only` | id, rótulo, grupo, habilitado |
| `describe_command` | `id` | parâmetros e `input_schema` |
| `run_command` | `id`, `params` | resultado, `changed`, `status`; erro do comando → `isError` com a mensagem |
| `run_batch` | `steps`, `stop_on_error` | relatório por passo; `isError` se algum falhou |
| `inspect_document` | — | documentos, cores, ferramenta, camadas, seleção, guias, canais, histórico |
| `preview_document` | `max_side` | imagem PNG (`image/png`) |

Registro num cliente MCP (exemplo, a partir do pacote instalado):
`claude mcp add openpixstudio -- "<pasta do OpenPix Studio>\openpixstudio-cli.exe" mcp --read-root <pasta> --write-root <pasta>`.

## Janela aberta (`--bridge`) **[A]**

Com `--bridge`, `run`, `serve` e `mcp` editam o documento que o usuário está vendo: cada comando
entra no histórico da janela e a tela se atualiza ao fim de cada pedido. Sem `--bridge` nada muda
(motor próprio, sem janela).

- **Opt-in.** Desligado por padrão. Liga em **Editar › Preferências › Automação** (fica gravado)
  ou só naquela execução com `OpenPixStudio --control`.
- **Descoberta.** A janela escuta só em `127.0.0.1`, porta escolhida pelo sistema, e grava
  `{"port", "token", "pid", "app", "version"}` em `control.json` na pasta do usuário
  (`%LOCALAPPDATA%\OpenPixStudio` no Windows; `~/Library/Application Support/OpenPixStudio` no macOS;
  `$XDG_RUNTIME_DIR/openpixstudio` ou `~/.cache/OpenPixStudio` no Linux, permissão 0600;
  `OPENPIXSTUDIO_CONTROL_FILE` troca o caminho). A senha tem 32 bytes aleatórios e muda a cada vez que
  o controle liga; desligar, fechar a janela ou sair do programa apaga o arquivo (se ainda for
  daquela janela).
- **Aperto de mão.** Primeira linha `{"method": "hello", "params": {"token", "read_roots",
  "write_root"}}`; senha comparada em tempo constante. Senha errada fecha a conexão; oito erradas
  seguidas desligam o controle. Até 4 conexões ao mesmo tempo; pedido de até 1 MiB por linha.
- **Protocolo.** Depois do `hello`, o mesmo do `serve` (`info`, `commands`, `describe`, `run`,
  `batch`, `inspect`, `preview`, `quit`). `info` traz `live: true`.
- **Pastas.** As `--read-root`/`--write-root` dadas à CLI valem também na janela; sem elas (`run`
  local do usuário), os caminhos são livres, como no `run` sem `--bridge`.
- **O usuário primeiro.** `run`/`batch` são recusados, com o motivo, enquanto há diálogo modal
  aberto, botão do mouse apertado ou transformação na tela. `doc.close` não fecha documento com
  alterações não salvas (nem com `force`): isso fica com o usuário.
- **Erros.** Sem janela aceitando controle, porta fechada ou senha recusada: código **1** e a
  mensagem em stderr (no `mcp`, o erro volta na ferramenta, `isError`).

Exemplo de agente na janela aberta:
`claude mcp add openpixstudio -- "<pasta do OpenPix Studio>\openpixstudio-cli.exe" mcp --bridge --write-root <pasta>`.

## Estilos de camada (ficha 23) **[A]**

`layer.style` muda um efeito por chamada e mantém os outros: `effect` (id do efeito), `enabled`
(padrão true), `mode`/`mode2` (ids de `doc.inspect.blend_modes`), `opacity`/`opacity2` 0..1,
`color`/`color2`, `angle`, `distance`, `spread`, `size`, `variant` (brilho interno `edge|center`;
chanfro `inner|outer|emboss|pillow`; traçado `outside|inside|center`; degradê o tipo), `depth`,
`altitude`, `soften`, `invert`. Sem `effect` valem só `fill_opacity`, `blend_if_self` e
`blend_if_below` (`[preto_de, preto_até, branco_de, branco_até]`). Camada de ajuste ou
bloqueada e valores que o motor recusa viram erro; repetir o mesmo estilo devolve
`changed: false`. `layer.style_clear` e `layer.style_bake` limpam e rasterizam.

Exemplo: `openpixstudio-cli run foto.png --cmd layer.style effect=drop_shadow distance=8 size=10
--cmd layer.style effect=stroke size=3 color=#ffffff --out saida.png`.

## Sensível ao conteúdo e refinar seleção (ficha 24) **[A]**

`edit.content_fill` refaz a seleção com o entorno (erro sem seleção ou sem origem);
`edit.content_scale` muda o conteúdo da camada ativa (`width`, `height`, até o dobro;
`protect_selection`) e devolve o retângulo novo; `select.refine` aceita `radius`, `smooth`,
`feather`, `contrast`, `shift`, `sample_all` e `output` (`selection`, `layer_mask`,
`new_layer`) — útil para limpar a borda de uma máscara vinda de um modelo de segmentação
(`select.load_mask` → `select.refine radius=8 output=layer_mask`).

## Liquefazer (ficha 25) **[A]**

`layer.liquify` abre o Liquefazer na camada ativa, passa um traço e grava um estado:
`tool` (`push`, `reconstruct`, `twirl_cw`, `twirl_ccw`, `pucker`, `bloat`), `points`
(`[[x, y], …]` em pixels do documento; um ponto só age no lugar), `size` (2–1500 px),
`pressure` e `density` (%) e `repeat` (1–100, útil para girar, contrair e inflar no lugar).
Traço que não muda a camada é erro e não grava nada.

## Camadas de forma (ficha 26) **[A]**

`layer.shape` cria uma camada de forma acima da ativa e devolve `{"index": i}`. `kind` escolhe
o tipo: `rect` (`x`, `y`, `width`, `height`, `radius` do canto), `ellipse` (`x`, `y`, `width`,
`height`), `polygon` (`x`, `y` do centro, `radius`, `sides` 3–100, `star` 0–99 % de recuo das
pontas, `angle` em graus com 0 = ponta para cima) e `line` (`points` `[[x0, y0], [x1, y1]]`,
`line_width`). `color` (padrão: cor da frente), `opacity` (0..1) e `name` valem para todos. A
forma continua vetorial: mover, cortar, girar, espelhar e mudar o tamanho da imagem levam o
caminho junto, sem perder nitidez. Medida inválida ou grupo bloqueado é erro e não grava nada.

O caminho também viaja em JSON: `{"rule": "nonzero"|"evenodd", "subpaths": [{"closed": true,
"points": [[x, y], [x, y, in_x, in_y, out_x, out_y], …]}]}` — ponto com dois números é canto; com
seis, âncora e alças absolutas. `layer.shape kind=path path=…` cria a forma (um subcaminho em
sentido contrário dentro de outro faz furo na regra `nonzero`), `layer.path [index]` devolve
`{"index", "path"}` e `layer.set_path [index] path=…` troca o caminho (um estado “Editar forma”;
igual ao atual, camada bloqueada ou que não é forma é erro).

## Consulta de cores (ficha 29) **[A]**

`effect.color_lookup` aplica uma tabela `.cube` (3D ou 1D) à camada ativa: `path` (dentro das
pastas de leitura autorizadas) e `amount` (0–100 %, padrão 100). Respeita a seleção e grava
um estado; arquivo inválido é erro com a linha (“Linha 3: esperava três números.”) e não muda
nada. A tabela é solta ao fim do comando, com sucesso ou erro. Numa imagem:
`openpixstudio-cli run foto.jpg --cmd effect.color_lookup path=look.cube amount=80 --out foto-look.jpg`;
numa pasta, o mesmo passo num roteiro
(`[{"id": "effect.color_lookup", "params": {"path": "look.cube", "amount": 80}}]`) com
`openpixstudio-cli batch --script look.json --in fotos --out saida`.

## Objetos inteligentes (ficha 32) **[A]**

`layer.to_smart` converte a camada ativa; a partir daí `layer.transform` e `layer.transform_quad`
partem do original (reduzir e voltar devolve o conteúdo idêntico). `smart.replace path=…` troca o
conteúdo pela imagem do arquivo no mesmo lugar e escala e devolve `bounds` e `size`;
`smart.export path=…` grava o original (extensão de exportação). Pintura e efeitos num objeto
inteligente são erro até `layer.rasterize`. `doc.inspect` mostra `smart` por camada.

## Geração por IA: o que o motor oferece **[A]**

Fluxo de preencher uma área com imagem gerada (inpainting) sem nada de IA dentro do motor:

1. `doc.export` (imagem) e `select.save_mask` (PNG em tons de cinza do tamanho do documento:
   branco = selecionado; `invert` grava o contrário). Sem seleção, a máscara sai toda branca.
2. O gerador, fora do OpenPix Studio, produz a imagem.
3. `layer.place` traz o arquivo como camada nova acima da ativa (achatado; sem `x`/`y`,
   centralizado; nome = nome do arquivo) e `layer.mask {operation: add, mode: from_selection}`
   recorta pela área.

`select.load_mask` faz o caminho inverso para segmentação: uma imagem do tamanho do documento
(canal cinza ou alfa, opcionalmente invertido) vira seleção combinada por `replace/add/subtract/
intersect`; tamanho diferente é recusado com os dois tamanhos na mensagem.

Para o módulo de IA dentro da interface, a ABI tem as mesmas peças em memória:

| Função | Uso |
| --- | --- |
| `qx_place(path, x, y, center)` | abre (qualquer formato de leitura), achata e insere como camada; um estado; falha não muda o documento. Também em Arquivo → Colocar imagem… |
| `qx_insert_rgba(data, length, stride, w, h, x, y, name)` | pixels RGBA8 (alfa não premultiplicado) vindos de memória viram camada (contrato de `edit_insert.h`) |
| `qx_selection_mask(&w, &h)` | máscara da seleção (w × h bytes) ou NULL sem seleção; vale até a próxima mudança |
| `qx_selection_set(data, length, w, h, op)` | seleção a partir de máscara do tamanho do documento; um estado ("Seleção de máscara"); tamanho ou buffer inválido → recusa sem mudar nada |

ABI versão **8** (hoje 9, ficha 21; as quatro funções acima entraram na 8; `insert_rgba` já existia no C e ganhou
assinatura em `ui/native.py`). `Engine.insert_image`, `Engine.place`, `Engine.selection_mask` e
`Engine.set_selection_mask` conferem tamanhos antes de chamar o C.

## Verificação

- Nativo (`tests/test_insert.c`): colocar arquivo (centralizado e em posição dada, nome, pixels,
  um estado, arquivo inexistente sem mudança, desfazer); seleção de máscara (limites, tamanho
  errado, buffer curto, NULL, subtrair até esvaziar, desfazer).
- Python (`tests/test_cli.py`): ids únicos e esquemas fechados; validação antes do motor; todos os
  efeitos com os padrões; pintar/desfazer/ler pixel; fluxo de IA (máscara → camada → máscara de
  camada); subcomandos e códigos 0/1/2; `batch` com sufixo e formato; `serve` e `mcp` com pastas
  autorizadas, imagem de prévia, erros e linha longa; um processo real de `mcp` cuja saída só tem
  mensagens do protocolo.
- Janela (`tests/test_composition_ui.py`): Arquivo → Colocar imagem… e aviso de arquivo inválido.
- Ponte (`tests/test_bridge.py`, janela real + processo da CLI): arquivo de controle (porta, pid,
  senha, só 127.0.0.1); `run --bridge` muda o documento aberto, um estado por comando e a vista
  do usuário intacta; `mcp --bridge` com prévia e recusa de fechar documento sujo; pastas
  liberadas valendo na janela; senha errada recusada sem mudança; diálogo aberto bloqueando;
  controle desligado sem arquivo.

## Fora desta entrega

- Gotas (droplets) e recursos MCP (`resources/*`). As ações gravadas da interface chegaram na 0.20
  ([ficha 31](31-acoes-e-lote.md)): uma ação exportada é um roteiro `--script` desta ficha.
- Escalas de parâmetro por ferramenta descritas uma a uma em `tool.options` (hoje vale a lista de
  `doc.inspect.settings`).
- Geração por IA em si (modelo, chave de API, interface): fica para o módulo de IA, que usa as
  funções acima.
