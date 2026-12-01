# aixt API reference

The 28 public handlers, from the doc blocks in `src/aixt.lcb` (the IDE dictionary reads the
same blocks; `tools/build-api-reference.py` writes this file from them, and its `--check` is a
gate). Read [getting-started.md](getting-started.md) first: it has the conventions, the limits and
worked examples: a question answered, an answer shown as it is written, search by meaning and a
recording transcribed.

## The library

### `aiLibraryVersion`

`aiLibraryVersion() returns String`

Returns the versions of aixt and of the llama.cpp and whisper.cpp it was built with.

Returns: Text such as "aixt 0.1.0 (llama.cpp b12868, whisper.cpp 1.9.6)".

The first call that reaches the native library checks that it is the one this binding was written for, and throws if it is not.

```
put aiLibraryVersion() into field "about"
```

### `aiLastError`

`aiLastError() returns String`

Returns why the last call was refused.

Returns: A sentence, or empty when the last call worked.

Every call that reaches the library clears it, so ask right after the call that returned 0, false or empty.

```
put aiModelLoad(tPath, 0, 0) into tModel
if tModel is 0 then answer aiLastError()
```

### `aiSystemInfo`

`aiSystemInfo() returns String`

Returns what this computer's processor offers llama.cpp.

Returns: llama.cpp's own line of features, such as "CPU : SSE3 = 1 | SSSE3 = 1 | AVX = 0 | ...".

Useful in a bug report. The library is built to run on any 64-bit processor of the last ten years, so it does not use the newest features even where they are there.

### `aiFreeAll`

`aiFreeAll() returns Integer`

Frees every model, speech model and job.

Returns: How many there were.

Jobs still running are cancelled first. Handles kept in script are no longer valid afterwards: a call with one is refused.

```
on closeStack
get aiFreeAll()
end closeStack
```

## Language models

### `aiModelLoad`

`aiModelLoad(in pPath as String, in pContext as Integer, in pThreads as Integer) returns Integer`

Loads a language model from a GGUF file.

