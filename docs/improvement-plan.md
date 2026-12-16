# Plano de melhoria — parecer de engenharia de 09/12/2026

Parecer técnico do projeto inteiro (motor C, interface Qt/Python, ferramentas,
empacotamento, documentação e processo) e plano priorizado de melhoria. Este
documento é o registro durável da avaliação; o que já foi corrigido está em
[engineering-review.md](engineering-review.md).

## Método e limites

- Leitura integral de `src/`, `ui/`, `tools/`, `tests/`, `docs/`, `specs/`,
  `third_party/` e `.github/`, com duas auditorias independentes (motor C e
  interface/build/release) e conferência própria dos achados que mais pesam.
- Verificado por execução nesta data: `tools/check.ps1` completo (fronteiras,
  build com `-Werror`, 12 suítes nativas, 118 testes Python na época) e as
  mudanças de hoje (oráculo de composição, compositor por região, orçamento de
  memória, contrato de ABI, CI).
- **Não medido**: desempenho. Os gargalos da seção P2 são inferidos da leitura do
  código, não de medição — por isso o primeiro item de P2 é um banco de medição.
- **Não verificado**: comportamento do PySide6 para exceção não tratada em slot;
  cobertura em tempo de execução de 11 wrappers da ABI sem referência estática
  em testes; o ramo POSIX do orçamento de memória (só o Windows compila aqui);
  primeira execução do CI no repositório remoto.

## Veredito

O projeto é **arquitetado como produto maduro e testado com cuidado**; o que
falta é o último quilômetro — desempenho medido, observabilidade em tempo de
execução e disciplina de release — mais um punhado de lacunas de fronteira que
a auditoria de hoje expôs e que estão em correção.

| Área | Nota | Base da nota |
| --- | --- | --- |
| Arquitetura e fronteiras | A− | Camadas verificáveis por ferramenta (`tools/check_architecture.py`, com teste que prova a detecção), ABI opaca, menus gerados pelo catálogo do motor, registro de ações com chave estável. Falta uma fonte única para as assinaturas da ABI. |
| Especificações e proveniência | A | Fichas com marcadores [P]/[A]/[E], processo clean-room registrado, documentação consistente com o código (verificado). |
| Testes e corretude | A− | 137 funções de teste em C (12 suítes), 150 métodos Python, oráculo de composição, contrato de ABI, entradas hostis, instalador com integração Windows falsa. Lacunas: 11 wrappers da ABI sem referência direta; `edit_ops.c` com 15 de 41 símbolos públicos referenciados. |
| Memória e concorrência | A− | Contagem de referências com cópia na escrita, 69 sítios OpenMP inspecionados sem toque em refcount, padrão validar→mutar→commit com rollback. Invariantes por convenção, não impostas; alguns testes de NULL mortos após `px_malloc`. |
| Fronteira de arquivo e segurança | B+ | Leitor `.apx` blindado contra arquivo hostil, recusa pelo cabeçalho antes de decodificar, gravação atômica, orçamento de memória. Lacunas encontradas hoje: TIFF sem orçamento, caminho sem cabeçalho legível, temporário fixo `.tmp`. |
| Performance interativa | C+ | Composição por região com halo e cache por região suja (entregues hoje). Cinco pontos quentes identificados por leitura, nenhum medido; carimbagem do pincel serial; canvas copia o quadro inteiro. |
| Observabilidade e resiliência | C | Sem `sys.excepthook` nem registro de falhas; DLL ausente vira traceback cru no app empacotado; filtros de exceção estreitos derrubam os servidores de automação. |
| Build, CI e reprodutibilidade | B− | CMake com `-Werror`, produtos gerados fora da árvore, terceiros em C fixados por SHA-256, workflow de CI novo. Python sem hash/lockfile, empacotamento fora do CI, sem job Linux, ramo POSIX não exercitado. |
| Distribuição e conformidade | C+ | Instalador com escopos, elevação, zip-slip e 23 testes. Executáveis sem assinatura (SmartScreen), sem metadado de versão, avisos de licença a revisar. |
| Automação e controle | A− | Canal restrito a localhost, token de 256 bits, `hmac.compare_digest`, teto de clientes, gate de ocupação, sandbox de caminhos, limites de linha/lote/prévia. Falta resiliência a defeito interno (ver P1-3). |
| Processo e versionamento | B+ | Histórico granular, `AGENTS.md` com regras executáveis, revisão de engenharia honesta e datada. Sem revisão por pull request, `CHANGELOG` nem tags de release. |
| Documentação | A− | Coerente com o código, exceto o roadmap (seções duplicadas e estados contraditórios). |

