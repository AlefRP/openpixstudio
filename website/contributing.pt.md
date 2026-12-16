# Contribuir

## Organização do repositório

```text
src/             motor C, I/O, operações do editor e ABI
ui/              pacote Qt: components/, dialogs/, features/ e coordenação
assets/          marca OpenPix Studio, ícones vetoriais de origem e imagens do README
tests/           testes nativos e de integração Qt
tools/           preparação, build, execução, pacote e geração de assets
cmake/           funções de compilação
specs/           contratos funcionais e roadmap (em português)
docs/            arquitetura, plataformas e avisos de dependências
website/         as páginas deste site
```

## Arquitetura modular

O OpenPix Studio é um monólito modular: cada módulo só depende dos que estão abaixo dele, e
`tools/check_architecture.py` falha se um include ou um import subir de camada.

```text
C:       core <- io <- editor <- bridge
Python:  paths, themes <- brand, style, native, translations <- components
         <- dialogs <- features <- window <- main, installer
```

Processamento de pixels, composição, pintura, transformações e histórico ficam no **C**. O Qt
fornece widgets, tela e renderização nativa de fontes. Só `ui/native.py` carrega a biblioteca
e conhece a ABI `qx_*`; a ponte confere toda entrada (índices, números não finitos, caminhos)
e sempre devolve JSON válido. O Qt é o único frontend.

Os detalhes estão em `docs/architecture.md`, e o que muda de um sistema para o outro — janela,
pacote e o que foi verificado onde — está em `docs/platforms.md`.

## Compilar e testar

Um comando verifica tudo, igual nos três sistemas:

=== "Windows"

    ```powershell
    powershell -ExecutionPolicy Bypass -File tools/check.ps1
    ```

=== "Linux e macOS"

    ```sh
    tools/openpixstudio.sh check
    ```

Ele cobre as fronteiras entre módulos, o build com avisos como erro, os testes nativos em
Release e em Debug (que confere as invariantes do histórico) e os testes da interface.

Para rodar as partes separadamente, carregue antes os caminhos gerados:

=== "Windows"

    ```powershell
    . .\tools\workspace-paths.ps1
    ```

=== "Linux e macOS"

    ```sh
    . tools/workspace-paths.sh
    ```

```powershell
ctest --test-dir $OpenPixStudioBuildDir --output-on-failure
```

```powershell
& $OpenPixStudioPython -B -m unittest discover -s tests -p "test_*.py"
```

Uma alteração deve verificar os casos que afeta: pixels, transparência, seleção, bloqueio,
undo/redo e falhas que não deixam edição parcial. Mudanças visuais devem ser conferidas nos
dois temas, em janelas pequenas, nos diálogos e em outros DPI — um teste de geometria não
substitui olhar a imagem.

## Este site

As páginas ficam em `website/` como Markdown: `install.md` é o inglês (o padrão),
`install.pt.md` o português e `install.es.md` o espanhol. Gere ou veja a prévia pelo condutor:

```sh
python tools/openpixstudio.py docs --serve
```

O build acontece fora da árvore fonte, como todo arquivo gerado. Um push na `main` dispara
`.github/workflows/docs.yml`, que gera do mesmo jeito e publica no GitHub Pages — então
atualizar a documentação num commit atualiza o site.

Mantenha as páginas nos três idiomas, e mantenha o inglês como origem: escreva nele primeiro e
depois leve a mudança para `*.pt.md` e `*.es.md`.

## Créditos

A organização das ferramentas segue convenções correntes de editores de imagem e a arquitetura
pública do
[PhotoCraft](https://github.com/storytold/photocraft/blob/main/docs/architecture.md). Os temas
partem da hierarquia tonal do
[VS Code](https://code.visualstudio.com/api/references/theme-color) como referência, com
desenho e implementação próprios; os ícones são [Lucide](https://lucide.dev) (ISC) com ícones
próprios na mesma grade.
