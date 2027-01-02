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

/* refuse the statvfs output */
static size_t t1796_header_cb(char *ptr, size_t size, size_t nmemb,
                              void *userp)
{
  (void)userp;
  if((size * nmemb >= 8) && !memcmp(ptr, "statvfs:", 8))
    return 0;
  return size * nmemb;
}

/* Expected args: URL, two quote commands, user and private key file */
static CURLcode test_lib1796(const char *URL)
{
  CURL *curl = NULL;
  CURLcode result = TEST_ERR_MAJOR_BAD;
  struct curl_slist *quote = NULL;
  struct curl_slist *next;

  if(!libtest_arg5) {
    curl_mfprintf(stderr, "missing arguments\n");
    return result;
  }

  global_init(CURL_GLOBAL_ALL);
  easy_init(curl);

  quote = curl_slist_append(NULL, libtest_arg2);
  if(!quote)
    goto test_cleanup;
  next = curl_slist_append(quote, libtest_arg3);
  if(!next)
    goto test_cleanup;
  quote = next;

  easy_setopt(curl, CURLOPT_URL, URL);
  easy_setopt(curl, CURLOPT_VERBOSE, 1L);
  easy_setopt(curl, CURLOPT_QUOTE, quote);
  easy_setopt(curl, CURLOPT_USERPWD, libtest_arg4);
  easy_setopt(curl, CURLOPT_SSH_PRIVATE_KEYFILE, libtest_arg5);
  easy_setopt(curl, CURLOPT_SSL_VERIFYPEER, 0L);
  easy_setopt(curl, CURLOPT_HEADERFUNCTION, t1796_header_cb);

  result = curl_easy_perform(curl);

test_cleanup:
  curl_easy_cleanup(curl);
  curl_slist_free_all(quote);
  curl_global_cleanup();

  return result;
}
