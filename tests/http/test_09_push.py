#***************************************************************************
#                                  _   _ ____  _
#  Project                     ___| | | |  _ \| |
#                             / __| | | | |_) | |
#                            | (__| |_| |  _ <| |___
#                             \___|\___/|_| \_\_____|
#
# Copyright (C) Daniel Stenberg, <daniel@haxx.se>, et al.
#
# This software is licensed as described in the file COPYING, which
# you should have received as part of this distribution. The terms
# are also available at https://curl.se/docs/copyright.html.
#
# You may opt to use, copy, modify, merge, publish, distribute and/or sell
# copies of the Software, and permit persons to whom the Software is
# furnished to do so, under the terms of the COPYING file.
#
# This software is distributed on an "AS IS" basis, WITHOUT WARRANTY OF ANY
# KIND, either express or implied.
#
# SPDX-License-Identifier: curl
#
###########################################################################
#
import logging
import os
import socket
import ssl
import struct
import threading

import pytest
from testenv import CurlClient, Env, LocalClient

log = logging.getLogger(__name__)


class PushServer:
    # A minimal HTTP/2 server for one connection. On the first request it
    # sends the given PUSH_PROMISEs, answers the ones it is told to and then
    # the request itself.

    DATA, HEADERS, RST_STREAM, SETTINGS, PUSH_PROMISE = 0, 1, 3, 4, 5
    END_STREAM, ACK, END_HEADERS = 1, 1, 4
    PROTOCOL_ERROR, CANCEL = 1, 8

    def __init__(self, env: Env, host: str):
        creds = env.get_credentials(env.domain1)
        assert creds  # convince pytype this is not None
        self._ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self._ctx.load_cert_chain(creds.cert_file, creds.pkey_file)
        self._ctx.set_alpn_protocols(['h2'])
        family = socket.AF_INET6 if ':' in host else socket.AF_INET
        self._sock = socket.create_server((host, 0), family=family)
        self._sock.settimeout(Env.SERVER_TIMEOUT)
        port = self._sock.getsockname()[1]
        self.authority = f'[{host}]:{port}' if ':' in host else f'{host}:{port}'
        self.pushes = []
        self.resets = {}  # error code by stream id
        self._thread = threading.Thread(target=self._run, daemon=True)

    def push(self, stream_id: int, answer: bool, scheme: str = 'https',
             authority: str | None = None):
        self.pushes.append((stream_id, answer, [
            (':method', 'GET'),
            (':scheme', scheme),
            (':authority', authority or self.authority),
            (':path', f'/push{stream_id}'),
        ]))

    def __enter__(self):
        self._thread.start()
        return self

    def __exit__(self, *args):
        self._thread.join(timeout=Env.SERVER_TIMEOUT)
        self._sock.close()

    @staticmethod
    def _frame(ftype: int, flags: int, stream_id: int, payload: bytes = b''):
        return struct.pack('>I', len(payload))[1:] + \
            struct.pack('>BBI', ftype, flags, stream_id) + payload

    @staticmethod
    def _hpack(headers) -> bytes:
        # literal header fields without indexing and without huffman
        out = b''
        for name, value in headers:
            out += b'\0' + bytes([len(name)]) + name.encode() + \
                bytes([len(value)]) + value.encode()
        return out

    def _response(self, stream_id: int, body: bytes) -> bytes:
        return self._frame(self.HEADERS, self.END_HEADERS, stream_id,
                           self._hpack([(':status', '200')])) + \
            self._frame(self.DATA, self.END_STREAM, stream_id, body)

    def _answer(self) -> bytes:
        out = b''
        for stream_id, _, headers in self.pushes:
            out += self._frame(self.PUSH_PROMISE, self.END_HEADERS, 1,
                               struct.pack('>I', stream_id) +
                               self._hpack(headers))
        for stream_id, answer, _ in self.pushes:
            if answer:
                out += self._response(stream_id, b'pushed')
        return out + self._response(1, b'requested')

    def _run(self):
        try:
            sock, _ = self._sock.accept()
            sock.settimeout(Env.SERVER_TIMEOUT)
            with self._ctx.wrap_socket(sock, server_side=True) as conn, \
                    conn.makefile('rb') as fd:
                fd.read(24)  # connection preface
                conn.sendall(self._frame(self.SETTINGS, 0, 0))
                while True:
                    head = fd.read(9)
                    if len(head) < 9:
                        break
                    ftype, flags, stream_id = struct.unpack('>BBI', head[3:])
                    payload = fd.read(int.from_bytes(head[:3], 'big'))
                    if ftype == self.SETTINGS and not flags & self.ACK:
                        conn.sendall(self._frame(self.SETTINGS, self.ACK, 0))
                    elif ftype == self.HEADERS:
                        conn.sendall(self._answer())
                    elif ftype == self.RST_STREAM:
                        code = struct.unpack('>I', payload)[0]
                        self.resets[stream_id] = code
        except OSError as e:
            log.info(f'push server: {e}')


