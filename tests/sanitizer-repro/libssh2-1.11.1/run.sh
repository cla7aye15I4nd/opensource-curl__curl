#!/bin/sh
# SPDX-License-Identifier: curl
# Run from a curl checkout with a local libssh2 git clone and Paramiko 5.1.0.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
curl_src=$(cd "$here/../../.." && pwd)
repo=${1:?pass the path to a libssh2 git clone containing both revisions}
work=$(mktemp -d)
echo "Builds and stderr logs in $work"
export CC=${CC:-clang}
export CFLAGS="-O0 -g -fno-omit-frame-pointer -fsanitize=address,undefined -fno-sanitize-recover=all ${CFLAGS:-}"
jobs=${CMAKE_BUILD_PARALLEL_LEVEL:-4}

build_ssh() {
  cmake -G Ninja -S "$tree" -B "$tree/build" -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_EXAMPLES=OFF -DBUILD_TESTING=OFF -DCRYPTO_BACKEND=OpenSSL
  cmake --build "$tree/build" --target libssh2_static -j "$jobs"
  cp "$tree/build/src/libssh2.a" "$work/libssh2.a"
}

run_case() {
  echo "$label / $1"
  if ! python3 "$here/reproduce.py" "$work/cli/src/curl" "$1" ${clean:+"$clean"} \
      2>"$tree/$1.log"; then
    cat "$tree/$1.log" >&2
    failed=1
  fi
}

failed=0
for label in tag comparison; do
  clean=
  revision=a312b43325e3383c865a87bb1d26cb52e3292641
  if [ "$label" = comparison ]; then
    revision=8e93749dc25ebf3db627500078f1c735ac991b56
    clean=--clean
  fi
  tree="$work/$label"
  mkdir "$tree"
  git -C "$repo" archive "$revision" > "$work/source.tar"
  tar -xf "$work/source.tar" -C "$tree"
  build_ssh
  # Hold curl and its compile-time headers constant. Only the linked
  # library changes between runs.
  cmake -G Ninja -S "$curl_src" -B "$work/cli" -DBUILD_SHARED_LIBS=OFF \
    -DBUILD_TESTING=OFF -DCURL_USE_OPENSSL=ON -DCURL_USE_LIBSSH2=ON \
    -DLIBSSH2_LIBRARY="$work/libssh2.a" -DLIBSSH2_INCLUDE_DIR="$work/tag/include" \
    -DCURL_USE_LIBPSL=OFF -DUSE_NGHTTP2=OFF -DUSE_LIBIDN2=OFF -DCURL_BROTLI=OFF \
    -DCURL_ZSTD=OFF -DCURL_DISABLE_LDAP=ON -DCURL_DISABLE_LDAPS=ON
  cmake --build "$work/cli" --target curl -j "$jobs"
  "$work/cli/src/curl" -V
  for case_name in control duplicate stderr realpath status mkdir scp agent keyend keykdf; do
    run_case "$case_name"
  done
  # Isolate fault injection from all normal test runs.
  python3 "$here/inject.py" "$tree"
  cmake --build "$tree/build" --target libssh2_static -j "$jobs"
  cp "$tree/build/src/libssh2.a" "$work/libssh2.a"
  cmake --build "$work/cli" --target curl -j "$jobs"
  run_case alloc
done
exit "$failed"
