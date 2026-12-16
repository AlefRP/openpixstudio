# Revisão de engenharia — 16/11/2026

Revisão do projeto inteiro depois da mudança de nome para Alpha Pix: leitura das
fronteiras (formato de arquivo, ponte C, `ui/native.py`, coordenador Qt), análise
estática e testes escritos para reproduzir cada defeito antes da correção.

## Método e evidência

- GCC 13.2 com `-Wall -Wextra -Wshadow -Wformat=2 -Wnull-dereference` em todo `src/`:
  sem avisos. `-Wconversion`/`-Wdouble-promotion`: só conversões int→float de
  coordenadas, revisadas e sem efeito. `gcc -fanalyzer` nos módulos de fronteira: sem achados.
- pyflakes em `ui/`, `tests/` e `tools/`: sem nomes indefinidos.
- O JSON de estado e de catálogo da ponte foi comparado byte a byte, antes e depois da
  reescrita, num roteiro de 11 estados (documento, camadas, seleção, grupo, prévia de
  efeito, zoom): idêntico.
- `tools/check.ps1`: fronteiras, build com `-Werror`, 6 suítes CTest e 31 testes Python.

Não foram usados sanitizers (o GCC do MinGW não oferece ASan/UBSan) nem fuzzing
contínuo do leitor `.apx`; os testes de truncamento e de valores hostis cobrem os
casos conhecidos, não todos os possíveis.

## Defeitos corrigidos

| Defeito | Como aparecia | Correção | Teste |
| --- | --- | --- | --- |
| JSON de estado com bytes que não são UTF-8 | Um nome de camada inválido (projeto corrompido) fazia `Engine.state()` lançar exceção: a janela parava de atualizar | `quoted()` valida UTF-8 e troca bytes inválidos por U+FFFD | `test_native_boundary.py` |
| `nan`/`inf` no JSON e em valores guardados | NaN vindo da ABI passava por `px_clampf`, era gravado como opacidade e tornava o projeto salvo ilegível | Clamps devolvem o limite inferior para NaN; a ponte ignora números não finitos; `number()` nunca emite `nan` | `test_core.c`, `test_native_boundary.py` |
| Gravação do projeto direto no destino | Disco cheio ou falha no meio destruía o arquivo anterior | `px_write_file_atomic`: temporário + troca numa operação | `test_io.c`, `test_native_boundary.py` |
| Posição de camada sem limite no arquivo e ao mover | `x + largura` podia estourar `int` na composição; o limite só existia em inserir/transformar | `PX_LAYER_OFFSET_LIMIT` no núcleo; leitura, mover, arrastar e redimensionar tela usam `px_layer_offset_clamp` | `test_core.c`, `test_io.c` |
| Dimensões conferidas depois de decodificar | Um PNG enorme era alocado inteiro antes de ser recusado | `stbi_info*` confere o cabeçalho antes de alocar | `test_io.c` |
| Caminho maior que `Session.path` | Era truncado em silêncio: "Salvar" gravaria em outro arquivo | Abrir/salvar/exportar recusam com mensagem | `test_editor.c`, `test_native_boundary.py` |
| Buffer de texto sem tamanho na ABI | Um buffer menor que largura × altura × 4 seria lido além do fim | `Engine.put_text_layer` confere o tamanho | `test_native_boundary.py` |
| Origem de camada de texto ilegível | JSON inválido no arquivo derrubava "editar texto" | `layer_source` devolve `None` | `test_native_boundary.py` |
| `setup-ui.ps1` com outro ambiente virtual ativo | `python -m venv` falhava com acesso negado | Usa o interpretador base (`sys._base_executable`) | execução real |

## Estrutura

- A lógica de salvar/exportar saiu da ponte (`qx_save`) para o editor
  (`editor_save_path`, `editor_export_path`): a ponte só adapta chamadas.
- `bridge.c` e `bridge_state.c` foram reescritos em funções pequenas e formatadas,
  com uma única macro de exportação e a versão da ABI num só lugar.
- `tools/check_architecture.py` passou a verificar também as camadas do Python e a
  exclusividade de `ui/native.py` sobre a biblioteca; `tests/test_architecture.py`
  prova que cada regra detecta a violação correspondente.
- Removidos de `ui/window.py` três métodos sem chamadores (`select_layer`,
  `visibility_changed`, `rename_layer`), substituídos pelos sinais de `StudioDock`.
