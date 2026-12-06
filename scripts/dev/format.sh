#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
REPO_ROOT="$(cd "$SCRIPT_DIR/../.." && pwd)"
cd "$REPO_ROOT"

check_only=0
base_ref=""
explicit_files=()

while [[ $# -gt 0 ]]; do
    case "$1" in
    --check)
        check_only=1
        shift
        ;;
    --base)
        base_ref="$2"
        shift 2
        ;;
    -h | --help)
        cat <<'EOF'
Usage: ./scripts/dev/format.sh [--check] [--base <git-ref>] [files...]

Applies or checks KeePassXC's .clang-format rules strictly on:
  - newly added or untracked C/C++ files (whole file)
  - changed hunk line ranges of modified tracked C/C++ files (so pre-existing
    upstream formatting drift such as src/gui/tag/TagsEdit.cpp is untouched)

When --base <ref> is omitted and no files are given, checks/formats staged and
unstaged changes against HEAD plus untracked C/C++ files.
EOF
        exit 0
        ;;
    *)
        explicit_files+=("$1")
        shift
        ;;
    esac
done

if ! command -v clang-format >/dev/null 2>&1; then
    echo "Error: clang-format is not installed or not on PATH." >&2
    exit 1
fi

is_cpp_file() {
    case "$1" in
    *.h | *.hpp | *.c | *.cpp | *.cc | *.cxx | *.hh)
        return 0
        ;;
    *)
        return 1
        ;;
    esac
}

run_clang_format() {
    if [[ "$check_only" -eq 1 ]]; then
        clang-format --dry-run --Werror "$@"
    else
        clang-format -i "$@"
    fi
}

whole_files=()
modified_files=()

if [[ ${#explicit_files[@]} -gt 0 ]]; then
    for f in "${explicit_files[@]}"; do
        if [[ -f "$f" ]] && is_cpp_file "$f"; then
            whole_files+=("$f")
        fi
    done
else
    diff_ref="${base_ref:-HEAD}"
    while IFS= read -r f; do
        [[ -n "$f" && -f "$f" ]] && is_cpp_file "$f" && whole_files+=("$f")
    done < <(git diff --name-only --diff-filter=AR "$diff_ref")

    while IFS= read -r f; do
        [[ -n "$f" && -f "$f" ]] && is_cpp_file "$f" && whole_files+=("$f")
    done < <(git ls-files --others --exclude-standard)

    while IFS= read -r f; do
        [[ -n "$f" && -f "$f" ]] && is_cpp_file "$f" && modified_files+=("$f")
    done < <(git diff --name-only --diff-filter=M "$diff_ref")
fi

if [[ ${#whole_files[@]} -gt 0 ]]; then
    # Deduplicate while preserving order
    mapfile -t whole_files < <(printf '%s\n' "${whole_files[@]}" | awk '!seen[$0]++')
    run_clang_format "${whole_files[@]}"
fi

if [[ ${#modified_files[@]} -gt 0 ]]; then
    diff_ref="${base_ref:-HEAD}"
    for f in "${modified_files[@]}"; do
        mapfile -t line_flags < <(
            git diff -U0 "$diff_ref" -- "$f" | python3 -c '
import re, sys
for line in sys.stdin:
    m = re.match(r"^@@ -\d+(?:,\d+)? \+(\d+)(?:,(\d+))? @@", line)
    if not m:
        continue
    start = int(m.group(1))
    count = 1 if m.group(2) is None else int(m.group(2))
    if count <= 0:
        continue
    end = start + count - 1
    print(f"--lines={start}:{end}")
'
        )
        if [[ ${#line_flags[@]} -gt 0 ]]; then
            run_clang_format "${line_flags[@]}" "$f"
        fi
    done
fi

if [[ "$check_only" -eq 1 ]]; then
    git diff --check "${base_ref:-HEAD}"
fi
