## Change Summary
<!-- Describe what changed, why, and any affected components (`src/core/VaultSession`, `src/gui2/`, `GuiFrontend`, shared upstream files). -->

## Regression Tests Added / Updated
<!-- New features, bug fixes, and security hardening targeting `modern-ui` require matching regression tests. -->
- [ ] Unit / core tests added or updated (`tests/TestVaultSession.cpp`, `tests/TestConfig.cpp`)
- [ ] GUI / integration tests added or updated (`tests/gui/TestModernGui.cpp`, `tests/gui/TestGui.cpp`)
- [ ] Verified locally (`./scripts/dev/format.sh --check`, `./scripts/dev/security-hygiene.sh`, `./scripts/dev/test.sh all`)
- [ ] Headless Light/Dark visual capture verified (`./scripts/dev/capture-modern.sh`) *(if `src/gui2/` UI/styles touched)*

## Type of Change
- [ ] Bug fix (non-breaking)
- [ ] Security fix / hardening
- [ ] New feature / UX enhancement
- [ ] Upstream sync (`keepassxreboot/keepassxc`)
- [ ] Docs / CI / tests only

---

## Transparent Security Audit Template (Required PR Comment)
> Merging into `modern-ui` requires posting a public audit comment (or PR review) covering the PR's **current** `HEAD` commit SHA so `security-audit/transparent-review` turns green. New commits require re-auditing.

```markdown
<!-- security-audit-report -->
## Security Audit
- **Audited-Commit:** `<FULL_OR_SHORT_HEAD_SHA>`
- **Audit-Status:** `PASS`

### Scope & Threat Surface
- Audited diff, modified modules, untrusted inputs, and trust boundaries.

### Secrets, Memory & Clipboard
- Secret lifetime, lock/clipboard clearing, zeroization, and anti-screen-capture hygiene.

### Input Validation & UI Safety
- PlainText rendering (`Qt::PlainText`), URL scheme allowlisting, path containment, bounds/state checks.

### Regression Verification
- Verification commands and pass counts (`format.sh --check`, `security-hygiene.sh`, `test.sh all`).

### Findings
- `None` (or detail findings with resolution verified in this PR).
```
