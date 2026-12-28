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
#include "http.h"

static CURLcode t3237_setup(struct Curl_easy **easy)
{
  CURLcode result = CURLE_OK;

  global_init(CURL_GLOBAL_ALL);
  *easy = curl_easy_init();
  if(!*easy) {
    curl_global_cleanup();
    return CURLE_OUT_OF_MEMORY;
  }
  return result;
}

static void t3237_stop(struct Curl_easy *easy)
{
  curl_easy_cleanup(easy);
  curl_global_cleanup();
}

static CURLcode test_unit3237(const char *arg)
{
  struct Curl_easy *easy;

  UNITTEST_BEGIN(t3237_setup(&easy))

#ifndef CURL_DISABLE_HTTP
  const char *url = "http://example.com/";
  long count = -1;

  easy->state.uh = curl_url();
  abort_unless(easy->state.uh, "curl_url failed");
  curl_easy_setopt(easy, CURLOPT_MAXREDIRS, -1L);
  Curl_bufref_set(&easy->state.url, url, 0, NULL);
  easy->state.followlocation = 65535;
  fail_unless(!Curl_http_follow(easy, url, FOLLOW_REDIR),
              "cannot follow redirect");
  curl_easy_getinfo(easy, CURLINFO_REDIRECT_COUNT, &count);
  fail_unless(count == 65536, "redirect count wrapped to zero");
#endif

  UNITTEST_END(t3237_stop(easy))
}
