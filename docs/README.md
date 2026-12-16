# OpenPix Studio documentation

This index gathers the technical documentation, the functional specifications and the
project's research. The main split is:

- [`specs/`](../specs/README.md): **what** OpenPix Studio is meant to do — contracts, formulas,
  formats, interface and roadmap (written in Portuguese);
- `docs/`: **how** the project is built and assessed — architecture, decisions, reviews,
  research and comparisons.

The user-facing documentation lives in [`website/`](../website/) and is published as a site in
English, Portuguese and Spanish.

## Start here

- [Overview and running it](../README.md)
- [Architecture](architecture.md)
- [Functional specification](../specs/README.md)
- [Roadmap](../specs/10-roadmap.md)

## Functional specifications

The [specification sheets](../specs/README.md) are part of the project's documentation, even
though they stay in their own `specs/` directory. They are the reference for implementation
and they record public provenance, OpenPix Studio's own decisions and interoperability facts. There
is no need to duplicate those contracts in `docs/`.

## Engineering and verification

- [Engineering review](engineering-review.md)
- [Improvement plan and engineering opinion](improvement-plan.md)
- [Cleanup and validation](cleanup-and-validation.md)

## Research

The research notes (coverage by area, the gap map, priorities, structured editing and the
public sources consulted) live in `docs/research/`, **outside version control**: they compare
the project with third-party products and therefore do not enter the repository, the build or
the package.

## Dependencies

- [Qt notices](qt-notices/README.md)

`knowledge-base/` is local reference material kept in isolation, outside the code, the tests
and the distribution. It is not a dependency of this documentation, of the build or of running
OpenPix Studio.
