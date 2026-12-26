import os, subprocess
from pathlib import Path

os.environ["ASAN_OPTIONS"] = "detect_leaks=0:halt_on_error=1"
os.environ["UBSAN_OPTIONS"] = "halt_on_error=1"
q = "/sources Marx\n/sources Mill\n/visit 5000\n/model study\n/ask What is the capital of Ireland?\n/model 135\n/ask What is the capital of Ireland?\n/study What is the capital of Ireland?\n/model\n/quit\n"
r = subprocess.run(
    ["../checkstudy"], cwd="checks", input=q, text=True, capture_output=True
)
print(r.stdout, r.stderr)
assert r.returncode == 0 and not r.stderr
for s in ["Study 135M", "InfraWiki", "John Stuart Mill", "Smol 135M Q4", "No match"]:
    assert s in r.stdout
assert r.stdout.count("STUDY  /") == 2
