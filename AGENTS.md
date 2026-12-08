# Agent Development Guide

This repository maintains all fork additions on a single feature branch, `feature/alternative-gui`, branched off upstream `develop` (`origin/develop`).

## Branch Topology & Upstream Hygiene

```text
origin/develop                # Upstream KeePassXC history (unchanged)
  └── feature/alternative-gui # UI switcher + VaultSession + Modern GUI + agent tooling
```

### Maintenance Guidelines
- **`feature/alternative-gui`** holds all fork changes:
  - Runtime UI/theme switcher (`GuiFrontendRegistry` in `src/gui/GuiFrontend.{h,cpp}`, `Config::GUI_Interface`, Settings/View switchers, null-`MainWindow` guards, runtime `BaseStyle::applicationStyleSheet()` theme-switch fix)
  - Frontend-agnostic `VaultSession` & helpers (`src/core/VaultSession.{h,cpp}`, `src/core/DatabaseSave.h`, `tests/TestVaultSession.cpp`)
  - The Modern GUI (`src/gui2/*`, `keepassxc_gui_2` target, `tests/gui/TestModernGui.cpp`) registered via `registerModernFrontend()`
  - `AGENTS.md`, `RELEASE_NOTES.md`, `.agents/skills/`, and `scripts/dev/`
- Keep edits to existing upstream files minimal and isolated (never modify upstream `CHANGELOG.md`), so rebasing or merging upstream `origin/develop` updates and security fixes stays low-conflict.
- Never rewrite shared upstream history on `develop`.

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
| Line-scoped format check (`HEAD` or `--base <commit>`) | `./scripts/dev/format.sh --check` |
| Auto-format only your changed C++ lines | `./scripts/dev/format.sh` |
| Capture headless Light/Dark Modern GUI screenshots (+ optional MP4/GIF) | `./scripts/dev/capture-modern.sh /tmp/modern-verify [--video]` |

---

## Reusable Skills & Auto-Application Policy

Canonical skill definitions live in [`.agents/skills/`](.agents/skills/) (and are registered in the local agent skill library). Load a skill via `lookup_skill` when available, or read `.agents/skills/<name>/SKILL.md` directly.

| Skill | Repo Path | Policy | Trigger Condition |
| :--- | :--- | :--- | :--- |
| `quota-checkpoint-delivery` | `.agents/skills/quota-checkpoint-delivery/SKILL.md` | **Auto-apply** | Any multi-step feature, refactor, or task spanning 3+ files or >1 milestone, or when quota/session resumability helps. |
| `keepassxc-sync-upstream` | `.agents/skills/keepassxc-sync-upstream/SKILL.md` | **Auto-apply** | Any upstream KeePassXC sync, merge, rebase, or upstream drift inspection (`develop` or release tags) into `feature/alternative-gui`. |
| `keepassxc-fork-release` | `.agents/skills/keepassxc-fork-release/SKILL.md` | **Auto-apply** | Preparing a verified milestone release, updating `RELEASE_NOTES.md` for a release, or cutting an annotated `2.8.0-modern-gui.<N>` tag. |
| `gui-visual-ux-audit` | `.agents/skills/gui-visual-ux-audit/SKILL.md` | **Auto-apply** | Any visual, layout, widget, icon, QSS, or theme-token edit in `src/gui2/` (or diagnosing wrapping, horizontal scrollbars, clipping, contrast, or focus bugs). |
| `keepassxc-local-build-install` | `.agents/skills/keepassxc-local-build-install/SKILL.md` | **Auto-apply** | When the user asks how to compile, update, or locally install the latest version of the fork (including side-by-side installation and desktop launcher setup), or asks for the latest build/install command. |
| `deep-security-audit` | `.agents/skills/deep-security-audit/SKILL.md` | **Explicit request ONLY (never auto-apply)** | Deep security audits are token-/quota-expensive. Invoke **only** when the user explicitly requests a security audit (or asks to resume an existing security audit checkpoint). |

### Auto-Application Guidelines
- **Apply the 5 auto-apply skills proactively based on judgement:** Do not wait for the user to explicitly name them when a task clearly matches their trigger condition.
- **Never auto-invoke `deep-security-audit`:** During normal feature work or upstream syncs, keep standard security hygiene (and use `keepassxc-sync-upstream`'s security sweep during syncs). If you notice a broader security concern warranting a full audit, mention it briefly and wait for explicit user approval before running `deep-security-audit`.
- **Keep repo and skill registry in sync:** Treat `.agents/skills/<name>/SKILL.md` as the source of truth when editing a skill, and re-sync via `save_skill` / `update_skill` when changing instructions.

---

## Architecture & Module Map

- **`src/gui/GuiFrontend.{h,cpp}`**: Pluggable `GuiFrontendRegistry` (`classicId()`, `registerFrontend()`, `hasMultipleFrontends()`, `resolveId()`, `isOverriddenByEnv()`, `persistId()`). Hides Interface switcher UI automatically when only Classic is linked.
- **`src/main.cpp`**: Registers Classic (`MainWindow`) and Modern (`registerModernFrontend()`); preserves `--config`, `--localconfig`, and `--allow-screencapture` across `RESTART_EXITCODE`.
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
- Use annotated SemVer 2.0 prerelease tags (`2.8.0-modern-gui.<N>`) at verified tips of `feature/alternative-gui`.
- `CMakeLists.txt` automatically reads `git tag --points-at HEAD` when a tag contains `[0-9]+\.[0-9]+\.[0-9]+`, preserves `KEEPASSXC_BUILD_TYPE=Snapshot` due to the prerelease suffix, and strips `-.*$` for `KEEPASSXC_VERSION_CLEAN`.

---

## Definition of Done

- [ ] Code compiles cleanly with `cmake --build build -j"$(nproc)"` with zero new warnings.
- [ ] `./scripts/dev/format.sh --check` (or `--base <commit>`) passes cleanly.
- [ ] `./scripts/dev/test.sh all` passes (`unit`, `gui` under Xvfb, and all 3 `smoke` launches).
- [ ] For visual or layout edits in `src/gui2/`, run `./scripts/dev/capture-modern.sh /tmp/modern-verify` and visually inspect the affected Light/Dark PNGs.
- [ ] `git status --short` is clean and changes are committed on `feature/alternative-gui`.
