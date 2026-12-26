from pathlib import Path
import re, unicodedata, json
from bs4 import BeautifulSoup
import pyarrow.parquet as pq


def clean(s):
    s = s.translate(str.maketrans("“”‘’—–", "\"\"''--"))
    return " ".join(
        unicodedata.normalize("NFKD", s).encode("ascii", "ignore").decode().split()
    )


def add(tag, title, url, text):
    text = clean(text)
    if len(text) < 65:
        return
    spans = re.findall(r".{1,179}(?: |$)", text[:1500])
    items.append(dict(tag=tag, title=clean(title), url=url, spans=spans))


items = []
for tag, folder, pre in [
    ("Wikisource", "ws", "https://en.wikisource.org/wiki/"),
    ("Wikiquote", "wq", "https://en.wikiquote.org/wiki/"),
    ("InfraWiki", "iw", "https://www.infrawiki.us/wiki/"),
]:
    for path in sorted(Path("corpus", folder).glob("*")):
        if not path.is_file():
            continue
        a = BeautifulSoup(path.read_bytes(), "lxml")
        b = a.select(".mw-parser-output")
        if not b:
            continue
        b = max(b, key=lambda e: len(e.get_text()))
        for j in b.select(
            "table,style,script,sup,.reference,.mw-editsection,.navbox,.noprint,.licenseContainer,.sister-wikipedia,.thumb,.toc,.ws-noexport"
        ):
            j.decompose()
        title = path.name.replace("+", "/")
        url = pre + title
        pars = [s.get_text(" ", strip=True) for s in b.select("p")]
        pars = [
            x
            for x in pars
            if len(x) > 68
            and not re.search(
                "published before January|public domain|Creative Commons|Wikimedia|This work was|^Copyright|This article|This page",
                x,
                re.I,
            )
        ]
        if folder == "wq":
            pars = pars[:1]
            for li in b.select("ul > li"):
                if not li.find("ul", recursive=False):
                    continue
                note = li.find("ul", recursive=False).get_text(" ", strip=True)
                if not re.search(r"\b1[5-8]\d\d\b", note) or re.search(
                    "song|lyrics|music|hymn|poem|verse|ballad|translat", note, re.I
                ):
                    continue
                s = " ".join(
                    k.get_text(" ", strip=True) if hasattr(k, "get_text") else str(k)
                    for k in li.children
                    if k.name != "ul"
                )
                if 80 < len(s) < 450:
                    pars.append(s)
                if len(pars) > 5:
                    break
        if folder == "ws" and len(" ".join(pars)) < 800:
            continue
        add(tag, title.replace("_", " "), url, " ".join(pars))
wanted = "April|Ireland|Dublin|Computer|Central processing unit|History of computing|Solar System|Astronomy|Earth|Mars|Ocean|Language|Mathematics|Science|Geography|Book|English language|Printing press|European Union|Democracy|Industry|Steam engine|London|Economics|Philosophy|Literature|World War I|French Revolution|Education|Physics|Gravity|Geology|Logic|Water|Planet".split(
    "|"
)
for part in pq.ParquetFile("cddev/simple.parquet").iter_batches(batch_size=8192):
    for row in part.to_pylist():
        if row["title"] in wanted:
            add("Simple Wikipedia", row["title"], row["url"], row["text"])
for tag in ["Wikisource", "Wikiquote", "InfraWiki", "Simple Wikipedia"]:
    entries = [u for u in items if u["tag"] == tag][:24]
    for i, u in enumerate(entries):
        u["split"] = "test" if i % 5 == 1 else "train"
        print(tag, u["title"], u["spans"][0][:48])
json.dump([u for u in items if "split" in u], open("corpus/data.json", "w"))
