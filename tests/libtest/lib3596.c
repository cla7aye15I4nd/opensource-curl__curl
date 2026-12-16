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

#if !defined(CURL_DISABLE_MIME) && !defined(CURL_DISABLE_HTTP)
static int callback_free_count = 0;

static void test_cb_free(void *ptr)
{
  (void)ptr;
  callback_free_count++;
}

static size_t test_cb_read(char *buffer, size_t size, size_t nitems, void *arg)
{
  (void)buffer;
  (void)size;
  (void)nitems;
  (void)arg;
  return 0;
}
#endif

static CURLcode test_lib3596(const char *arg)
{
  UNITTEST_BEGIN_SIMPLE

#if !defined(CURL_DISABLE_MIME) && !defined(CURL_DISABLE_HTTP)

  CURL *curl = NULL;
  CURLcode result = CURLE_OK;
  curl_mime *root = NULL;
  curl_mime *current = NULL;
  curl_mime *sub = NULL;
  curl_mimepart *part = NULL;
  int i;

  callback_free_count = 0;

  if(curl_global_init(CURL_GLOBAL_ALL) != CURLE_OK) {
    curl_mfprintf(stderr, "curl_global_init() failed\n");
    return TEST_ERR_MAJOR_BAD;
  }

  curl = curl_easy_init();
  fail_unless(curl != NULL, "curl_easy_init() failed");

  /* An attachment that would exceed MAX_MIME_LEVELS must fail before the
     MIME tree can be used by recursive readers. */
  root = curl_mime_init(curl);
  fail_unless(root != NULL, "curl_mime_init root failed");

  /* A failed attachment must not free existing content in the tree. */
  part = curl_mime_addpart(root);
  fail_unless(part != NULL, "curl_mime_addpart sibling failed");
  result = curl_mime_data_cb(part, 0, test_cb_read, NULL, test_cb_free, NULL);
  fail_unless(result == CURLE_OK, "curl_mime_data_cb failed");

  current = root;

  for(i = 0; i < 39; i++) {
    part = curl_mime_addpart(current);
    abort_unless(part != NULL, "curl_mime_addpart failed");
    sub = curl_mime_init(curl);
    abort_unless(sub != NULL, "curl_mime_init sub failed");
    result = curl_mime_subparts(part, sub);
    abort_unless(result == CURLE_OK, "valid subparts rejected");
    current = sub;
  }

  part = curl_mime_addpart(current);
  abort_unless(part != NULL, "curl_mime_addpart failed");
  sub = curl_mime_init(curl);
  abort_unless(sub != NULL, "curl_mime_init sub failed");
  abort_unless(curl_mime_addpart(sub) != NULL, "curl_mime_addpart failed");
  result = curl_mime_subparts(part, sub);
  fail_unless(result == CURLE_TOO_LARGE,
              "over-deep subparts attachment did not fail");
  fail_unless(callback_free_count == 0,
              "free callback invoked during rejected attachment");
  curl_mime_free(sub); /* Rejection must leave ownership with the caller. */

  sub = curl_mime_init(curl);
  abort_unless(sub != NULL, "curl_mime_init sub failed");
  result = curl_mime_subparts(part, sub);
  fail_unless(result == CURLE_OK, "valid empty subparts rejected");

  curl_easy_cleanup(curl);
  curl_mime_free(root);
  fail_unless(callback_free_count == 1,
              "free callback not invoked during root cleanup");
  curl_global_cleanup();
#else
  (void)arg;
#endif

  UNITTEST_END_SIMPLE
}
