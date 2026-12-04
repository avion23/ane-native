#!/usr/bin/env bash
# Builds .github/contributors.svg in the same layout as contrib.rocks:
# 64px round avatars with a 1px #c0c0c0 border, 4px apart, 12 per row.
# Avatars are embedded as data URIs, so the image renders on GitHub
# (which blocks external images inside SVGs) with no third-party service.
#
# Usage: .github/scripts/update-contributors.sh [owner/repo]
# Needs: gh (logged in, or GH_TOKEN set), curl, base64.
set -euo pipefail

REPO="${1:-paoloanzn/ane-native}"
OUT="$(cd "$(dirname "$0")/.." && pwd)/contributors.svg"

SIZE=64 GAP=4 COLUMNS=12
STEP=$((SIZE + GAP))

# Same source and limit as contrib.rocks: the contributors API, first 100.
rows="$(gh api "repos/${REPO}/contributors?per_page=100" --jq '.[] | [.login, .avatar_url] | @tsv')"
if [ -z "$rows" ]; then
  echo "No contributors found; leaving $OUT unchanged." >&2
  exit 1
fi

count="$(printf '%s\n' "$rows" | wc -l | tr -d ' ')"
cols=$((count < COLUMNS ? count : COLUMNS))
lines=$(((count + COLUMNS - 1) / COLUMNS))
width=$((cols * STEP - GAP))
height=$((lines * STEP - GAP))

tmp="$(mktemp)"
avatar="$(mktemp)"
trap 'rm -f "$tmp" "$avatar"' EXIT

{
  printf '<?xml version="1.0"?>\n'
  printf '<svg width="%d" height="%d"\n' "$width" "$height"
  printf '     viewBox="0 0 %d %d"\n' "$width" "$height"
  printf '     xmlns="http://www.w3.org/2000/svg"\n'
  printf '     xmlns:xlink="http://www.w3.org/1999/xlink">\n'

  i=0
  while IFS=$'\t' read -r login url; do
    type="$(curl -fsSL --retry 3 -o "$avatar" -w '%{content_type}' "${url}&s=${SIZE}")"
    type="${type%%;*}"
    data="$(base64 < "$avatar" | tr -d '\n')"
    x=$(((i % COLUMNS) * STEP))
    y=$((i / COLUMNS * STEP))

    printf '<svg x="%d" y="%d" width="%d" height="%d">\n' "$x" "$y" "$SIZE" "$SIZE"
    printf '<title>%s</title>\n' "$login"
    printf '<circle cx="32" cy="32" r="32" stroke="#c0c0c0" stroke-width="1" fill="url(#fill%d)" />\n' "$i"
    printf '<defs>\n'
    printf '<pattern id="fill%d" x="0" y="0" width="%d" height="%d" patternUnits="userSpaceOnUse" >\n' "$i" "$SIZE" "$SIZE"
    printf '<image x="0" y="0" width="%d" height="%d" xlink:href="data:%s;base64,%s" />\n' "$SIZE" "$SIZE" "$type" "$data"
    printf '</pattern>\n'
    printf '</defs>\n'
    printf '</svg>\n'
    i=$((i + 1))
  done <<< "$rows"

  printf '</svg>\n'
} > "$tmp"

mv "$tmp" "$OUT"
echo "Wrote $count contributors to $OUT"
