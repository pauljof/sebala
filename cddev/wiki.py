import pyarrow.parquet as pq, os, zlib, gzip, struct, unicodedata, re
from pathlib import Path

os.chdir(Path(__file__).parent)


def ascii(s):
    s = s.translate(str.maketrans("“”‘’—–", "\"\"''--"))
    return b" ".join(unicodedata.normalize("NFKD", s).encode("ascii", "ignore").split())


idx = []
with open("../disc/ARTICLES.DAT", "wb") as f:
    for part in pq.ParquetFile("simple.parquet").iter_batches(batch_size=2048):
        for row in part.to_pylist():
            name = ascii(row["title"]) or ("Article " + row["id"]).encode()
            text = ascii(row["text"]) or name
            data = zlib.compress(text[:740000], 5)
            idx.append(
                (
                    name.lower(),
                    name,
                    struct.pack("<III", f.tell(), len(data), int(row["id"])),
                )
            )
            f.write(data)
raw = b"".join(header + title + b"\0" for _, title, header in sorted(idx))
Path("../disc/TITLES.GZ").write_bytes(gzip.compress(raw, mtime=0))
print(len(idx), len(raw), os.stat("../disc/ARTICLES.DAT").st_size)
