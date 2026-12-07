# Release Notes

All fork additions live on a single active branch, `feature/alternative-gui`, off upstream KeePassXC `develop` (`2bc4c18`), versioned with SemVer 2.0 prerelease tags:

- **`2.8.0-modern-gui.<N>`** (`feature/alternative-gui`): Includes the runtime GUI frontend registry / interface & theme switcher, `VaultSession` core layer, `ClassicBridge`, the Modern Qt Widgets frontend (`src/gui2/`), and agentic development tooling. (The earlier `feature/ui-switcher` stack branch was consolidated into `feature/alternative-gui`.)

Upstream [`CHANGELOG.md`](CHANGELOG.md) is left untouched so rebases/merges from `origin/develop` stay conflict-free.

---

## 2.8.0-modern-gui.1 (2026-12-06)

Branch: `feature/alternative-gui` (originally stacked on [`2.8.0-ui-switcher.1`](#280-ui-switcher1-2026-12-06), now consolidated)

### Highlights
- **Experimental Modern GUI (`src/gui2/`)**: Registered via `registerModernFrontend()` into `GuiFrontendRegistry` and built into `keepassxc_gui_2`. Provides a 3-pane Qt Widgets layout (group/filter sidebar, searchable entry list with favicons/icons, live entry preview with TOTP countdown and quick copy, and an inline entry editor with a collapsible password/passphrase generator drawer).
- **Frontend-agnostic Vault Core (`VaultSession`)**: Added `src/core/VaultSession.{h,cpp}` and `src/core/DatabaseSave.h` to decouple database unlock/save, search filtering, live TOTP updates, and password/passphrase generation from Classic widgets.
- **Classic Dialog Bridging (`ClassicBridge`)**: Reuses proven Classic KeePassXC dialogs for Application Settings, Database Settings, Database Reports, and Import/Export workflows directly from the Modern UI.
- **Theme & Interface Switcher Integration**: Modern toolbar `Theme` menu dynamically populates all registered interfaces (`GuiFrontendRegistry::frontends()`) alongside live Automatic / Light / Dark / Classic color theme switching.
- **Agentic Development Setup (`AGENTS.md`, `scripts/dev/`)**: Added `AGENTS.md` plus `configure.sh` (Ninja + non-destructive `ccache`), `format.sh` (line-scoped `clang-format`), `test.sh` (`quick`/`unit`/`gui`/`smoke`/`all` under Xvfb), and `capture-modern.sh` (headless Light/Dark screenshot and MP4/GIF harness).
- **Test Coverage**: Added `testvaultsession` (`tests/TestVaultSession.cpp`) and `testguimodern` (`tests/gui/TestModernGui.cpp`).

### How to Launch
- Temporary launch via environment variable: `KEEPASSXC_GUI=modern keepassxc`
- Persistent switch via Classic menu: **View → Interface → Modern** or **Settings → General → Interface**
- Switch back at any time via Modern **Theme → Classic (requires restart)**, **Settings → General → Interface**, or `KEEPASSXC_GUI=classic keepassxc`

### Known Limitations
- Experimental interface track: Classic remains the default when `GUI/Interface` is unset.
- Some secondary workflows (browser setup, auto-type details, YubiKey edge cases) open bridged Classic dialogs or require the Classic interface while incremental replacement continues.

---

## 2.8.0-ui-switcher.1 (2026-12-06)

Branch: `feature/ui-switcher` (upstream PR candidate off `develop`)

### Highlights
- **Pluggable Frontend Registry (`GuiFrontendRegistry`)**: Added `src/gui/GuiFrontend.{h,cpp}` and `Application::activeGuiInterface()` to decouple frontend selection (`KEEPASSXC_GUI` env override > `Config::GUI_Interface` > `"classic"` fallback) and preserve `--config`, `--localconfig`, and `--allow-screencapture` across `RESTART_EXITCODE`.
- **Settings & Classic View Menu Switchers**:
  - Added **Theme** and dynamic **Interface** controls to `ApplicationSettingsWidget` (`ApplicationSettingsWidgetGeneral.ui`) and Classic **View → Theme** / **View → Interface** menus (`MainWindow.{ui,h,cpp}`).
  - Interface selection controls hide automatically when only a single frontend (`classic`) is compiled in (`GuiFrontendRegistry::hasMultipleFrontends() == false`).
- **Null-`MainWindow` Decoupling & Guards**:
  - Guarded `getMainWindow()` calls in `Icons.cpp`, `TagsEdit.cpp`, `PopupHelpWidget.cpp`, `ExportDialog.{h,cpp}`, and `BrowserService.cpp`.
  - Routed single-instance `--lock` requests through `Application::lockRequested()` instead of dereferencing `getMainWindow()->lockAllDatabases()` in `Application::socketReadyRead()`.
- **Runtime Theme-Switch Crash Fix**: Moved `BaseStyle::applicationStyleSheet()` stylesheet retrieval out of `QStyle::polish(QApplication*)` (`BaseStyle.{h,cpp}`, `Application::applyTheme()`) and cleared active `QStyleSheetStyle` before `QApplication::setStyle()`, preventing a Qt 6 use-after-free in `QGroupBox::event()` during live Light/Dark theme switches.
- **Test Coverage**: Added `TestConfig::testGuiInterfaceConfig()` and `TestGui::testGuiFrontendRegistryAndThemeSettings()`.

---

## Versioning & Tagging Convention

- **Active fork track (`feature/alternative-gui`)**: `2.8.0-modern-gui.<N>`
- **Historical switcher baseline**: `2.8.0-ui-switcher.1` (preserved as tag; `feature/ui-switcher` branch was consolidated into `feature/alternative-gui`)
- KeePassXC's `CMakeLists.txt` automatically reads `git tag --points-at HEAD` when a tag matches `[0-9]+\.[0-9]+\.[0-9]+`, retains `KEEPASSXC_BUILD_TYPE=Snapshot` when a `-<prerelease>` suffix is present, and strips `-.*$` to `KEEPASSXC_VERSION_CLEAN=2.8.0` for packaging and version comparisons.
- Do **not** edit upstream `CHANGELOG.md` for fork/experiment releases; append new sections here instead.
