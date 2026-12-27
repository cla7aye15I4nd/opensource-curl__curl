# SPDX-License-Identifier: curl
"""Simulate one allocation failure in a disposable libssh2 source tree."""

import sys
from pathlib import Path

path = Path(sys.argv[1]) / "src" / "userauth.c"
source = path.read_text(encoding="utf-8")
for target in (
    "*key_method = LIBSSH2_ALLOC(session, match_len);",
    "*method = SSH2_ALLOC(session, match_len + 1);",
):
    if source.count(target) == 1:
        pointer = target.split()[0]
        replacement = f'{pointer} = NULL; fprintf(stderr, "test allocation failed\\n");'
        path.write_text(
            "#include <stdio.h>\n" + source.replace(target, replacement),
            encoding="utf-8",
        )
        break
else:
    sys.exit(
        "Expected an unmodified libssh2 checkout at one of the documented revisions"
    )
