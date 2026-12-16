"""Dependências Python travadas por versão e hash (plano P1-6), sem rede.

O lockfile é gerado por tools/lock_requirements.py; aqui se confere que ele está
coerente com a lista de pinos do gerador, que todo requisito tem versão exata e
hash, e que o ambiente em uso tem exatamente as versões travadas.
"""

from importlib import metadata
from pathlib import Path
import re
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import lock_requirements  # noqa: E402

REQUIREMENT = re.compile(r"^([A-Za-z0-9_.-]+)==([^\s;]+)(?:\s*;\s*([^\\]+?))?\s*\\?$")


def parse(path):
    """{nome: (versão, marcador, [hashes])} e as linhas -r de um arquivo travado."""
    entries, includes, current = {}, [], None
    for line in path.read_text(encoding="utf-8").splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith("#"):
            continue
        if stripped.startswith("-r "):
            includes.append(stripped[3:])
            continue
        if stripped.startswith("--hash=sha256:"):
            digest = stripped.removeprefix("--hash=sha256:").rstrip(" \\")
            entries[current][2].append(digest)
            continue
        match = REQUIREMENT.match(stripped)
        if not match:
            raise AssertionError(f"{path.name}: linha sem versão exata: {line!r}")
        current = match.group(1).lower()
        entries[current] = (match.group(2), (match.group(3) or "").strip() or None, [])
    return entries, includes


def pins(table):
    return {name.lower(): (version, marker) for name, version, marker, _ in table}


class Lock(unittest.TestCase):
    def test_runtime_lock_matches_generator(self):
        entries, includes = parse(ROOT / "ui/requirements.txt")
        self.assertEqual(includes, [])
        self.assertEqual({n: (v, m) for n, (v, m, _) in entries.items()}, pins(lock_requirements.RUNTIME))

    def test_build_lock_extends_runtime(self):
        entries, includes = parse(ROOT / "ui/requirements-build.txt")
        self.assertEqual(includes, ["requirements.txt"])
        self.assertEqual({n: (v, m) for n, (v, m, _) in entries.items()}, pins(lock_requirements.BUILD))

    def test_docs_lock_matches_generator(self):
        entries, includes = parse(ROOT / "ui/requirements-docs.txt")
        self.assertEqual(includes, [])
        self.assertEqual({n: (v, m) for n, (v, m, _) in entries.items()}, pins(lock_requirements.DOCS))

    def test_docs_and_build_agree_on_shared_packages(self):
        """O condutor instala os três no mesmo ambiente: uma versão por pacote."""
        build, docs = pins(lock_requirements.BUILD), pins(lock_requirements.DOCS)
        runtime = pins(lock_requirements.RUNTIME)
        for name, (version, _) in docs.items():
            for other, label in ((build, "requirements-build.txt"), (runtime, "requirements.txt")):
                if name in other:
                    self.assertEqual(version, other[name][0], f"{name} difere de {label}")

    def test_every_requirement_has_sha256_hashes(self):
        for name in ("requirements.txt", "requirements-build.txt", "requirements-docs.txt"):
            entries, _ = parse(ROOT / "ui" / name)
            for package, (_, _, digests) in entries.items():
                self.assertTrue(digests, f"{name}: {package} sem hash")
                for digest in digests:
                    self.assertRegex(digest, r"^[0-9a-f]{64}$", f"{name}: {package}")

    def test_only_the_conductor_installs_dependencies(self):
        """Um caminho só instala dependências (tools/openpixstudio.py) e sempre confere o hash.

        Os envoltórios dos três sistemas apenas chamam o condutor: se algum
        instalasse por conta própria, escaparia da lista travada aqui.
        """
        conductor = (ROOT / "tools/openpixstudio.py").read_text(encoding="utf-8")
        self.assertEqual(conductor.count('"pip", "install"'), 1)
        self.assertIn('"--require-hashes"', conductor)
        wrappers = [*(ROOT / "tools").glob("*.ps1"), *(ROOT / "tools").glob("*.sh"),
                    *ROOT.glob("*.cmd"), *ROOT.glob("*.sh")]
        for path in wrappers:
            self.assertNotIn("pip install", path.read_text(encoding="utf-8"), path.name)

    def test_environment_has_the_locked_runtime(self):
        for name, (version, _) in pins(lock_requirements.RUNTIME).items():
            try:
                installed = metadata.version(name)
            except metadata.PackageNotFoundError:
                self.skipTest(f"{name} não instalado neste ambiente")
            self.assertEqual(installed, version, name)


if __name__ == "__main__":
    unittest.main()