## Princípios a preservar (e o que não fazer)

Decisões que estão corretas para este produto e devem ser protegidas de
"modernização" oportunista:

1. **Monólito modular C11 + Qt Widgets/PySide6.** Núcleo nativo sem coletor de
   lixo no caminho do pixel; interface de alto nível para iteração rápida; um
   processo, um build. Não reescrever o núcleo em C++ ou Rust, não separar em
   processos/serviços, não migrar para QML.
2. **Fronteiras executáveis.** A regra de camadas é verificada por código e
   testada; qualquer módulo novo declara seu nível.
3. **ABI opaca e contrato escrito.** Ponteiros devolvidos pertencem ao motor e
   valem até a próxima chamada; a UI copia antes de reutilizar.
4. **Catálogo do motor como fonte de menus e diálogos.** Novo efeito no C
   aparece na interface sem tocar no Qt. As opções de ferramenta seguem o mesmo
   caminho: `src/editor/editor_settings.c` é a tabela única que a ponte, o estado
   e a barra de opções leem.
5. **Um gesto, um estado no histórico.** Cancelar restaura a origem.
6. **Especificação antes do código, com proveniência.** Nada de pseudocódigo de
   terceiros; cada regra marcada como pública, decisão própria ou fato observado.
7. **Posse na thread da UI; OpenMP só em pixels independentes.** Contadores não
   atômicos são uma decisão, não um esquecimento.

Regras de desenho que a auditoria de hoje mostrou valerem a pena:

- **Invariante por convenção vira invariante verificável.** A exclusividade da
  cópia na escrita e a imutabilidade dos estados do histórico dependem de quem
  chama; um teste que muta, desfaz e compara bytes do snapshot vale mais que
  qualquer comentário.
- **Toda política afirmada em comentário precisa de um teste que falhe se ela for
  violada.** O orçamento de memória estava documentado em `px_base.h` e
  verificado em três pontos de entrada, mas não no TIFF: faltava um teste de
  tabela que percorresse todos os pontos de entrada.
- **Caminho de erro inalcançável é mentira.** `if (!p)` logo após `px_malloc`
  (que aborta) nunca dispara; a mensagem que o acompanha engana quem lê.
- **Fronteira é uma tabela.** Enumerar os pontos de entrada e exigir o mesmo
  comportamento de cada um é o que transforma "costume" em garantia.
- **Medir antes de otimizar.** Os cinco pontos quentes de hoje são hipótese.
- **Crescimento da interface por registro, não por ramo.** Fluxo que precisa de
  mais que um diálogo e uma chamada sai de `Window.run` e vira módulo em
  `ui/features/`.

## Plano priorizado

Esforço: **P** (até 2 h), **M** (meio dia), **G** (1–3 dias). Cada item vira um
commit isolado com o teste que o prova.

### P0 — lacunas de fronteira encontradas hoje (resolvidas em 09/12/2026)

