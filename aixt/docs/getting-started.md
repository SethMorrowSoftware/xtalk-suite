# Getting started with aixt

aixt runs AI models on the computer the stack runs on. Nothing is sent to a service, no account
or key is needed, and it works with no network. What it needs is a model FILE, which the stack
points at: none ships with the library, because a useful one is hundreds of megabytes.

## The models to fetch

Language models are GGUF files. Hugging Face has a GGUF version of nearly every open model;
pick a quantised one (Q4_K_M is a good balance of size and quality). For a start:

| For | A model | About |
|---|---|---|
| Answers, summaries, rewriting, on any laptop | Qwen2.5 1.5B Instruct, Q4_K_M | 1 GB |
| Better answers, on a recent computer | Llama 3.2 3B Instruct or Phi-3.5 mini, Q4_K_M | 2 to 2.4 GB |
| Search by meaning | nomic-embed-text v1.5 or bge-small-en v1.5 | 70 to 140 MB |
| Speech to text, English | whisper.cpp's ggml-base.en.bin | 142 MB |
| Speech to text, any language | whisper.cpp's ggml-base.bin or ggml-small.bin | 142 to 466 MB |

Every model has its own licence (most of these allow business use; Llama's has conditions).
Reading it is the stack author's job, as it is for a font or a picture.

A model takes about as much memory as its file. Load it once, when the stack opens, and keep
the handle.

## One question, one answer

```livecodescript
local sModel

on openStack
   put aiModelLoad(specialFolderPath("documents") & "/qwen2.5-1.5b-instruct-q4_k_m.gguf", 0, 0) into sModel
   if sModel is 0 then answer "The model did not load:" && aiLastError()
end openStack

on mouseUp
   local tOptions
   put 150 into tOptions["maxTokens"]
   put 0.3 into tOptions["temperature"]
   put aiAnswer(sModel, "Write a polite two-line reply to this email:" & return & field "email", tOptions) into field "reply"
end mouseUp

on closeStack
   get aiFreeAll()
end closeStack
```

`aiModelLoad` takes the file, the context (how many tokens of prompt and answer the model can
hold at once; 0 for 4096) and the threads (0 to choose for this computer). `aiAnswer` WAITS:
the stack does nothing else until the answer is written. For a short answer that is a second
or two; for anything longer, use a job.

## An answer shown as it is written

A job writes on a thread of its own. The stack asks how far it got, from a timer, and the
window stays alive:

```livecodescript
local sModel, sJob, sMessages

on askQuestion pQuestion
   local tN
   put the number of elements of sMessages + 1 into tN
   put "user" into sMessages[tN]["role"]
   put pQuestion into sMessages[tN]["content"]
   put empty into field "answer"
   put aiChat(sModel, sMessages, empty) into sJob
   if sJob is 0 then
      answer aiLastError()
   else
      send "showAnswer" to me in 50 milliseconds
   end if
end askQuestion

on showAnswer
   put aiJobTake(sJob) after field "answer"
   if aiJobState(sJob) is "running" then
      send "showAnswer" to me in 50 milliseconds
      exit showAnswer
   end if
   put aiJobTake(sJob) after field "answer"
   -- keep the answer in the conversation, so the next question follows on
   put "assistant" into sMessages[the number of elements of sMessages + 1]["role"]
   put aiJobText(sJob) into sMessages[the number of elements of sMessages]["content"]
   get aiJobFree(sJob)
end showAnswer
```

A conversation is an array numbered from 1, each element an array with a `role` (`system`,
`user` or `assistant`) and a `content`. A `system` message first sets the tone ("You answer in
one short paragraph."). The model remembers nothing between jobs: the conversation IS its
memory, so send all of it each time, and drop the oldest messages when it grows past the
context.

`aiJobCancel` stops a job within a word (a Stop button), and `aiJobInfo` says why it ended and
how fast it went. Free every job when its text has been taken: a model writes one answer at a
time, and a second job for it is refused while the first runs.

## Options

Every option is a key of an array; leave it out for the default.

| Option | Default | What it does |
|---|---|---|
| `maxTokens` | 512 | the longest answer, in tokens (a token is a few letters) |
| `temperature` | 0.8 | 0 always picks the likeliest word; higher is more varied |
| `topK`, `topP`, `minP` | 40, 0.95, 0.05 | which words are considered at each step |
| `repeatPenalty`, `repeatLastN` | 1.1, 64 | discourage repeating the last words |
| `seed` | random | the same seed, prompt and options write the same answer |
| `stop` | none | texts that end the answer, a line each; the stop text is left out |
| `grammar` | none | a GBNF grammar the answer must follow |

A grammar makes the model answer in a shape a script can read. For a yes or a no:

```livecodescript
put "root ::= " & quote & "yes" & quote & " | " & quote & "no" & quote into tOptions["grammar"]
put aiAnswer(sModel, "Is this email a complaint?" & return & field "email", tOptions) into tVerdict
```

llama.cpp's grammar guide (its `grammars/README.md`) has the full syntax, JSON included.

## Search by meaning

An embedding model turns a text into a list of numbers; texts that mean the same thing get
numbers that point the same way, whatever words they use:

```livecodescript
on indexDocuments
   local tLine
   put empty into sVectors
   repeat for each line tLine in field "documents"
      put aiEmbed(sEmbedModel, tLine) & return after sVectors
   end repeat
end indexDocuments

function bestMatch pQuestion
   local tQuery, tBest, tBestLine, tScore, tN
   put aiEmbed(sEmbedModel, pQuestion) into tQuery
   put -2 into tBest
   repeat with tN = 1 to the number of lines of sVectors
      put aiSimilarity(tQuery, line tN of sVectors) into tScore
      if tScore > tBest then
         put tScore into tBest
         put tN into tBestLine
      end if
   end repeat
   return line tBestLine of field "documents"
end bestMatch
```

`aiSimilarity` is 1 for the same meaning and near 0 for unrelated texts. Compare only numbers
made by the same model, and keep the vectors (in a custom property or a file) rather than
embedding the documents again each time. A model writing an answer cannot embed until its job
ends, so a stack that does both loads an embedding model of its own.

## Speech to text

```livecodescript
local sSpeech, sJob

on openStack
   put aiSpeechLoad(specialFolderPath("documents") & "/ggml-base.en.bin", 0) into sSpeech
end openStack

on transcribe pFile
   local tOptions
   put "en" into tOptions["language"]
   put aiTranscribe(sSpeech, pFile, tOptions) into sJob
   send "showWords" to me in 200 milliseconds
end transcribe

on showWords
   local tLine
   set the itemDelimiter to tab
   repeat for each line tLine in aiJobTake(sJob)
      put item 3 to -1 of tLine & return after field "transcript"   -- after the start and end
   end repeat
   if aiJobState(sJob) is "running" then send "showWords" to me in 200 milliseconds
   else get aiJobFree(sJob)
end showWords
```

Each part of the recording comes as a line of three tab-separated items: its start and its end
in milliseconds, and its words. `aiTranscribeText`
does the whole recording in one call and returns only the words, and WAITS while it does.

A recording is a WAV, MP3 or FLAC file of any rate and any number of channels. Options:
`language` (a code such as `en` or `de`, or `auto` to detect it; `aiSpeechLanguages` lists
them), `translate` (true writes English whatever was spoken) and `prompt` (names and words the
recording is likely to hold, which helps the model spell them). A model whose name ends in
`.en` hears English only.

## When something is refused

No call throws on a bad file or a bad argument: it returns 0, false or empty, and
`aiLastError()` says why, in a sentence a stack can show. Ask right after the call: the next
call clears it. A job that fails on its thread (a question longer than the context, a
recording that is not one) ends with the state `failed`, and its `aiJobInfo` says why in
`error`.

## Limits

- **The processor only.** No graphics card is used. A 1 to 4 billion parameter model answers
  at reading speed on a recent computer; larger ones are slower. docs/building.md says what
  the portable build gives up.
- **64-bit Windows, macOS (Apple and Intel) and Linux (x86_64 and arm64).** Not 32-bit, not
  Android, not the web.
- **One job per model at a time.** Load a second model for a second job at once (and the
  memory it takes).
- **Models are files you choose.** The library checks a file's structure and refuses the
  damage it can recognise with a reason, but a model is trusted the way a program is: fetch it
  from where its makers publish it.
