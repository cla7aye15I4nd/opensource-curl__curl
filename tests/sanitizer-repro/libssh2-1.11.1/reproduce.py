# SPDX-License-Identifier: curl
"""Replay one libssh2 regression via curl, using only ephemeral local fixtures."""

import argparse
import base64
import logging
import os
import socket
import struct
import subprocess
import sys
import tempfile
import textwrap
import threading
import time
from pathlib import Path

import paramiko as ssh

# Require the expected sanitizer class and stack frame, not just a failed transfer.
CASES = {
    "control": None,
    "duplicate": ("heap-buffer-overflow", "_libssh2_key_sign_algorithm"),
    "stderr": ("heap-use-after-free", "_libssh2_packet_add"),
    "realpath": ("heap-buffer-overflow", "sftp_symlink"),
    "status": ("double-free", "sftp_open"),
    "mkdir": ("double-free", "sftp_shutdown"),
    "scp": ("heap-buffer-overflow", "_libssh2_transport_send"),
    "agent": ("heap-buffer-overflow", "plain_method"),
    "keyend": ("heap-buffer-overflow", "_libssh2_pub_priv_openssh_keyfile"),
    "keykdf": ("heap-use-after-free", "_libssh2_openssh_pem_parse_data"),
    "alloc": ("SEGV", "_libssh2_store_str"),
}


# curl exit codes observed with the comparison revision. Authentication and
# protocol errors are expected for invalid fixtures.
CLEAN_EXIT = {
    "duplicate": 67,
    "stderr": 0,
    "realpath": 79,
    "status": 79,
    "mkdir": 21,
    "scp": 25,
    "agent": 67,
    "keyend": 67,
    "keykdf": 67,
    "alloc": 67,
}


def u32(value):
    return struct.pack(">I", value)


def string(data):
    return u32(len(data)) + data


def read(stream, size):
    buf = bytearray()
    while len(buf) < size:
        data = stream.recv(size - len(buf))
        if not data:
            raise EOFError
        buf.extend(data)
    return bytes(buf)


def frame(stream):
    return read(stream, int.from_bytes(read(stream, 4), "big"))


def mock_agent(listener, reached):
    with listener.accept()[0] as conn:
        conn.settimeout(5)
        assert frame(conn) == b"\x0b"
        method = b"sk-"
        conn.sendall(
            string(b"\x0c" + u32(1) + string(string(method)) + string(b"local"))
        )
        assert frame(conn)[0] == 13
        reached.set()
        conn.sendall(string(b"\x0e" + string(string(method) + string(b"ok"))))


def fixture(path, case):
    """Synthetic OpenSSH containers without usable key material."""
    cipher, kdf, payload = b"none", b"none", string(b"ssh-ed25519")
    if case == "keykdf":
        cipher, kdf, payload = b"aes256-ctr", b"bcrypt", b"12345678"
    data = (
        b"openssh-key-v1\0"
        + string(cipher)
        + string(kdf)
        + string(b"")
        + u32(1)
        + string(b"x")
        + string(u32(2) * 2 + payload)
    )
    encoded = "\n".join(textwrap.wrap(base64.b64encode(data).decode("ascii"), 64))
    path.write_text(
        f"-----BEGIN OPENSSH PRIVATE KEY-----\n{encoded}\n-----END OPENSSH PRIVATE KEY-----\n",
        encoding="ascii",
    )


