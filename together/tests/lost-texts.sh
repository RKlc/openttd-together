#!/usr/bin/env bash
# Which texts does a language lose while it is compiled? A translation that does not fit its English original is left out, and the game shows the English one instead; nobody is told but whoever reads the compiler's notes.
#   lost-texts.sh        after build.sh, half a minute; has to say "none"
# The most frequent reason: where the original has {RAW_STRING}, or {STRING1} and the like, a translation has to say {STRING}.
P=/opt/px; S=$P/src/src/lang; G=$P/build/src/strgen/strgen; T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
"$G" -s "$S" -d "$T" "$S/english.txt" > "$T/english.out" 2>&1 || { cat "$T/english.out"; exit 1; }
for f in "$S"/*.txt; do n=$(basename "$f" .txt); [ "$n" = english ] || echo "$n"; done | xargs -P 3 -I{} sh -c '"$0" -s "$1" -d "$2" "$1/{}.txt" > "$2/{}.out" 2>&1' "$G" "$S" "$T"
# known, and not ours: a line of the Blueprint patch in all its languages, and the name of a text that OpenTTD no longer has
lost=$(grep -H "info:\|error:\|warning:" "$T"/*.out | grep -v "STR_BLUEPRINT_INFO_VERSION\|STR_BADGE_FILTER_IS_LABEL" | sed "s|^$T/||; s|\.out:[^ ]*||; s|info: ||")
[ -z "$lost" ] && { echo "none, in $(ls "$T"/*.lng | wc -l) languages"; exit 0; }; echo "$lost" | sort -k2 | head -60; echo "$(echo "$lost" | wc -l) lost"; exit 1
