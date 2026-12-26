# Sebala CD 2.1 build notes

This is optional development material. The ISO already contains everything the XP application needs. See disc/START.TXT for the user guide and disc/SOURCES.TXT and LEGAL.TXT for upstream notices.

## Build the executable

Use a modern Linux system with make, GCC, i686 MinGW-w64 GCC POSIX and binutils, Windows static zlib, and Linux zlib development files. The env file prepends local tool paths but will use system binaries if absent. Adjust CC if necessary.

```sh
source ./env
tar xf bear.tgz
make -C bearssl-0.6 -j4 CC="$CC" AR=i686-w64-mingw32-ar CFLAGS="-Os -march=i686 -ffunction-sections -fdata-sections -DBR_USE_WIN32_RAND=1" build/libbearssl.a
bash buildcd
```

For testing on Linux compile with gcc -O2 core.c -lz -lm -o testcd. Run from a writable scratch directory with copies of the disc data. The Linux backend is a harness. It reads a file named fixture containing an HTTP response for network tests and stores notes in the working directory. Only the Windows build uses real network requests and APPDATA.

## Create the data CD

Use the five data files SMOL.S4, LARGE.S4, TALES.S4, ARTICLES.DAT and TITLES.GZ from the released ISO in disc/ or regenerate them with Python 3, numpy, pyarrow and the inputs below. Original upstream checkpoints and the full source wiki dataset are excluded to keep this kit compact.

- cddev/model.safetensors and cddev/tokenizer.json from HuggingFaceTB/SmolLM2-135M-Instruct
- cddev/large/model.safetensors from HuggingFaceTB/SmolLM2-360M-Instruct, with the same vocabulary
- cddev/stories15M.bin from karpathy/tinyllamas and cddev/tokenizer.bin from karpathy/llama2.c
- cddev/simple.parquet from wikimedia/wikipedia, 20231101.simple/train-00000-of-00001.parquet

Run python cddev/pack.py, python cddev/large.py and python cddev/wiki.py to regenerate. The model shapes, vocabulary and article count are specific to those inputs. The supplied Nano weights are the original custom build. The larger models are separately converted open weights.

Install pycdlib. Run python cddev/iso.py. It checks all 19 files after writing. The release ISO uses ISO 9660 and Joliet.

## Tests

cddev/test.py uses a writable checks/ folder with copies of the disc contents. Build testcd as above and checkcd using gcc -O1 -g -fsanitize=address,undefined core.c -lz -lm -o checkcd. Supply a Wikipedia Jupiter search JSON response in wiki and an Exa MCP web_search_exa result for Pentium 4 in cddev/exa. The test script replaces checks/fixture and writes test notes. Never point it at personal notes.

Engine and parser tests ran on Linux, with 360M tested without instrumentation. Native Windows console, XP TLS, disk-backed model loading, drive performance and physical CD burning have not been tested on the target PC.

## Study adapter

The exact trained output is disc/STUDY.BIN. It is included so rebuilding does not require the training downloads. No raw additional wiki excerpts are bundled here. To experiment with fresh text use Python with PyTorch CPU, NumPy, BeautifulSoup4, lxml and pyarrow. Run from the project root using these steps after preparing SMOL.S4 and cddev/simple.parquet.

1. Run python corpus/get.py to retrieve the listed public articles if permitted by current site terms and robots policies. Network availability and revisions can change.
2. Run python corpus/extract.py. This produces corpus/data.json. The original run used the subset of retrieved pages listed in disc/PAGES.TXT. For the same split, filter the JSON by exact page URL, copy the training/validation assignments in that file to split as train/test, and order by the manifest. No source dumps are needed for running the released CD.
3. Back up disc/STUDY.BIN and run python corpus/train.py. This uses the quantised 135M matrices decoded to floats, with the original layers frozen. Exact reproduction is not guaranteed. Update disc/PAGES.TXT, STUDY.TXT and attributions if changing the corpus.
4. For a held-out test compile score.c with gcc -O3 -lz -lm (libraries after the source). Run from disc with one ASCII passage per line on stdin. The score is mean negative log likelihood over up to 37 token transitions per line. The final test used the first 220 ASCII characters of the additional pages listed in corpus/review with source labels. score.c uses the deployed SSE2 implementation for both passes.

The application and adapter are for the existing CD data layout. To install on a hard disk, copy the whole disc directory. Do not mix the files with earlier floppy builds.
