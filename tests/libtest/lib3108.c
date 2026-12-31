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

static CURLcode test_lib3108(const char *URL)
{
  CURLcode result = CURLE_OK;
  CURLSH *share;
  CURL *curl = NULL;

  global_init(CURL_GLOBAL_ALL);

  share = curl_share_init();
  if(!share) {
    curl_global_cleanup();
    return TEST_ERR_MAJOR_BAD;
  }
  curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_COOKIE);

  easy_init(curl);
  easy_setopt(curl, CURLOPT_SHARE, share);
  easy_setopt(curl, CURLOPT_PROXY, URL);
  easy_setopt(curl, CURLOPT_URL, "http://example.com/");

  /* goes into the shared cookie engine */
  easy_setopt(curl, CURLOPT_COOKIELIST,
              "example.com\tFALSE\t/\tFALSE\t0\tshared\tyes");

  /* stop using the shared cookie engine */
  easy_setopt(curl, CURLOPT_COOKIEFILE, NULL);
  /* makes the handle create a cookie engine of its own */
  easy_setopt(curl, CURLOPT_COOKIELIST,
              "example.com\tFALSE\t/\tFALSE\t0\tprivate\tyes");
  /* switch off cookies again, which must free the private cookie engine */
  easy_setopt(curl, CURLOPT_COOKIEFILE, NULL);

  /* use the shared cookie engine again */
  easy_setopt(curl, CURLOPT_SHARE, NULL);
  easy_setopt(curl, CURLOPT_SHARE, share);
  easy_setopt(curl, CURLOPT_COOKIEFILE, "");

  result = curl_easy_perform(curl);

test_cleanup:
  curl_easy_cleanup(curl);
  curl_share_cleanup(share);
  curl_global_cleanup();

  return result;
}
