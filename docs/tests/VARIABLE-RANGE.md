# Maximum file offset in a variable range

On Linux with 64-bit file offsets, run this manual regression check on a build
containing commit 8f836229. The device supplies zero bytes at any offset.

```sh
./src/curl -q -sS --variable 'x[9223372036854775800-9223372036854775807]@/dev/zero' --expand-write-out '{{x:b64}}\n' file:///dev/null
```

Expected stdout is `AAAAAAAAAAA=` followed by a newline, and exit status 0.
The eight-byte range ends at the maximum signed 64-bit offset. An affected
build can consume gigabytes of memory reading beyond the end of the range.
