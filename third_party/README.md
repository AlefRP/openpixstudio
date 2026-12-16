# Bibliotecas de terceiros

Copiadas sem modificação, com versão fixada. Para atualizar, troque os arquivos e registre a nova
versão e o SHA-256 aqui.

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

## SHA-256

```text
594c2fe35d49488b4382dbfaec8f98366defca819d916ac95becf3e75f4200b3  stb/stb_image.h
cbd5f0ad7a9cf4468affb36354a1d2338034f2c12473cf1a8e32053cb6914a05  stb/stb_image_write.h
```

No CMake, os includes destas bibliotecas entram como `SYSTEM` ([`CMakeLists.txt`](CMakeLists.txt)):
os avisos rígidos do projeto valem só para o código do OpenPix Studio.
