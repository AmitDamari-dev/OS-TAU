# test_server.py - checks for hw3server. Not part of the submission.
import os, socket, struct, subprocess, sys, tempfile, time

SERVER = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../src/hw3server")
s = socket.socket()
s.bind(("127.0.0.1", 0))
PORT = s.getsockname()[1]
s.close()
log = tempfile.TemporaryFile()
server = subprocess.Popen([SERVER, str(PORT)], stdout=log)
time.sleep(0.3)

def check(ok, what):
    print("OK  :" if ok else "FAIL:", what)
    if not ok:
        server.kill()
        sys.exit(1)

def connect(data):
    c = socket.create_connection(("127.0.0.1", PORT))
    c.sendall(data)
    time.sleep(0.1)
    return c

def got(c, wait=0.3):
    c.settimeout(wait)
    data = b""
    try:
        while True:
            part = c.recv(65536)
            if not part:
                return data + b"<closed>"
            data += part
    except socket.timeout:
        return data

def printed():
    log.seek(0)
    return log.read().decode().splitlines()

silent = connect(b"")
ben, amit, dana = connect(b"ben\n"), connect(b"amit\n"), connect(b"dana\n")
check(printed() == ["client %s connected from 127.0.0.1" % n for n in ("ben", "amit", "dana")],
      "connected lines, and a client without a name blocks nobody")

ben.sendall(b"hello all\n")
check([got(c) for c in (ben, amit, dana)] == [b"ben: hello all\n"] * 3, "normal message reaches everyone")
check(got(silent) == b"", "client without a name gets nothing")

ben.sendall(b"@amit secret text\n")
check([got(c) for c in (ben, amit, dana)] == [b"", b"ben: @amit secret text\n", b""], "whisper reaches only the friend")
ben.sendall(b"@nobody hi\n@ hi\n")
check([got(c) for c in (ben, amit, dana)] == [b"server: no such client\n" * 2, b"", b""], "whisper to an unknown name")

amit.sendall(b"one\ntwo\nthr")
time.sleep(0.1)
amit.sendall(b"ee\n")
check(got(dana) == b"amit: one\namit: two\namit: three\n", "joined and split lines")
got(ben), got(amit)

check(got(connect(b"ben\n")) == b"server: name already in use\n<closed>", "duplicate name is rejected")
check(got(connect(b"a b\n")) == b"server: invalid name\n<closed>", "name with a space is rejected")

dana.sendall(b"!exit\n")
dana.shutdown(socket.SHUT_WR)
check(got(dana) == b"dana: !exit\n<closed>", "!exit comes back before the connection closes")
check(got(ben) == b"dana: !exit\n" and got(amit) == b"dana: !exit\n", "!exit reaches the others")
check(printed()[-1] == "client dana disconnected", "disconnected line")

# SO_LINGER with 0 seconds closes with RST, like a crash
amit.setsockopt(socket.SOL_SOCKET, socket.SO_LINGER, struct.pack("ii", 1, 0))
amit.close()
time.sleep(0.1)
check(printed()[-1] == "client amit disconnected", "sudden disconnection")

stuck = connect(b"stuck\n")          # never reads
chunk = (b"x" * 4000 + b"\n") * 250
ben.settimeout(10)
for _ in range(30):
    ben.sendall(chunk)
    left = 250 * 4006
    while left > 0:
        left -= len(ben.recv(min(left, 1 << 20)))
check("client stuck disconnected" in printed(), "client that stops reading is dropped")

many = [connect(b"u%d\n" % i) for i in range(50)]
ben.sendall(b"hi\n")
check(all(got(c, 0.05).endswith(b"ben: hi\n") for c in many), "50 more clients")
check(server.poll() is None, "server is still running")
server.kill()
print("all tests passed")
