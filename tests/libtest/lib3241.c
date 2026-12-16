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

static CURLcode test_lib3241(const char *URL)
{
  CURL *curl;
  CURLcode result = CURLE_OUT_OF_MEMORY;
  struct curl_slist *headers = NULL;
  const char * const custom_headers[] = {
    "X-Injected-Auth: value\r\nAuthorization: secret",
    "X-Injected-Cookie: value\ncOoKiE: secret",
    "X-Injected-CR: value\rCookie: secret",
    "X-Multiline: one\r\nX-Other: two",
    "Authorization: direct",
    "Cookie: direct"
  };
  size_t i;

  if(curl_global_init(CURL_GLOBAL_ALL) != CURLE_OK)
    return TEST_ERR_MAJOR_BAD;

  curl = curl_easy_init();
  if(!curl) {
    curl_global_cleanup();
    return TEST_ERR_MAJOR_BAD;
  }

  for(i = 0; i < sizeof(custom_headers) / sizeof(custom_headers[0]); ++i) {
    struct curl_slist *next = curl_slist_append(headers, custom_headers[i]);
    if(!next)
      goto test_cleanup;
    headers = next;
  }

  easy_setopt(curl, CURLOPT_URL, URL);
  easy_setopt(curl, CURLOPT_PROXY, libtest_arg2);
  easy_setopt(curl, CURLOPT_NOPROXY, "");
  easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
  easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  result = curl_easy_perform(curl);

test_cleanup:
  curl_slist_free_all(headers);
  curl_easy_cleanup(curl);
  curl_global_cleanup();
  return result;
}
