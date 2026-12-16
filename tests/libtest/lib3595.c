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

static CURLcode test_lib3595(const char *arg)
{
  UNITTEST_BEGIN_SIMPLE

#if !defined(CURL_DISABLE_MIME) &&                                      \
  (!defined(CURL_DISABLE_HTTP) ||                                       \
   !defined(CURL_DISABLE_SMTP) ||                                       \
   !defined(CURL_DISABLE_IMAP))

  curl_mime *root = NULL;
  curl_mime *current = NULL;
  curl_mime *sub = NULL;
  curl_mimepart *part = NULL;
  int i;

  if(curl_global_init(CURL_GLOBAL_ALL) != CURLE_OK) {
    curl_mfprintf(stderr, "curl_global_init() failed\n");
    return TEST_ERR_MAJOR_BAD;
  }

  /* Create a deeply nested mime structure to verify that non-recursive
     curl_mime_free works properly and nesting is bounded at attachment. */
  (void)arg;
  root = curl_mime_init(NULL);
  fail_unless(root != NULL, "curl_mime_init root failed");
  current = root;

  for(i = 0; i < 40; i++) {
    part = curl_mime_addpart(current);
    abort_unless(part != NULL, "curl_mime_addpart failed");
    sub = curl_mime_init(NULL);
    abort_unless(sub != NULL, "curl_mime_init sub failed");
    abort_unless(curl_mime_subparts(part, sub) == CURLE_OK,
                 "valid subparts rejected");
    current = sub;
  }

  part = curl_mime_addpart(current);
  abort_unless(part != NULL, "curl_mime_addpart failed");
  sub = curl_mime_init(NULL);
  abort_unless(sub != NULL, "curl_mime_init sub failed");
  fail_unless(curl_mime_subparts(part, sub) == CURLE_TOO_LARGE,
              "over-deep subparts accepted");
  curl_mime_free(sub);

  /* Free deep structure */
  curl_mime_free(root);
  curl_global_cleanup();
#else
  (void)arg;
#endif

  UNITTEST_END_SIMPLE
}
