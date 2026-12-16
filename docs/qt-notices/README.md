# Alpha Pix desktop — componentes

O aplicativo usa Qt 6 / PySide6 Essentials 6.12.0 e Shiboken 6.12.0, sem alterações,
carregados como bibliotecas compartilhadas. Licença escolhida: LGPLv3.
Os textos LGPLv3 e GPLv3 estão nesta pasta. A instalação em pasta mantém as DLLs
separadas e permite substituí-las por versões compatíveis.

- Qt: https://code.qt.io/cgit/qt/qtbase.git/ (tag v6.12.0)
- Qt SVG: https://code.qt.io/cgit/qt/qtsvg.git/ (tag v6.12.0)
- PySide/Shiboken: https://code.qt.io/cgit/pyside/pyside-setup.git/ (tag v6.12.0)
- Informações e avisos de terceiros do Qt: https://doc.qt.io/qt-6/licenses-used-in-qt.html
- Pacotes: https://pypi.org/project/PySide6-Essentials/6.12.0/

Python é distribuído sob PSF License, incluída em PYTHON.txt. O empacotamento usa
PyInstaller (GPL com exceção para os executáveis produzidos).
Ícones Lucide: licença ISC/MIT, em assets/icons/LICENSE. A marca PX é um desenho
original deste projeto. As dependências do motor C estão documentadas em
third_party/README.md no código-fonte do Alpha Pix.
