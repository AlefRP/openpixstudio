# Bibliotecas de terceiros

Copiadas com versão fixada e sem mudança de comportamento. Para atualizar, troque os arquivos,
reaplique as alterações listadas abaixo e registre a nova versão e o SHA-256 aqui.

| Biblioteca | Versão | Origem | Licença | Uso |
| --- | --- | --- | --- | --- |
| stb_image | 2.30 | github.com/nothings/stb, commit `fe3a2a73bfd5` | MIT ou domínio público | leitura de imagens |
| stb_image_write | 1.16 | mesmo commit | MIT ou domínio público | gravação de imagens |
| Lucide | 2026-11 (ícones) | github.com/lucide-icons/lucide | ISC (alguns ícones MIT/Feather) | ícones vetoriais das ferramentas e da interface |

Os SVGs utilizados pelo Qt ficam em `assets/icons/`, junto à licença completa.
A marca OpenPix Studio é mantida em `assets/brand.svg` e `assets/brand-small.svg`.
GLFW, Nuklear e o atlas de ícones do frontend C antigo foram retirados.

O stb foi fixado num commit de setembro de 2026, anterior a uma série de mudanças em novembro
(uma delas causava falha ao gravar JPEG/BMP/TGA, corrigida depois pelo autor).

### Alterações locais

`stb/stb_image.h`: dois comentários citavam um produto de terceiros pelo nome (o cabeçalho do
carregador de PSD e uma nota sobre máscaras de BMP). O texto foi trocado por uma descrição
neutra; nenhuma linha de código mudou, a atribuição dos autores continua, e o SHA-256 abaixo é
o do arquivo já alterado.

## SHA-256

```text
51f122d6f11ffbf783f114df2352d450977a3478bc4f01248ce132965f4bbc4d  stb/stb_image.h
cbd5f0ad7a9cf4468affb36354a1d2338034f2c12473cf1a8e32053cb6914a05  stb/stb_image_write.h
```

No CMake, os includes destas bibliotecas entram como `SYSTEM` ([`CMakeLists.txt`](CMakeLists.txt)):
os avisos rígidos do projeto valem só para o código do OpenPix Studio.
