import os
import pty
import select
import tempfile
import time

shell = os.path.abspath("novash")
with tempfile.TemporaryDirectory() as tmp:
    pid, fd = pty.fork()
    if not pid:
        os.chdir(tmp)
        os.environ["NO_COLOR"]="1"
        os.execv(shell, [shell, "--history"])

    def send(data):
        os.write(fd, data)

    def expect(marker=b" > "):
        buf = b""
        end = time.monotonic()+5
        while marker not in buf:
            assert select.select([fd], [], [], max(0, end-time.monotonic()))[0], buf
            buf += os.read(fd, 4096)
        return buf

    def control(key):
        end = time.monotonic()+3
        while os.tcgetpgrp(fd) == pid:
            assert time.monotonic() < end
            time.sleep(.01)
        send(key)

    try:
        expect()
        send(b"sleep 30|cat\n")
        control(b"\x1a")
        assert b"Stopped" in expect()
        send(b"bg %1\n")
        assert b"Running" in expect()
        send(b"jobs\n")
        assert b"Running" in expect()
        send(b"fg\n")
        control(b"\x03")
        expect()
        send(b"printf $?\n")
        assert b"130" in expect()
        send(b"sleep 0.1 &\n")
        assert b"Running" in expect()
        time.sleep(.35)
        assert not open(f"/proc/{pid}/task/{pid}/children").read().strip()
        send(b"history\n")
        assert b"  1  sleep 30|cat" in expect()
        send(b"cat &\n")
        expect()
        for _ in range(15):
            send(b"jobs\n")
            if b"Stopped" in expect():
                break
            time.sleep(.02)
        else:
            raise AssertionError("background terminal read did not stop")
        send(b"fg\n")
        control(b"\x03")
        expect()
        send(b"junk\x03")
        expect()
        send(b"\x04")
        end = time.monotonic()+4
        while True:
            child, st = os.waitpid(pid, os.WNOHANG)
            if child:
                pid = None
                assert os.waitstatus_to_exitcode(st) == 130, st
                break
            assert time.monotonic() < end
            time.sleep(.02)
    finally:
        os.close(fd)
        if pid:
            os.kill(pid, 9)
            os.waitpid(pid, 0)
