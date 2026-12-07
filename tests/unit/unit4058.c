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
#include "vtls/vtls.h"

static CURLcode test_unit4058(const char *arg)
{
  UNITTEST_BEGIN_SIMPLE
#ifdef CURL_MEMDEBUG
  struct Curl_easy *easy;
  struct curl_slist *engines = NULL;
  abort_unless(!curl_global_init(CURL_GLOBAL_DEFAULT), "global init");
  easy = curl_easy_init();
  if(easy) {
    curl_dbg_memlimit(0);
    engines = Curl_ssl_engines_list(easy);
    fail_unless(!engines, "allocation failure must not return a partial list");
    curl_slist_free_all(engines);
    curl_easy_cleanup(easy);
  }
  else
    fail("easy init");
  curl_global_cleanup();
#endif
  UNITTEST_END_SIMPLE
}
