"""Sessão de automação: o motor do OpenPix Studio sem janela, comandado por id.

Cada comando tem id estável (`doc.open`, `layer.new`, `effect.gaussian_blur`,
`tool.stroke`…), rótulo em português, parâmetros descritos e conferidos e o estado
"habilitado agora" com o motivo quando não está. Serve à CLI, ao modo `serve`
(JSON por linha) e ao servidor MCP para agentes de IA.

O catálogo fica dividido por família em ui/automation/commands/: cada módulo tem
`build(session)`. Aqui fica a sessão: o motor, a execução e o lote, as pastas
autorizadas, os gestos do ponteiro, a imagem composta e o texto.

Regras desta fronteira:
- Todo processamento de pixels é do motor C; aqui só se traduz o pedido em chamadas
  da ABI (ui/native.py) e se conferem as entradas antes (ui/automation/schema.py).
- Coordenadas são pixels do documento. A sessão mantém o zoom em 100% e o encaixe
  desligado, para que um ponto pedido seja exatamente o ponto usado.
- Com pastas de leitura/gravação (modo serve/MCP), caminhos fora delas são recusados
  e só se gravam extensões de imagem e de projeto.
"""

import ctypes as C
import os
import sys
from contextlib import contextmanager
from difflib import get_close_matches
from pathlib import Path
from PySide6.QtCore import QBuffer, QIODevice, Qt
from PySide6.QtGui import QImage
from ui.automation.commands import build
from ui.automation.commands.common import (
    CURVE_CHANNELS,
    CURVE_MAX_POINTS,
    LAYER_KINDS,
    MODIFIERS,
    POINTER_DRAG,
    POINTER_PRESS,
    POINTER_RELEASE,
    TOOL_IDS,
    VIEWPORT,
    hex_color,
)
from ui.automation.schema import CommandError, validate
from ui.brand import APP_NAME, APP_VERSION
from ui.native import ABI_VERSION, CMD, DIALOG_EFFECT, DIALOG_MESSAGE, Engine


