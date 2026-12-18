"""Instalador: pacote, instalação, atualização, remoção e a janela, sem tocar no sistema real.

Atalhos e registro passam por uma integração falsa que só anota as chamadas; a única
coisa real do Windows testada aqui é criar um atalho .lnk numa pasta temporária.
"""

import contextlib
import io
import json
import os
from pathlib import Path
import sys
import tempfile
import unittest
import zipfile
from unittest.mock import patch

os.environ.setdefault("QT_QPA_PLATFORM", "offscreen")
sys.path.insert(0, str(Path(__file__).resolve().parents[1]))

from PySide6.QtCore import QEvent
from PySide6.QtWidgets import QApplication
from ui.translations import SOURCE_LANGUAGE, set_language

# Os rótulos conferidos aqui são os do código, em português; a cobertura dos
# catálogos fica em tests/test_i18n.py. Vale antes de importar a interface:
# há tabelas montadas no import.
set_language(SOURCE_LANGUAGE)

from ui.installer import system
from ui.installer.wizard import InstallerWindow, main

APP = QApplication.instance() or QApplication([])


class FakeIntegration(system.WindowsIntegration):
    def __init__(self, folder):
        super().__init__()
        self.enabled = False
        self.folder = Path(folder)
        self.calls = []

    def start_menu_dir(self):
        return self.folder / "menu"

    def desktop_dir(self):
        return self.folder / "desktop"

    def create_shortcut(self, link, target):
        Path(link).parent.mkdir(parents=True, exist_ok=True)
        Path(link).write_text(str(target), encoding="utf-8")
        self.calls.append(("shortcut", str(link)))
        return True

    def write_uninstall_entry(self, values):
        self.calls.append(("uninstall_entry", values))

    def remove_uninstall_entry(self):
        self.calls.append(("remove_uninstall_entry",))

    def associate(self, exe):
        self.calls.append(("associate", str(exe)))

    def unassociate(self):
        self.calls.append(("unassociate",))

    def remove_preferences(self):
        self.calls.append(("remove_preferences",))


def make_app(folder, files):
    for name, data in files.items():
        path = Path(folder) / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
    return Path(folder)


