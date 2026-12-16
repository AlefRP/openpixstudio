# 31 — Ações e lote

Leva 7, parte A, do mapa de lacunas. Repetir uma sequência de edições num documento ou em
todas as imagens de uma pasta, sem programar. Decisão própria **[A]**, sobre o catálogo de
automação que a linha de comando já usa (ficha 20).

## Ação **[A]**

| Item | Regra |
| --- | --- |
| Forma | nome (até 60 caracteres) e lista de passos `{"id": comando, "params": {...}}` — o mesmo formato de `openpixstudio-cli run --script` e `batch --script`; uma ação exportada é um roteiro da CLI e vice-versa |
| Limites | até 200 ações e 500 passos por ação |
| Arquivo | `acoes.json` na pasta de dados do usuário (ao lado das bibliotecas), gravado inteiro e de forma atômica a cada mudança. Arquivo ilegível não é sobrescrito ao abrir: a janela avisa e só regrava quando o usuário muda uma ação |
| Conferência | passos importados ou editados são conferidos no catálogo (comando conhecido, parâmetros com tipo e faixa certos) antes de salvar; o erro diz o número do passo |

## Gravação **[A]**

Com Gravar ligado, o que for **confirmado** na janela vira passo da ação escolhida:

| Origem | Passo |
| --- | --- |
| comando do motor sem parâmetros (menus, atalhos, paleta) que mudou o histórico | o comando de automação equivalente (`image.flip_horizontal`, `layer.merge_visible`, `select.invert`, `effect.invert`…) |
| ajuste ou filtro confirmado no diálogo de efeito | `effect.<id>` com todos os valores do diálogo (listas pelo nome da opção, cores em `#rrggbb`, curvas por canal) |
| Tamanho da imagem / Tamanho da tela | `image.resize` / `image.canvas_size` com largura e altura |
| Consulta de cores | `effect.color_lookup` com o caminho absoluto do `.cube` e a intensidade |

Não são gravados: pinceladas e seleções feitas à mão, transformações na tela, comandos que
não mudam o documento (zoom, vista), cancelamentos e a edição de uma camada de ajuste
existente. Os passos gravados podem ser reordenados, removidos ou editados em JSON. Fechar a
janela Ações encerra a gravação; executar fica desligado enquanto grava.

## Execução **[A]**

| Item | Regra |
| --- | --- |
| No documento | Executar (ou duplo clique na ação) roda os passos no documento ativo pela sessão de automação da própria janela; cada passo grava seu estado no histórico, como se fosse feito à mão |
| Erro | para no primeiro passo recusado e diz qual (“Passo 2 (effect.gaussian_blur): …”); os passos anteriores ficam e podem ser desfeitos |
| Transformação pendente | é resolvida antes (como ao salvar) |

## Lote **[A]**

Arquivo › Automatizar › Lote… (ou o botão Lote… da janela Ações):

| Item | Regra |
| --- | --- |
| Entrada | as imagens da pasta escolhida (sem subpastas): PNG, JPEG, BMP, TGA, TIFF, GIF, PSD/PSB, HDR e projetos `.opx` |
| Saída | pasta escolhida (criada se faltar); nome original + sufixo; formato “Mesmo do original” (o de entrada, se o OpenPix Studio grava; senão PNG) ou PNG, JPEG, TIFF, BMP, TGA, PSD (camadas) ou projeto `.opx` |
| Segurança | saída igual à entrada é recusada (os originais nunca são trocados); sufixo sem `\ / : * ? " < > |` |
| Motor | um motor à parte, criado para o lote e fechado no fim: o documento aberto na janela não muda e o histórico dele não recebe nada |
| Andamento | um arquivo por volta do laço de eventos, com barra de progresso e uma linha por arquivo (“Gravada: a.jpg → a-web.jpg” ou “Erro: b.png: passo 2 (…): …”); Parar interrompe entre dois arquivos |
| Fim | “12 de 12 imagens: 11 gravadas, 1 com erro.”, também na barra de status |

A mesma lógica (`ui/automation/batch.py`) atende `openpixstudio-cli batch`.

## Fronteira

| Peça | Papel |
| --- | --- |
| `ui/automation/batch.py` | arquivos de entrada, nome de saída, passo de gravação e `process(session, arquivo, passos, saída)`; usado pela CLI e pela janela |
| `ui/features/actions.py` | `ActionStore`, `Recorder`, `ActionsDialog`, `BatchDialog`, menus Arquivo › Automatizar › Ações… (Alt+F9) e Lote… |
| `ui/window.py` | `window.recorder`; `run()` avisa o gravador depois de um comando e do Tamanho da imagem/tela |
| `ui/dialogs/effects.py` | avisa o gravador quando o efeito é confirmado (não em camada de ajuste) |
| `ui/features/color_lookup.py` | avisa o gravador ao aplicar |
| Motor e ABI | sem mudança |

## Verificação

- `tests/test_qt_ui.py::test_actions_record_edit_run_and_persist`: grava Inverter (menu), Brilho/
  Contraste pelo diálogo e Tamanho da imagem; zoom não entra; desfaz tudo e Executar chega aos
  mesmos pixels; edição em JSON recusa comando desconhecido e aceita o válido; exportar e
  importar; `acoes.json` regravado e relido; arquivo quebrado não apaga nada.
- `tests/test_qt_ui.py::test_batch_dialog_processes_folder`: pasta com duas imagens, um arquivo
  danificado e um `.txt`; mesma pasta de saída recusada; duas gravadas com sufixo, uma com erro,
  resumo exato; de novo em JPEG; o documento da janela não muda.
- `tests/test_cli.py` (batch pela lógica comum).
- Capturas da janela Ações (normal, gravando e no tamanho mínimo de 640 × 380) e do Lote antes e
  depois de executar, nos temas grafite e branco.

## Limitações

- Não grava pinceladas, seleções à mão, transformações na tela nem caixas de diálogo de
  arquivo; esses passos podem ser escritos em JSON (`tool.stroke`, `select.rect`,
  `layer.transform`…).
- Sem passos condicionais, pausa para o usuário (“diálogo modal”) ou subpastas no lote.
- O lote roda na thread da interface, um arquivo por vez: imagens enormes deixam a janela
  ocupada durante cada arquivo.
