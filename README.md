# Sebala CD

A local reader and small language model runtime for 32-bit Windows XP. Sebala opens in an 80 × 25 console and runs from a data CD. The main target is a Dell Dimension 8200 with a 2 GHz Pentium 4 and 256 MiB of RAM.

[Download the CD image](https://github.com/pauljof/sebala/releases/download/v2.1/Sebala_CD_21.iso) · [User guide](disc/START.TXT) · [Build from source](BUILD.md)

## First run

Burn the ISO as a disc image or extract its contents into one folder. Open **SEBALA.EXE** from Windows. The CD is not bootable. If the console layout looks wrong, run `SEBALA.EXE --plain` from the same directory.

Try these commands in order.

```text
/local Central processing unit
/find instructions
/ask Explain what a CPU does in one sentence.
/bench
/free
```

The first two commands look up passages from the offline Simple English Wikipedia snapshot dated 1 November 2023. The third generates a new answer independently. Use the reader to check claims and quotations. The models can invent details.

## Memory and model selection

Close other programs on a 256 MiB machine and leave at least 300 MiB free on the Windows temporary drive. The runtime can use a temporary file when RAM is tight. Copying all 19 files to a hard disk can shorten startup.

| Command | Model | Use |
| --- | --- | --- |
| `/model 135` | SmolLM2 135M Instruct | Start here for short questions |
| `/model study` | 135M with a rank-16 adapter | Experiment with reference prose |
| `/model 360` | SmolLM2 360M Instruct | Larger model, heavy paging on 256 MiB |
| `/write` | TinyStories 15M | Short fiction |
| `/raw` | Sebala Nano | Small text completions |

The three larger models use four-bit block quantisation followed by lossless compression. The instruction models have a 256-token context. The [study evaluation](disc/STUDY.TXT) measures next-token prediction on a small sample. It does not measure factual accuracy.

## Files and network access

Notes are stored in `%APPDATA%\Sebala\MIND.SAV` as plain text. The offline reader and inference engine work without a connection. Optional search and page commands send requests to external services. Support for those services may change.

The [source manifest](disc/SOURCES.TXT), [page list](disc/PAGES.TXT) and [third-party notices](disc/LEGAL.TXT) describe the included datasets, models and libraries. Large model and article files live in the release ISO. See [BUILD.md](BUILD.md) for regeneration steps.

## Testing

The 32-bit executable was cross-compiled for Windows 5.1 and SSE2. Engine and parser tests ran on Linux. Native XP console behaviour, live networking and performance on the Dimension 8200 remain unverified.