- `px_document.c` tinha todas as linhas duplicadas por uma conversão de fim de linha
  (1107 linhas para 598 reais); 60 arquivos misturavam CRLF e LF. Tudo normalizado
  para LF, como já pedia o `.editorconfig`, e fixado em `.gitattributes`.
- README, arquitetura, ficha 09 e roadmap descreviam grupos, camadas de ajuste e o
  `.apx` versão 3 como inexistentes; foram alinhados ao código e aos testes.

## Pendências recomendadas

1. **Controle de versão.** O projeto não é um repositório git: não há histórico, revisão
   por diff nem como desfazer uma mudança ruim. É a pendência mais importante.
   *(atualizado 09/12/2026: há repositório git com histórico granular e workflow de CI em
   `.github/workflows/ci.yml` chamando `tools/check.ps1`; falta validar o CI no primeiro
   push para um repo remoto.)*
2. **Formatação do C.** Não há `clang-format` instalado; trechos de `px_document.c`
   (hierarquia), `px_composite.c` e `px_apx.c` (versão 3) seguem compactados, fora do
   `.clang-format` do projeto. Reformatar é mecânico, mas deve ser um commit isolado.
   *(atualizado 09/12/2026: `px_document.c` e `px_apx.c` reformatados em commit isolado;
   `px_composite.c` foi reescrito junto com a composição por região.)*
3. **Composição com grupos.** `px_composite_region` recompõe o documento inteiro quando
   há grupos ou ajustes, até para amostrar um pixel (conta-gotas, varinha). Em
   documentos grandes isso pesa a cada movimento do pincel.
   *(resolvido em 09/12/2026: a recursão do compositor passou a ser parametrizada pela
   região, com halo igual à soma dos alcances dos ajustes espaciais
   (`px_effect_reach`); ajustes não locais/ancorados caem no caminho completo, que
   preserva a semântica antiga. O contrato "região == recorte da composição completa"
   está travado pelo oráculo em `tests/test_composition.c`, com prova de sensibilidade
   por mutação.)*
4. **Cópia do quadro no canvas.** `Canvas.sync` copia a imagem composta inteira a cada
   versão, embora o motor só recomponha a região alterada. Evitar a cópia exige manter
   o contrato de vida do buffer descrito em `architecture.md`.
   *(especificado em 09/12/2026, aguardando os arquivos: `qx_pixels` já calcula o
   retângulo sujo internamente (`session_take_dirty(s, &area, &all)`); o plano é expor
   essa área na ABI (ex.: campo `"recompose"` no estado ou retorno junto de `qx_pixels`,
   com versão da ABI) e fazer `Canvas.sync` copiar só as linhas/retângulo alterado para
   o `QImage` persistente, mantendo a cópia antes de qualquer outra chamada `qx_*`.
   Arquivos envolvidos: `src/bridge/bridge_state.c`, `ui/native.py`, `ui/components/canvas.py`.)*
   *(resolvido em 11/12/2026, ABI 11: `qx_pixels_since(&quadro, rect)` numera cada
   recomposição e devolve a união das áreas refeitas desde o quadro que o canvas copiou
   (tudo se for outro documento, outro tamanho ou mais de 16 quadros atrás); `Canvas.sync`
   pinta só esse retângulo na cópia própria. A cópia continua existindo — o contrato de
   vida do buffer não mudou.)*
5. **Falta de memória.** `px_malloc` encerra o processo. Transformar e inserir já
   devolvem erro; abrir um projeto muito grande ainda pode abortar em vez de recusar.
   *(resolvido em 09/12/2026 na fronteira: `px_memory_budget`/`px_budget_allows`
   (`src/io/px_file.c`) conferem o orçamento — 3/4 da RAM física, piso de 256 MiB —
   antes de alocar rasters e máscaras na leitura de `.apx`, de decodificar imagem e
   de codificar exportação; o excesso falha pelo caminho de "arquivo inválido", sem
   documento pela metade. `px_malloc` continua abortando de propósito, agora com a
   política documentada em `px_base.h`. O ramo POSIX do orçamento ainda não foi
   exercitado — só o Windows compila aqui.)*
6. **`.venv-ui/` na raiz.** É um ambiente antigo dentro da árvore fonte, contra a regra
   de manter produtos gerados na área externa; pode ser apagado.