class InstallerSystem(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="openpixstudio-installer-")
        self.root = Path(self.tmp.name)
        self.integration = FakeIntegration(self.root / "system")
        source = make_app(self.root / "dist", {
            "OpenPixStudio.exe": b"MZ-app", "_internal/core.dll": b"core", "_internal/assets/icon.svg": b"<svg/>",
        })
        self.payload = self.root / "payload.zip"
        self.assertEqual(system.build_payload(source, self.payload), 3)
        self.target = self.root / "Programs" / "OpenPix Studio"

    def tearDown(self):
        self.tmp.cleanup()

    def install(self, payload=None, **options):
        opts = system.InstallOptions(self.target, **options)
        steps = list(system.Installation(payload or self.payload, opts, "0.5.0", self.integration).steps())
        self.assertEqual(steps[-1][0], steps[-1][1])  # termina em 100%
        return steps

    def test_install_writes_files_marker_shortcuts_and_registry(self):
        self.install()
        self.assertEqual((self.target / "OpenPixStudio.exe").read_bytes(), b"MZ-app")
        self.assertTrue((self.target / "_internal/assets/icon.svg").exists())
        marker = system.read_marker(self.target)
        self.assertEqual(marker.version, "0.5.0")
        self.assertIn("_internal/core.dll", marker.files)
        self.assertTrue(marker.associated)
        self.assertEqual(len(marker.shortcuts), 2)
        entry = next(call[1] for call in self.integration.calls if call[0] == "uninstall_entry")
        self.assertEqual(entry["DisplayName"], "OpenPix Studio")
        self.assertIn("--uninstall", entry["UninstallString"])
        self.assertIn(str(self.target), entry["UninstallString"])
        self.assertTrue(entry["DisplayIcon"].endswith("OpenPixStudio.exe"))
        self.assertIn(("associate", str(self.target / "OpenPixStudio.exe")), self.integration.calls)

    def test_options_and_files_only_install(self):
        self.install(desktop=False, associate=False)
        kinds = [call[0] for call in self.integration.calls]
        self.assertEqual(kinds.count("shortcut"), 1)
        self.assertNotIn("associate", kinds)
        self.integration.calls.clear()
        self.install(system=False)
        self.assertEqual(self.integration.calls, [])
        self.assertTrue((self.target / "OpenPixStudio.exe").exists())

    def test_update_removes_files_the_new_version_dropped(self):
        self.install()
        (self.target / "meu projeto.opx").write_text("do usuário", encoding="utf-8")
        newer = make_app(self.root / "dist2", {"OpenPixStudio.exe": b"MZ-v2", "_internal/core.dll": b"core2"})
        payload2 = self.root / "payload2.zip"
        system.build_payload(newer, payload2)
        self.install(payload=payload2)
        self.assertEqual((self.target / "OpenPixStudio.exe").read_bytes(), b"MZ-v2")
        self.assertFalse((self.target / "_internal/assets").exists())  # a versão nova não traz mais
        self.assertTrue((self.target / "meu projeto.opx").exists())     # arquivo alheio fica

    def test_zip_slip_is_refused(self):
        evil = self.root / "evil.zip"
        with zipfile.ZipFile(evil, "w") as archive:
            archive.writestr("OpenPixStudio.exe", b"MZ")
            archive.writestr("../fora.txt", b"x")
        steps = system.Installation(evil, system.InstallOptions(self.target), "0.5.0", self.integration).steps()
        with self.assertRaises(ValueError):
            list(steps)
        self.assertFalse((self.target.parent / "fora.txt").exists())

    def test_uninstall_removes_only_what_was_installed(self):
        self.install()
        (self.target / "nota.txt").write_text("do usuário", encoding="utf-8")
        self.integration.calls.clear()
        steps = list(system.Uninstallation(self.target, self.integration, remove_preferences=True).steps())
        self.assertEqual(steps[-1][0], steps[-1][1])
        self.assertFalse((self.target / "OpenPixStudio.exe").exists())
        self.assertFalse((self.target / "_internal").exists())
        self.assertFalse((self.target / system.MARKER).exists())
        self.assertTrue((self.target / "nota.txt").exists())  # a pasta fica porque não está vazia
        kinds = [call[0] for call in self.integration.calls]
        self.assertEqual(kinds, ["remove_uninstall_entry", "unassociate", "remove_preferences"])
        self.assertFalse(any((self.root / "system").rglob("*.lnk")))
        (self.target / "nota.txt").unlink()
        self.install()
        list(system.Uninstallation(self.target, self.integration).steps())
        self.assertFalse(self.target.exists())  # vazia: a pasta também sai

    def test_uninstall_without_installation_fails_cleanly(self):
        steps = system.Uninstallation(self.root / "nada", self.integration).steps()
        with self.assertRaises(FileNotFoundError):
            list(steps)

    def test_silent_command_line(self):
        code = main(["--silent", "--payload", str(self.payload), "--target", str(self.target), "--no-system"])
        self.assertEqual(code, 0)
        self.assertTrue((self.target / "OpenPixStudio.exe").exists())
        self.assertEqual(main(["--silent", "--uninstall", "--target", str(self.target), "--no-system"]), 0)
        self.assertFalse(self.target.exists())
        with contextlib.redirect_stderr(io.StringIO()) as errors:  # sem instalação: falha com aviso
            self.assertEqual(main(["--silent", "--uninstall", "--target", str(self.target), "--no-system"]), 1)
        self.assertIn("Não há instalação", errors.getvalue())

    @unittest.skipUnless(sys.platform == "win32", "o cmd é do Windows")
    def test_delayed_removal_deletes_a_file_with_spaces(self):
        folder = self.root / "pasta com espaço (x86)"
        folder.mkdir()
        victim = folder / "Desinstalar OpenPix Studio.exe"
        victim.write_bytes(b"MZ")
        import subprocess
        subprocess.run(system.removal_command(victim, folder), creationflags=0x08000000, check=False, timeout=30)
        self.assertFalse(victim.exists())
        self.assertFalse(folder.exists())

    @unittest.skipUnless(sys.platform == "win32", "o cmd é do Windows")
    def test_delayed_removal_waits_until_the_file_is_released(self):
        import subprocess
        import time
        folder = self.root / "travado"
        folder.mkdir()
        victim = folder / "Desinstalar OpenPix Studio.exe"
        victim.write_bytes(b"MZ")
        handle = open(victim, "rb")  # como o executável em uso: o Windows não deixa apagar
        process = subprocess.Popen(system.removal_command(victim, folder), creationflags=0x08000000)
        time.sleep(1.5)
        self.assertTrue(victim.exists())
        handle.close()
        process.wait(timeout=30)
        self.assertFalse(victim.exists())
        self.assertFalse(folder.exists())

    def test_marker_records_scope_and_removal_uses_it(self):
        self.install(all_users=True)
        self.assertTrue(system.read_marker(self.target).all_users)
        scopes = []

        def integration(all_users=False):
            scopes.append(all_users)
            return self.integration

        with patch.object(system, "WindowsIntegration", side_effect=integration):
            list(system.Uninstallation(self.target).steps())
        self.assertEqual(scopes, [True])
        self.assertFalse(self.target.exists())

    def test_find_installation_prefers_the_registry_and_reads_the_scope(self):
        self.install(all_users=True)
        elsewhere = self.root / "padrao"

        class Registry:
            def __init__(self, all_users=False):
                self.all_users = all_users

            def registered_location(inner):
                return self.target if inner.all_users else None

        with patch.object(system, "default_install_dir", return_value=elsewhere):
            self.assertEqual(system.find_installation(Registry), (self.target, True))
            self.assertIsNone(system.find_installation(lambda all_users: Registry(False)))

    def test_scope_folders(self):
        machine, user = system.WindowsIntegration(True), system.WindowsIntegration(False)
        self.assertIn("ProgramData", str(machine.start_menu_dir()))
        self.assertTrue(str(machine.desktop_dir()).endswith("Desktop"))
        self.assertNotEqual(machine.start_menu_dir(), user.start_menu_dir())
        self.assertEqual(system.default_install_dir(True), system.program_files() / system.APP_NAME)
        self.assertIn("Programs", str(system.default_install_dir(False)))

    @unittest.skipUnless(sys.platform == "win32", "administrador é do Windows")
    def test_silent_all_users_requires_admin(self):
        with patch.object(system, "is_admin", return_value=False), \
                contextlib.redirect_stderr(io.StringIO()) as errors:
            code = main(["--silent", "--all-users", "--payload", str(self.payload), "--target", str(self.target)])
        self.assertEqual(code, 1)
        self.assertIn("administrador", errors.getvalue())
        self.assertFalse(self.target.exists())

    @unittest.skipUnless(sys.platform == "win32", "atalhos .lnk são do Windows")
    def test_real_shortcut_in_temporary_folder(self):
        self.install(system=False)
        link = self.root / "atalhos" / "OpenPix Studio.lnk"
        self.assertTrue(system.WindowsIntegration().create_shortcut(link, self.target / "OpenPixStudio.exe"))
        self.assertTrue(link.exists() and link.stat().st_size > 0)


