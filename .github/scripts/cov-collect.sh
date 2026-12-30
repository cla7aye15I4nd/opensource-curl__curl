#!/usr/bin/env bash
# Copyright (C) Daniel Stenberg, <daniel@haxx.se>, et al.
#
# SPDX-License-Identifier: curl
#
# Turn the gcov data of a CI build in ./bld into ./cov/cov.info, an lcov
# tracefile with paths relative to the source tree.
# Usage: cov-collect.sh <config name>

set -u
name="${1:-unknown}"
top="$(pwd)"
mkdir -p cov
printf '%s\n' "${name}" > cov/name.txt

if [ ! -d bld ] || [ -z "$(find bld/ -name '*.gcda' -print -quit)" ]; then
  echo "no coverage data found"
  exit 0
fi

if ! command -v lcov >/dev/null; then
  if [ "$(uname)" = 'Darwin' ]; then
    HOMEBREW_NO_AUTO_UPDATE=1 brew install lcov >/dev/null
  elif command -v apt-get >/dev/null; then
    sudo apt-get -o Dpkg::Use-Pty=0 -qq update >/dev/null
    sudo apt-get -o Dpkg::Use-Pty=0 -qq install lcov >/dev/null
  elif command -v pacman >/dev/null; then
    pacman --noconfirm --noprogressbar --sync --needed lcov >/dev/null
  fi
fi

# find the compiler used for the build
cc=''
if [ -f bld/CMakeCache.txt ]; then
  cc="$(sed -n 's/^CMAKE_C_COMPILER:[A-Z]*=//p' bld/CMakeCache.txt | head -1)"
elif [ -f bld/config.log ]; then
  cc="$(sed -n "s/^CC='\\(.*\\)'\$/\\1/p" bld/config.log | head -1)"
fi
cc="${cc%% *}"
[ -z "${cc}" ] && cc=cc
ccpath="$(command -v "${cc}" || echo "${cc}")"
echo "compiler: ${ccpath}"

# pick the gcov implementation matching the compiler
wrap="${RUNNER_TEMP:-/tmp}/cov-gcov"
if "${ccpath}" --version 2>/dev/null | grep -qi 'clang'; then
  if [ "$(uname)" = 'Darwin' ]; then
    tool='xcrun llvm-cov'
  else
    dir="$(dirname "$(readlink -f "${ccpath}")")"
    ver="$("${ccpath}" -dumpversion 2>/dev/null | cut -d. -f1)"
    tool=''
    for t in "${dir}/llvm-cov" "llvm-cov-${ver}" llvm-cov; do
      if command -v "${t}" >/dev/null; then tool="${t}"; break; fi
    done
  fi
  printf '#!/bin/sh\nexec %s gcov "$@"\n' "${tool:-llvm-cov}" > "${wrap}"
else
  g=gcov
  for c in "${ccpath}" "$(readlink -f "${ccpath}" 2>/dev/null)"; do
    base="$(basename "${c}")"
    case "${base}" in
      *gcc*)
        if [ -x "$(dirname "${c}")/${base/gcc/gcov}" ]; then
          g="$(dirname "${c}")/${base/gcc/gcov}"; break
        elif command -v "${base/gcc/gcov}" >/dev/null; then
          g="${base/gcc/gcov}"; break
        fi;;
    esac
  done
  printf '#!/bin/sh\nexec %s "$@"\n' "${g}" > "${wrap}"
fi
chmod +x "${wrap}"
echo "gcov tool: $(tail -1 "${wrap}")"

ign='mismatch,negative,inconsistent,unused,source,gcov,empty,format,corrupt,range'
lcov --capture --directory bld --gcov-tool "${wrap}" --output-file cov/raw.info \
  --ignore-errors "${ign}" --rc geninfo_unexecuted_blocks=1 --quiet 2>&1 | tail -5

# keep only sources from this tree, with paths relative to it
if [ -s cov/raw.info ]; then
  python3 - "${top}" cov/raw.info cov/cov.info <<'PYEOF'
import os
import sys
top, src, dst = sys.argv[1], sys.argv[2], sys.argv[3]
top = os.path.realpath(top)
keep = False
with open(src, errors='replace') as f, open(dst, 'w') as o:
    for line in f:
        if line.startswith('SF:'):
            p = os.path.realpath(line[3:].strip())
            rel = os.path.relpath(p, top).replace('\\', '/')
            keep = rel.startswith(('lib/', 'src/', 'include/'))
            if keep:
                o.write('TN:\nSF:' + rel + '\n')
            continue
        if line.startswith('TN:'):
            continue
        if keep:
            o.write(line)
PYEOF
  rm -f cov/raw.info
  lcov --summary cov/cov.info --ignore-errors "${ign}" 2>&1 | grep -E 'lines|functions' || true
fi
exit 0
