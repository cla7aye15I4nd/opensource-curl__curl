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
#include "tool_sdecls.h"
#include "tool_operate.h"
#include "tool_cb_hdr.h"

static CURLcode test_tool4056(const char *arg)
{
  UNITTEST_BEGIN_SIMPLE
#ifdef CURL_MEMDEBUG
  struct per_transfer per;
  struct OperationConfig config;
  char dir[] = "dir";
  char *replacement = curlx_strdup("header-name");
  memset(&per, 0, sizeof(per));
  memset(&config, 0, sizeof(config));
  per.config = &config;
  config.output_dir = dir;
  per.outs.filename = curlx_strdup("url-name");
  per.outs.alloc_filename = TRUE;
  if(per.outs.filename && replacement) {
    curl_dbg_memlimit(0);
    fail_unless(!set_filename(&per.outs, &per, replacement),
                "expected allocation failure");
    fail_unless(per.outs.filename && !strcmp(per.outs.filename, "url-name"),
                "retry must retain the URL filename");
  }
  else {
    curlx_free(replacement);
    fail("setup allocation failed");
  }
  curlx_free(per.outs.filename);
#endif
  UNITTEST_END_SIMPLE
}
