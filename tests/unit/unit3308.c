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
#include "urldata.h"

static void t3308_cleanup(struct Curl_easy *easy)
{
  curl_easy_cleanup(easy);
  curl_global_cleanup();
}

static CURLcode test_unit3308(const char *arg)
{
  struct Curl_easy *easy = NULL;
  UNITTEST_BEGIN(curl_global_init(CURL_GLOBAL_ALL))
#ifdef CURL_MEMDEBUG
  CURLcode result;
  easy = curl_easy_init();
  abort_unless(easy, "easy init failed");
  result = curl_easy_setopt(easy, CURLOPT_COPYPOSTFIELDS, "old");
  abort_unless(!result, "initial copy failed");

  curl_dbg_memlimit(0);
  result = curl_easy_setopt(easy, CURLOPT_COPYPOSTFIELDS, "replacement");
  fail_unless(result == CURLE_OUT_OF_MEMORY, "replacement should fail");
  fail_unless(easy->set.a.str_copypostfields &&
              easy->set.postfields == easy->set.a.str_copypostfields &&
              !strcmp(easy->set.postfields, "old"), "lost original POST body");
#endif
  UNITTEST_END(t3308_cleanup(easy))
}
