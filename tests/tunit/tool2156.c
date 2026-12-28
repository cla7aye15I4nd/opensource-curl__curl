/***************************************************************************
 *                                  _   _ ____  _
 *  Project                     ___| | | |  _ \| |
 *                             / __| | | | |_) | |
 *                            | (__| |_| |  _ <| |___
 *                             \___|\___/|_| \_\_____|
 *
 * Copyright (C) Daniel Stenberg, <daniel@haxx.se>, et al.
 *
 * This software is licensed as described in the file COPYING, which
 * you should have received as part of this distribution. The terms
 * are also available at https://curl.se/docs/copyright.html.
 *
 * You may opt to use, copy, modify, merge, publish, distribute and/or sell
 * copies of the Software, and permit persons to whom the Software is
 * furnished to do so, under the terms of the COPYING file.
 *
 * This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
 * KIND, either express or implied.
 *
 * SPDX-License-Identifier: curl
 *
 ***************************************************************************/
#include "unitcheck.h"
#include "tool_getparam.h"
#include "tool_parsecfg.h"
#include "curlx/dynbuf.h"

static CURLcode test_tool2156(const char *arg)
{
  UNITTEST_BEGIN_SIMPLE

  struct dynbuf buf;
  int line = INT_MAX - 1;
  bool error = FALSE;

  curlx_dyn_init(&buf, 1024);
  fail_unless(my_get_line(stdin, &buf, &error, &line), "missing option");
  fail_unless(!error && line == INT_MAX, "line number must stop at INT_MAX");
  fail_unless(my_get_line(stdin, &buf, &error, &line), "missing last line");
  fail_unless(!error && line == INT_MAX, "line number must stay at INT_MAX");
  curlx_dyn_free(&buf);

  UNITTEST_END_SIMPLE
}
