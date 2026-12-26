from pathlib import Path
import pycdlib, hashlib, io, tempfile

base = Path("disc")


def sha(f):
    return hashlib.file_digest(f, "sha256").hexdigest()


files = sorted(base.iterdir())
assert len(files) == 19, len(files)
assert all(f.suffix not in [".SAV", ".tmp"] for f in files)
iso = pycdlib.PyCdlib()
iso.new(interchange_level=1, vol_ident="SEBALA_21", joliet=3)
for p in files:
    iso.add_file(str(p), iso_path="/" + p.name + ";1", joliet_path="/" + p.name)
fn = "Sebala_CD_21.iso"
iso.write(fn)
iso.close()
iso = pycdlib.PyCdlib()
iso.open(fn)
for p in files:
    with tempfile.TemporaryFile() as out:
        iso.get_file_from_iso_fp(out, iso_path="/" + p.name + ";1")
        out.seek(0)
        assert sha(out) == sha(p.open("rb"))
        assert iso.get_record(joliet_path="/" + p.name).data_length == p.stat().st_size
iso.close()
print(len(files), "files verified", Path(fn).stat().st_size, sha(open(fn, "rb")))
