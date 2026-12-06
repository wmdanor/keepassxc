# Agent Development Guide

This repository uses a two-branch stacked layout off `develop` so the minimal upstream-ready UI/theme switcher stays isolated from the experimental Modern GUI and agent tooling.

## Stacked Branch Topology

```text
develop
  └── feature/ui-switcher         # Upstream-clean C++/Qt changes ONLY
        └── feature/alternative-gui   # Experimental Modern GUI + VaultSession + agent tooling
```

### Strict Separation Rules
- **`feature/ui-switcher`** is the upstream PR candidate. Keep it strictly limited to C++/Qt UI & test code:
  - `GuiFrontendRegistry` (`src/gui/GuiFrontend.{h,cpp}`), `Config::GUI_Interface`, and `Application::activeGuiInterface()`
  - Settings General & Classic `View -> Interface` / `View -> Theme` switchers
  - Shared dialog/icon null-`MainWindow` guards and runtime `BaseStyle::applicationStyleSheet()` theme-switch fix
  - **NEVER** commit `src/gui2/`, `src/core/VaultSession.*`, `AGENTS.md`, or `scripts/dev/` onto `feature/ui-switcher`.
- **`feature/alternative-gui`** stacks on top of `feature/ui-switcher` and holds:
  - `AGENTS.md` and `scripts/dev/`
  - Frontend-agnostic `VaultSession` & helpers (`src/core/VaultSession.{h,cpp}`, `src/core/DatabaseSave.h`, `tests/TestVaultSession.cpp`)
  - The experimental Modern GUI (`src/gui2/*`, `keepassxc_gui_2` target, `tests/gui/TestModernGui.cpp`) registered via `registerModernFrontend()`.

### Updating the Stack
When adding or revising commits on `feature/ui-switcher`:
```bash
git checkout feature/alternative-gui
git rebase feature/ui-switcher
git push --force-with-lease origin feature/alternative-gui
```
Only use `--force-with-lease` on `feature/alternative-gui` after restacking; never force-push `develop` or rewrite shared upstream history.

---

## Quick Commands

| Task | Command |
| :--- | :--- |
| Configure `build/` (Ninja + safe `ccache`) | `./scripts/dev/configure.sh` |
| Build everything | `cmake --build build -j"$(nproc)"` |
| Fast inner-loop tests (`testconfig`, `testvaultsession`, `testgui`, `testguimodern`) | `./scripts/dev/test.sh quick` |
| All non-GUI unit tests (`ctest`) | `./scripts/dev/test.sh unit` |
| Xvfb GUI + CLI tests (excludes `testguifdosecrets` hang) | `./scripts/dev/test.sh gui` |
| Config & `KEEPASSXC_GUI` smoke launches (`default_classic`, `config_modern`, `env_override_classic`) | `./scripts/dev/test.sh smoke` |
| Full verification (`unit` + `gui` + `smoke`) | `./scripts/dev/test.sh all` |
| Line-scoped format check against `feature/ui-switcher` | `./scripts/dev/format.sh --check --base feature/ui-switcher` |
| Auto-format only your changed C++ lines | `./scripts/dev/format.sh` |
| Capture headless Light/Dark Modern GUI screenshots (+ optional MP4/GIF) | `./scripts/dev/capture-modern.sh /tmp/modern-verify [--video]` |

---

## Architecture & Module Map

- **`src/gui/GuiFrontend.{h,cpp}`**: Pluggable `GuiFrontendRegistry` (`classicId()`, `registerFrontend()`, `hasMultipleFrontends()`, `resolveId()`, `isOverriddenByEnv()`, `persistId()`). Hides Interface switcher UI automatically when only Classic is linked.
- **`src/main.cpp`**: Registers Classic (`MainWindow`) and, on `feature/alternative-gui`, calls `registerModernFrontend()`; preserves `--config`, `--localconfig`, and `--allow-screencapture` across `RESTART_EXITCODE`.
- **`src/gui/Application.{h,cpp}` & `src/gui/styles/base/BaseStyle.{h,cpp}`**: Tracks `activeGuiInterface()`, applies font sizes, and applies `BaseStyle::applicationStyleSheet()` outside `QApplication::setStyle()`.
- **`src/gui/MainWindow.{ui,h,cpp}` & `src/gui/ApplicationSettingsWidget.{h,cpp}`**: Classic `View -> Theme` / dynamic `View -> Interface` menus and Settings -> General dropdowns.
- **`src/core/VaultSession.{h,cpp}` & `src/core/DatabaseSave.h`**: Frontend-agnostic vault unlock/save, search, TOTP, password generator, and shared DB operations (`Database::saveAs`, `EntrySearcher`).
- **`src/gui2/ModernFrontend.{h,cpp}`**: Registers the `"modern"` frontend into `GuiFrontendRegistry`.
- **`src/gui2/ModernWindow.{h,cpp}`**: Modern 3-pane Qt Widgets window (vault sidebar filters, entry list, live preview, inline editor, Theme/Interface toolbar menu).
- **`src/gui2/ModernTheme.{h,cpp}`**: Palette-derived light/dark surface tokens and QSS stylesheet builder.
- **`src/gui2/EntryEditorWidget.{h,cpp}`, `CustomFieldsEditor.{h,cpp}`, `PasswordGeneratorPanel.{h,cpp}`, `ClassicBridge.{h,cpp}`**: In-pane entry editor, inline password/passphrase generator drawer, and dialogs bridged from Classic KeePassXC (`DatabaseSettingsDialog`, `ApplicationSettingsWidget`, `DatabaseReportsDialog`, import/export).
- **Tests**:
  - `tests/TestConfig.{h,cpp}` (`testGuiInterfaceConfig`)
  - `tests/TestVaultSession.cpp` (`testvaultsession`)
  - `tests/gui/TestGui.{h,cpp}` (`testGuiFrontendRegistryAndThemeSettings`)
  - `tests/gui/TestModernGui.cpp` (`testguimodern`)

