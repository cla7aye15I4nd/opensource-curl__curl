"""Run with a curl built using -fstrict-flex-arrays=3 -fsanitize=undefined."""
import socket
import subprocess
import sys
import threading


def reply(listener):
    conn, _ = listener.accept()
    with conn:
        conn.settimeout(5)
        conn.recv(8192)
        conn.sendall(b'HTTP/1.1 200 OK\r\nX-Check: ok\r\n'
                     b'Content-Length: 2\r\n\r\nOK')


with socket.socket() as server:
    server.bind(('127.0.0.1', 0))
    server.listen(1)
    threading.Thread(target=reply, args=(server,), daemon=True).start()
    url = 'http://127.0.0.1:%d/' % server.getsockname()[1]
    result = subprocess.run([sys.argv[1], '-q', '-sS', '--noproxy', '*',
                             '-m', '3', '-w', '%header{x-check}', url],
                            capture_output=True, timeout=6)
    if result.returncode or result.stdout != b'OKok' or b'runtime error:' in result.stderr:
        raise SystemExit(result.stderr.decode(errors='replace') or 'Bad header')
