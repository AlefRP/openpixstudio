# Alpha Pix — marca e remoção do frontend antigo

Revisão de 13/11/2026. O nome exibido é Alpha Pix. Em 16/11/2026 o código também
adotou `alphapix` (antes `photox`); `.phx` e QSettings PhotoX/Studio são lidos para
migração.

## Mudanças

- Alfa vermelho redesenhado em SVG a partir da referência fornecida, com fundo
  e miolo transparentes; variante de 16–32 px e PNG/ICO gerados externamente.
- Seleção de controles com vermelho translúcido nos dois temas, preservada no hover.
- Qt como único frontend; retirados `src/gui`, `src/app`, `src/platform`, GLFW,
  Nuklear, atlas C, seu gerador e cópias de SVG usadas exclusivamente por ele.
- Retirado o serializador INI exclusivo do app antigo; QSettings continua ativo.
- Retirados `px_adjust.c` e `px_filter.c`: já não pertenciam ao CMake, usavam a
  estrutura antiga de efeitos e foram substituídos por `src/core/fx`.
- Retiradas funções sem consumidores e metadados de cursor/agrupamento exclusivos
  do frontend antigo. Preservados IDs de ferramentas/comandos e ABI qx versão 2.
- Atalhos [ / ] integrados ao caminho de teclado usado pelo Qt antes de retirar
  o antigo callback de caracteres; teste cobre tamanho, bloqueio modal e histórico.
- `ui` convertido em pacote com imports qualificados; canvas, cores, curvas e
  controles em `components`, diálogos em `dialogs`, fluxos em `features`.
- Miniaturas usam a cópia de buffer centralizada em `ui/native.py`.

## Evidência

- Conferência de CMake, imports, referências de símbolos e consumidores antes
  das retiradas. Os 61 arquivos C restantes em `src` pertencem ao build.
- Build Release com ALPHAPIX_WERROR=ON; seis suítes CTest aprovadas.
- Dez testes de integração Qt/nativo aprovados: pintura, undo/redo, camadas,
  projetos UTF-8, efeitos, máscaras, seleção, texto, layout e atalhos do pincel.
- Ruff F sem erros. Callbacks Qt e argumentos recebidos dos sinais não foram
  removidos só por aparecerem como não usados na análise estática.
- Capturas de widgets Qt nos temas grafite/branco, 640×480, 800×500 e 1440×900,
  escalas 100%, 150% e 200%, tela inicial, documento, criação e curvas.
- Clique real via QTest confirmou troca de ferramenta, bloqueio de camada e
  vermelho da seleção sob hover. Canal alfa do logo verificado nos tamanhos
  16, 20, 24, 32, 64 e 128 px.
- Pacote AlphaPix.exe gerado e iniciado fora da pasta do projeto, com saída 0;
  launcher por módulo também gerou sua captura com sucesso.

Capturas, pacote e cópias de segurança ficam na área externa resolvida por
`tools/workspace-paths.ps1`: `artifacts/visual-review`, `desktop/AlphaPix`,
`artifacts/before-alpha-pix` e `artifacts/retired-legacy`. Os módulos retirados
ficam arquivados fora da árvore fonte. `knowledge-base` não foi alterada.

A verificação visual usou o backend offscreen do Qt no Windows; não é uma
validação universal de monitores ou sistemas operacionais. A análise de referências
não promete detectar todo código morto possível. Consulte o mapa atual em
[architecture.md](architecture.md).