| ID | Item | Evidência | Proposta | Esforço |
| --- | --- | --- | --- | --- |
| P0-1 | TIFF carrega sem conferir o orçamento; o teste de NULL após `px_malloc` é inalcançável | `src/io/px_tiff.c:422-428`; política em `src/core/px_base.h:96` | Conferir `px_budget_allows(strip + rgba)` antes de alocar e falhar com erro limpo | P |
| P0-2 | Formato cujo cabeçalho `stbi_info` não lê passa pela conferência de orçamento com `w=h=0` e aloca sem limite | `src/io/px_image.c:16-36` | Conferir o orçamento também depois do `stbi_load`, antes de criar o raster | P |
| P0-3 | Temporário fixo `<caminho>.tmp` na gravação atômica: dois salvamentos concorrentes colidem e um `.tmp` do usuário é sobrescrito | `src/io/px_file.c:75-85` | Nome único por processo e chamada (`<caminho>-<pid>-<n>.tmp`), mantendo o sufixo e o `.gitignore` | P |
| P0-4 | Política sem teste de tabela | `px_apx.c`, `px_image.c`, `px_tiff.c`, `px_file.c` | Teste que percorre todos os pontos de entrada de arquivo com `px_memory_budget_set(1)` e exige recusa limpa | M |

Entregue além dos itens: `px_zlib_inflate` com tamanho esperado passou a usar buffer
fixo (um fluxo que descomprime além do esperado falha em vez de alocar sem limite —
defesa contra bomba de compressão), `px_png_decode` confere decodificação e cópia,
`px_read_file` confere o orçamento antes de carregar o arquivo inteiro e
`STBI_MAX_DIMENSIONS` ficou igual a `PX_MAX_DIM`, de modo que a decodificação
recusa na origem o formato cujo cabeçalho `stbi_info` não lê. O teste de NULL
inalcançável de `px_tiff.c` foi removido (P3-3 parcialmente resolvido).

### P1 — alto valor, baixo risco

| ID | Item | Evidência | Proposta | Esforço |
| --- | --- | --- | --- | --- |
| P1-1 | `Engine.call` aceita nome não vinculado em `_SIGNATURES`: o ctypes converte com o padrão (`float` vira `double`) e corrompe a chamada em silêncio | `ui/native.py:313-317` | Exigir nome vinculado; erro claro do lado Python *(resolvido até 10/12/2026: `Engine.call` recusa nome sem assinatura com `AttributeError` e também chamada depois de `close()`.)* | P |
| P1-2 | Falha ao carregar a DLL vira traceback cru; app empacotado não mostra nada | `ui/main.py:42`, `ui/native.py:293-303` | Mensagem amigável e `sys.excepthook` com registro em arquivo na pasta de dados *(resolvido até 10/12/2026: `ui/crashlog.py` troca `sys.excepthook`/`threading.excepthook`, grava em `paths.log_dir()` com teto por arquivo e por dia e avisa a interface uma vez por intervalo; `tests/test_crashlog.py`.)* | M |
| P1-3 | Defeito interno (`TypeError`, `KeyError`, `AttributeError`) encerra o servidor de automação no meio da conversa | `ui/automation/protocol.py:132-134,289-294`, `ui/features/control.py:159-205` | Capturar `Exception` na fronteira do protocolo, registrar e responder erro, mantendo o servidor de pé *(resolvido até 10/12/2026: `serve` responde erro, `mcp` responde `isError`/-32603, o detalhe vai para o registro e a conexão segue; `tests/test_server_resilience.py`.)* | M |
| P1-4 | Cópia na escrita e imutabilidade do histórico dependem de convenção | `src/core/px_raster.h:26-35`, `src/editor/session.c:65-82` | Teste de imutabilidade (mutar, desfazer, comparar bytes do snapshot) e asserção em build de depuração *(resolvido até 10/12/2026: `tests/test_history_integrity.c` percorre ferramentas, efeitos e comandos e confere por impressão digital que estados guardados não mudam e que desfazer/refazer são exatos.)* | M |
| P1-5 | Forma do JSON de estado não é testada; a comparação byte a byte foi feita uma vez, à mão | `src/bridge/bridge_state.c` | Teste dourado do estado (documento, camadas, seleção, grupo, prévia, zoom) que falhe se um campo mudar de nome ou tipo *(resolvido até 10/12/2026: `tests/test_state_shape.py` compara caminho e tipo de cada campo de `qx_state`/`qx_catalog` com `tests/golden/state-shape.txt`.)* | M |
| P1-6 | Dependências Python fixadas por versão, sem hash nem lockfile; contraste com o C fixado por SHA-256 | `ui/requirements.txt`, `tools/setup-ui.ps1:12`, `third_party/README.md:16-24` | Lockfile com hashes (`--require-hashes`) e cache de pip no CI *(resolvido até 10/12/2026: `tools/lock_requirements.py` gera os requisitos com SHA-256; `setup-ui.ps1` e `package-ui.ps1` instalam com `--require-hashes`; `tests/test_requirements_lock.py`.)* | M |
| P1-7 | Roadmap com duas seções "Versão 0.4" e estados contraditórios (itens ⬜ em 0.5 e ✅ em 0.9) | `specs/10-roadmap.md:42,110,61-62,104-107` | Consolidar seções e reconciliar estados *(resolvido: uma seção por versão, sobras só na linha original.)* | P |

