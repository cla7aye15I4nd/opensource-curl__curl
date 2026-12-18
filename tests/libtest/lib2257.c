/***************************************************************************
 *                                  _   _ ____  _
 *  Project                     ___| | |  _ \| |
 *                             / __| | | |_) | |
 *                            | (__| |_| |  _ <| |___
 *                             \___|\___/|_| \_\_____|
 *
 * Copyright (C) Daniel Stenberg, <daniel@haxx.se>, et al.
 *
 * SPDX-License-Identifier: curl
 *
 ***************************************************************************/
#include "first.h"

static CURLcode test_lib2257(const char *URL)
{
  CURL *curl = NULL;
  CURLcode result = CURLE_OK;

  global_init(CURL_GLOBAL_ALL);
  easy_init(curl);
  easy_setopt(curl, CURLOPT_URL, URL);
  easy_setopt(curl, CURLOPT_FOLLOWLOCATION, 1L);
  if(libtest_arg3 && !strcmp(libtest_arg3, "trusted"))
    easy_setopt(curl, CURLOPT_UNRESTRICTED_AUTH, 1L);
  if(libtest_arg2 && !strcmp(libtest_arg2, "account"))
    easy_setopt(curl, CURLOPT_FTP_ACCOUNT, "private-account");
  else
    easy_setopt(curl, CURLOPT_FTP_ALTERNATIVE_TO_USER,
                "USER replacement");

  result = curl_easy_perform(curl);

test_cleanup:
  curl_easy_cleanup(curl);
  curl_global_cleanup();
  return result;
}
