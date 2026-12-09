# Sanitizer reproductions for dependency bugs reachable from the CLI

These are **not** regular test cases (they need an ASan build of the
dependency and a malicious peer). They document, with captured sanitizer
output, memory-safety bugs in libraries curl links against that a plain
`curl` command line triggers against a hostile server.

## libssh2 1.11.1 — heap-buffer-overflow WRITE via `curl scp://`

* Upstream: CVE-2026-66035 / GHSA-6c79-444r-wx26, libssh2 fix `42e33d8`
  (not in the 1.11.1 release tag).
* Class: heap-buffer-overflow WRITE (ASan), pre-authentication.
* Reachable from: `curl scp://…` / `curl sftp://…` over
  `lib/vssh/libssh2.c` → `libssh2_session_handshake()` → `_libssh2_transport_read()`
  → `fullpacket()`.

### Setup

Build libssh2 1.11.1 with ASan and link curl statically against it so the
report is symbolized inside libssh2:

```sh
git clone --branch libssh2-1.11.1 https://github.com/libssh2/libssh2.git
cmake -S libssh2 -B libssh2/build -DBUILD_SHARED_LIBS=OFF -DBUILD_EXAMPLES=OFF \
      -DBUILD_TESTING=OFF -DCRYPTO_BACKEND=OpenSSL -DCMAKE_C_COMPILER=clang \
      -DCMAKE_C_FLAGS="-fsanitize=address -fno-omit-frame-pointer -g -O1"
cmake --build libssh2/build

cmake -S curl -B curl/build -DBUILD_SHARED_LIBS=OFF -DUSE_LIBSSH2=ON -DUSE_LIBSSH=OFF \
      -DLIBSSH2_INCLUDE_DIR=$PWD/libssh2/include \
      -DLIBSSH2_LIBRARY=$PWD/libssh2/build/src/libssh2.a \
      -DCMAKE_C_COMPILER=clang \
      -DCMAKE_C_FLAGS="-fsanitize=address -fno-omit-frame-pointer -g -O1" \
      -DCMAKE_EXE_LINKER_FLAGS="-fsanitize=address"
cmake --build curl/build --target curl
```

### Reproduce

```sh
python3 tests/sanitizer-repro/libssh2_cve-2026-66035_evil_ssh.py 5 &
ASAN_OPTIONS=detect_leaks=0 \
  curl/build/src/curl --insecure -u u:p scp://127.0.0.1:2222/whatever
```

The peer forces `aes128-cbc` + `hmac-sha2-256-etm@openssh.com`, rewrites the
first encrypted server packet to `packet_length = 5` (less than the 16-byte
cipher block) and recomputes the EtM MAC over the shortened packet so the
client's MAC check passes. libssh2 1.11.1 then computes
`decrypt_size = total_num - mac_len - 4 = 5`, allocates 5 bytes and copies
`blocksize - 1 = 15` bytes of the decrypted first block into it.

Expected on 1.11.1: `libssh2_cve-2026-66035_asan.txt` (captured report,
`WRITE of size 15` … `0 bytes after 5-byte region`, frames from
`main` → `serial_transfers` → `ssh_state_startup` →
`libssh2_session_handshake` → `fullpacket`).