class AutomationSession:
    """Um motor e o catálogo de comandos. Feche com close() (ou use `with`)."""

    def __init__(self, engine=None, *, read_roots=None, write_root=None, live=False):
        """live=True: o motor é o da janela aberta (ui/features/control.py). A sessão não
        mexe na área de desenho nem no encaixe do usuário; um gesto usa 100% de zoom e
        encaixe desligado só durante o gesto e devolve a vista em seguida."""
        self.engine = engine or Engine()
        self._owns_engine = engine is None
        self.live = live
        self.restricted = read_roots is not None or write_root is not None
        self.read_roots = [Path(r).resolve() for r in (read_roots or [])]
        self.write_root = Path(write_root).resolve() if write_root else None
        self._gui = None
        if not live:
            self.engine.call("viewport", VIEWPORT, VIEWPORT)
            self.engine.call("setting", "snap", 0.0)
        self._commands = {}
        for command in build(self):
            if command.id in self._commands:
                raise ValueError(f"comando duplicado: {command.id}")
            self._commands[command.id] = command

    def __enter__(self):
        return self

    def __exit__(self, *exc):
        self.close()

    def close(self):
        if self._owns_engine and self.engine is not None:
            self.engine.close()
        self.engine = None

    # ---- consulta ----

    def state(self):
        return self.engine.state()

    def command(self, command_id):
        command = self._commands.get(command_id)
        if command is None:
            near = get_close_matches(command_id, list(self._commands), n=3)
            hint = f"; quis dizer {', '.join(f'`{n}`' for n in near)}?" if near else ""
            raise CommandError(f"comando desconhecido `{command_id}`{hint}")
        return command

    def commands(self, text=None, enabled_only=False, group=None):
        state = self.state()
        out = []
        for command in self._commands.values():
            row = command.describe(state)
            if enabled_only and not row["enabled"]:
                continue
            if group and command.group != group:
                continue
            if text and text.lower() not in (command.id + " " + command.label + " " + command.description).lower():
                continue
            out.append(row)
        return out

    def describe(self, command_id):
        """Linha do catálogo com o esquema JSON dos parâmetros (describe/describe_command)."""
        command = self.command(command_id)
        row = command.describe(self.state())
        row["input_schema"] = command.input_schema()
        return row

    def info(self):
        return {"app": APP_NAME, "version": APP_VERSION, "abi": ABI_VERSION,
                "commands": len(self._commands), "tools": list(TOOL_IDS),
                "restricted": self.restricted, "live": self.live,
                "read_roots": [str(r) for r in self.read_roots], "write_root": str(self.write_root or "")}

    # ---- execução ----

    def run(self, command_id, params=None):
        """Executa um comando; devolve um dicionário de resultado ou levanta CommandError."""
        command = self.command(command_id)
        values = validate(command, params)
        state = self.state()
        enabled, reason = command.availability(state)
        if not enabled:
            raise CommandError(f"`{command_id}` indisponível agora: {reason}")
        before = self._marker(state)
        status_before = state.get("status")
        result = command.run(self, values) or {}
        self._check_message()
        after = self.state()
        result.setdefault("changed", self._marker(after) != before)
        if after.get("status") and after.get("status") != status_before:
            result.setdefault("status", after["status"])
        return result

    def batch(self, steps, stop_on_error=True):
        """Passos [{id, params}] em ordem. Não é transação: os passos já feitos ficam."""
        results, failed = [], False
        for index, step in enumerate(steps):
            if not isinstance(step, dict) or not isinstance(step.get("id"), str):
                entry = {"step": index, "ok": False, "error": "passo precisa de {\"id\": ..., \"params\": {...}}"}
            else:
                unknown = set(step) - {"id", "params"}
                try:
                    if unknown:
                        raise CommandError(f"campo desconhecido no passo: {', '.join(sorted(unknown))}")
                    entry = {"step": index, "id": step["id"], "ok": True,
                             "result": self.run(step["id"], step.get("params"))}
                except CommandError as error:
                    entry = {"step": index, "id": step["id"], "ok": False, "error": str(error)}
            results.append(entry)
            if not entry["ok"]:
                failed = True
                if stop_on_error:
                    break
        return {"ok": not failed, "completed": sum(1 for r in results if r["ok"]), "results": results}

    @staticmethod
    def _marker(state):
        doc = state.get("doc")
        sessions = tuple((s.get("name"), s.get("dirty")) for s in state.get("sessions", []))
        if not doc:
            return sessions, None
        return sessions, doc["id"], doc["version"], len(doc["history"]), doc["history_index"]

    def _check_message(self):
        if self.engine.call("dialog") == DIALOG_MESSAGE:
            raise CommandError(self.state().get("message") or "o motor recusou a operação")

    def _require(self, ok, what):
        """Funções da ABI que devolvem 0 quando recusam: vira erro com a explicação do motor."""
        if ok:
            return
        detail = ""
        if self.engine.call("dialog") == DIALOG_MESSAGE:
            detail = self.state().get("message") or ""
        detail = detail or self.state().get("status") or ""
        raise CommandError(f"{what}: recusado pelo motor" + (f" ({detail})" if detail else ""))

    def _doc(self):
        state = self.state()
        if not state.get("doc"):
            raise CommandError("nenhum documento aberto")
        return state

    # ---- caminhos ----

    def _path(self, value, *, write, extensions):
        path = Path(os.path.expanduser(value))
        if path.suffix.lower() not in extensions:
            raise CommandError(f"extensão não suportada em `{value}`; use {', '.join(sorted(extensions))}")
        if not self.restricted:
            return str(path if path.is_absolute() else (Path.cwd() / path).resolve())
        roots = [self.write_root] if write else self.read_roots
        roots = [root for root in roots if root]
        if not roots:
            raise CommandError("esta sessão não tem pasta de " + ("gravação" if write else "leitura") + " autorizada")
        if path.is_absolute():
            candidate = path.resolve()
        else:
            options = [(root / path).resolve() for root in roots]
            candidate = next((p for p in options if p.exists()), options[0]) if not write else options[0]
        if not any(candidate.is_relative_to(root) for root in roots):
            raise CommandError(f"`{value}` está fora das pastas autorizadas")
        return str(candidate)

    # ---- visão e ponteiro ----

    def _actual_zoom(self, gesture=False):
        """100% de zoom: limiares do motor (arrasto mínimo, fechar polígono) são em pixels de tela.
        Na janela aberta só vale durante um gesto (gesture=True); a vista do usuário fica."""
        if self.live and not gesture:
            return
        doc = self.state().get("doc")
        if doc and abs(doc["zoom"] - 1.0) > 1e-6:
            self.engine.call("command", CMD["ZOOM_ACTUAL"])

    @contextmanager
    def _gesture_view(self):
        """Na janela aberta: guarda zoom, centro e encaixe; devolve tudo depois do gesto."""
        if not self.live:
            yield
            return
        state = self.state()
        doc, view = state.get("doc"), state.get("view", {})
        saved = None
        if doc and doc["zoom"] > 0:
            width, height = view.get("viewport_w", 0), view.get("viewport_h", 0)
            saved = (doc["id"], doc["zoom"], (width / 2 - doc["x"]) / doc["zoom"], (height / 2 - doc["y"]) / doc["zoom"])
        snap = float(view.get("snap", 0))
        if snap:
            self.engine.call("setting", "snap", 0.0)
        try:
            yield
        finally:
            if snap:
                self.engine.call("setting", "snap", snap)
            after = self.state().get("doc")
            if saved and after and after["id"] == saved[0]:
                self.engine.call("view", saved[1], saved[2], saved[3])

    def _gesture(self, points, modifiers=0, button=0):
        with self._gesture_view():
            self._actual_zoom(gesture=True)
            doc = self._doc()["doc"]

            def screen(point):
                return float(doc["x"] + point[0] * doc["zoom"]), float(doc["y"] + point[1] * doc["zoom"])

            x, y = screen(points[0])
            self.engine.call("pointer", POINTER_PRESS, x, y, button, modifiers)
            for point in points[1:]:
                x, y = screen(point)
                self.engine.call("pointer", POINTER_DRAG, x, y, button, modifiers)
            self.engine.call("pointer", POINTER_RELEASE, x, y, button, modifiers)

    def _select_tool(self, tool_id):
        self.engine.call("tool", TOOL_IDS.index(tool_id))

    @staticmethod
    def _modifiers(names):
        value = 0
        for name in names or ():
            if name not in MODIFIERS:
                raise CommandError(f"modificador desconhecido `{name}`; use shift, ctrl ou alt")
            value |= MODIFIERS[name]
        return value

    def _with_tool(self, tool_id, action):
        """Usa outra ferramenta só durante o comando e devolve a anterior."""
        previous = self.state()["tool"]
        self._select_tool(tool_id)
        try:
            return action()
        finally:
            self.engine.call("tool", previous)

    # ---- imagem composta ----

    def composite(self):
        """(bytes RGBA, largura, altura) da composição do documento ativo."""
        doc = self._doc()["doc"]
        pointer = self.engine.call("pixels")
        if not pointer:
            raise CommandError("composição indisponível")
        return C.string_at(pointer, doc["w"] * doc["h"] * 4), doc["w"], doc["h"]

    def preview_png(self, max_side=1024):
        rgba, width, height = self.composite()
        image = QImage(rgba, width, height, width * 4, QImage.Format.Format_RGBA8888).copy()
        if max(width, height) > max_side:
            image = image.scaled(max_side, max_side, Qt.AspectRatioMode.KeepAspectRatio,
                                 Qt.TransformationMode.SmoothTransformation)
        buffer = QBuffer()
        buffer.open(QIODevice.OpenModeFlag.WriteOnly)
        image.save(buffer, "PNG")
        return bytes(buffer.data()), image.width(), image.height()

    def inspect(self):
        state = self.state()
        out = {
            "documents": [{"index": i, "name": s.get("name"), "path": s.get("path") or None,
                           "dirty": bool(s.get("dirty")), "active": i == state["active"]}
                          for i, s in enumerate(state["sessions"])],
            "foreground": hex_color(state["fg"]), "background": hex_color(state["bg"]),
            "tool": TOOL_IDS[state["tool"]], "settings": state["settings"],
            # Os ids, não os rótulos da tela: é o que `layer.set blend=` aceita de volta.
            "blend_modes": state["blend_ids"], "document": None,
        }
        doc = state.get("doc")
        if doc:
            out["document"] = {
                "width": doc["w"], "height": doc["h"], "ppi": doc.get("ppi"),
                "active_layer": doc["active"], "selection": bool(doc["selection"]),
                "selection_bounds": doc.get("selection_bounds"),
                "history": doc["history"], "history_index": doc["history_index"],
                "guides": doc.get("guides", []), "channels": doc.get("channels", []),
                "quick_mask": bool(doc.get("quick_mask")),
                "layers": [self._layer_row(i, layer, state["blend_ids"]) for i, layer in enumerate(doc["layers"])],
            }
        return out

    @staticmethod
    def _layer_row(index, layer, blends):
        kind = layer.get("kind", 0)
        return {
            "index": index, "id": layer.get("id"), "name": layer["name"],
            "kind": LAYER_KINDS[kind] if 0 <= kind < len(LAYER_KINDS) else kind,
            "visible": bool(layer["visible"]), "locked": bool(layer["locked"]),
            "opacity": layer["opacity"], "blend": blends[layer["blend"]] if 0 <= layer["blend"] < len(blends) else None,
            "bounds": [layer["x"], layer["y"], layer["w"], layer["h"]], "parent_id": layer.get("parent_id", 0),
            "depth": layer.get("depth", 0), "mask": bool(layer["mask"]), "clipped": bool(layer.get("clipped")),
            "text": bool(layer["generated"]), "picked": bool(layer.get("picked")), "link": layer.get("link", 0),
            "smart": bool(layer.get("smart")),
        }

    # ---- texto (o Qt desenha as letras) ----

    def _ensure_gui(self):
        from PySide6.QtGui import QFontDatabase, QGuiApplication

        if QGuiApplication.instance() is not None:
            return
        if sys.platform not in ("win32", "darwin") and not (os.environ.get("DISPLAY") or os.environ.get("WAYLAND_DISPLAY")):
            os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
        self._gui = QGuiApplication(["openpixstudio-cli"])
        if not QFontDatabase.families() and sys.platform == "win32":  # offscreen no Windows não acha as fontes
            fonts = Path(os.environ.get("WINDIR", "C:/Windows")) / "Fonts"
            for face in ("segoeui.ttf", "segoeuib.ttf", "segoeuii.ttf", "segoeuiz.ttf", "arial.ttf", "consola.ttf"):
                QFontDatabase.addApplicationFont(str(fonts / face))


    # ---- efeitos (ajustes e filtros vêm do catálogo do motor) ----

    def _apply_effect(self, effect, values):
        self.engine.call("command", effect["command"])
        event = self.engine.call("dialog")
        if event == DIALOG_MESSAGE:
            raise CommandError(self.state().get("message") or f"{effect['id']}: recusado pelo motor")
        if event != DIALOG_EFFECT:  # efeito sem parâmetros: já aplicado
            return
        self._apply_effect_values(effect, values)

    def _apply_effect_values(self, effect, values):
        """Prévia aberta no motor: grava os valores e confirma (um estado no histórico); erro cancela."""
        try:
            for param in effect["params"]:
                if param["id"] not in values:
                    continue
                value = values[param["id"]]
                if param["type"] == "choice":
                    value = param["choices"].split("|").index(value)
                elif param["type"] == "color":
                    r, g, b = value
                    value = (r << 16) | (g << 8) | b
                self.engine.call("effect_set", param["id"], float(value))
            if "curves" in values:
                for channel, points in _curves(values["curves"]).items():
                    self.engine.set_curve(channel, points)
        except Exception:
            self.engine.call("effect_end", 0)
            raise
        self.engine.call("effect_end", 1)


def _curves(spec):
    out = {}
    for name, points in spec.items():
        if name not in CURVE_CHANNELS:
            raise CommandError(f"canal de curva desconhecido `{name}`; use {', '.join(CURVE_CHANNELS)}")
        if not isinstance(points, list) or not 2 <= len(points) <= CURVE_MAX_POINTS:
            raise CommandError(f"curva `{name}` precisa de 2 a {CURVE_MAX_POINTS} pontos")
        clean = []
        for point in points:
            if (not isinstance(point, (list, tuple)) or len(point) != 2
                    or any(isinstance(c, bool) or not isinstance(c, (int, float)) or not 0 <= c <= 1 for c in point)):
                raise CommandError(f"curva `{name}`: pontos [x, y] com valores de 0 a 1")
            clean.append((float(point[0]), float(point[1])))
        if any(b[0] <= a[0] for a, b in zip(clean, clean[1:])):
            raise CommandError(f"curva `{name}`: x precisa crescer de um ponto ao seguinte")
        out[CURVE_CHANNELS.index(name)] = clean
    return out