### P2 — desempenho (medir primeiro)

| ID | Item | Evidência | Proposta | Esforço |
| --- | --- | --- | --- | --- |
| P2-0 | Nenhum número de desempenho | — | Banco de medição isolado (sem Qt) para os cinco pontos abaixo, com documentos sintéticos de 2k, 4k e 8k | *(resolvido em 10/12/2026: `tests/bench_engine.c` + `tools/bench.ps1`, JSON em `artifacts/bench/`. Medianas de 5 repetições nesta máquina, 2k / 4k / 8k: prévia de desfoque gaussiano por passo do controle 56 / 275 / 1146 ms (efeito na camada inteira = 87–90 %); prévia de transformação 26 / 97 / 397 ms por quadro; cópia do quadro inteiro 0,7 / 3,1 / 15 ms contra 0,2 ms de recomposição de um carimbo; seleção rápida 1,1 / 1,3 / 2,2 ms por movimento; `qx_state` 0,06–2,9 ms; traço de pincel 0,1 / 0,25 / 0,7 ms por movimento. Ordem que os números pedem: P2-1, P2-2, P2-6; P2-3, P2-4 e P2-5 não são gargalo hoje.)* M |
| P2-1 | Prévia de efeito reaplica o efeito à camada inteira a cada mudança de parâmetro e invalida tudo | `src/editor/preview.c:25-37,57-63` | Aplicar só a caixa que a prévia precisa e limitar a invalidação; ou aplicar em miniatura enquanto o controle é arrastado *(resolvido em 11/12/2026, 0.22: efeitos de alcance finito em blocos de 512 px, só camada ∩ seleção, cada bloco sujando só a sua área; fatias de 30 ms com a vista primeiro (`qx_effect_step`); sem fatias, os blocos rodam em paralelo entre si. Desfoque gaussiano, 2k / 4k / 8k: 1ª imagem 37 / 35 / 35 ms (antes 56 / 275 / 1146 por passo); tudo de uma vez 35 / 118 / 472 ms. Resultado igual ao da camada inteira, salvo até 2 níveis de arredondamento em pixels semitransparentes de desfoques; o mesmo em fatias ou de uma vez — `tests/test_preview_tiles.c`.)* | G |
| P2-2 | Prévia de transformação tira snapshot do documento inteiro e compõe tudo a cada quadro | `src/editor/edit_transform.c:69-80,164-175` | Compor apenas os limites da camada transformada *(resolvido em 11/12/2026, 0.22: moldura reaproveitada (`EditPreviewFrame`), cada quadro refaz só camada ∪ destino ∪ quadro anterior, mais o halo; `qx_transform_preview_area` e a interface copia só isso. Objeto de 1/8 do lado: 1,2 / 3,0 / 9,3 ms por quadro contra 9,5 / 31 / 124 compondo tudo. Camada do tamanho do documento: sem ganho (373 ms em 8k), o custo é reamostrar a camada inteira — fica para uma prévia em resolução de tela.)* | G |
| P2-3 | Seleção rápida cresce sementes no documento inteiro a cada movimento do ponteiro | `src/editor/tools/tool_quick_select.c:35-55`, `src/core/px_select.c:171` | Restringir à vizinhança do ponteiro ou limitar a frequência | M |
| P2-4 | `qx_state` reconstrói o JSON completo a cada consulta; automação que consulta muito gasta CPU e alocação | `src/bridge/bridge_state.c:374-410` | Cache por versão da sessão ou estado parcial | M |
| P2-5 | Carimbagem do pincel é serial (nenhum OpenMP em `px_paint.c`) | `src/core/px_paint.c:662-708` | Paralelizar por dab ou por linha dentro do dab, com escritas disjuntas e sem tocar refcount | G |
| P2-6 | Canvas copia o quadro inteiro a cada versão, embora o motor recomponha só a região suja | `ui/components/canvas.py:52-65`; `src/bridge/bridge.c:418-442` | Expor a área suja na ABI e copiar só ela (projeto já registrado em `engineering-review.md`) *(resolvido em 11/12/2026, 0.22: `qx_pixels_since` numera as recomposições e o canvas copia só a união das áreas desde a última cópia (antes 16 ms por quadro em 8k). De quebra: com grupos/ajustes a área suja cresce só pelo halo (`px_composite_halo`) em vez de virar o documento inteiro, e área vazia (soltar um traço, mover sem carimbo) não recompõe mais o documento.)* | M |

