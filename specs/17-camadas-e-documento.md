# 17 — Camadas, documento e transformação completa

Contrato da leva 2 do mapa de lacunas, conferido em 17/11/2026. **[P]** indica
comportamento público documentado de editores de imagem; **[A]** indica uma decisão
própria do OpenPix Studio. Implementação independente em C11/Qt; material de análise não
participa de build, testes ou distribuição.

## Máscara de recorte

- **[P]** Uma camada recortada só aparece onde a camada de base tem pixels. A base é a
  camada logo abaixo; várias recortadas seguidas formam um grupo de recorte. Camada →
  Criar máscara de recorte (Ctrl+Alt+G) e Liberar máscara de recorte.
- **[P]** As recortadas herdam a opacidade e o modo de mesclagem da base; base oculta
  esconde o grupo inteiro. Soltar uma camada no meio do grupo solta também as de cima.
- **[A]** A base é a camada irmã (mesmo grupo) mais próxima abaixo que não está recortada.
  Grupo, camada de pixels e de preenchimento podem ser base; camada de ajuste não (as
  recortadas acima dela aparecem como camadas comuns). Sem irmã abaixo, a camada aparece
  sem recorte e o comando Criar é recusado.
- **[A]** Composição: a base é composta à parte com opacidade 1 e modo Normal; cada
  recortada entra "por cima" dela (W3C *source-atop* com o modo da camada: o alfa da base
  não muda e, onde a base é semitransparente, a cor da recortada entra na proporção
  1 − αbase); ajuste recortado só altera esse conjunto. O resultado vai para o documento com
  a opacidade e o modo da base. Documentos com recorte usam o caminho de composição com
  estrutura (recompõem a tela inteira, como grupos).
- **[A]** Mesclar abaixo de uma recortada sobre a própria base aplica o recorte; mesclar
  uma camada comum sobre uma recortada é recusado (a imagem mudaria).

## Camadas de preenchimento

- **[P]** Camada → Nova camada de preenchimento → Cor sólida… ou Degradê…; duplo clique
  na camada reabre o editor. Havendo seleção, ela vira a máscara da camada.
- **[A]** Degradê: as cinco formas da ferramenta (linear, radial, angular, refletido,
  losango), ângulo (0° = da esquerda para a direita, 90° = de baixo para cima), escala
  10–1000% (100% = atravessa a tela pelo centro) e inverter. Sem editor de paradas nem
  padrões nesta leva.
- **[A]** A camada guarda a especificação e os pixels gerados, sempre do tamanho da tela;
  cortar, girar, espelhar e redimensionar geram os pixels de novo. Para a composição, as
  miniaturas e as fusões é uma camada de pixels; pintura, efeitos, mover e transformar a
  recusam. Rasterizar a transforma em camada comum, com os pixels atuais.
- **[A]** Cores e medidas da especificação são `float` 0..1 (RGBA não premultiplicado), no
  motor e no arquivo: a mesma especificação serve quando o motor tiver 16 bits.

## Guias e encaixe

- **[P]** Arrastar de uma régua cria uma guia; a ferramenta Mover arrasta guias; soltar a
  guia sobre a régua ou fora da tela a exclui. Exibir → Guias: Mostrar (Ctrl+;), Bloquear
  (Ctrl+Alt+;), Nova guia…, Limpar guias. Guias não aparecem na imagem exportada.
- **[A]** Até 64 guias por documento, posição em pixels do documento (pode ficar fora da
  tela, até ±262144). Ao arrastar, a posição cai na borda de um pixel; Shift deixa
  fracionária. Criar, mover, excluir e limpar são estados do histórico; acompanham cortar,
  girar, espelhar, tamanho da tela e da imagem.
- **[P]** Exibir → Encaixar (Ctrl+Shift+;) e Encaixar em: guias, grade, limites do documento.
- **[A]** Tolerância de 8 pixels de tela. Encaixam: os cantos do letreiro e do corte, as
  pontas do degradê, os vértices do laço poligonal e as bordas (esquerda/direita,
  topo/base) dos pixels da camada movida com a ferramenta Mover. A grade só conta enquanto
  estiver à mostra. Encaixe ligado por padrão.

## Canais alfa, máscara rápida e pintura em máscaras

