# aixt

**Local AI for OpenXTalk / the xTalk family: language models and speech recognition that run on
this computer, with no service, no account and nothing sent anywhere.**

aixt binds [llama.cpp](https://github.com/ggml-org/llama.cpp) and
[whisper.cpp](https://github.com/ggml-org/whisper.cpp) (both MIT), the C/C++ engines most local
AI tools are built on, behind the family's flat C shim and a thin LCB layer:

```
llama.cpp b12868 + whisper.cpp 1.9.6 (pinned to commits, static, one ggml)
   |- C++ shim   src/aix_shim.cpp  ->  aixt.{so,dll,dylib}          (ABI: aix_*, v1)
        |- LCB binding  src/aixt.lcb     (org.openxtalk.library.aixt; public ai*)
```

A model is a file the stack points at; none ships with the library. Writing an answer and
transcribing a recording run on a thread of the shim's own, and a stack follows them from a
timer, so the window stays alive while the words come.

## What it can do

- **Answer and write.** Load any GGUF language model (Llama, Qwen, Phi, Gemma, Mistral and
  the rest of Hugging Face's GGUF shelf) and ask it a question with `aiAnswer`, or hold a
  conversation with `aiChat` and show the answer as it is written. The model's own chat
  template is used; a JSON-like shape can be forced with a GBNF grammar; the same seed writes
  the same words.
- **Search by meaning.** `aiEmbed` turns a text into numbers and `aiSimilarity` says how alike
  two are, so "invoice overdue" finds "payment is late".
- **Hear.** Load a whisper.cpp speech model and `aiTranscribe` a WAV, MP3 or FLAC recording, in
  about a hundred languages or translated into English, with the time of every part.
- **The family's rules.** Nothing ever calls script from the shim's threads (rule 1): a job is
  polled. Every export runs inside a firewall that turns a C++ exception into a refused call
  (rule 2). No call throws on a bad file or argument: a refused one returns 0, false or empty,
  and `aiLastError()` says why.

## Quick taste

```livecodescript
local sModel, sJob

on openStack
   put aiModelLoad(specialFolderPath("documents") & "/qwen2.5-1.5b-instruct-q4_k_m.gguf", 0, 0) into sModel
   if sModel is 0 then answer aiLastError()
end openStack

on summarise
   local tOptions
   put 120 into tOptions["maxTokens"]
   put aiAnswer(sModel, "Summarise in one sentence:" & return & field "notes", tOptions) into field "summary"
end summarise

on askAndWatch
   local tMessages
   put "user" into tMessages[1]["role"]
   put field "question" into tMessages[1]["content"]
   put empty into field "answer"
   put aiChat(sModel, tMessages, empty) into sJob
   send "showAnswer" to me in 50 milliseconds
end askAndWatch

on showAnswer
   put aiJobTake(sJob) after field "answer"
   if aiJobState(sJob) is "running" then
      send "showAnswer" to me in 50 milliseconds
   else
      put aiJobTake(sJob) after field "answer"
      get aiJobFree(sJob)
   end if
end showAnswer
```

[docs/getting-started.md](docs/getting-started.md) carries on from there: which models to
fetch, search by meaning, speech, the options and the limits.

## Status

Joined the suite on 2026-11-30. What has run, and where:

- **Natively**, on x86_64 Linux: the smoke test (`tests/smoke_test.c`) calls every export over a
  test model the repository makes from nothing (`tools/build-test-model.py`: a two-layer llama
  network with random weights, 172 KB) and whisper.cpp's own test model and recording, and
  makes every refusal; a second test (`tests/fuzz_test.c`) makes random calls in random order,
  frees models under running jobs and loads damaged model files and noise as recordings. Both
  are clean under ASan/UBSan (the fuzz test over 150 seeds, 185,925 checks). The fuzz test found three faults,
  each fixed with a check that fails without the fix: a zero byte in an answer, a chat template
  that wrote nothing, and a damaged vocabulary that reached an assert in llama.cpp's loader
  and ended the process.
- **On an engine**, the same day: `tests/engine-selftest.lc` ran on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT, x86_64) over a locally built library: 70 checks, none
  failed. It loaded the module, followed jobs from script the way a stack does, carried
  options and conversations as script arrays and text beyond ASCII both ways, embedded and
  compared, transcribed and cancelled, and called every public handler once.
- **Real models**, 2026-12-01: the smoke test's REAL section ran in the native lane on
  x86_64 Linux (run 46569035259), over the files it now pins. Karpathy's stories15M wrote an
  English story at about 650 tokens a second; bge-small-en put "The cat sat on the mat."
  nearer "A kitten was lying on a rug." (0.73) than "Quarterly revenue rose five percent."
  (0.39); and whisper's tiny.en model heard whisper.cpp's sample as "And so my fellow
  Americans ask not what your country can do for you / ask what you can do for your
  country", each line with its times. The smoke test: 199 checks, none failed.
- **Its committed libraries**, 2026-12-01: the suite's release-binaries dispatch (run
  46571526482) built the four, `x86_64-linux`, `arm64-linux`, `x86_64-win32` and
  `universal-mac` (its two slices built one at a time and joined), ran the smoke test on each
  (the mac x86_64 slice under Rosetta) and committed them under `src/code/`. The same day the
  engine self-test passed over the committed `x86_64-linux` library on OXT-Beyond's headless
  Linux server engine (9.7.1-OXT): 70 checks, none failed.
- **As people install it**: the package from the suite's extensions site
  (`v2026.12.26.7`) passed `tests/engine-selftest.lc` on OXT-Beyond 0.2.8's server engines
  for Windows, Linux (x86_64 and ARM) and macOS (Apple silicon, and as an Intel program),
  2026-12-26: 60 checks on each, none failed, the speech checks left out, as there is no
  speech model there (the suite's run 52027642081). On 2026-12-27 OXT-Beyond 0.2.10's IDE
  on Windows, macOS and Linux (x86_64 and ARM) installed it, and it loaded, answered one
  call and was there again after a restart (run 52034978284). The suite repeats both after
  every release.
- **Not yet:** no real model has been used through an engine, nothing has been transcribed
  on an engine but 64-bit Linux's, and no IDE has made more than that one call: there it is
  verified statically; needs an OXT pass.

## Building and testing

```sh
cmake -S . -B build -DAIXT_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release && cmake --build build -j && (cd build && ctest)
cmake -S . -B build-asan -DAIXT_BUILD_TESTS=ON -DAIXT_SANITIZE=address && cmake --build build-asan -j && (cd build-asan && ctest)
bash tools/run-gates.sh
```

A C++17 compiler, CMake 3.22 and git are all it needs; llama.cpp and whisper.cpp are fetched at
configure time and checked against their pinned commits. [docs/building.md](docs/building.md)
has the details.

## Documentation

- [docs/getting-started.md](docs/getting-started.md) - models, answers, jobs, search by meaning,
  speech, the options, the limits.
- [docs/api-reference.md](docs/api-reference.md) - every `ai*` handler, generated from the
  binding's doc blocks.
- [docs/building.md](docs/building.md) - builds, sanitizers, the tests, the gates.
- [CLAUDE.md](CLAUDE.md) - rules and gotchas for anyone changing this member.

## License

MIT (see [LICENSE](LICENSE)). llama.cpp, ggml and whisper.cpp are under the MIT License, and the
miniaudio decoder compiled in is under MIT No Attribution; every text is in the same file. A
MODEL carries its own licence, which is the stack author's to honour.

<!-- ==== SUITE RELATIONSHIP BEGIN (generated by tools/sync-member-readmes.py in the xTalk suite from tools/member-registry.py and the carried-copy registries; do not edit inside the markers) ==== -->

## Relationship to the xTalk suite

aixt is developed in the **xTalk suite** monorepo at https://github.com/SethMorrowSoftware/xtalk-suite, as its
`aixt/` member, and PUBLISHED from there into this repository,
https://github.com/SethMorrowSoftware/aixt: once a change lands on the suite's `main` and
the suite's gates pass, the suite's `tools/publish-members.py` replays it
here as a commit carrying a `Suite-Commit:` trailer that names the suite
commit it came from. The suite is the source of truth; this repository is
its published copy, one commit for each change to `aixt/` that landed on
the suite's `main`.

**Contributing.** Please open issues and pull requests at the suite. A pull
request opened here is not lost - the suite brings it home with
`python3 tools/publish-members.py port aixt --ref pull/<n>/head`, keeping its
author - but a commit made here directly holds up the next publish until
it has been ported, because publishing never overwrites work it did not
write. The suite's `docs/MEMBER-REPO-SPLIT.md` is the whole workflow.

**Suite-level paths cited from here.** This member's `CLAUDE.md` and
`docs/` cite files that live at the suite root, not in this tree:
`docs/OXT-ENGINE-NOTES.md` (engine behaviour, the authoritative list),
`docs/OXT-PASS-RUNBOOK.md`, `tools/build-all.sh`,
`tests/suite-selftest.livecodescript` and the suite-level `docs/`
index. Read them at `https://github.com/SethMorrowSoftware/xtalk-suite/blob/main/<path>`. A path of the
form `../<member>/...` names a sibling member of the suite; each has its
own repository, listed in `tools/member-registry.py` there.

**Sibling members this member's gates need beside it.** None: `bash
tools/run-gates.sh` (this member's own gate list, the one CI runs)
needs nothing but this checkout and Python 3.

**Carried copies inside this member, and where their masters are.**
Every runnable stack here is one paste-and-run file, so it carries what
it needs verbatim between marker lines. The masters, and the drift gates
that hold every copy byte-identical to them, live in the suite and do
not travel with this member; refresh a copy from the suite (the marker
lines name the master) rather than editing inside the markers.

- `tools/check-livecodescript.py`, `tools/check-shim-coverage.py`, `tools/test-shim-coverage.py`: byte-identical copies of the family's unified tooling, held identical across members by the suite's `tools/check-checker-drift.py` and fixture-tested there by `tools/test-checker.py`.

**What this repository cannot check on its own.** The suite-wide gates -
cross-library name disjointness (`tools/check-cross-library-names.py`),
the carried-copy drift gates above, embed freshness, the cross-member
handler-call and typed-boundary checks (`tools/check-handler-calls.py`,
`tools/check-lcb-call-types.py`), the timer-pin closure, and the suite
paste's coverage ratchet (`tools/check-suite-coverage.py`) - run only in
the suite. `tools/run-gates.sh` here is this member's own list, and the
suite's `tools/build-all.sh` runs that same script, so the two cannot
disagree about what this member's gates are.

<!-- ==== SUITE RELATIONSHIP END ==== -->
