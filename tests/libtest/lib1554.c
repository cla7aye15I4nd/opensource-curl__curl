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

static const char * const ldata_names[] = {
  "NONE",
  "SHARE",
  "COOKIE",
  "DNS",
  "SESSION",
  "CONNECT",
  "PSL",
  "HSTS",
  "NULL",
};

static void t1554_test_lock(CURL *curl, curl_lock_data data,
                            curl_lock_access laccess, void *useptr)
{
  (void)curl;
  (void)data;
  (void)laccess;
  (void)useptr;
  curl_mprintf("-] Mutex lock %s\n", ldata_names[data]);
}

static void t1554_test_unlock(CURL *curl, curl_lock_data data, void *useptr)
{
  (void)curl;
  (void)data;
  (void)useptr;
  curl_mprintf("[- Mutex unlock %s\n", ldata_names[data]);
}

/* test function */
static CURLcode test_lib1554(const char *URL)
{
  CURLcode result = CURLE_OK;
  CURLSH *share = NULL;
  int i;

  global_init(CURL_GLOBAL_ALL);

  share = curl_share_init();
  if(!share) {
    curl_mfprintf(stderr, "curl_share_init() failed\n");
    goto test_cleanup;
  }

  curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT);
  curl_share_setopt(share, CURLSHOPT_LOCKFUNC, t1554_test_lock);
  curl_share_setopt(share, CURLSHOPT_UNLOCKFUNC, t1554_test_unlock);

  /* The second transfer reuses the first connection. Unsharing the pool
     before the third transfer forces it to open a new connection. */

  for(i = 0; i < 3; i++) {
    CURL *curl;
    if(i == 2) {
      if(curl_share_setopt(share, CURLSHOPT_UNSHARE, CURL_LOCK_DATA_CONNECT) ||
         curl_share_setopt(share, CURLSHOPT_SHARE, CURL_LOCK_DATA_CONNECT)) {
        result = TEST_ERR_FAILURE;
        goto test_cleanup;
      }
    }
    curl = curl_easy_init();
    if(curl) {
      curl_easy_setopt(curl, CURLOPT_URL, URL);

      /* use the share object */
      curl_easy_setopt(curl, CURLOPT_SHARE, share);

      /* Perform the request, result gets the return code */
      result = curl_easy_perform(curl);

      if(!result) {
        long connects = -1;
        result = curl_easy_getinfo(curl, CURLINFO_NUM_CONNECTS, &connects);
        if(!result && connects != (i == 1 ? 0 : 1)) {
          curl_mfprintf(stderr, "transfer %d opened %ld connections\n",
                        i, connects);
          result = TEST_ERR_FAILURE;
        }
      }

      /* always cleanup */
      curl_easy_cleanup(curl);

      /* Check for errors */
      if(result)
        goto test_cleanup;
    }
  }

test_cleanup:
  curl_share_cleanup(share);
  curl_global_cleanup();

  return result;
}
