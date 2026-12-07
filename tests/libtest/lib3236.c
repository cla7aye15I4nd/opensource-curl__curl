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
#include "first.h"

static CURLcode test_lib3236(const char *URL)
{
  CURLSH *share = NULL;
  CURL *easy = NULL;
  CURL *easy2 = NULL;
  CURLSHcode shresult;
  CURLcode result = CURLE_OK;

  (void)URL;
  global_init(CURL_GLOBAL_ALL);

  share = curl_share_init();
  if(!share) {
    result = TEST_ERR_FAILURE;
    goto test_cleanup;
  }

  shresult = curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_COOKIE);
  if(shresult != CURLSHE_OK) {
    result = TEST_ERR_FAILURE;
    goto test_cleanup;
  }
  shresult = curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_HSTS);
  if(shresult != CURLSHE_OK) {
    result = TEST_ERR_FAILURE;
    goto test_cleanup;
  }

  easy_init(easy);
  easy_setopt(easy, CURLOPT_SHARE, share);

  /* 1. Cookie: detach from shared cookie engine, create private CookieInfo,
     then disable cookies again (tests cookiefile() cleanup guard). */
  easy_setopt(easy, CURLOPT_COOKIEFILE, NULL);
  easy_setopt(easy, CURLOPT_COOKIELIST,
              "example.com\tFALSE\t/\tFALSE\t0\ta\tb");
  easy_setopt(easy, CURLOPT_COOKIEFILE, NULL);

  /* 2. HSTS: detach from shared HSTS cache, create private cache, then
     disable via CURLOPT_HSTS_CTRL = 0L. */
  easy_setopt(easy, CURLOPT_HSTS_CTRL, 0L);
  easy_setopt(easy, CURLOPT_HSTS_CTRL, (long)CURLHSTS_ENABLE);
  easy_setopt(easy, CURLOPT_HSTS_CTRL, 0L);

  /* 3. HSTS: CURLOPT_HSTS = NULL while detached initializes and must free
     the private HSTS cache immediately. */
  easy_setopt(easy, CURLOPT_HSTS, NULL);

  /* 4. HSTS: create private HSTS cache while still attached to HSTS share
     and let curl_easy_cleanup() free it cleanly. */
  easy_setopt(easy, CURLOPT_HSTS_CTRL, (long)CURLHSTS_ENABLE);
  curl_easy_cleanup(easy);
  easy = NULL;

  /* 5. Verify shared cookie and HSTS containers remain intact and are not
     freed when detaching a handle that still points to them. */
  easy_init(easy2);
  easy_setopt(easy2, CURLOPT_SHARE, share);
  easy_setopt(easy2, CURLOPT_COOKIEFILE, NULL);
  easy_setopt(easy2, CURLOPT_HSTS, NULL);
  easy_setopt(easy2, CURLOPT_HSTS_CTRL, 0L);

test_cleanup:
  curl_easy_cleanup(easy);
  curl_easy_cleanup(easy2);
  curl_share_cleanup(share);
  curl_global_cleanup();
  return result;
}