---

## Build, Qt 6 & Headless Xvfb Gotchas

1. **Do NOT flip `-DCMAKE_CXX_COMPILER_LAUNCHER=ccache` on an existing `build/`**: Changing compiler launcher flags invalidates precompiled headers and objects across all ~589 targets. `./scripts/dev/configure.sh` inspects `build/CMakeCache.txt` first and only adds `ccache` on fresh build directories or matching caches.
2. **System packages**:
   - Ubuntu / Debian: `libbotan-2-dev` (or `libbotan-3-dev`), `qt6-base-dev`, `qt6-svg-dev`, `ninja-build`, `ccache`, `xvfb`
   - Fedora: `botan2-devel` (or `botan3-devel`), `qt6-qtbase-devel`, `qt6-qtsvg-devel`, `ninja-build`, `ccache`, `xorg-x11-server-Xvfb`
3. **Always run GUI tests under Xvfb**: `xvfb-run -a --server-args="-screen 0 1280x800x24" ...`. Set `QT_QPA_PLATFORM=offscreen` only for non-X11 tests; Xvfb is preferred for `TestGui` / `TestModernGui` focus and geometry behavior.
4. **`testguifdosecrets` exclusion**: In bare Xvfb (without a full desktop Secret Service daemon), `TestGuiFdoSecrets::testServiceSearchBlockingUnlock` hangs until CTest timeout. `./scripts/dev/test.sh gui` explicitly excludes `testguifdosecrets`.
5. **Expected environment skips**:
   - `TestCli::testYubiKeyOption()` skips when no hardware YubiKey is attached.
   - `TestGui::testTrayRestoreHide()` skips under Xvfb (`QSystemTrayIcon::isSystemTrayAvailable() == false`).
6. **Phantom style `QMenu` sections**: KeePassXC's `BaseStyle.cpp` ignores header text passed to `QMenu::addSection()`. Use disabled non-checkable `QAction` headers when adding section titles inside `QMenu`.
7. **Runtime `applyTheme()` crash hazard**: Never call `app->setStyleSheet(...)` inside `QStyle::polish(QApplication*)`. Replacing `QStyleSheetStyle` re-entrantly during `QApplication::setStyle()` leaves stale style pointers on hidden widgets (such as `ImportWizard`'s `QGroupBox`) and crashes in `QGroupBox::event()` when `applyFontSize()` runs. Keep stylesheet clearing/application outside `setStyle()` via `BaseStyle::applicationStyleSheet()`.
8. **Pre-existing `TagsEdit.cpp` formatting drift**: `src/gui/tag/TagsEdit.cpp` has pre-existing upstream style differences and is excluded in `cmake/CLangFormat.cmake`. Always use `./scripts/dev/format.sh` (line-scoped on modified tracked files) rather than running `clang-format -i` blindly across shared Classic files.
9. **Comment hygiene**: Preserve existing comments and docstrings unrelated to your changes.

---

## Versioning & Release Notes

- Document releases and fork changes in [`RELEASE_NOTES.md`](RELEASE_NOTES.md) on `feature/alternative-gui`; never modify upstream [`CHANGELOG.md`](CHANGELOG.md).
- Use annotated SemVer 2.0 prerelease tags matching each branch track:
  - `2.8.0-ui-switcher.<N>` at verified tips of `feature/ui-switcher`
  - `2.8.0-modern-gui.<N>` at verified tips of `feature/alternative-gui`
- `CMakeLists.txt` automatically reads `git tag --points-at HEAD` when a tag contains `[0-9]+\.[0-9]+\.[0-9]+`, preserves `KEEPASSXC_BUILD_TYPE=Snapshot` due to the prerelease suffix, and strips `-.*$` for `KEEPASSXC_VERSION_CLEAN`.

---

## Definition of Done

- [ ] Code compiles cleanly with `cmake --build build -j"$(nproc)"` with zero new warnings.
- [ ] `./scripts/dev/format.sh --check` (or `--base feature/ui-switcher`) passes cleanly.
- [ ] `./scripts/dev/test.sh all` passes (`unit`, `gui` under Xvfb, and all 3 `smoke` launches).
- [ ] For visual or layout edits in `src/gui2/`, run `./scripts/dev/capture-modern.sh /tmp/modern-verify` and visually inspect the affected Light/Dark PNGs.
- [ ] `git status --short` is clean and changes are committed on the correct branch (`feature/ui-switcher` vs `feature/alternative-gui`).
