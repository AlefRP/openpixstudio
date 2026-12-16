---
hide:
  - toc
description: >-
  Editor de imagens livre e de código aberto para Windows, macOS e Linux: camadas, máscaras, 81 ajustes e filtros, arquivos PSD e linha de comando.
seo_title: OpenPix Studio — editor de imagens livre para Windows, macOS e Linux
---

<div class="op-hero" markdown>
<span class="op-hero__chip"><span class="op-hero__rgb" aria-hidden="true"><i></i><i></i><i></i></span>Editor de imagens de mesa, de código aberto</span>

# Cada pixel, <em>à vista.</em>

<p class="op-hero__lead">Um editor de imagens com motor C11 próprio e interface Qt 6: camadas, máscaras, 81 ajustes e filtros, e uma linha de comando para todo o resto.</p>

<div class="op-download" data-op-download>
<a class="md-button md-button--primary op-download__button" href="install/#windows" data-os="windows"><svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true"><path fill="currentColor" d="M1 2.5 7 1.7v5.8H1zM8 1.6 15 .7v6.8H8zM1 8.5h6v5.8l-6-.8zM8 8.5h7v6.8l-7-.9z"/></svg><span><strong>Baixar para Windows</strong><span class="op-download__file">Assistente · .exe</span></span></a>
<a class="md-button md-button--primary op-download__button" href="install/#macos" data-os="macos"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3z"/></svg><span><strong>Baixar para macOS</strong><span class="op-download__file">Imagem de disco · .dmg</span></span></a>
<a class="md-button md-button--primary op-download__button" href="install/#linux" data-os="linux"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m4 17 6-6-6-6"/><path d="M12 19h8"/></svg><span><strong>Baixar para Linux</strong><span class="op-download__file">Pacote · .tar.gz</span></span></a>
<a class="md-button op-download__guide" href="user-guide/">Ler o guia</a>
</div>

<p class="op-download__all">Disponível para Windows, macOS e Linux: <a href="#download">todos os downloads</a></p>

</div>

O OpenPix Studio é um editor de imagens de mesa. O processamento de pixels vive num **motor C11**
e a interface é **Qt 6 (PySide6)**. O espaço de trabalho reúne ferramentas, opções
contextuais, documentos em abas, cores, camadas e histórico, nos temas **Tinta** e
**Papel** — o mesmo esquema de cores, invertido.

