---
name: openpixstudio-ui-design
description: Projeta, implementa e verifica visualmente a interface Qt do OpenPix Studio (barra de título integrada, painéis, temas Tinta e Papel, marca OpenPix Studio). Use para trabalho em ui/ do OpenPix Studio.
---

# Interface e qualidade visual do OpenPix Studio

Leia `AGENTS.md`, `docs/architecture.md` e `especificacao/11-refinamento-visual.md`.
Organização familiar a editores de imagem (o PhotoCraft guia os fluxos),
identidade própria: temas Tinta (escuro) e Papel (claro) em neutros de grafite,
violeta da marca só em ação e estado.

- Apresentação em `ui/components` (sinais de intenção), fluxos em `ui/features`
  (`window.add_action(menu, chave, rótulo, callback, shortcut=, enabled=)`),
  coordenação em `ui/window.py`. Processamento de imagem fica no C.
- Cores só pelos tokens de `ui/themes.py`; nada de hex solto num widget.
- Barra de título integrada (`ui/components/title_bar.py`): marca, menus, nome do
  documento e botões da janela numa faixa só. Mover/redimensionar usam as operações
  nativas (`startSystemMove`/`startSystemResize`). No macOS fica a moldura do sistema.
- Ajustes e filtros: menus e diálogos vêm de `Engine.catalog()`. Não escreva
  diálogos por efeito; descreva os parâmetros no C.
- Abas de painel: rótulo em caixa alta, a ativa em cor forte, sem sublinhado (design system). Abas de documento:
  linha superior no violeta. Painéis densos, sem cartões grandes.
- A marca é um O feito de pixels, aberto no canto superior direito, onde ficam os três
  subpixels de uma tela (R/G/B). Três desenhos: `assets/brand-16.svg` até 24 px (traço
  contínuo), `assets/brand-small.svg` até 48 px (a grade) e `assets/brand.svg` acima
  disso (a grade com os subpixels); os limites estão em `ui/brand.py`, com o nome
  exibido. Confira 16, 24 e 32 px. PNG/ICO são gerados por `tools/gen_app_icon.py`
  fora da árvore.

## Verificação

Testes Qt (`tests/test_qt_ui.py`, com `timeout` — um diálogo modal preso trava o
processo) e capturas reais: os dois temas, documento aberto, janela pequena
(640×480, 800×500) e diálogo. Gere as capturas com `QT_QPA_PLATFORM=offscreen` em
`$OpenPixStudioArtifactsDir`. Olhe as imagens: geometria certa não prova aparência boa.

## Fluxos com estado temporário

- Transformação visual apresenta alças em coordenadas lógicas e solicita prévia
  ao C. Não reamostre pixels com Python nem grave estados durante o arraste.
- Mantenha Aplicar/Cancelar acessíveis no menor canvas suportado. Mudança de
  documento/camada ou undo invalida a prévia; salvar deve resolver a operação
  pendente explicitamente. Confira Enter, Esc, foco e zoom.
- Grupos usam identidade persistente para hierarquia/recolhimento. Índices mudam
  ao reordenar; sinais não devem reter QListWidgetItem após reconstruir a lista.
- Ajustes editáveis usam o catálogo e o diálogo de efeito existente. Duplo clique
  reabre parâmetros; cancelar restaura o snapshot e não cria histórico.
