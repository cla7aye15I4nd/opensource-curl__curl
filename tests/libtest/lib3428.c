/***************************************************************************
 *                                  _   _ ____  _
 *  Project                     ___| | | |  _ \| |
 *                 / __| | | | |_) | |
 *                | (__| |_| |  _ <| |___
 *                 \___|\___/|_| \_\_____|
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
#include "urldata.h"

/* A no-TLS OpenLDAP build must not send a simple bind with credentials when
   TLS is required. CURLOPT_USE_SSL is unavailable in this build, so set the
   policy internally to exercise the fail-closed connection path. */
static CURLcode test_lib3428(const char *URL)
{
#if defined(USE_OPENLDAP) && !defined(USE_SSL)
  struct Curl_easy *easy;
  CURLcode result;

  easy = curl_easy_init();
  if(!easy)
    return TEST_ERR_EASY_INIT;

  result = curl_easy_setopt(easy, CURLOPT_URL, URL);
  if(!result)
    result = curl_easy_setopt(easy, CURLOPT_USERPWD, "cn=admin:secret");
  if(!result) {
    easy->set.use_ssl = CURLUSESSL_CONTROL;
    result = curl_easy_perform(easy);
    if(result == CURLE_USE_SSL_FAILED)
      result = CURLE_OK;
    else {
      curl_mfprintf(stderr, "expected CURLE_USE_SSL_FAILED, got %d\n",
                    (int)result);
      result = TEST_ERR_FAILURE;
    }
  }
  curl_easy_cleanup(easy);
  return result;
#else
  (void)URL;
  return CURLE_OK;
#endif
}
