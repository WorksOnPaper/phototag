#!/bin/sh
# Prints the version of the files given, as date.commit of the last change to them: 2026-12-30.04881f1
# "-dirty" at the end: there are changes that aren't committed. See "Versions" in docs/NOTES.md
cd "$(dirname "$0")/.."
v=$(git log -1 --abbrev=7 --date=format:%Y-%m-%d --format=%cd.%h -- "$@" 2>/dev/null)
[ -n "$v" ] || { echo unknown; exit; }
[ -z "$(git --no-optional-locks status --porcelain -- "$@")" ] || v=$v-dirty
echo "$v"
