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
