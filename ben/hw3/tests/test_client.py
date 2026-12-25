# test_client.py - checks for hw3client with hw3server. Not part of the submission.
import os, socket, subprocess, sys, tempfile, time

SRC = os.path.join(os.path.dirname(os.path.abspath(__file__)), "../src/")
s = socket.socket()
s.bind(("127.0.0.1", 0))
PORT = str(s.getsockname()[1])
s.close()
log = tempfile.TemporaryFile()
server = subprocess.Popen([SRC + "hw3server", PORT], stdout=log)
time.sleep(0.3)

def check(ok, what):
    print("OK  :" if ok else "FAIL:", what)
    if not ok:
        server.kill()
        sys.exit(1)

class Client:
    def __init__(self, name, addr="127.0.0.1", stdin=subprocess.PIPE):
        self.out = tempfile.TemporaryFile()
        self.seen = 0
        self.p = subprocess.Popen([SRC + "hw3client", addr, PORT, name], stdin=stdin,
                                  stdout=self.out, stderr=subprocess.STDOUT)
        time.sleep(0.2)

    def type(self, text):
        self.p.stdin.write(text)
        self.p.stdin.flush()
        time.sleep(0.2)

    def new(self):          # what was displayed since the last call
        self.out.seek(self.seen)
        data = self.out.read()
        self.seen += len(data)
        return data

ben, amit, dana = Client("ben"), Client("amit", "localhost"), Client("dana")
ben.type(b"hello\n")
check([c.new() for c in (ben, amit, dana)] == [b"ben: hello\n"] * 3, "normal message")
ben.type(b"@amit psst\n")
check([c.new() for c in (ben, amit, dana)] == [b"", b"ben: @amit psst\n", b""], "whisper")

amit.type(b"half a ")
ben.type(b"news\n")
check(amit.new() == b"ben: news\n", "message is displayed in the middle of typing")
amit.type(b"line\nand another\n")
check(dana.new() == b"ben: news\namit: half a line\namit: and another\n", "the typed line is sent whole")
ben.new()

dana.type(b"!exit\nnot sent\n")
check(dana.p.wait(3) == 0 and dana.new() == b"dana: !exit\nclient exiting\n", "!exit")
check(ben.new() == b"dana: !exit\n", "!exit is sent to the others, nothing after it")

twin = Client("ben")
check(twin.p.wait(3) == 1 and twin.new().startswith(b"server: name already in use\n"), "duplicate name")

amit.p.stdin.close()
check(amit.p.wait(3) == 0, "Ctrl+D")

big = tempfile.TemporaryFile()
big.write(b"".join(b"line %d\n" % i for i in range(300000)) + b"!exit\n")
big.seek(0)
pipe = Client("big", stdin=big)
code = pipe.p.wait(60)
text = pipe.new()
check(code == 0 and text.count(b"big: line ") == 300000 and text.endswith(b"big: !exit\nclient exiting\n"),
      "300000 lines at once, nothing is lost")

server.kill()
check(ben.p.wait(3) == 1 and ben.new().endswith(b"connection closed by the server\n"), "server stopped")
late = Client("late")
check(late.p.wait(3) == 1 and b"refused" in late.new(), "no server to connect to")
print("all tests passed")
