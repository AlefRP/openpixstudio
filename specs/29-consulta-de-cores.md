# 29 — Consulta de cores (`.cube`)

Leva 6, parte B, do mapa de lacunas. Aplicar à camada ativa uma tabela de consulta de cores
(LUT) no formato `.cube`, o mesmo que câmeras, editores de vídeo e geradores de “looks”
exportam. Leitor próprio (`src/core/px_lut.c`), escrito a partir da especificação pública
“Cube LUT Specification” 1.0 da Adobe **[P]**. As escolhas de interface, os limites e o
modo de aplicar são decisão própria **[A]**.

## Arquivo **[P]**

| Item | Aceito |
| --- | --- |
| Tabela | `LUT_3D_SIZE` de 2 a 128 ou `LUT_1D_SIZE` de 2 a 65536; uma só por arquivo |
| Domínio | `DOMAIN_MIN`/`DOMAIN_MAX` (três números cada; padrão 0 e 1) e as formas antigas `LUT_3D_INPUT_RANGE`/`LUT_1D_INPUT_RANGE` (dois números) |
| Título | `TITLE "…"` (até 127 bytes); sem ele, a barra de status usa o nome do arquivo |
| Dados | três números por linha; na 3D o vermelho varia mais rápido, depois o verde, depois o azul |
| Números | decimais com ponto e expoente opcional (`1.0E-3`), lidos sem depender do idioma do sistema |
| Outros | linhas vazias e comentários `#` são ignorados; palavras-chave de outros programas também, como a especificação pede |

Recusado com mensagem que aponta a linha (“Linha 12: esperava três números.”), sem mudar
nada: dados antes do tamanho, tamanho fora da faixa ou não inteiro, tamanho repetido,
número inválido, vírgula decimal, valor infinito ou `nan`, entradas a mais ou a menos que o
tamanho declarado, domínio com máximo ≤ mínimo, arquivo vazio ou acima de 256 MB e memória
acima do orçamento (`px_budget_allows`).

## Aplicação **[A]**

| Item | Regra |
| --- | --- |
| Consulta | 3D: interpolação trilinear entre os oito vizinhos; 1D: linear por canal. Valores fora do domínio usam a borda da tabela |
| Pixels | RGB passam pela tabela em 0..1; o alfa não muda (pixels não premultiplicados) |
| Intensidade | 0 a 100 %: mistura entre a cor original e a da tabela |
| Seleção | o peso da seleção (inclusive a borda suave) multiplica a intensidade; fora dela nada muda |
| Camada | só camadas de pixels; camada bloqueada, texto, preenchimento, forma, ajuste e grupo recusam com mensagem |
| Histórico | um estado, “Consulta de cores”; desfazer volta os pixels exatos |
| Estado pendente | arraste, prévia de efeito ou Liquefazer aberto recusam com “Conclua a operação atual…” |

A consulta é destrutiva: o `.apx` não guarda a tabela. Uma camada de ajuste “Consulta de
cores” editável depois exigiria guardar a tabela no projeto e um tipo de ajuste novo no
registro de efeitos, que hoje só tem parâmetros numéricos; ficou para depois.

## Interface **[A]**

| Item | Regra |
| --- | --- |
| Menu | Imagem › Ajustes › Consulta de cores (.cube)…; ativo com camada de pixels |
| Fluxo | escolher o arquivo; o diálogo mostra o nome, “Tabela 3D, 33 × 33 × 33” ou “Tabela 1D, 1024 entradas”, a intensidade (0–100 %) e Prévia |
| Prévia | a composição com a tabela aplicada a uma cópia da camada é desenhada por cima da tela (60 ms depois do último movimento do controle); o documento não muda até Aplicar |
| Botões | Aplicar é o botão padrão (Enter); Cancelar ou Esc solta a tabela, apaga a prévia e não cria estado |
| Erro | arquivo inválido mostra a mensagem do motor com a linha e não abre o diálogo |
| Automação | `effect.color_lookup` com `path` (`.cube`, dentro das pastas autorizadas) e `amount` (0–100, padrão 100). Também em `run` e `batch` |

## Fronteira

| Peça | Papel |
| --- | --- |
| `src/core/px_lut.{h,c}` | `PxLut` (contagem de referências), `px_lut_parse`, `px_lut_identity`, `px_lut_sample`, `px_lut_apply_layer` |
| `src/io/px_io.c` | `px_lut_load`: lê o arquivo com limite de tamanho e orçamento |
| `src/editor` | `editor_lut_load`/`editor_lut_clear` (a tabela carregada fica no editor, uma por vez), `edit_color_lookup` |
| ABI | `qx_lut_load(path)` → lado da 3D, −entradas da 1D ou 0; `qx_lut_preview(amount)` → composição RGBA na vaga da prévia de transformação ou NULL; `qx_lut_apply(amount)`; `qx_lut_clear`. Sem mudança de versão |
| Qt | `ui/features/color_lookup.py` (`ColorLookupDialog`, ação e fluxo); `ui/native.py` confere a intensidade (finita, 0..1) antes da chamada |

## Verificação

- `tests/test_lut.c` (86 verificações): leitura de 3D e 1D com domínio, títulos e números em
  notação científica; 16 arquivos inválidos com a mensagem certa; trilinear numa tabela 17³
  de uma curva suave perto da curva exata; aplicação com intensidade, seleção suave,
  camada deslocada e alfa preservado; camada bloqueada recusa sem estado; carregar do disco,
  aplicar pelo editor, um estado no histórico e desfazer.
- `tests/test_qt_ui.py::test_color_lookup_preview_apply_and_cancel`: prévia na metade da
  intensidade, desligar a prévia, Aplicar como botão padrão, cancelar sem estado nem mudança;
  aplicar cria “Consulta de cores”, solta a tabela e desfazer volta os pixels.
- `tests/test_cli.py::test_color_lookup_command`: inverter dentro da seleção, intensidade de
  50 %, erro com a linha e extensão recusada sem estado novo.
- Capturas do diálogo e da janela com a prévia, temas grafite e branco, tabela 3D e 1D.

## Limitações

- Sem camada de ajuste editável (ver Aplicação) e sem exportar LUT a partir de ajustes.
- Outros formatos de tabela (`.3dl`, `.csp`, `.look`, ICC de dispositivo) não são lidos.
- A tabela é aplicada aos valores RGB como estão; não há conversão de espaço de cor (log,
  gama linear) antes da consulta, então tabelas feitas para material log de câmera precisam
  ser usadas na imagem log original.