class Server(ssh.ServerInterface):
    def __init__(self, case, reached):
        self.case = case
        self.started = threading.Event()
        self.reached = reached

    def check_auth_password(self, username, password):
        return ssh.AUTH_SUCCESSFUL

    def check_auth_publickey(self, username, key):
        return ssh.AUTH_SUCCESSFUL

    def get_allowed_auths(self, username):
        if self.case in ("duplicate", "agent", "alloc", "keyend", "keykdf"):
            if self.case in ("keyend", "keykdf", "alloc"):
                self.reached.set()
            return "publickey"
        return "password"

    def check_channel_request(self, kind, chanid):
        return ssh.OPEN_SUCCEEDED

    def check_channel_subsystem_request(self, channel, name):
        self.started.set()
        return True

    def check_channel_exec_request(self, channel, command):
        self.started.set()
        return True

    def configure(self, transport):
        send = transport._send_message

        def outgoing(message):
            data = message.asbytes()
            if self.case == "duplicate" and data[0] == 7:  # SSH_MSG_EXT_INFO
                self.reached.set()
                data = (
                    b"\x07"
                    + u32(1)
                    + string(b"server-sig-algs")
                    + string(b"rsa-sha2-512,rsa-sha2-512,rsa-sha2-512")
                )
            # Leave enough window for INIT and REALPATH.
            if self.case == "mkdir" and data[0] == 91:
                data = data[:9] + u32(23) + data[13:]
            send(ssh.Message(data))

        transport._send_message = outgoing
        if self.case == "stderr":
            # Hold off reading WINDOW_ADJUST replies after receiving INIT.
            reader = transport.packetizer.read_message
            pause = False

            def next_message():
                nonlocal pause
                if pause:
                    time.sleep(1)
                    transport.packetizer.read_message = reader
                kind, body = reader()
                pause = kind == 94
                return kind, body

            transport.packetizer.read_message = next_message
        if self.case == "agent":
            # This process serves one connection. Accept a test identity prefix
            # for the signing step without parsing it as a valid key.
            def request(handler, message):
                if b"publickey" in message.asbytes():
                    reply = b"\x3c" + string(b"sk-") + string(string(b"sk-"))
                else:
                    reply = b"\x33" + string(b"publickey") + b"\x00"
                transport._send_message(ssh.Message(reply))

            ssh.auth_handler.AuthHandler._parse_userauth_request = request

    def serve(self, listener, hostkey):
        try:
            with listener.accept()[0] as conn, ssh.Transport(conn) as transport:
                self.configure(transport)
                transport.add_server_key(hostkey)
                transport.start_server(server=self)
                channel = transport.accept(5)
                if not channel or not self.started.wait(5):
                    return
                channel.settimeout(5)
                if self.case == "scp":
                    self.reached.set()
                    channel.sendall(b"\0")
                    # Discard any response. Do not log bytes from the client.
                    channel.recv(32768)
                    return
                self.sftp(channel)
        except (EOFError, OSError, ssh.SSHException):
            # curl may exit while the peer still has a pending send.
            pass

    def sftp(self, channel):
        for _ in range(20):
            data = frame(channel)
            op, request = data[0], data[1:5]
            if op == 1:
                if self.case == "stderr":
                    self.reached.set()
                    for _ in range(16000):
                        channel.send_stderr(b"x")
                reply = b"\x02" + u32(3)
            elif op == 16:  # REALPATH
                name = string(b"/a") + string(b"/a") + u32(0)
                if self.case == "realpath":
                    self.reached.set()
                    name = u32(600) + b"a"
                reply = b"h" + request + u32(1) + name
            elif op == 3:  # OPEN
                if self.case == "status":
                    self.reached.set()
                    channel.sendall(
                        string(b"e" + request + u32(0)) + u32(1) + b"g" + request
                    )
                    continue
                reply = b"f" + request + string(b"a")
            elif op in (7, 8, 17):
                reply = b"i" + request + u32(1) + struct.pack(">Q", 7)
            elif op == 5:
                reply = b"g" + request + string(b"example")
            else:
                reply = b"e" + request + u32(0)
            channel.sendall(string(reply))
            if self.case == "mkdir" and op == 16:
                self.reached.set()
                time.sleep(0.08)
                channel.close()
                return


def run(binary, case, root, clean):
    reached = threading.Event()
    key = ssh.RSAKey.generate(2048)
    env = dict(
        os.environ,
        HOME=str(root),
        CURL_HOME=str(root),
        SSH_AUTH_SOCK="",
        ASAN_OPTIONS="detect_leaks=0:abort_on_error=0",
    )
    with socket.socket() as listener, socket.socket(socket.AF_UNIX) as agent:
        if case == "stderr":
            listener.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 2048)
        listener.bind(("127.0.0.1", 0))
        listener.listen(1)
        listener.settimeout(6)
        server = Server(case, reached)
        threading.Thread(target=server.serve, args=(listener, key), daemon=True).start()
        addr = f"127.0.0.1:{listener.getsockname()[1]}"
        url = f"sftp://{addr}/file"
        opts = ["--key", os.devnull]
        if case == "agent":
            env["SSH_AUTH_SOCK"] = str(root / "agent.sock")
            agent.bind(env["SSH_AUTH_SOCK"])
            agent.listen(1)
            agent.settimeout(6)
            threading.Thread(
                target=mock_agent, args=(agent, reached), daemon=True
            ).start()
        elif case in ("duplicate", "alloc"):
            (root / "test.pub").write_text(
                "ssh-rsa " + key.get_base64() + "\n", encoding="ascii"
            )
            opts += ["--pubkey", "test.pub"]
        elif case in ("keyend", "keykdf"):
            fixture(root / "test.key", case)
            opts = ["--key", "test.key", "--pass", "example"]
        elif case == "mkdir":
            opts += ["-Q", "mkdir test"]
        elif case == "scp":
            (root / "sample").write_bytes(b"hello\n")
            opts += ["-T", "sample"]
            url = f"scp://{addr}/" + "a" * 4096
        cmd = [
            binary,
            "-q",
            "--noproxy",
            "*",
            "-ksS",
            "-m",
            "6",
            "-u",
            "test:test",
            *opts,
            url,
        ]
        result = subprocess.run(
            cmd, check=False, cwd=root, env=env, capture_output=True, timeout=12
        )
        log = result.stderr.decode(errors="replace")
        sys.stderr.write(log)
        if case == "control":
            return result.returncode == 0 and result.stdout == b"example"
        if not reached.is_set() or result.returncode < 0 or result.returncode == 28:
            return False
        if case == "alloc" and "test allocation failed" not in log:
            return False
        if clean:
            return (
                "Sanitizer" not in log
                and "runtime error:" not in log
                and result.returncode == CLEAN_EXIT[case]
                and (case != "stderr" or result.stdout == b"example")
            )
        return "ERROR: AddressSanitizer:" in log and all(
            token in log for token in CASES[case]
        )


if __name__ == "__main__":
    logging.getLogger("paramiko").setLevel(logging.CRITICAL)
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("curl", type=Path)
    parser.add_argument("case", choices=CASES)
    parser.add_argument(
        "--clean", action="store_true", help="expect the fixed dependency"
    )
    args = parser.parse_args()
    with tempfile.TemporaryDirectory() as tmp:
        passed = run(args.curl.resolve(strict=True), args.case, Path(tmp), args.clean)
    print(args.case, "PASS" if passed else "FAIL")
    sys.exit(0 if passed else 1)