- **[P]** Seleção → Salvar seleção… guarda a seleção num canal novo ou combina com um canal
  existente (substituir, adicionar, subtrair, interseção). Carregar seleção… traz um canal
  como seleção nova ou combinada, com opção de inverter.
- **[A]** Até 32 canais, do tamanho do documento, nomeados ("Alfa N" por padrão); acompanham
  as operações de imagem (redimensionar a imagem reamostra o canal; a seleção, não).
  Renomear e excluir em Seleção → Canais alfa. Cada operação é um estado do histórico.
  Ainda não há painel Canais.
- **[P]** Editar no modo máscara rápida (Q): o que está fora da seleção aparece em vermelho
  translúcido; pincel, lápis e borracha pintam a seleção. Preto tira, branco acrescenta.
- **[A]** A tinta vermelha (50%) é só apresentação: a imagem composta do documento não
  muda e a exportação não a inclui. Sem seleção, a máscara rápida parte de "tudo
  selecionado". Ligar e desligar não entram no histórico; cada traço entra ("Máscara rápida").
- **[P]** Pintar na máscara da camada (Camada → Máscara de camada → Pintar na máscara,
  Ctrl+\\): o pincel edita a máscara em tons de cinza.
- **[A]** Pincel e lápis pintam a luminosidade da cor da frente; a borracha, a da cor de
  fundo. Vale para camadas de pixels, de ajuste e de preenchimento; respeita bloqueio e a
  seleção. O alvo volta aos pixels quando a camada ativa não tem máscara. Usa o mesmo motor
  de pincel (espaçamento, dureza, fluxo e opacidade) dos pixels.

## Transformação completa

- **[P]** Editar → Transformar → Inclinar, Distorcer, Perspectiva; na transformação livre,
  Ctrl + canto distorce, Ctrl + lateral inclina, Ctrl+Alt+Shift + canto faz perspectiva.
  Seleção → Transformar seleção muda a forma da seleção sem mexer nos pixels.
- **[A]** Esses modos movem os quatro cantos livremente; o resultado é uma transformação
  projetiva (homografia do retângulo para o quadrilátero), amostrada com interpolação
  bilinear em alfa premultiplicado. O quadrilátero precisa ser convexo, sem lados cruzados
  ou nulos, com lados de até 20000 px. A máscara da camada acompanha; um estado no
  histórico; cancelar não muda nada. Escala e giro sem cantos livres continuam no caminho
  exato da ficha 12 (quartos de volta sem reamostrar).
- **[A]** Redução forte em perspectiva pode serrilhar (não há pré-filtro de minificação).

## Arquivo

- **[A]** Recorte, preenchimento, guias e canais exigem o `.opx` versão 4
  ([ficha 09](09-formatos-de-arquivo.md)). Documentos sem eles continuam gravados na menor
  versão capaz de representá-los.
- **[A]** Arquivo → Abrir recentes (10 últimos, nas preferências), Salvar uma cópia…
  (Ctrl+Alt+S, não muda o caminho nem o "modificado"), Reverter (F12, reabre o projeto
  salvo, após confirmação) e Fechar tudo (Ctrl+Alt+W, pergunta por documento modificado).

## Fora desta leva

Seleção múltipla de camadas, vínculo e distribuir; painéis Canais, Info e Navegador;
editor de paradas de degradê e padrões; deformar (malha) e marionete; guias inteligentes.
Ficam registrados nas notas de pesquisa (fora do controle de versão).

## Referências consultadas

- Documentação pública de editores de imagem para camadas de ajuste e preenchimento,
  transformações, grades e guias; URLs em `docs/research/fontes-publicas.md`, fora do
  controle de versão.
- PhotoCraft local (consulta de contratos e bordas): `crates/engine/src/clip_group.rs`,
  `crates/compose/src/composite.rs`, `crates/compose/src/gradient_fill.rs`,
  `crates/engine/src/snap.rs`, `crates/engine/src/cmd/channel_cmds.rs`,
  `crates/algo/src/perspective.rs`.
- [W3C Compositing and Blending](https://www.w3.org/TR/compositing-1/) para *source-atop*.

Validação: `tests/test_composition.c` (núcleo, editor e formato) e
`tests/test_composition_ui.py` (menus, diálogos, réguas, canvas e motor), mais capturas nos
temas grafite e branco.