### P3 — estrutura, manutenção e release

| ID | Item | Evidência | Proposta | Esforço |
| --- | --- | --- | --- | --- |
| P3-1 | `ui/automation/session.py` com ~1.200 linhas físicas é o maior ponto de colisão de mudanças | contagem física | Separar por família de comando, mantendo o registro de ids estáveis. *(resolvido em 09/12/2026: o catálogo foi para `ui/automation/commands/`, um módulo por família; `session.py` ficou com 405 linhas e os 144 comandos conferidos idênticos antes e depois.)* | M |
| P3-2 | Estilo compactado em `src/editor/preview.c` e `tests/test_structure.c`; números mágicos repetidos (épsilon de zoom, raio de overlay, `CLOSE_DISTANCE`); `SeedStack` e Sobel duplicados | `src/editor/preview.c:14-15,28-30,70-73,94-113`, `src/editor/view.c:25,31`, `src/core/px_fill.c:17-22`, `src/core/px_select.c:44-49` | Reformatar em commit isolado; nomear constantes; avaliar helper comum | P |
| P3-3 | Testes de NULL mortos após `px_malloc` | `src/editor/edit_selection.c:175-178`, `src/io/px_tiff.c:423-428` | Remover ou comentar como defensivo | P |
| P3-4 | 11 wrappers da ABI sem referência direta em testes; `edit_ops.c` com 15 de 41 símbolos públicos referenciados | `ui/native.py` (tabela de assinaturas) × `tests/` | Testes de contrato para os wrappers e para as operações de `edit_ops` | M |
| P3-5 | Executáveis sem assinatura e sem metadado de versão; avisos de licença a revisar; sem job Linux no CI | `tools/alphapix.spec`, `docs/architecture.md:265-266`, `.github/workflows/ci.yml` | Assinatura de código, versão nos EXEs, revisão de conformidade LGPL/PySide6, job Linux para o ramo POSIX | G |
| P3-6 | Sem `CHANGELOG`, tags de release, revisão por pull request nem proteção de branch | — | Adotar os três; releases com tag e notas | P |

## Cadência sugerida

1. **Hoje**: P0 (em execução), cada item com teste.
2. **Próximas duas semanas**: P1 em ordem de risco crescente (P1-1, P1-7, P1-4, P1-5, P1-2, P1-3, P1-6).
3. **Depois**: P2-0 e só então os itens de desempenho que o banco mostrar valerem a pena.
4. **Oportunista**: P3, um item por vez, sempre em commit isolado.

Definição de pronto: o item tem teste que falha sem a mudança, `tools/check.ps1`
verde e uma linha nesta tabela ou em `engineering-review.md` registrando o que
foi feito.