class TestPush:

    @pytest.fixture(autouse=True, scope='class')
    @classmethod
    def _class_scope(cls, env, httpd):
        push_dir = os.path.join(httpd.docs_dir, 'push')
        if not os.path.exists(push_dir):
            os.makedirs(push_dir)
        env.make_data_file(indir=push_dir, fname="data1", fsize=1 * 1024)
        env.make_data_file(indir=push_dir, fname="data2", fsize=1 * 1024)
        env.make_data_file(indir=push_dir, fname="data3", fsize=1 * 1024)

    def httpd_configure(self, env, httpd):
        httpd.set_extra_config(env.domain1, [
            'H2EarlyHints on',
            '<Location /push/data1>',
            '  H2PushResource /push/data2',
            '</Location>',
            '<Location /push/data2>',
            '  Header set Location "/push/data3"',
            '  Header set Strict-Transport-Security "max-age=60"',
            '  Header set Alt-Svc "h2=\\":443\\"; ma=60"',
            '  Header set Set-Cookie "pushcookie=1; Path=/"',
            '  H2PushResource /push/data1',
            '  H2PushResource /push/data3',
            '</Location>',
        ])
        # activate the new config
        httpd.reload_if_config_changed()

    # run the push client against a PushServer. It must get the requested
    # resource and exactly one push, and reset the given promised streams.
    def check_push(self, env: Env, server: PushServer, resets: dict):
        client = LocalClient(name='cli_h2_serverpush', env=env)
        if not client.exists():
            pytest.skip(f'example client not built: {client.name}')
        with server:
            r = client.run(args=[f'https://{server.authority}/'])
        r.check_exit_code(0)
        with open(client.download_file(0), 'rb') as fd:
            assert fd.read() == b'requested', r.dump_logs()
        with open(os.path.join(client.run_dir, 'push0'), 'rb') as fd:
            assert fd.read() == b'pushed', r.dump_logs()
        assert not os.path.exists(os.path.join(client.run_dir, 'push1'))
        assert server.resets == resets, r.dump_logs()

    # download a file that triggers a "103 Early Hints" response
    @pytest.mark.skipif(condition=not Env.have_h2_curl(), reason="curl without h2")
    def test_09_01_h2_early_hints(self, env: Env, httpd, configures_httpd):
        self.httpd_configure(env, httpd)
        curl = CurlClient(env=env)
        url = f'https://{env.domain1}:{env.https_port}/push/data1'
        r = curl.http_download(urls=[url], alpn_proto='h2', with_stats=False,
                               with_headers=True)
        r.check_exit_code(0)
        assert len(r.responses) == 2, f'{r.responses}'
        assert r.responses[0]['status'] == 103, f'{r.responses}'
        assert 'link' in r.responses[0]['header'], f'{r.responses[0]}'
        assert r.responses[0]['header']['link'] == '</push/data2>; rel=preload', f'{r.responses[0]}'

    @pytest.mark.skipif(condition=not Env.have_h2_curl(), reason="curl without h2")
    def test_09_02_h2_push(self, env: Env, httpd, configures_httpd):
        self.httpd_configure(env, httpd)
        # use localhost as we do not have resolve support in local client
        url = f'https://localhost:{env.https_port}/push/data1'
        client = LocalClient(name='cli_h2_serverpush', env=env)
        if not client.exists():
            pytest.skip(f'example client not built: {client.name}')
        r = client.run(args=[url])
        r.check_exit_code(0)
        assert os.path.exists(client.download_file(0))
        assert os.path.exists(os.path.join(client.run_dir, 'push0')), r.dump_logs()
        redirect_url = f'https://localhost:{env.https_port}/push/data3'
        assert f'**** push redirect URL: {redirect_url}' in r.stderr

    @pytest.mark.skipif(condition=not Env.have_h2_curl(), reason="curl without h2")
    @pytest.mark.parametrize("mode,flag,feature", [
        ("hsts-share", "-H", "HSTS"),
        ("hsts-push", "-s", "HSTS"),
        ("altsvc-push", "-a", "alt-svc"),
        ("cookie-push", "-c", None),
    ])
    def test_09_03_h2_push_origin(self, env: Env, httpd, configures_httpd,
                                  mode, flag, feature):
        if feature and not env.curl_has_feature(feature):
            pytest.skip(f'curl lacks {feature} support')
        self.httpd_configure(env, httpd)
        url = f'https://localhost:{env.https_port}/push/data1'
        client = LocalClient(name='cli_h2_serverpush', env=env)
        if not client.exists():
            pytest.skip(f'example client not built: {client.name}')
        r = client.run(args=[flag, url])
        r.check_exit_code(0)
        assert os.path.exists(client.download_file(0))
        assert os.path.exists(os.path.join(client.run_dir, 'push0')), r.dump_logs()

    # a push from a server that is addressed by its IP address
    @pytest.mark.skipif(condition=not Env.have_h2_curl(), reason="curl without h2")
    @pytest.mark.parametrize("host", ['127.0.0.1', '::1'])
    def test_09_04_h2_push_ip_origin(self, env: Env, host):
        if ':' in host and not env.curl_has_feature('IPv6'):
            pytest.skip('curl lacks IPv6 support')
        try:
            server = PushServer(env, host)
        except OSError as e:
            pytest.skip(f'cannot listen on {host}: {e}')
        server.push(2, answer=True)
        self.check_push(env, server, resets={})
