---
name: keepassxc-fork-release
description: Verify, document, and tag a release milestone on the KeePassXC feature/alternative-gui fork (2.8.0-modern-gui.<N>). Enforces full build, line-scoped clang-format, unit/Xvfb GUI/smoke test suite, headless Light/Dark screenshot inspection, RELEASE_NOTES.md update, and annotated SemVer 2.0 prerelease tagging without touching upstream CHANGELOG.md.
---

# KeePassXC Alternative-GUI Fork Release Workflow

Cut a verified, cleanly documented prerelease milestone on `feature/alternative-gui` following all repository conventions in `AGENTS.md` and `RELEASE_NOTES.md`.

---

## Pre-Flight & Versioning Rules

1. **Branch & Upstream Hygiene:**
   - Verify current branch is `feature/alternative-gui` and `git status --short` is clean.
   - Verify upstream `CHANGELOG.md` has zero fork edits (`git diff <upstream-base> -- CHANGELOG.md` is empty).
   - Never rewrite shared upstream history on `develop`.
2. **Tag Naming Convention:**
   - Inspect existing tags: `git tag -l '*-modern-gui.*' --sort=-v:refname | head -n 5`.
   - Next tag uses annotated SemVer 2.0 prerelease format: `<upstream-version>-modern-gui.<N>` (currently `2.8.0-modern-gui.<N>`).
   - Why this format matters: KeePassXC's `CMakeLists.txt` automatically reads `git tag --points-at HEAD` when it matches `[0-9]+\.[0-9]+\.[0-9]+`, retains `KEEPASSXC_BUILD_TYPE=Snapshot` due to the `-<prerelease>` suffix, and strips `-.*$` for `KEEPASSXC_VERSION_CLEAN`.

---

## Mandatory Verification Gate

Run all checks in order before writing release notes or creating the tag:

1. **Configure (only if `build/` is missing or `CMakeLists.txt` changed):**
   ```bash
   ./scripts/dev/configure.sh
   ```
   *(Never flip `-DCMAKE_CXX_COMPILER_LAUNCHER=ccache` on an existing `build/`.)*

2. **Full Zero-Warning Build:**
   ```bash
   cmake --build build -j"$(nproc)"
   ```
   Confirm zero new compiler warnings.

3. **Line-Scoped Formatting Check (since previous tag or upstream base):**
   ```bash
   ./scripts/dev/format.sh --check --base <previous-tag>
   ```
   If formatting drift is reported, fix with `./scripts/dev/format.sh --base <previous-tag>`, commit cleanly, and re-verify. *(Never run raw `clang-format -i` across shared Classic files like `TagsEdit.cpp`.)*

4. **Full Automated Verification Suite (`unit` + Xvfb `gui` + `smoke`):**
   ```bash
   ./scripts/dev/test.sh all
   ```
   Confirm:
   - `unit`: all non-GUI tests pass
   - `gui`: all Xvfb GUI + CLI tests pass (expected skips: `TestCli::testYubiKeyOption` without hardware YubiKey, `TestGui::testTrayRestoreHide` under Xvfb; `testguifdosecrets` is excluded by `test.sh`)
   - `smoke`: all 3 launches (`default_classic`, `config_modern`, `env_override_classic`) pass

5. **Headless Visual Regression Check (required whenever `src/gui2/`, `ModernTheme`, `BaseStyle`, or icons changed since `<previous-tag>`):**
   ```bash
   ./scripts/dev/capture-modern.sh /tmp/modern-release-verify
   ```
   *(Pass `--video` if generating walkthrough media.)*
   Visually inspect the key Light and Dark PNGs (`modern_01_unlock.png`, `modern_02_vault_light.png`, `modern_03_revealed_secrets.png`, `modern_04_in_pane_edit.png`, `modern_07_vault_dark.png`, `modern_08_edit_dark.png`, `modern_10_theme_menu_dark.png`) for clipping, horizontal scrollbars, contrast regressions, or broken theme tokens.

---

## Release Notes & Tagging

1. **Review changes since previous tag:**
   ```bash
   git log --oneline <previous-tag>..HEAD
   ```
2. **Update `RELEASE_NOTES.md`** *(never `CHANGELOG.md`)*:
   - Prepend a new dated section `## <new-tag> (YYYY-MM-DD)` above the previous release section.
   - Include:
     - Branch & upstream base commit SHA
     - `### Highlights` (user-facing Modern GUI features, `VaultSession` improvements, security/upstream sync updates, test coverage)
     - `### Verification` (exact pass counts for `unit`, `gui`, `smoke`, and visual capture status)
     - `### Known Limitations` (updated to remove resolved items and reflect current gaps accurately)
   - Commit cleanly:
     ```bash
     git add RELEASE_NOTES.md
     git commit -m "docs: add <new-tag> release notes"
     ```
3. **Create Annotated Tag at Verified Tip:**
   ```bash
   git tag -a <new-tag> -m "KeePassXC Modern GUI <new-tag>"
   ```
4. **Sanity-Check Tag & Repo State:**
   ```bash
   git show --stat <new-tag>
   git status --short
   ```
   Confirm working tree is completely clean.
5. **Pushing:**
   - Push branch and tag (`git push origin feature/alternative-gui <new-tag>`) only if the user requested publishing/pushing the release; otherwise report the ready local tag and exact push command.

---

## Release Handoff Summary
Report concisely:
- Tag name & commit SHA (plus upstream base SHA)
- Key highlights included since `<previous-tag>`
- Verification matrix results (build warnings, format check, `unit`/`gui`/`smoke` counts, visual capture check)
- Push status (pushed vs local-only ready to push)
