---
name: openpixstudio-integration
description: Integra mudanças entre motor C, ABI, interface Qt e projeto .opx do OpenPix Studio; verifica build, compatibilidade, empacotamento e fronteiras modulares. Use para alterações que atravessam essas camadas.
---

# Integração do OpenPix Studio

Leia `AGENTS.md` e `docs/architecture.md` do checkout ativo. Não presuma um caminho
fixo nem copie um pacote antigo para validar fontes novas.

- Combine assinaturas C/ctypes, vida dos buffers e campos JSON antes de dividir
  trabalho. Registre dono dos arquivos compartilhados e anuncie quando liberá-los.
- Extensões devem continuar a partir de `ui/features`, `ui/components` e operações
  `edit_*`; `ui/window.py` coordena. A ponte adapta dados, não implementa algoritmos.
- Dados persistentes exigem leitura retrocompatível, validação de arquivo inválido,
  teste salvar/reabrir e snapshots completos de undo/redo. Não reutilize IDs antigos.
- Execute `python -B tools/check_architecture.py`. É uma verificação de imports e
  includes, não substitui revisão de responsabilidades, dependências dinâmicas ou ABI.
- Resolva a área externa com `tools/workspace-paths.ps1`. Compile os testes e a DLL
  atuais; rode CTest e os testes Qt afetados após integrar os trabalhos dos agentes.
  Os testes Python podem ser descobertos com `-m unittest discover -s tests -p "test_*.py"`.
- Mudança de fluxo visual pede capturas de widgets nos dois temas e tamanhos
  afetados. Revise as imagens e relate limitações de backend/DPI.
- Para mudança no carregamento/imports/recursos, empacote com `tools/package-ui.ps1`
  e inicie o executável fora da pasta fonte. Não inclua `knowledge-base` no pacote.

Relate comportamento entregue, verificações executadas e limites reais. Falhas de
permissão ao escrever na área externa não justificam gerar builds nas fontes.
