# Documentação do Alpha Pix

Este índice reúne a documentação técnica, as especificações funcionais e as pesquisas
do projeto. A divisão principal é:

- [`specs/`](../specs/README.md): **o que** o Alpha Pix deve fazer — contratos,
  fórmulas, formatos, interface e roadmap;
- `docs/`: **como** o projeto é construído e avaliado — arquitetura, decisões,
  revisões, pesquisas e comparações.

## Começar

- [Visão geral e execução](../README.md)
- [Arquitetura](architecture.md)
- [Especificação funcional](../specs/README.md)
- [Roadmap](../specs/10-roadmap.md)

## Especificações funcionais

As [fichas de especificação](../specs/README.md) fazem parte da documentação do
projeto, embora permaneçam no diretório próprio `specs/`. Elas são a referência para
implementação e registram procedência pública, decisões do Alpha Pix e fatos de
interoperabilidade. Não é necessário duplicar esses contratos em `docs/`.

## Engenharia e verificação

- [Revisão de engenharia](engineering-review.md)
- [Plano de melhoria e parecer de engenharia](improvement-plan.md)
- [Limpeza e validação](cleanup-and-validation.md)

## Pesquisa

As notas de pesquisa (cobertura por área, mapa de lacunas, prioridades, edição
estruturada e fontes públicas consultadas) ficam em `docs/research/`, **fora do
controle de versão**: comparam o projeto com produtos de terceiros e por isso não
entram no repositório, no build nem no pacote.

## Dependências

- [Avisos do Qt](qt-notices/README.md)

`knowledge-base/` é material local de consulta isolada, preservado fora do código,
dos testes e da distribuição. Não é uma dependência desta documentação para compilar
ou executar o Alpha Pix.
