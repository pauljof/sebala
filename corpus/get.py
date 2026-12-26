import os, subprocess, time, concurrent.futures
from pathlib import Path

os.chdir(Path(__file__).parent)
sites = {
    "ws": (
        "https://en.wikisource.org/wiki/",
        [
            "Gettysburg_Address",
            "United_States_Declaration_of_Independence",
            "Magna_Carta",
            "The_Federalist_Papers/No._10",
            "The_Federalist_Papers/No._51",
            "Common_Sense_(Paine)",
            "The_Time_Machine_(Wells)/Chapter_I",
            "The_Adventures_of_Sherlock_Holmes/A_Scandal_in_Bohemia",
            "Pride_and_Prejudice/Chapter_1",
            "A_Modest_Proposal",
            "On_Liberty/Chapter_1",
            "The_Wealth_of_Nations/Book_I/Chapter_1",
            "The_Origin_of_Species/Introduction",
            "The_Descent_of_Man_(Darwin)/Introduction",
            "The_Art_of_War_(Sun)/Section_I",
            "The_Constitution_of_the_United_States_of_America",
            "The_Declaration_of_the_Rights_of_Man_and_of_the_Citizen",
            "The_Communist_Manifesto",
            "The_Soul_of_Man_Under_Socialism",
            "The_Rights_of_Man",
            "The_Adventures_of_Tom_Sawyer/Chapter_1",
            "Walden/Economy",
            "The_Prince_(Machiavelli)/Chapter_I",
            "The_Encyclopedia_Americana_(1920)/Ireland",
            "1911_Encyclop%C3%A6dia_Britannica/Ireland",
            "1911_Encyclop%C3%A6dia_Britannica/Telegraph",
            "1911_Encyclop%C3%A6dia_Britannica/Printing",
            "1911_Encyclop%C3%A6dia_Britannica/Steam-engine",
            "1911_Encyclop%C3%A6dia_Britannica/Logic",
            "1911_Encyclop%C3%A6dia_Britannica/Mathematics",
        ],
    ),
    "wq": (
        "https://en.wikiquote.org/wiki/",
        "Abraham_Lincoln John_Stuart_Mill Oscar_Wilde Jane_Austen Charles_Darwin Karl_Marx Friedrich_Engels Frederick_Douglass Benjamin_Franklin Adam_Smith Thomas_Paine Henry_David_Thoreau Mark_Twain Mary_Wollstonecraft John_Locke Thomas_Jefferson George_Washington David_Hume Francis_Bacon Charles_Dickens Jonathan_Swift Arthur_Conan_Doyle Alexander_Hamilton James_Madison Eleanor_Marx William_James James_Connolly John_Ruskin John_Adams Ralph_Waldo_Emerson".split(),
    ),
    "iw": (
        "https://www.infrawiki.us/wiki/",
        "InfraWiki Marxism Marxism-Leninism Karl_Marx Friedrich_Engels Vladimir_Lenin History Socialism Capitalism Communism Philosophy Materialism Dialectical_materialism Historical_materialism Political_economy Class_struggle Labour Trade_union Soviet_Union Great_Patriotic_War Industrial_Revolution Ireland James_Connolly China Wikipedia Multipolarity Imperialism Proletariat Bourgeoisie Labor_theory_of_value".split(),
    ),
}


def fetch(site):
    prefix, names = sites[site]
    Path(site).mkdir(exist_ok=True)
    for name in names:
        dest = Path(site, name.replace("/", "+"))
        if dest.exists():
            continue
        subprocess.run(
            [
                "curl",
                "-Ls",
                "--max-time",
                "15",
                "-A",
                "SebalaCD/2.1 (small offline training sample)",
                prefix + name,
                "-o",
                str(dest),
            ]
        )
        time.sleep(0.35)


if __name__ == "__main__":
    with concurrent.futures.ThreadPoolExecutor(3) as pool:
        list(pool.map(fetch, sites))
