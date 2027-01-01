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
/*
 * Verify that curl_easy_upkeep() sends an HTTP/2 PING right away. This test
 * plays the server itself, on the other end of a socket pair.
 */
#include "first.h"

#if defined(HAVE_SOCKETPAIR) && defined(HAVE_FCNTL_O_NONBLOCK)

#include <sys/socket.h>
#include <fcntl.h>

#define H2_PREFACE_LEN   24
#define H2_FRAME_HDR_LEN 9

#define H2_HEADERS       1
#define H2_PING          6

struct t1968_server {
  curl_socket_t sock;
  unsigned char buf[4096];
  size_t len;
  bool preface; /* the client connection preface was received */
};

static curl_socket_t t1968_opensocket(void *clientp, curlsocktype purpose,
                                      struct curl_sockaddr *address)
{
  (void)purpose;
  (void)address;
  return *(curl_socket_t *)clientp;
}

static int t1968_sockopt(void *clientp, curl_socket_t curlfd,
                         curlsocktype purpose)
{
  (void)clientp;
  (void)curlfd;
  (void)purpose;
  return CURL_SOCKOPT_ALREADY_CONNECTED;
}

/* Read what the client sent, without blocking, and count the frames of the
   given type. */
static int t1968_frames(struct t1968_server *s, int type)
{
  int count = 0;
  for(;;) {
    ssize_t nread = sread(s->sock, (char *)s->buf + s->len,
                          sizeof(s->buf) - s->len);
    if(nread <= 0)
      break;
    s->len += (size_t)nread;

    for(;;) {
      size_t skip;
      if(!s->preface)
        skip = H2_PREFACE_LEN;
      else if(s->len < H2_FRAME_HDR_LEN)
        break;
      else
        skip = H2_FRAME_HDR_LEN + (((size_t)s->buf[0] << 16) |
                                   ((size_t)s->buf[1] << 8) | s->buf[2]);
      if(s->len < skip)
        break;
      if(s->preface && (s->buf[3] == type))
        count++;
      s->preface = TRUE;
      s->len -= skip;
      memmove(s->buf, s->buf + skip, s->len);
    }
  }
  return count;
}

static CURLcode test_lib1968(const char *URL)
{
  static const unsigned char response[] = {
    0, 0, 0, 4, 0, 0, 0, 0, 0,       /* SETTINGS */
    0, 0, 0, 4, 1, 0, 0, 0, 0,       /* SETTINGS, ack */
    0, 0, 1, 1, 5, 0, 0, 0, 1, 0x88  /* HEADERS, stream 1, end: status 200 */
  };
  curl_socket_t sockets[2] = { CURL_SOCKET_BAD, CURL_SOCKET_BAD };
  struct t1968_server server;
  CURL *curl = NULL;
  CURLM *multi = NULL;
  CURLMsg *msg;
  CURLcode result = CURLE_OK;
  bool responded = FALSE;
  int running = 1;
  int numfds;
  int i;

  if(!strcmp("check", URL))
    return CURLE_OK; /* no output makes it not skipped */

  memset(&server, 0, sizeof(server));

  start_test_timing();

  if(CURL_SOCKETPAIR(AF_UNIX, SOCK_STREAM, 0, sockets)) {
    curl_mfprintf(stderr, "socketpair() failed\n");
    return TEST_ERR_MAJOR_BAD;
  }
  server.sock = sockets[1];
  if(fcntl(server.sock, F_SETFL, O_NONBLOCK) == -1) {
    curl_mfprintf(stderr, "fcntl() failed\n");
    sclose(sockets[0]);
    sclose(sockets[1]);
    return TEST_ERR_MAJOR_BAD;
  }

  global_init(CURL_GLOBAL_ALL);
  easy_init(curl);
  multi_init(multi);

  easy_setopt(curl, CURLOPT_URL, URL);
  easy_setopt(curl, CURLOPT_PROXY, "");
  easy_setopt(curl, CURLOPT_VERBOSE, 1L);
  easy_setopt(curl, CURLOPT_HTTP_VERSION,
              CURL_HTTP_VERSION_2_PRIOR_KNOWLEDGE);
  easy_setopt(curl, CURLOPT_OPENSOCKETFUNCTION, t1968_opensocket);
  easy_setopt(curl, CURLOPT_OPENSOCKETDATA, &sockets[0]);
  easy_setopt(curl, CURLOPT_SOCKOPTFUNCTION, t1968_sockopt);
  easy_setopt(curl, CURLOPT_UPKEEP_INTERVAL_MS, 1L);

  multi_add_handle(multi, curl);

  while(running) {
    multi_perform(multi, &running);
    abort_on_test_timeout();
    if(!responded && t1968_frames(&server, H2_HEADERS)) {
      if(swrite(server.sock, response, sizeof(response)) !=
         (ssize_t)sizeof(response)) {
        curl_mfprintf(stderr, "failed to send the response\n");
        result = TEST_ERR_FAILURE;
        goto test_cleanup;
      }
      responded = TRUE;
    }
    if(running)
      multi_poll(multi, NULL, 0, 10, &numfds);
  }

  msg = curl_multi_info_read(multi, &i);
  if(!msg || msg->data.result) {
    curl_mfprintf(stderr, "the transfer failed\n");
    result = TEST_ERR_FAILURE;
    goto test_cleanup;
  }

  (void)t1968_frames(&server, H2_PING); /* drain */

  for(i = 1; i <= 2; i++) {
    curlx_wait_ms(20); /* exceed the upkeep interval */
    result = curl_easy_upkeep(curl);
    curl_mprintf("upkeep %d returned %d, server got %d PING\n",
                 i, (int)result, t1968_frames(&server, H2_PING));
  }

test_cleanup:
  if(multi && curl)
    curl_multi_remove_handle(multi, curl);
  curl_multi_cleanup(multi);
  curl_easy_cleanup(curl);
  curl_global_cleanup();
  sclose(sockets[1]);
  return result;
}

#else /* !HAVE_SOCKETPAIR || !HAVE_FCNTL_O_NONBLOCK */

static CURLcode test_lib1968(const char *URL)
{
  (void)URL;
  curl_mprintf("lacks socketpair()\n");
  return TEST_ERR_FAILURE;
}

#endif /* HAVE_SOCKETPAIR && HAVE_FCNTL_O_NONBLOCK */
