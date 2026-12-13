#!/usr/bin/env bash
# Builds winui.json from src/theme.json and src/theme.css.
set -euo pipefail
cd "$(dirname "$0")"

tab=$(printf '\t')
theme=$(tr -d '\r' < src/theme.json)
# Match strings and escapes as well as block comments so their contents stay intact.
css=$(tr -d '\r' < src/theme.css | awk '
  { css = css $0 "\n" }
  END {
    while (match(css, /"([^"\\]|\\.)*"|\047([^\047\\]|\\.)*\047|\\.|\/\*/)) {
      token = substr(css, RSTART, RLENGTH)
      printf "%s", substr(css, 1, RSTART - 1)
      css = substr(css, RSTART + RLENGTH)
      if (token == "/*") {
        end = index(css, "*/")
        css = end == 0 ? "" : substr(css, end + 2)
      } else {
        printf "%s", token
      }
    }
    printf "%s", css
  }
')

{
  # theme.json without its closing brace, ready for one more property
  printf '%s\n' "$theme" | sed -e '$d' | sed -e '$s/$/,/'
  printf '  "css": "'
  printf '%s\n' "$css" |
    sed -e 's/\\/\\\\/g' -e 's/"/\\"/g' -e "s/$tab/\\\\t/g" |
    awk '{ printf "%s\\n", $0 }'
  printf '"\n}\n'
} > winui.json.tmp
mv winui.json.tmp winui.json

echo "Built winui.json"
