# 01 — Arquitetura

## Objetivo e escolha tecnológica [A]

OpenPix Studio é um editor de imagens raster com núcleo C11 e interface principal Qt 6.
A prioridade do C é manter o processamento de imagem nativo, com controle de
memória. A interface usa orientação a objetos e sinais Qt para separar
apresentação, intenções e coordenação.

O mapa atual de módulos, contratos e caminhos está em
[docs/architecture.md](../docs/architecture.md), a referência mantida de arquitetura.

## Invariantes do domínio [A]

- RGBA8, alfa não premultiplicado, linhas contíguas e origem superior esquerda.
- Rasters e máscaras com referência contada e cópia na escrita; snapshots do
  histórico compartilham dados imutáveis.
- Editor e referências pertencem à thread da UI. OpenMP pode executar laços de
  pixels independentes sem alterar referências ou widgets.
- O core não conhece arquivos nem janela; o editor não conhece Qt/GLFW/Nuklear.
- Uma operação valida seu estado antes de publicar mudanças; uma confirmação
  produz um estado no histórico quando há alteração.
- Algoritmos não são duplicados na UI. A ponte oferece uma ABI opaca, e a UI
  respeita a duração dos buffers que recebe.
- A seleção usa coordenadas do documento; camadas mantêm seus próprios offsets.
  Cada operação declara se atua na camada inteira ou respeita a seleção.

## Frontend [A]

`ui/` é o pacote desktop Qt, único frontend. Componentes, diálogos e fluxos de
ferramenta são módulos distintos. `src/bridge` adapta o editor C à ABI opaca.
O frontend C antigo e suas dependências exclusivas foram retirados. A apresentação
do canvas pode usar GPU na interface (QOpenGLWidget com QPainter) quando houver
contexto; o motor C e a ABI não dependem de API gráfica e o fallback é o canvas
QWidget/QPainter.

## Produtos de build [A]

O repositório mantém fontes e assets de origem. Build, ambiente Python, pacote e
capturas ficam na área externa por workspace resolvida pelos scripts de `tools/`.
`knowledge-base/` permanece isolada como consulta e não participa de compilação,
execução ou testes.
