# 16 — Interação básica

Contrato da leva 1, conferido em 17/11/2026. **[P]** indica comportamento público;
**[A]** indica uma decisão própria do OpenPix Studio. Implementação independente em
C11/Qt; `knowledge-base/` não participa de build, testes ou distribuição.

## Área de transferência

- **[P]** Copiar usa a camada ativa; Copiar mesclado usa o composto visível.
  A seleção limita a região e sua cobertura multiplica o alfa. Colar cria camada.
- **[A]** Qt troca imagens RGBA8 com a área de transferência do sistema. Uma cópia
  interna conserva sua posição; imagens externas são centralizadas. Sem documento,
  Colar cria um documento do tamanho da imagem. Texto copiado depois de uma imagem
  desabilita Colar: não se cola uma imagem antiga por engano.
- **[A]** Buffers são copiados antes da próxima chamada nativa. Recortar exige
  camada raster editável e respeita bloqueio herdado; falha não substitui a cópia.

## Seleção

- **[P]** Laço poligonal: cliques acrescentam vértices; duplo clique/Enter fecha,
  Backspace remove vértice, Esc cancela. Modificadores combinam a seleção.
- **[A]** Um polígono confirmado gera um estado; cancelamento não muda documento.
- **[A]** Reselecionar recupera a seleção mais recente do histórico compatível com
  as dimensões atuais, apenas quando não há seleção ativa.
- **[P]** Aumentar estende a seleção por adjacência; Semelhante busca na imagem toda.
  Usam tolerância e amostragem de camadas da varinha.
- **[A]** A amostra usa os extremos RGBA dos pixels com cobertura >=128, tolerância
  por canal e conectividade de quatro vizinhos. Isso não promete igualdade com
  produtos comerciais.
- **[A]** Intervalo de cores usa o composto, amostra RGB ou realces/meios-tons/sombras,
  tolerância 0–200 e inversão. A prévia é uma máscara separada; cancelar não modifica
  seleção ou histórico. Uma seleção existente restringe o resultado. Resultado vazio
  preserva a seleção anterior. A fórmula está em `src/core/px_select.h`.

## Preencher, contornar e geometria

- **[P]** Preencher oferece cor, opacidade, modo de mesclagem e preservar transparência.
  Contornar oferece ainda largura e posição dentro/centro/fora da seleção.
- **[A]** Só camadas raster editáveis aceitam essas operações; bloqueio próprio ou
  herdado impede a alteração. Sem seleção, Preencher afeta a camada inteira;
  Contornar exige seleção e aceita largura 1–250 px. Offsets são coordenadas de documento.
  O contorno pode sair da seleção, limitado pelo raster. Uma confirmação = um estado.
- **[A]** Alinhar move a caixa dos pixels não transparentes da camada ativa para os
  limites/centro da seleção ou da tela; não reamostra pixels. Respeita bloqueio.
- **[P]** Aparar usa transparência ou cor do canto superior esquerdo/inferior direito;
  permite escolher cada margem. Revelar tudo amplia a tela para conter as camadas.
- **[A]** Operações de tela são globais (como redimensionar tela), incluindo camadas
  bloqueadas. Não removem camadas; ajustam posições, máscaras e seleção pelo motor.
  Nenhuma mudança e argumentos inválidos não criam histórico; dimensões têm limite nativo.

## Degradês e exibição

- **[A]** Cinco geometrias: linear, radial, angular, refletido e losango; inversão,
  opacidade e cor final transparente são opções do mesmo motor de degradê.
- **[A]** Grade regular com espaçamento 1–4096 px e grade de pixels a partir de 800%
  são overlays independentes, sem efeito no arquivo exportado ou no histórico.
- **[A]** Histograma mostra luminosidade ou R/G/B, do composto ou da camada ativa,
  com contagens calculadas no C; pixels totalmente transparentes não contam.
  Acima de um milhão de pixels, o motor usa amostragem regular (não contagem exata).
  Atualização usa identidade/versão do documento e camada ativa, sem varrer pixels no Qt.

## Referências consultadas

- Documentação pública de editores de imagem para o comportamento visível dos
  comandos; a lista de URLs fica em `docs/research/fontes-publicas.md`, fora do
  controle de versão.
- PhotoCraft local: `crates/ui-egui/src/app/clipboard.rs`,
  `crates/engine/src/cmd/selection_cmds.rs` e `image_cmds.rs`, para contratos e bordas.
- Índices de análise estática mantidos fora do repositório: evidência e limites.
  Não oferecem prova de paridade dos fluxos desta leva.

Validação: testes nativos da leva 1, testes Qt de menus/diálogos/clipboard e capturas
grafite/branco. A matriz executada e os limites ficam nas notas de pesquisa.
