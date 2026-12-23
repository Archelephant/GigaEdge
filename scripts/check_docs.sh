#!/usr/bin/env bash
set -euo pipefail

# Doxygen contract gate for project-owned code (D10 / docs/review-checklist.md).
# Fails on undocumented symbols or undocumented parameters, and prints warnings.
#
# Usage:
#   DOXYGEN=/path/to/doxygen ./scripts/check_docs.sh [output_dir]

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]:-$0}")" && pwd)"
ROOT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
DOXY_BIN="${DOXYGEN:-doxygen}"
OUT_DIR="${1:-$ROOT_DIR/build/docs}"

if ! command -v "$DOXY_BIN" >/dev/null 2>&1; then
  echo "FAIL: doxygen not found (set DOXYGEN=/path/to/doxygen)" >&2
  exit 2
fi

mkdir -p "$OUT_DIR"
WARN_LOG="$OUT_DIR/doxygen.warn"

cat > "$OUT_DIR/Doxyfile" <<EOF
PROJECT_NAME           = "GigaEdge Voice Assistant"
INPUT                  = "$ROOT_DIR/app/include" "$ROOT_DIR/app/src"
FILE_PATTERNS          = *.h *.hpp *.hh *.cpp *.cc *.cxx
RECURSIVE              = YES
EXTRACT_ALL            = NO
EXTRACT_PRIVATE        = YES
EXTRACT_STATIC         = YES
WARN_IF_UNDOCUMENTED   = YES
WARN_NO_PARAMDOC       = YES
WARN_AS_ERROR          = YES
WARN_FORMAT            = "\$file:\$line: \$text"
WARN_LOGFILE           = "$WARN_LOG"
GENERATE_HTML          = NO
# Doxygen 1.9.8 emits false WARN_NO_PARAMDOC warnings when both HTML and LaTeX
# output are disabled; keep LaTeX output enabled (into OUT_DIR) to avoid that bug.
GENERATE_LATEX         = YES
LATEX_OUTPUT           = "$OUT_DIR/latex"
GENERATE_XML           = YES
XML_OUTPUT             = "$OUT_DIR/xml"
QUIET                  = YES
EOF

rm -f "$WARN_LOG"
if ! "$DOXY_BIN" "$OUT_DIR/Doxyfile" 2>&1; then
  echo "FAIL: Doxygen documentation gate failed" >&2
  if [[ -f "$WARN_LOG" ]]; then
    cat "$WARN_LOG" >&2
  fi
  exit 1
fi

echo "PASS: Doxygen documentation gate (WARN_IF_UNDOCUMENTED=YES, WARN_NO_PARAMDOC=YES, WARN_AS_ERROR=YES)"
