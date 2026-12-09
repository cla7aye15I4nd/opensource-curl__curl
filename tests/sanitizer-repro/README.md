# Sanitizer reproductions for dependency bugs reachable from the CLI

These are **not** regular test cases (they need an ASan build of the
dependency and a malicious peer). They document, with captured sanitizer
output, memory-safety bugs in libraries curl links against that a plain
`curl` command line triggers against a hostile server.

Build: libssh2 1.11.1 with `-fsanitize=address`, linked statically into an
ASan curl (see the sibling file for the CVE-2026-66035 setup; identical steps).

## libssh2 1.11.1 — unsigned length underflow → wild-pointer READ via `curl scp://`

* Upstream fix `18c3a345` "transport.c: Handle invalid etm packet padding (#1814)"
  (2026-03-06) — **not in the 1.11.1 release tag**, and **not covered by the
  CVE-2026-66035 fix `42e33d8`**, which only checks `total_num`.
* Class: heap-buffer-overflow READ → SEGV on a wild pointer (ASan), pre-auth.
* Reachable from: `curl scp://…` / `curl sftp://…`, same path as above
  (`libssh2_session_handshake()` → `fullpacket()` → `_libssh2_packet_add()`).

### Root cause (libssh2 1.11.1 `src/transport.c`, ETM branch of `fullpacket()`)

`padding_length` is taken from the decrypted first block and **never validated**
in the EtM path (the `padding_length > packet_length - 1` check exists only in
the non-EtM branch, transport.c:621). Then:

```c
session->fullpacket_payload_len = p->packet_length - 1;        /* 15 */
...
session->fullpacket_payload_len -= p->padding_length;          /* 15 - 200 → 2^64-185 */
...
rc = _libssh2_packet_add(session, p->payload,                 /* 15-byte heap buffer */
                         session->fullpacket_payload_len, ...); /* 2^64-185 */
```

In `_libssh2_packet_add()` every `SSH_MSG_*` branch that parses the payload sets
`buf.len = datalen`, so `_libssh2_check_length()` passes for any offset and
`_libssh2_get_string()` reads a `uint32_t` length from beyond the buffer, then
advances `dataptr` by that attacker-influenced value and reads again.

### Reproduce

```sh
python3 tests/sanitizer-repro/libssh2_padding_underflow_evil_ssh.py 16 200 1 &
ASAN_OPTIONS=detect_leaks=0 \
  curl/build/src/curl scp://127.0.0.1:2222/x          # no -k, no user, no known_hosts
```

Arguments: `packet_length=16` (full AES block, so the EtM MAC verifies and the
whole first block is attacker-chosen), `padding_length=200`, `msg type=1`
(`SSH_MSG_DISCONNECT`). Observed on a release (non-sanitizer) build under gdb:

```
MALICIOUS packet_add: datalen=18446744073709551431 data=0x5555557b2080 msg=1
DISCONNECT branch: buf.len=18446744073709551431
```

ASan report: `libssh2_padding_underflow_asan.txt`
(`SEGV ... READ ... _libssh2_ntohu32 ← _libssh2_get_string ← _libssh2_packet_add
← fullpacket ← libssh2_session_handshake ← ssh_state_startup ← main`).

With `msg type=20` (`SSH_MSG_KEXINIT`) outside the initial KEX the same
underflow makes `_libssh2_kex_agree_instr()` run `memchr(s, ',', left)` with
`left` taken from out-of-bounds heap data — observed scanning ~1.4 GB past the
15-byte buffer for ~20 s before curl exits with `curl: (2)`.
