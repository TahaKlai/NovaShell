"""Record a real PTY session using a disposable directory and synthetic input."""
import os
from pathlib import Path
import pty
import select
import tempfile
import time

shell = Path("novash").resolve()
with tempfile.TemporaryDirectory() as tmp:
    work = Path(tmp, "orbit")
    work.mkdir()
    pid, fd = pty.fork()
    if not pid:
        os.chdir(work)
        os.environ["TERM"] = "xterm-256color"
        os.environ.pop("NO_COLOR", None)
        os.execv(shell, [str(shell)])
    try:
        for line in ["printf 'hello world' | tr a-z A-Z > output.txt",
                     "cat <output.txt && echo", "export STAR='red giant'",
                     "printf '<%s>\\n' \"$STAR\"", "false", "printf 'status %s\\n' $?",
                     "exit"]:
            buf = b""
            while not buf.endswith(b"\033[0m "):
                assert select.select([fd], [], [], 4)[0], buf
                buf += os.read(fd, 4096)
            print(buf.decode().replace("\r", ""), end="")
            os.write(fd, line.encode()+b"\n")
        assert select.select([fd], [], [], 4)[0]
        print(os.read(fd, 4096).decode().replace("\r", ""), end="")
        end = time.monotonic()+4
        while time.monotonic()<end:
            child, status = os.waitpid(pid, os.WNOHANG)
            if child:
                pid = None
                assert status == 0
                break
            time.sleep(.01)
        assert pid is None
    finally:
        os.close(fd)
        if pid:
            os.kill(pid, 9)
            os.waitpid(pid, 0)
