# 08 — Interface Qt do OpenPix Studio

## Organização [A]

Qt 6/PySide6 é o único frontend. `ui/window.py` coordena sinais e operações do
motor; `ui/components` apresenta controles; `ui/dialogs` organiza os diálogos;
`ui/features` registra fluxos desktop. Processamento de imagem fica em C11.

A janela reúne barra de título e menus, opções contextuais, ferramentas à esquerda,
documentos em abas, canvas com réguas, estúdio à direita e barra de status.
O estúdio é destacável e redimensionável; suas abas agrupam cores, amostras,
ajustes, camadas e histórico. Ferramentas alternam entre uma e duas colunas
conforme a altura. Controles excedentes usam o menu de expansão.

## Apresentação do canvas [A]

Documento, xadrez, réguas, grade, seleção e overlays são desenhados com QPainter pelo
mesmo código (`CanvasBase` em `ui/components/canvas.py`). A variante `CanvasGL`
(`ui/components/canvas_gl.py`) herda `QOpenGLWidget` e usa o mesmo `paint_canvas` na
GPU quando há contexto OpenGL 2.0 ou superior. Na GPU, imagens com mais de 4096 px
por lado são desenhadas em blocos de 4096 px (com 1 px de folga na redução) para
não exceder a textura máxima; o documento pode ter até `PX_MAX_DIM` (20000) por lado. Sem contexto (plataformas
offscreen/minimal) ou com `OPENPIXSTUDIO_CANVAS=software` (também `cpu`, `off`, `0`,
`false`), `make_canvas` devolve o `Canvas` em `QWidget` com o mesmo resultado. É só
apresentação: o motor C, a ABI e os pixels continuam no mesmo caminho.

## Identidade e temas [A]

Nome exibido: **OpenPix Studio**. A marca é um O feito de pixels, aberto no canto
superior direito, onde ficam os três subpixels de uma tela (vermelho, verde e azul),
sem fundo, em `assets/brand.svg`; `brand-small.svg` adapta o rastro para 16–32 px.
PNG/ICO são gerados fora das fontes por `tools/gen_app_icon.py`.

`ui/themes.py` define os temas grafite e branco. Vermelho translúcido destaca
botões e ferramentas selecionados; o hover preserva esse estado. O contorno
reforça a seleção. Botões primários usam vermelho mais escuro e texto branco.
A seleção no documento conserva seu contorno próprio, sem preenchimento vermelho.
Os ícones de controles são SVGs Lucide em `assets/icons`, tingidos pelo tema.

Diálogos e janelas com moldura do sistema (mensagens, caixas de entrada, seletor de cor,
diálogos próprios, painéis flutuantes) recebem a barra de título do tema ao aparecer e quando
o tema muda **[A]**: no Windows 11, a cor exata da barra da janela principal (fundo, texto e
borda); no Windows 10, o modo escuro do sistema. As caixas Abrir/Salvar são as do próprio
Windows e seguem o tema do sistema. Os textos prontos do Qt (Salvar, Descartar, Cancelar…)
vêm da tradução pt-BR que acompanha o Qt.

Preferências de tema, geometria, painéis e amostras usam QSettings na chave
`OpenPixStudio/OpenPixStudio`. Se ela estiver vazia, as preferências da chave antiga
`PhotoX/Studio` são copiadas uma vez.

## Idioma da interface [A]

A interface abre em inglês, português ou espanhol. As chaves são os próprios
literais em português do código — a língua de origem — e `ui/locale/{en,es}.py`
guarda os catálogos; `tr()` troca um texto e `tr_name()` os nomes que o motor
inventa ("Fundo", "Camada 2", "Sem título-1"). Um nome escrito pelo usuário não
passa por tradução.

Caminho de menu ("Camada/Máscara de camada") é identidade, nunca texto traduzido:
só o título que aparece passa por `tr()`, uma vez, em `ActionRegistry.register()`.
Nada chama `tr()` no nível do módulo, porque o idioma só é escolhido depois do
import; tabelas de constantes guardam a chave e quem consome traduz. Frase montada
tem a frase inteira por chave, com `.format()` pondo o que varia.

As mensagens do motor (barra de status, diálogos) vêm do C com três partes: o
texto já montado, que a linha de comando lê (`specs/20`), o formato — a chave —
e cada argumento já convertido. A interface traduz o formato e põe os argumentos
de volta na ordem, então uma tradução precisa manter os mesmos `%s`/`%d`. Partes
que não combinam deixam o texto montado aparecer: a mensagem pode sair na língua
de origem, nunca pela metade.

A escolha vale na abertura seguinte (Preferências › Interface › Idioma), porque
menus, painéis e diálogos são montados uma vez; sem preferência gravada vale o
idioma do sistema, e `--lang` resolve uma execução. `tests/test_i18n.py` confere
os catálogos entre si, cada `tr("texto")` do código, cada mensagem do motor e a
janela montada em inglês.

## Interação [A]

Ações, atalhos e habilitação são compartilhados entre menus e ferramentas pelo
registro `ui/components/actions.py`. Comandos e ferramentas nativos preservam
seus IDs. Repetir M, B ou G alterna as ferramentas do respectivo grupo.

| Tecla | Ferramenta |
| --- | --- |
| V | Mover |
| M | Seleção retangular/elíptica |
| L / W / C | Laço / varinha / corte |
| I | Conta-gotas |
| B / E | Pincel/lápis / borracha |
| G | Balde/degradê |
| H / Z / S | Mão / zoom / carimbo |
| D / X | Cores padrão / trocar cores |
| [ / ] | Diminuir / aumentar pincel |

Roda ajusta zoom no cursor; Ctrl+0 ajusta à janela, Ctrl+1 usa 100%.
Ctrl+N cria, Ctrl+O abre, Ctrl+S salva projeto, Ctrl+Alt+E exporta.
Ctrl+Z desfaz e Ctrl+Shift+Z refaz. Arrastar arquivos abre documentos.

## Diálogos e operações [A]

Criação e tamanho compartilham `ui/dialogs/document.py`. Ajustes e filtros
usam `ui/dialogs/effects.py`, construído a partir do catálogo do motor. A barra de
opções (`ui/components/tool_options.py`) também lê do catálogo: o tipo e a faixa de
cada opção de ferramenta vêm do motor; rótulos, escala e ordem são da interface.
Controles numéricos e de cor ficam em `ui/components/effect_controls.py`;
curvas ficam em `ui/components/curve_editor.py`. A curva desenhada vem do C.
Confirmar grava uma operação; cancelar restaura a origem da prévia.
Texto, transformações e máscaras estão em `ui/features`.

## Verificação [A]

`python -m ui --capture arquivo.png --size 1000x700` captura widgets reais;
`--light` escolhe branco, `--fresh` ignora preferências ao abrir.
Para captura sem janela visível, use `QT_QPA_PLATFORM=offscreen`.
`--capture` usa o canvas CPU quando `OPENPIXSTUDIO_CANVAS` não está definido: no Qt 6.12,
`QWidget::grab()` corrompe o `QOpenGLWidget` com QPainter; para conferir a variante GPU
use uma captura real da janela.
Grave capturas na área externa de trabalho. Confira ambos os temas, estados
vazio/documento/diálogo e tamanhos pequenos; DPI deve ser verificado separadamente.
Veja a [ficha de refinamento visual](11-refinamento-visual.md) e os testes Qt.
