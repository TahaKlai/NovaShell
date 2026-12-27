import subprocess
import tempfile
from pathlib import Path

shell = Path("./novash").resolve()
with tempfile.TemporaryDirectory() as tmp:
    def check(script, out="", code=0, err=""):
        r = subprocess.run([shell], cwd=tmp, input=script, capture_output=True,
                           text=True, timeout=6)
        assert (r.stdout, r.returncode) == (out, code) and err in r.stderr, r

    Path(tmp, "sub").mkdir()
    check("  \ncd sub\npwd\nmissing_nova_cmd\nprintf ok", tmp+"/sub\nok", err="missing_nova_cmd")
    check("printf '<%s>' 'a b' \"\" c\\ d", "<a b><><c d>")
    check("echo 'oops", code=2, err="quote")
    check("false\nexit", code=1)
    check("exit 42\npwd", code=42)

    check("seq 200000|cat|wc -l", "200000\n")
    check("yes|head -n 1", "y\n")
    check("printf 'hello world'|tr a-z A-Z>out\nprintf '|'>>out\ncat<out", "HELLO WORLD|")
    check("missing_nova_cmd 2>err\ncat err|wc -l", "1\n")
    check("pwd>file\npwd>bad/f\npwd", tmp+"\n", err="bad/f")
    for bad in ("|pwd", "cat|", "echo >", "pwd >> <x"):
        check(bad, code=2, err="syntax")
    check("ls /proc/self/fd|wc -l\n"+"pwd>file\nprintf a|cat>file\n"*60+"ls /proc/self/fd|wc -l", "4\n4\n")

    check("export X='a b' && printf '<%s>' $X \"$X\" '$X' \\$X\nunset X && printf '<%s>' $X", "<a b><a b><$X><$X><>")
    check("false && pwd>skip || printf $?\ntrue || false && printf $?", "10")
    assert not Path(tmp, "skip").exists()
    check("missing_nova_cmd || printf $?", "127")
    check("export 1BAD=x", code=2, err="invalid")
    check("false|true\ntrue|false", code=1)

    check("exit invalid\nprintf $?", "2", err="integer")
    check("history", "History disabled. Start with --history to enable.\n")
    check("printf a&&printf b||printf c", "ab")
    check("cat <absent\npwd", tmp+"\n", err="absent")
