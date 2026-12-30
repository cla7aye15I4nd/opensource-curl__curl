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

#include "curl_md5.h"
#include "vauth/vauth.h"

static CURLcode test_unit3331(const char *arg)
{
  UNITTEST_BEGIN_SIMPLE

#if !defined(CURL_DISABLE_DIGEST_AUTH) && !defined(USE_WINDOWS_SSPI)
  static const char * const challenge[] = {
    "realm=\"r\", nonce=\"abcdef\"",
    "realm=\"r\", nonce=\"abcdef\", algorithm=MD5"
  };
  size_t i;

  /* MD5 is the default algorithm, leaving it out must make no difference */
  for(i = 0; i < CURL_ARRAYSIZE(challenge); i++) {
    struct digestdata digest;
    CURLcode result;

    memset(&digest, 0, sizeof(digest));
    result = Curl_auth_decode_digest_http_message(challenge[i], &digest);
#ifdef CURL_HAVE_MD5
    /* MD5 can be disabled at runtime (FIPS) */
    if(result != CURLE_NOT_BUILT_IN) {
      fail_unless(result == CURLE_OK, "challenge not accepted");
      fail_unless(digest.nonce, "nonce missing");
    }
#else
    fail_unless(result == CURLE_NOT_BUILT_IN, "MD5 challenge accepted");
    fail_unless(!digest.nonce, "challenge kept");
#endif
    Curl_auth_digest_cleanup(&digest);
  }
#endif

  UNITTEST_END_SIMPLE
}