class InstallerWindowFlow(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory(prefix="openpixstudio-installer-")
        self.root = Path(self.tmp.name)
        source = make_app(self.root / "dist", {"OpenPixStudio.exe": b"MZ", "_internal/a.dll": b"a"})
        self.payload = self.root / "payload.zip"
        system.build_payload(source, self.payload)
        self.target = self.root / "OpenPix Studio"
        self.integration = FakeIntegration(self.root / "system")

    def tearDown(self):
        APP.sendPostedEvents(None, QEvent.Type.DeferredDelete)
        APP.processEvents()
        self.tmp.cleanup()

    def run_until_idle(self, window):
        while window.busy:
            APP.processEvents()

    def test_install_then_uninstall_through_the_window(self):
        window = InstallerWindow(payload=self.payload, target=self.target, light=False, integration=self.integration)
        window.show()
        self.assertEqual(window.install_button.text(), "Instalar")
        window.desktop.setChecked(False)
        window.install_button.click()
        self.assertIs(window.pages.currentWidget(), window.progress_page)
        window.close()  # fechar durante a instalação é ignorado
        self.assertTrue(window.isVisible())
        self.run_until_idle(window)
        self.assertIs(window.pages.currentWidget(), window.done_page)
        self.assertIn("menu Iniciar", window.done_lead.text())
        self.assertNotIn("área de trabalho", window.done_lead.text())
        window.open_now.setChecked(False)
        with patch.object(system, "launch") as launch:
            window.finish()
            launch.assert_not_called()
        self.assertTrue((self.target / "OpenPixStudio.exe").exists())

        again = InstallerWindow(payload=self.payload, target=self.target, light=True, integration=self.integration)
        self.assertEqual(again.install_button.text(), "Atualizar")
        again.deleteLater()

        remover = InstallerWindow(target=self.target, uninstall=True, light=True, integration=self.integration)
        remover.show()
        remover.uninstall_button.click()
        self.run_until_idle(remover)
        self.assertIs(remover.pages.currentWidget(), remover.done_page)
        self.assertFalse(self.target.exists())
        remover.finish()

    def test_missing_payload_is_reported(self):
        window = InstallerWindow(payload=self.root / "nao-existe.zip", target=self.target, integration=self.integration)
        with patch("ui.installer.wizard.QMessageBox.critical") as critical:
            window.install_button.click()
            critical.assert_called_once()
        self.assertFalse(window.busy)
        self.assertFalse(self.target.exists())
        window.deleteLater()

    def test_theme_toggle(self):
        window = InstallerWindow(payload=self.payload, target=self.target, light=False, integration=self.integration)
        window.toggle_theme()
        self.assertTrue(window.light)
        self.assertEqual(window.header.theme_button.property("iconName"), "moon")
        window.deleteLater()

    def installed(self, all_users=False):
        options = system.InstallOptions(self.target, all_users=all_users)
        system.run_all(system.Installation(self.payload, options, "0.4.0", self.integration).steps())

    def test_existing_installation_offers_uninstall_in_the_installer(self):
        self.installed()
        window = InstallerWindow(payload=self.payload, target=self.target, integration=self.integration)
        window.show()
        self.assertEqual(window.install_button.text(), "Atualizar")
        self.assertTrue(window.scope_me.isChecked())  # o escopo da instalação encontrada
        self.assertIn("0.4.0", window.note.text())
        window.target_edit.setText(str(self.root / "Outra pasta"))  # outro lugar: avisa da instalação que fica
        self.assertEqual(window.install_button.text(), "Instalar")
        self.assertIn("Desinstalar…", window.note.text())
        window.target_edit.setText(str(self.target))
        window.remove_button.click()
        self.assertIs(window.pages.currentWidget(), window.confirm_page)
        self.assertEqual(window.windowTitle(), "Desinstalar OpenPix Studio")
        window.back_to_options()  # "Voltar" não remove nada
        self.assertIs(window.pages.currentWidget(), window.options_page)
        self.assertTrue((self.target / "OpenPixStudio.exe").exists())
        window.remove_button.click()
        window.uninstall_button.click()
        self.run_until_idle(window)
        self.assertIs(window.pages.currentWidget(), window.done_page)
        self.assertFalse(self.target.exists())
        with patch.object(system, "launch") as launch:
            window.finish()
            launch.assert_not_called()

    def test_fresh_install_has_no_uninstall_button(self):
        window = InstallerWindow(payload=self.payload, target=self.target, integration=self.integration)
        self.assertFalse(hasattr(window, "remove_button"))
        self.assertEqual(window.install_button.text(), "Instalar")
        window.deleteLater()

    def test_scope_switch_changes_the_default_folder_only(self):
        window = InstallerWindow(payload=self.payload, all_users=True, integration=self.integration,
                                 locate=lambda: None)
        self.assertEqual(window.target(), system.default_install_dir(True))
        self.assertIn("administrador", window.note.text())
        window.scope_me.setChecked(True)
        self.assertEqual(window.target(), system.default_install_dir(False))
        self.assertIn("sem pedir", window.note.text())
        window.target_edit.setText(str(self.target))
        window.scope_all.setChecked(True)
        self.assertEqual(window.target(), self.target)  # pasta escolhida pelo usuário fica
        window.deleteLater()

    def test_all_users_relaunches_elevated_with_the_choices(self):
        window = InstallerWindow(payload=self.payload, target=self.target, all_users=True, light=True,
                                 integration=self.integration)
        window.show()
        window.desktop.setChecked(False)
        with patch.object(InstallerWindow, "_needs_elevation", return_value=True), \
                patch.object(system, "relaunch_elevated", return_value=True) as relaunch:
            window.install_button.click()
        arguments = relaunch.call_args[0][0]
        for expected in ("--all-users", "--auto", "--light", "--no-desktop", str(self.target), str(self.payload)):
            self.assertIn(expected, arguments)
        self.assertNotIn("--no-start-menu", arguments)
        self.assertFalse(window.isVisible())  # a cópia elevada continua
        self.assertFalse(self.target.exists())

    def test_refused_elevation_keeps_the_window(self):
        window = InstallerWindow(payload=self.payload, target=self.target, all_users=True,
                                 integration=self.integration)
        window.show()
        with patch.object(InstallerWindow, "_needs_elevation", return_value=True), \
                patch.object(system, "relaunch_elevated", return_value=False), \
                patch("ui.installer.wizard.QMessageBox.warning") as warning:
            window.install_button.click()
            warning.assert_called_once()
        self.assertTrue(window.isVisible())
        self.assertIs(window.pages.currentWidget(), window.options_page)
        window.deleteLater()

    def test_auto_starts_and_never_loops_on_elevation(self):
        window = InstallerWindow(payload=self.payload, target=self.target, all_users=False, auto=True,
                                 integration=self.integration)
        window.show()
        APP.processEvents()  # o --auto começa sozinho
        self.run_until_idle(window)
        self.assertIs(window.pages.currentWidget(), window.done_page)
        stuck = InstallerWindow(payload=self.payload, target=self.root / "outra", all_users=True, auto=True,
                                integration=self.integration)
        with patch.object(InstallerWindow, "_needs_elevation", return_value=True), \
                patch.object(system, "relaunch_elevated") as relaunch, \
                patch("ui.installer.wizard.QMessageBox.warning") as warning:
            stuck.show()
            APP.processEvents()
            relaunch.assert_not_called()  # já é a cópia elevada: não abre outra
            warning.assert_called_once()
        stuck.deleteLater()
        window.deleteLater()


if __name__ == "__main__":
    unittest.main()
