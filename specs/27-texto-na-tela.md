# 27 — Texto na tela

Leva 5, parte F, do mapa de lacunas. Escrever e editar camadas de texto direto sobre o
documento, na escala da vista, em vez de uma janela. A camada de texto continua a mesma da
ficha 15 (pixels desenhados pelo Qt + dados de origem em JSON); muda só o fluxo. Regras de
interface são decisão própria **[A]**.

## Modo Texto (T)

| Item | Regra **[A]** |
| --- | --- |
| Entrar e sair | T, o botão Texto da caixa de ferramentas ou Camada › Texto na tela. O botão fica marcado e a ferramenta do motor desmarcada (ela continua guardada). Sai com T de novo, escolhendo outra ferramenta (caixa, barra de opções ou tecla), começando uma transformação ou fechando o documento |
| Clique | sobre uma camada de texto visível e desbloqueada (de cima para baixo, pela caixa da camada): abre o texto dela; em outro lugar: texto novo começando no clique (o canto da camada fica `PADDING` px acima e à esquerda) |
| Campo | caixa transparente sobre a tela, com a fonte, o tamanho × zoom, o estilo, a cor e o alinhamento do texto; cresce com o conteúdo, sem quebra automática. A roda do mouse sobre o campo muda o zoom da vista e o campo acompanha |
| Texto antigo | ao abrir um texto existente, a tela mostra a composição sem aquela camada (`qx_composite_without`), para não aparecer duas vezes; o documento não muda |
| Barra | no rodapé da tela: fonte, tamanho (4–2000 px), negrito, itálico, alinhamento, cor; Aplicar e Cancelar enquanto um texto está aberto. Mudar algo na barra muda o texto aberto na hora. Em tela estreita (< 700 px) a fonte encolhe e Aplicar/Cancelar vão para uma segunda linha |
| Aplicar | Ctrl+Enter, Aplicar ou um clique fora do campo: um estado (“Inserir texto” ou “Editar texto”), a camada nova fica acima da ativa; a fonte usada vira o padrão do próximo texto (até fechar o programa). Texto vazio não grava nada |
| Cancelar | Esc ou Cancelar: descarta sem estado; o modo continua |
| Recusa | documento trocado, desfeito ou mudado por outro comando enquanto o texto está aberto: o campo fecha sem gravar |
| Janela | Camada › Texto em janela… mantém o diálogo antigo (texto novo no centro ou edição da camada ativa) |

## ABI

| Função | Regra |
| --- | --- |
| `qx_composite_without(i)` | composição do documento com a camada `i` oculta numa cópia; usa a vaga da prévia de transformação (as duas não convivem) e vale até a próxima prévia; `i < 0` ou inválido solta e devolve nulo |
| Python | `Engine.composite_without(i)` devolve os bytes RGBA (ou None) |

## Verificação

- `tests/test_qt_ui.py` (`test_text_on_canvas`): T marca a ação e mostra a barra; clique cria o
  campo; a barra muda o tamanho do texto aberto; Ctrl+Enter grava “Inserir texto” com a posição do
  clique e o acento; clicar no texto o reabre com a composição sem ele; Aplicar grava “Editar
  texto”; Esc descarta sem estado; texto vazio não grava; outra ferramenta sai do modo.
- Capturas `text-{grafite,branco}-{1280x800,800x500}.png` (campo aberto sobre um texto) e
  `text-before-*.png` (o mesmo texto aplicado) na área de artefatos: o campo cobre exatamente os
  pixels do texto aplicado.
- Limitação das capturas: o Qt sem tela (`offscreen`) só tem a Segoe UI comum; o negrito sintético
  some em tamanhos grandes. No Windows com a fonte instalada, o negrito vem da própria fonte.

## Ainda não

Texto de parágrafo (caixa com quebra), estilos de caractere por trecho, kerning e entrelinha,
OpenType, texto em caminho e texto deformado.
