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
#include "tool_operate.h"
#include "tool_cb_prg.h"

static void t1729_columns(const char *cols)
{
#ifdef _WIN32
  _putenv_s("COLUMNS", cols);
#else
  setenv("COLUMNS", cols, 1);
#endif
}

/* call the progress callback for a transfer of unknown size */
static void t1729_progress(struct per_transfer *per, curl_off_t dlnow)
{
  /* get past the 10 Hz limit */
  memset(&per->progressbar.prevtime, 0, sizeof(per->progressbar.prevtime));
  tool_progress_cb(per, 0, dlnow, 0, 0);
}

static CURLcode test_tool1729(const char *arg)
{
  UNITTEST_BEGIN_SIMPLE

  struct per_transfer per;
  struct OperationConfig config;
  curl_off_t i;
  long before;
  FILE *out = curlx_fopen(arg, "wb");
  abort_unless(out, "could not open the output file");

  memset(&per, 0, sizeof(per));
  memset(&config, 0, sizeof(config));
  per.config = &config;
  progressbarinit(&per.progressbar);
  per.progressbar.out = out;

  /* move the marker 30 columns into a 100 columns wide bar */
  t1729_columns("100");
  for(i = 0; i <= 30; i++)
    t1729_progress(&per, i + 1);

  /* the terminal then gets narrower than where the marker is */
  t1729_columns("33");
  before = ftell(out);
  t1729_progress(&per, 100);

  /* a carriage return and one character for each column */
  fail_unless(ftell(out) - before == 34, "bar is not as wide as the terminal");

  curlx_fclose(out);

  UNITTEST_END_SIMPLE
}
