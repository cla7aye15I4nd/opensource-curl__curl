"""Run with an HTTP/2 curl built with strict flexible arrays and UBSan."""
import socket
import subprocess
import sys
import threading

preface = b'PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n'
received = bytearray()


def receive(listener):
    conn, _ = listener.accept()
    with conn:
        conn.settimeout(4)
        while len(received) <= len(preface):
            block = conn.recv(8192)
            if not block:
                break
            received.extend(block)
        # Close before returning headers. Only the outbound queue is tested.


with socket.socket() as server:
    server.bind(('127.0.0.1', 0))
    server.listen(1)
    peer = threading.Thread(target=receive, args=(server,), daemon=True)
    peer.start()
    url = 'http://127.0.0.1:%d/' % server.getsockname()[1]
    run = subprocess.run([sys.argv[1], '-q', '-sS', '--noproxy', '*',
                          '-m', '3', '--http2-prior-knowledge', url],
                         capture_output=True, timeout=6)
    peer.join(4)
    if (not received.startswith(preface) or len(received) <= len(preface)
            or run.returncode <= 0 or b'Sanitizer' in run.stderr
            or b'runtime error:' in run.stderr):
        raise SystemExit(run.stderr.decode(errors='replace') or 'Bad preface')
