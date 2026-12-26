import os, subprocess, pathlib, gzip
from pathlib import Path

os.environ["ASAN_OPTIONS"] = "detect_leaks=0:halt_on_error=1"
os.environ["UBSAN_OPTIONS"] = "halt_on_error=1"


def run(q, expected, cmd="../checkcd"):
    r = subprocess.run(
        [cmd], cwd="checks", input=q + "\n/quit\n", capture_output=True, text=True
    )
    assert not r.returncode and not r.stderr, (r.returncode, r.stderr[:700])
    for word in expected:
        assert word in r.stdout, (word, r.stdout[:1500])
    print("OK", q.splitlines()[0], flush=True)


run(
    "What is the capital of Ireland?\n/local Central processing unit\n/free",
    ["Dublin", "Central processing unit", "released"],
)
run(
    "/local Pentiu\n/pick 1\n/book\n/find Irene Adler\n/summary",
    ["Irene Adler", "RANKED TEXT"],
)
run(
    "/calc (3+5)*4\n1/0\n/note The spare key is in the blue drawer.\n/bench\n/raw Holmes",
    ["= 32", "division", "Stored", "512 greedy", "invented continuation"],
)
run(
    "Where is the spare key?\nWhere is the spare key on Neptune?\n/load START.TXT\n/summary\n/more\n/shelf 1",
    ["blue drawer", "Insufficient evidence", "Loaded", "Alice"],
)


def page(body, code=200):
    b = gzip.compress(body)
    Path("checks/fixture").write_bytes(
        (
            "HTTP/1.1 %s OK\r\nContent-Encoding: gzip\r\nTransfer-Encoding: chunked\r\n\r\n%x\r\n"
            % (code, len(b))
        ).encode()
        + b
        + b"\r\n0\r\n\r\n"
    )


page(Path("wiki").read_bytes())
run("/wiki Jupiter\n/find planet", ["Jupiter_%28god%29", "fifth planet"])
page(Path("cddev/exa").read_bytes())
run("/research Pentium 4", ["https://en.wikipedia.org/wiki/Pentium_4", "EXCERPT"])
page(b"<script>evil()</script><p>Alice &amp; Bob</p>")
run("/open https://example.org/", ["Alice & Bob"])
page(b"<title>Just a moment</title>")
run("/open https://example.org/", ["Access challenge"])
page(b"no", 403)
run("/open https://example.org/", ["HTTP 403"])
run(
    "/write Once upon a time\n/model 135\n/ask What is the capital of France?\n/free",
    ["15M", "Paris", "released"],
)
run(
    "/model 360\n/ask Explain what a CPU does in one short sentence.\n/model nano",
    ["360M", "CPU", "Nano"],
    "../testcd",
)
