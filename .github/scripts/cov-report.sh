#!/usr/bin/env bash
# Copyright (C) Daniel Stenberg, <daniel@haxx.se>, et al.
#
# SPDX-License-Identifier: curl
#
# Merge the per-configuration lcov tracefiles found below <indir> and write
# an HTML report, a per-configuration table and the list of functions that
# no configuration ran into <outdir>.
# Usage: cov-report.sh <indir> <outdir>

set -eu
in="$1"
out="$2"
ign='mismatch,negative,inconsistent,unused,source,empty,format,corrupt,range,category,count'
mkdir -p "${out}"

args=()
rows=''
n=0
for d in "${in}"/cov-*; do
  [ -s "${d}/cov.info" ] || continue
  name="$(cat "${d}/name.txt" 2>/dev/null || basename "${d}")"
  lines="$(lcov --summary "${d}/cov.info" --ignore-errors "${ign}" 2>/dev/null |
           sed -n 's/^ *lines\.*: *//p')"
  rows+="| $(basename "${d}") | ${name} | ${lines} |"$'\n'
  args+=(-a "${d}/cov.info")
  n=$((n + 1))
done

if [ "${n}" -eq 0 ]; then
  echo 'no coverage data' | tee "${out}/index.html"
  exit 0
fi

lcov "${args[@]}" -o "${out}/merged.info" --ignore-errors "${ign}" --quiet

genhtml "${out}/merged.info" -o "${out}" --ignore-errors "${ign},source,unmapped" \
  --title "curl ${GITHUB_SHA:-local}: ${n} CI configurations" --quiet

# functions no configuration executed, per source file
python3 - "${out}/merged.info" > "${out}/zero-functions.txt" <<'PYEOF'
import sys
cur = None
zero = {}
for line in open(sys.argv[1]):
    line = line.strip()
    if line.startswith('SF:'):
        cur = line[3:]
    elif line.startswith('FNA:'):        # lcov 2: FNA:index,count,name
        _, cnt, name = line[4:].split(',', 2)
        if cnt == '0':
            zero.setdefault(cur, set()).add(name)
    elif line.startswith('FNDA:'):       # lcov 1: FNDA:count,name
        cnt, name = line[5:].split(',', 1)
        if cnt == '0':
            zero.setdefault(cur, set()).add(name)
total = 0
for f in sorted(zero):
    for name in sorted(zero[f]):
        print(f'{f}: {name}')
        total += 1
print(f'# {total} functions in {len(zero)} files were not run by any configuration',
      file=sys.stderr)
PYEOF

{
  echo "## Coverage of ${n} CI configurations"
  echo
  lcov --summary "${out}/merged.info" --ignore-errors "${ign}" 2>/dev/null | grep -E 'lines|functions' | sed 's/^/    /'
  echo
  echo "Functions not run by any configuration: $(wc -l < "${out}/zero-functions.txt")"
  echo
  echo '| artifact | configuration | lines |'
  echo '|---|---|---|'
  printf '%s' "${rows}" | sort
} | tee "${out}/configs.md" >> "${GITHUB_STEP_SUMMARY:-/dev/null}"
