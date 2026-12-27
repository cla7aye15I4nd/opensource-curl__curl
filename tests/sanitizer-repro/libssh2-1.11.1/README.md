<!-- SPDX-License-Identifier: curl -->

# Reproducing ten libssh2 1.11.1 memory errors through curl

These standalone tests run the curl executable against a temporary SSH peer
on IPv4 loopback. Each case exercises a different libssh2 defect with a
public upstream fix. The curl revision tested was `7074e95a74`. No production
curl source changes are needed.

## Results

The table describes the access reported by AddressSanitizer. A reported copy
size includes any bytes still inside the buffer. The tests establish memory
errors. They do not establish code execution or a severity rating.

| Case | What triggers the error | Result with 1.11.1 | Upstream change |
| --- | --- | --- | --- |
| `duplicate` | A server repeats a supported signature name during RSA public-key authentication. The filter sizes its output for the local list but copies every match from the server list. | Heap out-of-bounds write, 12-byte copy | [b671ac9](https://github.com/libssh2/libssh2/commit/b671ac9bdd7fa4dc321c9c07d553bdea68bed727) |
| `stderr` | During SFTP initialization the server sends extended data while deferring reads. The client frees an ignored packet before a window adjustment can block. A retry reads the freed packet type. | Heap use-after-free, 1-byte read | [bf7fa4c](https://github.com/libssh2/libssh2/commit/bf7fa4c19f90e3b00b1ce5386925c57013197f9d) |
| `realpath` | The SFTP peer claims a longer name than its REALPATH response contains. The copy checks the destination size but misses the remaining input length. | Heap out-of-bounds read, 600-byte copy | [2dae302](https://github.com/libssh2/libssh2/commit/2dae3024897e1898d389835151f4e9606227721d) |
| `status` | The peer answers OPEN with a success status followed by an invalid handle packet. The error path frees the previous status response again. | Double free in `sftp_open` | [5e47761](https://github.com/libssh2/libssh2/commit/5e4776146552d898b9c0e1b313cd093fa8dc92d0), [CVE-2026-66032](https://github.com/advisories/GHSA-83r8-6c29-8gwr) |
| `mkdir` | With `-Q 'mkdir test'`, a small channel window suspends the write. The peer closes the channel. The failed retry frees the saved request and shutdown frees it again. | Double free in `sftp_shutdown` | [b925479](https://github.com/libssh2/libssh2/commit/b9254798b6437af5dd43180c6d3b3db555f03f6e) |
| `scp` | An SCP upload URL has a 4096-byte basename. The send uses the full length returned by `snprintf` after truncating the header to a 256-byte array. | Heap out-of-bounds read, 4105-byte copy | [4884fc6](https://github.com/libssh2/libssh2/commit/4884fc6102b32b76f0b1606a76477abe0e68ee51) |
| `agent` | A local test agent supplies a three-byte method prefix and the peer accepts the test identity. Prefix matching triggers a longer replacement in place. | Heap out-of-bounds write, 34-byte copy | [8bd003b](https://github.com/libssh2/libssh2/commit/8bd003b83c4c04c371d8164866ae21efe84b386d) |
| `keyend` | A malformed local OpenSSH key ends just after its type. A string comparison runs past the end of the unterminated type. | Heap out-of-bounds read | [0fcb662](https://github.com/libssh2/libssh2/commit/0fcb66251b6022f4b800d94c77242217a628aa92) |
| `keykdf` | A malformed local OpenSSH key has missing KDF parameters. The error branch frees a temporary buffer that common cleanup then wipes. | Heap use-after-free, 48-byte write | [2fb5803](https://github.com/libssh2/libssh2/commit/2fb5803ce1fadf03065da7d260fae6e1826f1acd) |
| `alloc` | A test-only allocation failure leaves the replacement method null. The caller checks the address of the pointer and passes a null source with a nonzero length to the serializer. | Null dereference in `_libssh2_store_str` | [51b35d1](https://github.com/libssh2/libssh2/commit/51b35d1b7ad1d8300f68c539353073359181f83c) |

## Run both versions

Tested on macOS arm64 with Apple Clang 21, CMake, Ninja, OpenSSL 3.6.3,
Python 3.15 and Paramiko 5.1.0. Use a disposable directory for the clone
and Python environment. From the root of this curl checkout run

```sh
lab=$(mktemp -d)
git clone https://github.com/libssh2/libssh2.git "$lab/libssh2"
python3 -m venv "$lab/venv"
. "$lab/venv/bin/activate"
python3 -m pip install paramiko==5.1.0

# macOS with Homebrew
export CC=/usr/bin/clang SDKROOT="$(xcrun --show-sdk-path)"
export OPENSSL_ROOT_DIR="$(brew --prefix openssl@3)"
export CFLAGS="-I$OPENSSL_ROOT_DIR/include"
export PKG_CONFIG_LIBDIR="$OPENSSL_ROOT_DIR/lib/pkgconfig"

suite=tests/sanitizer-repro/libssh2-1.11.1
"$suite/run.sh" "$lab/libssh2"
```

The script exports the tag [a312b43](https://github.com/libssh2/libssh2/commit/a312b43325e3383c865a87bb1d26cb52e3292641)
and comparison revision [8e93749](https://github.com/libssh2/libssh2/commit/8e93749dc25ebf3db627500078f1c735ac991b56)
to separate temporary directories. It keeps the curl build and tag headers
constant while switching static libraries. The tag's header reports
`1.11.1_DEV`. The comparison is a development commit. Check the linked
revision and any vendor backports before applying these results to another build.

For each revision the script first runs a normal SFTP download and nine
cases against unmodified sources. Only the last test uses `inject.py` to
simulate allocation failure at the corresponding call in each temporary
source copy. It checks for the injection marker. Leave the original clone
untouched and run the suite again for a fresh build.

The runner prints the temporary directory containing the builds and full
stderr logs. Each invocation creates fresh test credentials and an ephemeral
server. The agent case uses a private Unix socket. The runner disables the
user configuration, proxy, host verification for the ephemeral peer, and leak
checks. The peer has no configurable external target.

## Check a single case

With a separate ASan-enabled curl binary linked to the indicated libssh2
revision, use

```sh
python3 "$suite/reproduce.py" /path/to/tag/curl stderr
python3 "$suite/reproduce.py" /path/to/comparison/curl stderr --clean
```

On the tag, each failure must contain the expected ASan error type and
function. On the comparison build, each case must return the expected curl
exit code without a sanitizer diagnostic. The control and the fixed
`stderr` transfer must return the exact test body. The backpressure and
channel-close tests depend on socket buffering and scheduling. A timeout
or a missed trigger fails the test. See [selected ASan frames](asan.txt)
for the captured results.
