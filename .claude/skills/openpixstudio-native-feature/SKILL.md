---
name: openpixstudio-native-feature
description: Implementa ou revisa recursos do motor C11 do OpenPix Studio (pixels, efeitos, ferramentas, camadas, histórico, formato .opx) e a ABI usada pela interface Qt. Use para trabalho em src/core, src/editor, src/io ou src/bridge do OpenPix Studio.
---

# Recursos nativos do OpenPix Studio

Leia `AGENTS.md`, `docs/architecture.md` e a ficha de `especificacao/` do assunto.

## Onde cada coisa fica

| Mudança | Arquivos |
| --- | --- |
| Ajuste ou filtro | função + `PxEffectInfo` num `src/core/fx/fx_*.c`; valor em `PxEffectKind` (`px_effect.h`); linha na tabela de `px_effect.c`. Menus e diálogo saem do catálogo sozinhos. |
| Operação de documento | algoritmo em `src/core`; validação + histórico em `src/editor/edit_*.c`; adaptador curto em `src/bridge/bridge_*.c`; assinatura em `ui/native.py`. |
| Ferramenta de gesto | `src/editor/tools/tool_*.c` com `ToolOps`; linha em `tool_registry.c`; ID novo só no fim do enum. |
| Dado persistente | `.opx` versionado em `src/io/px_opx.c` (grave a versão mais antiga que representa o documento) + teste de ida e volta e de truncamento. |

## Regras

- RGBA8, alfa não pré-multiplicado, origem no canto superior esquerdo. Interpolação e
  desfoque em float pré-multiplicado (`fx_to_premultiplied`).
- Rasters, máscaras e `PxBlob` têm contagem de referências e cópia na escrita.
  Antes de escrever: `px_doc_prepare_layer_edit` / `px_doc_prepare_mask_edit`.
- Valide o tipo de camada antes de editar: grupos e ajustes não são pixels.
  O bloqueio efetivo inclui os ancestrais; não confira só `layer.locked`.
  Use os predicados do documento/editor e preserve os IDs entre snapshots.
- Máscara de camada tem sempre o tamanho do raster; toda função que muda o raster
  de tamanho muda a máscara junto (`px_layer_set_content`).
- No editor: (1) validar sem tocar em nada, (2) `editor_flush_pending`,
  (3) alterar, (4) `session_commit` — um estado por operação confirmada.
  Falha validada não altera documento nem histórico.
- Valores vindos da UI são hostis: finitos, limites, overflow de offset
  (`EDITOR_LAYER_OFFSET_LIMIT`). OpenMP só em laços de pixels independentes.

## Testes

Teste o comportamento: pixels/alfa exatos quando definidos, seleção, bloqueio,
offsets, desfazer/refazer, cancelamento, falha sem efeito e arquivo.
Núcleo puro: `tests/test_core_fx.c`; editor e `.opx`: `tests/test_layer_ops.c`.
Para grupos/ajustes, cubra ordem, visibilidade, opacidade, máscara, ciclos de pais,
cópia de subárvore e efeitos restritos ao grupo. Cache regional precisa considerar
ajustes que dependem da imagem inteira; pixels corretos no core não bastam se o
cache da ponte ficar desatualizado. Consulte a ficha de camadas estruturadas.

```powershell
. .\tools\workspace-paths.ps1
cmake --build $OpenPixStudioBuildDir; ctest --test-dir $OpenPixStudioBuildDir --output-on-failure
```

`knowledge-base/` é pesquisa isolada: nunca é entrada de código, build ou teste.