- pPath: The model file (.gguf).
- pContext: How many tokens of conversation the model can hold at once, or 0 for 4096 (or the model's own limit, if smaller). More takes more memory.
- pThreads: How many processor threads to use, or 0 for as many as the computer has cores, up to 8.

Returns: A model handle, or 0 if the file could not be loaded (then `aiLastError` says why).

A model takes about as much memory as its file, plus its context. Loading reads the file, which takes a moment for a large one: load once, keep the handle and use it for every question. Free it with `aiModelFree`. Quantised models (Q4_K_M and the like) are smaller and faster than full ones and answer nearly as well.

```
put aiModelLoad(specialFolderPath("documents") & "/qwen2.5-1.5b-instruct-q4_k_m.gguf", 0, 0) into tModel
```

### `aiModelFree`

`aiModelFree(in pModel as Integer) returns Boolean`

Frees a language model.

- pModel: A model handle from `aiModelLoad`.

Returns: True, or false if there was no such model.

A job still writing with the model is cancelled and ends first.

### `aiModelInfo`

`aiModelInfo(in pModel as Integer) returns Array`

Returns what is known about a loaded model.

- pModel: A model handle from `aiModelLoad`.

Returns: An array with the keys "name", "description" (llama.cpp's: the architecture, size and kind of quantisation), "parameters", "bytes", "context" (the tokens it was loaded with room for), "trainedContext", "embeddingSize", "vocabulary", "threads", "chatTemplate" (true when the file carries its own) and "busy" (true while a job of its own runs), or an empty array if refused.

```
put aiModelInfo(tModel) into tInfo
put tInfo["name"] && "(" & tInfo["parameters"] && "parameters)" into field "model"
```

### `aiTokenCount`

`aiTokenCount(in pModel as Integer, in pText as String) returns Integer`

Returns how many tokens a text is for a model.

- pModel: A model handle from `aiModelLoad`.
- pText: Any text.

Returns: The number of tokens, or -1 if refused.

A model reads text as tokens, a few letters each. Its context (`aiModelLoad`) is counted in tokens, and so is the length of an answer.

### `aiChatPrompt`

`aiChatPrompt(in pModel as Integer, in pMessages as Array, in pTemplate as String) returns String`

Returns the prompt a chat model expects for a conversation.

- pModel: A model handle from `aiModelLoad`.
- pMessages: The conversation: an array numbered from 1, each element an array with "role" ("system", "user" or "assistant") and "content".
- pTemplate: The name of one of llama.cpp's chat templates (`aiChatTemplates`), or empty for the model's own.

Returns: The prompt, ending where the assistant's answer begins, or empty if refused.

`aiChat` does this and `aiGenerate` in one call. Use this handler to see or change the prompt first.

```
put "You answer in one sentence." into tMessages[1]["content"]
put "system" into tMessages[1]["role"]
put "What is a GGUF file?" into tMessages[2]["content"]
put "user" into tMessages[2]["role"]
put aiChatPrompt(tModel, tMessages, "") into tPrompt
```

### `aiChatTemplates`

`aiChatTemplates() returns String`

Returns the names of the chat templates llama.cpp knows.

Returns: The names, a line each ("chatml", "llama3", "phi3", "gemma" ...).

A model file normally carries its own template, and an empty template name uses it. Name one for a model that has none.

### `aiGenerate`

`aiGenerate(in pModel as Integer, in pPrompt as String, in pOptions as Array) returns Integer`

Starts a model writing text that follows a prompt.

- pModel: A model handle from `aiModelLoad`.
- pPrompt: The text to continue.
- pOptions: An array of options, or an empty array for the defaults: "maxTokens" (the longest answer, 512), "temperature" (0 always picks the likeliest word; 0.8 by default), "topK" (40), "topP" (0.95), "minP" (0.05), "repeatPenalty" (1.1), "repeatLastN" (64), "seed" (the same seed, prompt and options write the same words), "stop" (texts that end the answer, a line each; the stop text is left out) and "grammar" (a GBNF grammar the answer must follow, such as root ::= "yes" | "no").

Returns: A job handle, or 0 if refused.

The model writes on a thread of its own. Follow the job with `aiJobTake` from a timer, and free it with `aiJobFree`. A model writes one answer at a time: a second job for it is refused until the first ends. A chat model answers best through `aiChat`, which writes the prompt in the form it was trained on.

```
put 200 into tOptions["maxTokens"]
put aiGenerate(tModel, "A haiku about rain:" & return, tOptions) into tJob
```

### `aiChat`

`aiChat(in pModel as Integer, in pMessages as Array, in pOptions as Array) returns Integer`

Starts a chat model writing its answer to a conversation.

- pModel: A model handle from `aiModelLoad`.
- pMessages: The conversation: an array numbered from 1, each element an array with "role" ("system", "user" or "assistant") and "content".
- pOptions: An array of options, as for `aiGenerate`, or an empty array.

Returns: A job handle, or 0 if refused.

The prompt is written with the model's own chat template (`aiChatPrompt`). To go on with the conversation, add the answer as an "assistant" message and the next question as a "user" one, and call this handler again, because the model remembers nothing between jobs.

```
put "user" into tMessages[1]["role"]
put field "question" into tMessages[1]["content"]
put aiChat(tModel, tMessages, tOptions) into sJob
send "showAnswer" to me in 50 milliseconds
```

### `aiAnswer`

`aiAnswer(in pModel as Integer, in pQuestion as String, in pOptions as Array) returns String`

Asks a chat model one question and returns its answer.

- pModel: A model handle from `aiModelLoad`.
- pQuestion: The question, or the instruction and the text it is about.
- pOptions: An array of options, as for `aiGenerate`, or an empty array.

Returns: The answer, or empty if refused (then `aiLastError` says why).

The simplest call, and it WAITS: the stack does nothing else until the answer is written, a few seconds for a short one. For a long answer, or to show the words as they come, use `aiChat`.

```
put aiAnswer(tModel, "Summarise in one sentence:" & return & field "notes", tOptions) into field "summary"
```

### `aiEmbed`

`aiEmbed(in pModel as Integer, in pText as String) returns String`

Returns the meaning of a text as a list of numbers.

- pModel: A model handle from `aiModelLoad`, best an embedding model.
- pText: The text, up to the model's context.

Returns: The numbers, separated by commas, or empty if refused.

Two texts that mean the same thing have numbers that point the same way, which `aiSimilarity` measures: the way to search by meaning rather than by word. Embedding models (nomic-embed-text, bge, e5, all-MiniLM) are small and made for this; a chat model works too, less well. Compare only numbers from the same model. A model writing an answer cannot embed until its job ends.

```
repeat for each line tLine in field "documents"
put aiEmbed(tModel, tLine) & return after tVectors
end repeat
```

### `aiSimilarity`

`aiSimilarity(in pVectorA as String, in pVectorB as String) returns Number`

Returns how alike in meaning two texts are, from their embeddings.

- pVectorA: Numbers from `aiEmbed`.
- pVectorB: Numbers from `aiEmbed`, from the same model.

Returns: From -1 to 1: 1 means the same, 0 unrelated. 0 if refused.

The cosine similarity. Any two lists of numbers of one length can be compared; lists of different lengths are refused.

```
put aiSimilarity(aiEmbed(tModel, "a cat sat on the mat"), aiEmbed(tModel, "a kitten on a rug")) into tScore
```

## Jobs

### `aiJobTake`

`aiJobTake(in pJob as Integer) returns String`

Returns what a job has written since it was last asked.

- pJob: A job handle from `aiGenerate`, `aiChat` or `aiTranscribe`.

Returns: The new text, or empty if there is none yet (or no such job).

Call it from a timer while the job runs, and once more after it ends: the last words may come with the end.

```
on showAnswer
put aiJobTake(sJob) after field "answer"
if aiJobState(sJob) is "running" then
send "showAnswer" to me in 50 milliseconds
else
get aiJobFree(sJob)
end if
end showAnswer
```

### `aiJobText`

`aiJobText(in pJob as Integer) returns String`

Returns everything a job has written.

- pJob: A job handle from `aiGenerate`, `aiChat` or `aiTranscribe`.

Returns: The whole text so far, or empty if there is no such job.

For a transcription, a line for each part of the recording: its start and end in milliseconds and its words, separated by tabs.

### `aiJobState`

`aiJobState(in pJob as Integer) returns String`

Returns whether a job is still running.

- pJob: A job handle from `aiGenerate`, `aiChat` or `aiTranscribe`.

Returns: "running", "done", "failed" or "cancelled", or empty if there is no such job.

A failed job says why in `aiJobInfo`'s "error".

### `aiJobInfo`

`aiJobInfo(in pJob as Integer) returns Array`

Returns the facts of a job.

- pJob: A job handle from `aiGenerate`, `aiChat` or `aiTranscribe`.

Returns: An array with "state", "reason" (why it ended: "done", "length" for maxTokens, "stop" for a stop text, "context" when the model's context was full, "cancelled" or "error"), "error", "promptTokens", "tokens", "seconds", "tokensPerSecond" and, for a transcription, "language"; an empty array if there is no such job.

### `aiJobCancel`

`aiJobCancel(in pJob as Integer) returns Boolean`

Asks a job to stop.

- pJob: A job handle from `aiGenerate`, `aiChat` or `aiTranscribe`.

Returns: True, or false if there is no such job.

The job stops within a word and its state becomes "cancelled"; what it wrote is kept. Free it with `aiJobFree`.

### `aiJobWait`

`aiJobWait(in pJob as Integer, in pMilliseconds as Integer) returns Boolean`

Waits for a job to end.

- pJob: A job handle from `aiGenerate`, `aiChat` or `aiTranscribe`.
- pMilliseconds: The longest wait, 0 to 3600000.

Returns: True if the job has ended, false if it is still running (or there is no such job).

The stack does nothing else while it waits. A timer with `aiJobState` keeps the window alive instead.

### `aiJobFree`

`aiJobFree(in pJob as Integer) returns Boolean`

Frees a job.

- pJob: A job handle from `aiGenerate`, `aiChat` or `aiTranscribe`.

Returns: True, or false if there was no such job.

A job still running is cancelled first. Free every job when its text has been taken: a model takes no new job while one of its own is still running.

## Speech

### `aiSpeechLoad`

`aiSpeechLoad(in pPath as String, in pThreads as Integer) returns Integer`

Loads a speech recognition model.

- pPath: A whisper.cpp model file (ggml-base.en.bin, ggml-small.bin and the like).
- pThreads: How many processor threads to use, or 0 for as many as the computer has cores, up to 8.

Returns: A speech model handle, or 0 if the file could not be loaded.

Models whose names end in ".en" hear English only and are a little better at it; the others hear about a hundred languages (`aiSpeechLanguages`). "base" is a good start; "small" and "medium" hear more and take longer.

```
put aiSpeechLoad(tFolder & "/ggml-base.en.bin", 0) into tSpeech
```

### `aiSpeechFree`

`aiSpeechFree(in pSpeech as Integer) returns Boolean`

Frees a speech model.

- pSpeech: A speech model handle from `aiSpeechLoad`.

Returns: True, or false if there was no such speech model.

A transcription still running with it is cancelled and ends first.

### `aiSpeechInfo`

`aiSpeechInfo(in pSpeech as Integer) returns Array`

Returns what is known about a loaded speech model.

- pSpeech: A speech model handle from `aiSpeechLoad`.

Returns: An array with "type" (tiny, base, small, medium or large), "multilingual" (true or false), "threads" and "busy" (true while it transcribes), or an empty array if refused.

### `aiTranscribe`

`aiTranscribe(in pSpeech as Integer, in pAudioPath as String, in pOptions as Array) returns Integer`

Starts turning a recording into text.

- pSpeech: A speech model handle from `aiSpeechLoad`.
- pAudioPath: A WAV, MP3 or FLAC file, of any rate and any number of channels.
- pOptions: An array of options, or an empty array: "language" (a code such as "en" or "de", or "auto" to detect it), "translate" (true writes English whatever was spoken) and "prompt" (words the recording is likely to hold, such as names, which helps the model spell them).

Returns: A job handle, or 0 if refused.

Follow the job with `aiJobTake`: each part of the recording comes as a line of its start and end in milliseconds and its words, separated by tabs. When it is done, `aiJobInfo` says which language it heard.

```
put "auto" into tOptions["language"]
put aiTranscribe(tSpeech, tFolder & "/meeting.wav", tOptions) into sJob
```

### `aiTranscribeText`

`aiTranscribeText(in pSpeech as Integer, in pAudioPath as String, in pOptions as Array) returns String`

Turns a recording into text and returns it.

- pSpeech: A speech model handle from `aiSpeechLoad`.
- pAudioPath: A WAV, MP3 or FLAC file.
- pOptions: An array of options, as for `aiTranscribe`, or an empty array.

Returns: The words, a line for each part of the recording, or empty if refused (then `aiLastError` says why).

It WAITS: the stack does nothing else until the recording is done, which takes a fraction of its length on a recent computer. For a long recording, or to show the words as they come, use `aiTranscribe`.

```
put aiTranscribeText(tSpeech, tFolder & "/memo.wav", tOptions) into field "memo"
```

### `aiSpeechLanguages`

`aiSpeechLanguages() returns String`

Returns the languages whisper.cpp can hear.

Returns: A line for each: its code, a tab and its name ("en" tab "english").