![Janela do OpenPix Studio: barra de título integrada, caixa de ferramentas, tela com xadrez de
transparência e painel Estúdio](img/app-dark.png#only-dark)
![Janela do OpenPix Studio: barra de título integrada, caixa de ferramentas, tela com xadrez de
transparência e painel Estúdio](img/app-light.png#only-light)

No código o nome é `openpixstudio` (biblioteca `openpixstudio_native`, alvos CMake, variáveis
`OPENPIXSTUDIO_*`) e os projetos usam a extensão `.opx`. Projetos `.phx` antigos ainda abrem e são
salvos como `.opx`.

## Baixar o OpenPix Studio { #download }

<p class="op-download__lead">A página escolhe o seu sistema. Todos os pacotes saem das mesmas fontes.</p>

<div class="op-cards">
<a class="op-card" href="install/#windows" data-os="windows">
<span class="op-card__badge">Seu sistema</span>
<span class="op-card__icon"><svg viewBox="0 0 16 16" width="16" height="16" aria-hidden="true"><path fill="currentColor" d="M1 2.5 7 1.7v5.8H1zM8 1.6 15 .7v6.8H8zM1 8.5h6v5.8l-6-.8zM8 8.5h7v6.8l-7-.9z"/></svg></span>
<span class="op-card__name">Windows</span>
<span class="op-card__text">Assistente de instalação, com atalho no menu Iniciar e associação de arquivos.</span>
<span class="op-card__file">OpenPixStudio-Setup.exe</span>
</a>
<a class="op-card" href="install/#macos" data-os="macos">
<span class="op-card__badge">Seu sistema</span>
<span class="op-card__icon"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="M9 6a3 3 0 1 0-3 3h12a3 3 0 1 0-3-3v12a3 3 0 1 0 3-3H6a3 3 0 1 0 3 3z"/></svg></span>
<span class="op-card__name">macOS</span>
<span class="op-card__text">OpenPixStudio.app dentro de uma imagem de disco: arraste para Aplicativos.</span>
<span class="op-card__file">OpenPixStudio.dmg</span>
</a>
<a class="op-card" href="install/#linux" data-os="linux">
<span class="op-card__badge">Seu sistema</span>
<span class="op-card__icon"><svg viewBox="0 0 24 24" width="16" height="16" fill="none" stroke="currentColor" stroke-width="1.75" stroke-linecap="round" stroke-linejoin="round" aria-hidden="true"><path d="m4 17 6-6-6-6"/><path d="M12 19h8"/></svg></span>
<span class="op-card__name">Linux</span>
<span class="op-card__text">Pacote nativo com atalho .desktop para o seu menu.</span>
<span class="op-card__file">OpenPixStudio.tar.gz</span>
</a>
</div>

<p class="op-download__note">Prefere compilar? <a href="install/#a-partir-das-fontes">Compile a partir das fontes</a> com <code>./build-package.sh</code> ou <code>build-installer.cmd</code>.</p>

## O que ele faz

- **Camadas raster** — opacidade, 27 modos de mesclagem, visibilidade, bloqueio, duplicação,
  ordenação, fusão e deslocamento.
- **Grupos e camadas de ajuste** — agrupar, desagrupar e mover camadas entre grupos; ajustes
  não destrutivos com máscara, reeditáveis, avaliados na composição.
- **Seleções** — retângulo, elipse, laço, varinha mágica e as operações de combinação, além de
  **Seleção → Modificar** com difusão, expandir, contrair e borda.
- **Pintura** — pincel, lápis, borracha, balde, degradê e conta-gotas.
- **Carimbo** — `Alt`+clique define a origem; pintar copia da camada ativa, com alinhamento,
  seleção, opacidade e um estado de histórico por traço.
- **Transformar** (`Ctrl+T`) — escala, proporções vinculadas, rotação arbitrária e
  deslocamento, além de inclinar, distorcer e perspectiva. Preserva transparência e pixels
  fora da tela; confirmar registra uma edição reversível.
- **Texto reeditável** (`T`) — fonte instalada, tamanho, negrito/itálico, cor e alinhamento. A
  camada guarda o texto e pode ser reaberta.
- **Objetos inteligentes** — converter, transformar sem perda acumulada, substituir o conteúdo
  e exportar a origem.
- **Máscaras** — máscara de camada (revelar tudo, ocultar tudo ou a partir da seleção;
  inverter, preencher, ativar/desativar, carregar como seleção, aplicar e excluir), máscara de
  recorte, máscara rápida e pintura na máscara.
- **81 ajustes e filtros** (24 ajustes e 57 filtros) com prévia ao vivo.
- **Camadas de preenchimento**, **guias** com encaixe, **canais alfa** e transformar seleção.
- **Arquivos** — projetos `.opx` gravados de forma atômica; importa e exporta uma lista longa
  de [formatos](formats.md).
- **Ações e lote** — gravar uma sequência de operações e repeti-la sobre vários arquivos.
- **Linha de comando** — editar e exportar sem abrir janela, ou dirigir a janela aberta
  ([linha de comando](cli.md)).

## Ainda não inclui

Texto de parágrafo, formas personalizadas e operações booleanas de vetor, ajustes e texto
editáveis vindos do PSD, nem 16 bits por canal na edição. O carimbo amostra somente a camada
ativa. Grupos e ajustes usam composição por região com halo; efeitos não locais ainda
recompõem a camada inteira a cada passo.

## Por onde começar

- [Instalar](install.md) — pacotes, assistente de instalação e compilar a partir das fontes.
- [Guia de uso](user-guide.md) — o espaço de trabalho, as ferramentas e os painéis.
- [Linha de comando](cli.md) — automação, lotes e agentes de IA.
- [Contribuir](contributing.md) — organização do repositório, fronteiras e testes.
