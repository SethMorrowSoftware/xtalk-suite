/*
 * smoke_test.c - every export of the aixt shim, called with its results
 * checked, through the same C entry points the binding binds.
 *
 * The language model is tests/fixtures/tiny.gguf (tools/build-test-model.py:
 * random weights, so its words are nonsense; every call is real). The speech
 * model and the recording are whisper.cpp's own test files from the pinned
 * source (its for-tests-ggml-tiny.bin has placeholder weights, so it hears
 * nothing; the calls around it are what is tested). Where AIXT_REAL_MODEL,
 * AIXT_REAL_EMBED, AIXT_REAL_SPEECH and AIXT_REAL_AUDIO name files, a REAL
 * model is tested too: what it writes and what it hears (native-aixt.yml
 * downloads them, each pinned by SHA-256).
 *
 * Every check prints PASS or FAIL; the last line is "aixt smoke: N passed,
 * M failed" and the exit status is 1 when any failed.
 */
#include "aix_exports.h"

#include <locale.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifndef AIX_EXPECT_LLAMA
#define AIX_EXPECT_LLAMA "b"
#endif
#ifndef AIX_EXPECT_WHISPER
#define AIX_EXPECT_WHISPER ""
#endif

static int g_passed, g_failed;

static void check(const char *name, int ok, const char *detail) {
    if (ok) {
        g_passed++;
        printf("PASS %s\n", name);
    } else {
        g_failed++;
        printf("FAIL %s - %s\n", name, detail ? detail : "");
    }
    fflush(stdout);
}

/* A copy of a text the shim returned, by the length it reports (the shim's
 * buffer is reused by its next call). Never NULL. */
static char *dup(const char *p) {
    int n = aix_text_length(p);
    char *c = (char *)malloc((size_t)n + 1);
    if (!c) {
        fprintf(stderr, "out of memory\n");
        exit(2);
    }
    if (n > 0) memcpy(c, p, (size_t)n);
    c[n] = 0;
    return c;
}

static char *err(void) { return dup(aix_last_error()); }

/* check that the last call was refused with a reason containing want */
static void refused(const char *name, const char *want) {
    char *e = err();
    char detail[600];
    snprintf(detail, sizeof detail, "the reason was [%.500s]", e);
    check(name, want ? strstr(e, want) != NULL : e[0] != 0, detail);
    free(e);
}

static int contains(const char *hay, const char *needle) { return strstr(hay, needle) != NULL; }

/* The value of "name TAB value" in an info text, as a new string. */
static char *field(const char *info, const char *name) {
    size_t n = strlen(name);
    const char *p = info;
    while (p && *p) {
        if (strncmp(p, name, n) == 0 && p[n] == '\t') {
            const char *v = p + n + 1;
            const char *e = strchr(v, '\n');
            size_t len = e ? (size_t)(e - v) : strlen(v);
            char *out = (char *)malloc(len + 1);
            memcpy(out, v, len);
            out[len] = 0;
            return out;
        }
        p = strchr(p, '\n');
        if (p) p++;
    }
    char *none = (char *)malloc(1);
    none[0] = 0;
    return none;
}

static char *job_field(int job, const char *name) {
    char *info = dup(aix_job_info(job));
    char *v = field(info, name);
    free(info);
    return v;
}

/* Is s well-formed UTF-8 (what the binding turns into a script string)? */
static int valid_utf8(const char *s, size_t n) {
    size_t i = 0;
    while (i < n) {
        unsigned char c = (unsigned char)s[i];
        size_t k = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        if (k == 0 || i + k > n) return 0;
        for (size_t j = 1; j < k; j++)
            if (((unsigned char)s[i + j] & 0xC0) != 0x80) return 0;
        i += k;
    }
    return 1;
}

static int file_exists(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return 0;
    fclose(f);
    return 1;
}

/* Write a file of n bytes copied from the start of src (a truncated model),
 * or a short WAV of silence when src is NULL. */
static void write_file(const char *path, const char *src, size_t n) {
    FILE *o = fopen(path, "wb");
    if (!o) return;
    if (src) {
        FILE *i = fopen(src, "rb");
        char buf[4096];
        size_t left = n;
        while (i && left > 0) {
            size_t got = fread(buf, 1, left < sizeof buf ? left : sizeof buf, i);
            if (got == 0) break;
            fwrite(buf, 1, got, o);
            left -= got;
        }
        if (i) fclose(i);
    } else {
        /* 0.05 s of 16 kHz mono 16-bit silence: 800 samples */
        unsigned int data = 800 * 2, riff = 36 + data, sr = 16000, br = 32000, fmt = 16;
        unsigned short pcm = 1, ch = 1, align = 2, bits = 16;
        fwrite("RIFF", 1, 4, o);
        fwrite(&riff, 4, 1, o);
        fwrite("WAVEfmt ", 1, 8, o);
        fwrite(&fmt, 4, 1, o);
        fwrite(&pcm, 2, 1, o);
        fwrite(&ch, 2, 1, o);
        fwrite(&sr, 4, 1, o);
        fwrite(&br, 4, 1, o);
        fwrite(&align, 2, 1, o);
        fwrite(&bits, 2, 1, o);
        fwrite("data", 1, 4, o);
        fwrite(&data, 4, 1, o);
        for (unsigned i = 0; i < data; i++) fputc(0, o);
    }
    fclose(o);
}

/* Run a generation to its end and return everything it wrote, taken piece
 * by piece as the binding's timer would. */
static char *run_to_end(int model, const char *prompt, const char *options, int *job_out) {
    int job = aix_generate(model, prompt, options);
    size_t cap = 256, len = 0;
    char *all = (char *)malloc(cap);
    all[0] = 0;
    if (job_out) *job_out = job;
    if (!job) return all;
    for (;;) {
        int finished = aix_job_wait(job, 5);
        char *piece = dup(aix_job_take(job));
        size_t n = strlen(piece);
        if (len + n + 1 > cap) {
            while (len + n + 1 > cap) cap *= 2;
            all = (char *)realloc(all, cap);
        }
        memcpy(all + len, piece, n + 1);
        len += n;
        free(piece);
        if (finished == 1) {
            piece = dup(aix_job_take(job));   /* anything written after the last take */
            n = strlen(piece);
            if (len + n + 1 > cap) {
                while (len + n + 1 > cap) cap *= 2;
                all = (char *)realloc(all, cap);
            }
            memcpy(all + len, piece, n + 1);
            free(piece);
            break;
        }
        if (finished < 0) break;
    }
    return all;
}

/* ------------------------------------------------------------------ */

static void test_library(void) {
    char *v;
    check("ABI 1", aix_abi_version() == 1, NULL);
    v = dup(aix_library_version());
    check("the version names llama.cpp's tag", contains(v, "llama.cpp " AIX_EXPECT_LLAMA), v);
    check("the version names whisper.cpp's", contains(v, "whisper.cpp " AIX_EXPECT_WHISPER), v);
    check("the version is aixt's", strncmp(v, "aixt 0.1.0 ", 11) == 0, v);
    free(v);
    v = err();
    check("no error before a failure", v[0] == 0, v);
    free(v);
    check("the length of no text is 0", aix_text_length(NULL) == 0, NULL);
    check("the length of a plain C string", aix_text_length("abc") == 3, NULL);
    v = dup(aix_system_info());
    check("the system information is there", strlen(v) > 3, v);
    free(v);
    v = dup(aix_chat_templates());
    check("the chat templates include chatml and llama3", contains(v, "chatml") && contains(v, "llama3"), v);
    free(v);
    v = dup(aix_speech_languages());
    check("the languages include English and German", contains(v, "en\tenglish") && contains(v, "de\tgerman"), v);
    free(v);
}

static void test_model_refusals(void) {
    char trunc[1024];
    check("no file name", aix_model_load("", 0, 0) == 0, NULL);
    refused("  ...says so", "no file was given");
    check("no NULL file name", aix_model_load(NULL, 0, 0) == 0, NULL);
    refused("  ...says so", "no file was given");
    check("a missing file", aix_model_load("/no/such/model.gguf", 0, 0) == 0, NULL);
    refused("  ...says so", "there is no file at /no/such/model.gguf");
    check("a file that is not a model", aix_model_load(AIX_TEST_AUDIO, 0, 0) == 0, NULL);
    refused("  ...says it is not GGUF", "not a GGUF model file");
    check("a negative context", aix_model_load(AIX_TEST_MODEL, -1, 0) == 0, NULL);
    refused("  ...says so", "the context is a number of tokens");
    check("too many threads", aix_model_load(AIX_TEST_MODEL, 0, 9999) == 0, NULL);
    refused("  ...says so", "the threads are a number");
    snprintf(trunc, sizeof trunc, "%s/truncated.gguf", AIX_TEST_DIR);
    write_file(trunc, AIX_TEST_MODEL, 4000);
    check("a model cut short", aix_model_load(trunc, 0, 0) == 0, NULL);
    refused("  ...as damaged", "the model file is damaged");
    remove(trunc);
    /* One byte changed in the vocabulary, so two tokens are the same text:
     * llama.cpp's loader asserts on that and ends the process, so the shim
     * reads the token list first and refuses it (the fuzz test found it). */
    {
        FILE *f = fopen(AIX_TEST_MODEL, "rb");
        static unsigned char model[262144];
        size_t n = f ? fread(model, 1, sizeof model, f) : 0;
        if (f) fclose(f);
        /* the token "\xE2\x96\x81t" (a word that starts with t), length-prefixed */
        static const unsigned char word_t[] = { 4, 0, 0, 0, 0, 0, 0, 0, 0xE2, 0x96, 0x81, 't' };
        unsigned char *at = NULL;
        for (size_t i = 0; n >= sizeof word_t && i + sizeof word_t <= n && !at; i++)
            if (memcmp(model + i, word_t, sizeof word_t) == 0) at = model + i;
        check("the test model has the token for a word starting with t", at != NULL, NULL);
        if (at) {
            at[sizeof word_t - 1] = 'e'; /* now the same as the token before it */
            snprintf(trunc, sizeof trunc, "%s/twice.gguf", AIX_TEST_DIR);
            FILE *o = fopen(trunc, "wb");
            if (o) {
                fwrite(model, 1, n, o);
                fclose(o);
            }
            check("a vocabulary that names a token twice", aix_model_load(trunc, 0, 0) == 0, NULL);
            refused("  ...is refused, not an assert in llama.cpp", "names token");
            remove(trunc);
        }
    }
    check("a model handle never given", aix_model_free(12345) == 0, NULL);
    refused("  ...says so", "no model is loaded with handle 12345");
    check("info of no model is empty", aix_model_info(0)[0] == 0, NULL);
    refused("  ...and says why", "no model is loaded with handle 0");
    check("tokens of no model", aix_token_count(-5, "x") == -1, NULL);
    check("an answer from no model", aix_generate(7, "hi", "") == 0, NULL);
    check("an embedding from no model is empty", aix_embed(7, "hi")[0] == 0, NULL);
    check("a chat prompt from no model is empty", aix_chat_prompt(7, "user\x1fhi\x1e", "", 1)[0] == 0, NULL);
}

static int test_model(void) {
    int m = aix_model_load(AIX_TEST_MODEL, 256, 2);
    char *info, *v;
    char detail[200];
    check("the test model loads", m > 0, aix_last_error());
    if (m <= 0) return 0;
    info = dup(aix_model_info(m));
    v = field(info, "name");
    check("its name", strcmp(v, "aixt test model") == 0, v);
    free(v);
    v = field(info, "vocabulary");
    check("its vocabulary", strcmp(v, "314") == 0, v);
    free(v);
    v = field(info, "context");
    check("the context asked for", strcmp(v, "256") == 0, v);
    free(v);
    v = field(info, "trainedContext");
    check("the context it was made for", strcmp(v, "512") == 0, v);
    free(v);
    v = field(info, "embeddingSize");
    check("its embedding size", strcmp(v, "32") == 0, v);
    free(v);
    v = field(info, "chatTemplate");
    check("it has a chat template", strcmp(v, "true") == 0, v);
    free(v);
    v = field(info, "threads");
    check("the threads asked for", strcmp(v, "2") == 0, v);
    free(v);
    v = field(info, "busy");
    check("it is not busy", strcmp(v, "false") == 0, v);
    free(v);
    free(info);

    {
        int n = aix_token_count(m, "hello world");
        snprintf(detail, sizeof detail, "%d", n);
        check("text counts as tokens", n > 2, detail);
        check("no text is no tokens", aix_token_count(m, "") == 0, NULL);
        check("a NULL text is no tokens", aix_token_count(m, NULL) == 0, NULL);
    }
    {
        int d = aix_model_load(AIX_TEST_MODEL, 0, 0);
        char *dinfo = dup(aix_model_info(d));
        char *ctx = field(dinfo, "context");
        check("context 0 is the model's own when that is under 4096", d > 0 && strcmp(ctx, "512") == 0, ctx);
        free(ctx);
        free(dinfo);
        check("a second model loads beside the first, and is freed", aix_model_free(d) == 1, NULL);
        check("  ...and is gone", aix_model_info(d)[0] == 0, NULL);
        check("  ...and cannot be freed twice", aix_model_free(d) == 0, NULL);
    }
    return m;
}

static void test_chat(int m) {
    char *p = dup(aix_chat_prompt(m, "system\x1fYou are terse.\x1euser\x1fHi\x1e", "", 1));
    check("the model's own template writes the system message",
          contains(p, "<|im_start|>system\nYou are terse.<|im_end|>"), p);
    check("  ...and the user's", contains(p, "<|im_start|>user\nHi<|im_end|>"), p);
    {
        size_t n = strlen(p), t = strlen("<|im_start|>assistant\n");
        check("  ...and opens the answer", n >= t && strcmp(p + n - t, "<|im_start|>assistant\n") == 0, p);
    }
    free(p);
    p = dup(aix_chat_prompt(m, "user\x1fHi\x1e", "", 0));
    check("without opening an answer", !contains(p, "assistant"), p);
    free(p);
    p = dup(aix_chat_prompt(m, "user\x1fHi\x1e", "llama3", 1));
    check("a named template (llama3)", contains(p, "<|start_header_id|>user<|end_header_id|>"), p);
    free(p);
    p = dup(aix_chat_prompt(m, "user\x1f" "Caf\xc3\xa9 \xe2\x82\xac\x1e", "", 1));
    check("UTF-8 crosses whole", contains(p, "Caf\xc3\xa9 \xe2\x82\xac"), p);
    free(p);
    check("an unknown template", aix_chat_prompt(m, "user\x1fHi\x1e", "no-such-template", 1)[0] == 0, NULL);
    refused("  ...says so", "llama.cpp has no chat template named no-such-template");
    check("a role that is not a chat role", aix_chat_prompt(m, "robot\x1fHi\x1e", "", 1)[0] == 0, NULL);
    refused("  ...says so", "system, user or assistant, not robot");
    check("no messages", aix_chat_prompt(m, "", "", 1)[0] == 0, NULL);
    refused("  ...says so", "there are no messages");
    check("NULL messages", aix_chat_prompt(m, NULL, NULL, 1)[0] == 0, NULL);
    /* gemma folds a system message into the first user message, so alone
     * it writes nothing; that is refused, not answered with "" (the fuzz
     * test found it) */
    check("a template that writes nothing", aix_chat_prompt(m, "system\x1f" "Be terse.\x1e", "gemma", 0)[0] == 0, NULL);
    refused("  ...says so", "wrote nothing for these messages");
}

static void test_generate(int m) {
    char *a, *b, *v;
    int job, job2;
    char detail[300];

    a = run_to_end(m, "the cat", "maxTokens\x1f" "20\x1etemperature\x1f" "0\x1e", &job);
    check("an answer starts", job > 0, aix_last_error());
    check("it is written in pieces that add up to the whole", strcmp(a, v = dup(aix_job_text(job))) == 0, a);
    free(v);
    check("it is valid UTF-8 (whatever bytes the model chose)", valid_utf8(a, strlen(a)), a);
    check("it is done", aix_job_state(job) == 1, NULL);
    v = job_field(job, "reason");
    check("  ...because it reached maxTokens", strcmp(v, "length") == 0, v);
    free(v);
    v = job_field(job, "tokens");
    check("  ...20 tokens", strcmp(v, "20") == 0, v);
    free(v);
    v = job_field(job, "promptTokens");
    check("  ...after a prompt of some", atoi(v) > 1, v);
    free(v);
    v = job_field(job, "seconds");
    check("  ...in a time", strlen(v) > 0, v);
    free(v);
    v = job_field(job, "tokensPerSecond");
    check("  ...at a speed", atof(v) > 0, v);
    free(v);
    v = job_field(job, "state");
    check("  ...in words", strcmp(v, "done") == 0, v);
    free(v);
    check("a finished job has nothing left to take", aix_job_take(job)[0] == 0, NULL);
    check("a finished job's wait is at once", aix_job_wait(job, 0) == 1, NULL);
    check("a job is freed", aix_job_free(job) == 1, NULL);
    check("  ...and its handle is refused", aix_job_state(job) == -1, NULL);
    refused("  ...saying so", "no job has handle");
    check("  ...and cannot be freed twice", aix_job_free(job) == 0, NULL);

    b = run_to_end(m, "the cat", "maxTokens\x1f" "20\x1etemperature\x1f" "0\x1e", &job2);
    check("temperature 0 writes the same answer twice", strcmp(a, b) == 0, b);
    check("a freed handle is not reused for the next job", job2 != job, NULL);
    aix_job_free(job2);
    free(a);
    free(b);

    a = run_to_end(m, "the dog", "maxTokens\x1f" "30\x1eseed\x1f" "42\x1etemperature\x1f" "1.2\x1e", &job);
    aix_job_free(job);
    b = run_to_end(m, "the dog", "maxTokens\x1f" "30\x1eseed\x1f" "42\x1etemperature\x1f" "1.2\x1e", &job);
    aix_job_free(job);
    check("one seed writes the same answer twice", strcmp(a, b) == 0, b);
    free(a);
    free(b);

    /* a stop text ends the answer and is not part of it */
    a = run_to_end(m, "once", "maxTokens\x1f" "60\x1etemperature\x1f" "0\x1e", &job);
    aix_job_free(job);
    {
        size_t n = strlen(a), k;
        char stop[3] = {0, 0, 0};
        for (k = 4; k + 2 <= n; k++) {
            unsigned char c0 = (unsigned char)a[k], c1 = (unsigned char)a[k + 1];
            if (c0 > 32 && c0 < 127 && c1 > 32 && c1 < 127) {
                stop[0] = a[k];
                stop[1] = a[k + 1];
                break;
            }
        }
        if (stop[0]) {
            char opts[200];
            char *want = dup(a);
            char *at = strstr(want, stop);
            if (at) *at = 0;
            snprintf(opts, sizeof opts, "maxTokens\x1f" "60\x1etemperature\x1f" "0\x1estop\x1fnever here\n%s\x1e", stop);
            b = run_to_end(m, "once", opts, &job);
            v = job_field(job, "reason");
            snprintf(detail, sizeof detail, "stop [%s], reason %s", stop, v);
            check("a stop text ends the answer", strcmp(v, "stop") == 0, detail);
            free(v);
            check("  ...before the stop text", strcmp(b, want) == 0, b);
            aix_job_free(job);
            free(b);
            free(want);
        } else {
            check("a stop text could be chosen from the answer", 0, a);
        }
    }
    free(a);

    /* a grammar decides what can be written */
    a = run_to_end(m, "answer", "temperature\x1f" "0\x1emaxTokens\x1f" "10\x1egrammar\x1froot ::= \"yes\" | \"no\"\x1e", &job);
    check("a grammar allows only its words", strcmp(a, "yes") == 0 || strcmp(a, "no") == 0, a);
    v = job_field(job, "reason");
    check("  ...and the answer ends when the grammar does", strcmp(v, "done") == 0, v);
    free(v);
    aix_job_free(job);
    free(a);
    check("a grammar with a mistake is refused at once", aix_generate(m, "x", "grammar\x1froot ::= (\x1e") == 0, NULL);
    refused("  ...saying so", "the grammar could not be read");

    /* the options */
    check("an option that does not exist", aix_generate(m, "x", "nope\x1f" "1\x1e") == 0, NULL);
    refused("  ...is named", "there is no option named nope");
    check("an option that is not a number", aix_generate(m, "x", "temperature\x1fwarm\x1e") == 0, NULL);
    refused("  ...says so", "the option temperature is not a number: warm");
    check("an option out of its range", aix_generate(m, "x", "topP\x1f" "2\x1e") == 0, NULL);
    refused("  ...says so", "the option topP is 2, outside 0 to 1");
    check("an empty prompt", aix_generate(m, "", "") == 0, NULL);
    refused("  ...says so", "the prompt is empty");

    /* one job at a time per model; the rest of the model's calls wait */
    job = aix_generate(m, "a long one", "maxTokens\x1f" "100000\x1e");
    check("a long answer starts", job > 0, aix_last_error());
    check("a second at once is refused", aix_generate(m, "x", "") == 0, NULL);
    refused("  ...saying the model is busy", "the model is already writing an answer");
    {
        char *info = dup(aix_model_info(m));
        char *busy = field(info, "busy");
        check("the model says it is busy", strcmp(busy, "true") == 0, busy);
        free(busy);
        free(info);
    }
    check("an embedding while it writes is refused", aix_embed(m, "x")[0] == 0, NULL);
    refused("  ...saying so", "the model is writing an answer");
    check("the job is running", aix_job_state(job) == 0 || aix_job_state(job) == 1, NULL);
    check("it is cancelled", aix_job_cancel(job) == 1, NULL);
    check("  ...and stops", aix_job_wait(job, 20000) == 1, NULL);
    {
        int st = aix_job_state(job);
        v = job_field(job, "reason");
        snprintf(detail, sizeof detail, "state %d reason %s", st, v);
        /* The test model writes about 5000 tokens a second: by the time the
         * cancel lands it may have reached its context. Both are an end. */
        check("  ...as cancelled, or at its context's end", (st == 3 && strcmp(v, "cancelled") == 0) ||
                                                              (st == 1 && strcmp(v, "context") == 0), detail);
        free(v);
    }
    aix_job_free(job);

    /* an answer stops at the end of the context */
    a = run_to_end(m, "fill it", "maxTokens\x1f" "100000\x1etemperature\x1f" "0\x1e", &job);
    v = job_field(job, "reason");
    check("an answer that fills the context stops there", strcmp(v, "context") == 0, v);
    free(v);
    aix_job_free(job);
    free(a);

    /* a prompt longer than the context is the job's failure, with a reason */
    {
        char *big = (char *)malloc(4000);
        size_t i;
        for (i = 0; i < 3998; i += 2) {
            big[i] = 'x';
            big[i + 1] = ' ';
        }
        big[3998] = 0;
        job = aix_generate(m, big, "");
        free(big);
        check("a prompt too long for the context starts a job", job > 0, aix_last_error());
        aix_job_wait(job, 20000);
        check("  ...which fails", aix_job_state(job) == 2, NULL);
        v = job_field(job, "error");
        check("  ...saying why", contains(v, "load it with a larger context or shorten the prompt"), v);
        free(v);
        v = job_field(job, "state");
        check("  ...in words", strcmp(v, "failed") == 0, v);
        free(v);
        aix_job_free(job);
    }

    /* a model freed under a running job stops it first */
    {
        int m2 = aix_model_load(AIX_TEST_MODEL, 256, 1);
        int j = aix_generate(m2, "go", "maxTokens\x1f" "100000\x1e");
        check("a job on a second model", m2 > 0 && j > 0, aix_last_error());
        check("the model is freed while it writes", aix_model_free(m2) == 1, NULL);
        check("  ...and the job has ended", aix_job_state(j) == 3 || aix_job_state(j) == 1, NULL);
        check("  ...and its text can still be read", aix_job_text(j) != NULL, NULL);
        check("  ...and it is freed", aix_job_free(j) == 1, NULL);
    }

    /* every job call on a handle that is not a job */
    check("take from no job is empty", aix_job_take(999)[0] == 0, NULL);
    refused("  ...and says why", "no job has handle 999");
    check("the text of no job is empty", aix_job_text(999)[0] == 0, NULL);
    check("the info of no job is empty", aix_job_info(999)[0] == 0, NULL);
    check("the state of no job is -1", aix_job_state(999) == -1, NULL);
    check("no job cannot be cancelled", aix_job_cancel(999) == 0, NULL);
    check("no job cannot be waited for", aix_job_wait(999, 1) == -1, NULL);
    check("no job cannot be freed", aix_job_free(999) == 0, NULL);
    job = aix_generate(m, "x", "maxTokens\x1f" "1\x1e");
    check("a wait of a negative time is refused", aix_job_wait(job, -1) == -1, NULL);
    refused("  ...saying so", "the wait is 0 to 3600000 milliseconds");
    aix_job_free(job);
}

static void test_embed(int m) {
    char *a = dup(aix_embed(m, "the cat sat"));
    char *b = dup(aix_embed(m, "the cat sat"));
    char *c = dup(aix_embed(m, "zebra quux"));
    char detail[200];
    int commas = 0;
    const char *p;
    double length = 0, s;
    check("an embedding", a[0] != 0, aix_last_error());
    for (p = a; *p; p++)
        if (*p == ',') commas++;
    snprintf(detail, sizeof detail, "%d numbers", commas + 1);
    check("  ...is the model's 32 numbers", commas == 31, detail);
    for (p = a; *p;) {
        char *end;
        double d = strtod(p, &end);
        length += d * d;
        p = *end == ',' ? end + 1 : end;
        if (end == p && *p) break;
    }
    snprintf(detail, sizeof detail, "%g", length);
    check("  ...scaled to length 1", fabs(length - 1.0) < 1e-4, detail);
    s = aix_similarity(a, b);
    snprintf(detail, sizeof detail, "%g", s);
    check("the same text is similarity 1", fabs(s - 1.0) < 1e-6, detail);
    s = aix_similarity(a, c);
    snprintf(detail, sizeof detail, "%g", s);
    check("other text is less", s < 0.9999, detail);
    free(a);
    free(b);
    free(c);
    check("no text has no embedding", aix_embed(m, "")[0] == 0, NULL);
    refused("  ...saying so", "there is no text");

    s = aix_similarity("1,0", "0,1");
    check("similarity of two at right angles is 0", fabs(s) < 1e-12, NULL);
    s = aix_similarity("1, 2, 3", "2,4,6");
    check("similarity of one direction is 1", fabs(s - 1.0) < 1e-12, NULL);
    s = aix_similarity("1,0", "-1,0");
    check("similarity of opposites is -1", fabs(s + 1.0) < 1e-12, NULL);
    check("similarity of vectors of two lengths is refused", aix_similarity("1,2", "1,2,3") == 0.0, NULL);
    refused("  ...saying so", "the two vectors are not the same length (2 and 3)");
    check("similarity of words is refused", aix_similarity("one,two", "1,2") == 0.0, NULL);
    refused("  ...saying so", "a vector is numbers separated by commas");
    check("similarity of nothing is refused", aix_similarity("", "") == 0.0, NULL);
    check("similarity with a zero vector is 0", aix_similarity("0,0", "1,1") == 0.0, NULL);
}

/* ------------------------------------------------------------------ */
/* Numbers cross with a "." whatever the locale says: an engine that    */
/* leaves the user's locale in place has a decimal comma in half of     */
/* Europe, where strtod stops at the "." of 0.8 and printf writes 0,5.  */
/* ------------------------------------------------------------------ */
static void test_locale(int m) {
    static const char *const names[] = { "de_DE.UTF-8", "de_DE.utf8", "de_DE", "fr_FR.UTF-8",
                                         "fr_FR.utf8", "German_Germany.1252", "French_France.1252", NULL };
    const char *set = NULL;
    char *a, *v;
    char detail[200];
    int i, job = 0, commas = 0;
    const char *p;
    double s;
    for (i = 0; names[i] && !set; i++)
        if (setlocale(LC_NUMERIC, names[i]) && localeconv()->decimal_point[0] == ',') set = names[i];
    if (!set) {
        setlocale(LC_NUMERIC, "C");
        if (getenv("AIXT_REQUIRE_COMMA_LOCALE")) check("a decimal-comma locale is installed", 0, "none of de_DE, fr_FR");
        else printf("SKIP  the decimal-comma locale checks: no such locale is installed\n");
        return;
    }
    printf("locale: %s for numbers\n", set);

    a = run_to_end(m, "the cat", "maxTokens\x1f" "4\x1etemperature\x1f" "0.8\x1etopP\x1f" "0.95\x1eseed\x1f" "7\x1e", &job);
    check("an option with a decimal point is read under a decimal comma", job != 0, aix_last_error());
    free(a);
    if (job) {
        v = job_field(job, "seconds");
        check("  ...and the time it took has no comma", strlen(v) > 0 && !strchr(v, ','), v);
        free(v);
        v = job_field(job, "tokensPerSecond");
        check("  ...nor the speed", strlen(v) > 0 && !strchr(v, ','), v);
        free(v);
        aix_job_free(job);
    }
    check("a decimal comma is not a number there either", aix_generate(m, "x", "temperature\x1f" "0,8\x1e") == 0, NULL);
    refused("  ...says so", "the option temperature is not a number: 0,8");
    check("an option out of its range", aix_generate(m, "x", "topP\x1f" "1.5\x1e") == 0, NULL);
    refused("  ...is named with a point", "the option topP is 1.5, outside 0 to 1");

    a = dup(aix_embed(m, "the cat sat"));
    for (p = a; *p; p++)
        if (*p == ',') commas++;
    snprintf(detail, sizeof detail, "%d numbers", commas + 1);
    check("an embedding is still the model's 32 numbers", commas == 31, detail);
    check("  ...each with a point", strchr(a, '.') != NULL, a);
    s = aix_similarity(a, a);
    check("  ...and is read back: similarity 1 with itself", fabs(s - 1.0) < 1e-6, aix_last_error());
    free(a);
    s = aix_similarity("0.5,0.5", "1,1");
    check("similarity of vectors with decimal points", fabs(s - 1.0) < 1e-12, aix_last_error());
    s = aix_similarity("0.6, 0.8", "-0.8,0.6");
    check("  ...at right angles", fabs(s) < 1e-12 && aix_last_error()[0] == 0, aix_last_error());
    s = aix_similarity("1.5e0,.5,2.", "3,1,4");
    check("  ...in every shape a number has", fabs(s - 1.0) < 1e-12, aix_last_error());
    check("two lengths are still two lengths", aix_similarity("0.5,0.5", "0.5,0.5,0.5") == 0.0, NULL);
    refused("  ...saying so", "the two vectors are not the same length (2 and 3)");
    setlocale(LC_NUMERIC, "C");
}

static void test_speech(void) {
    char *v, *info;
    int sp, job;
    char path[1024];
    check("no speech model name", aix_speech_load("", 0) == 0, NULL);
    refused("  ...says so", "no file was given");
    check("a missing speech model", aix_speech_load("/no/such/ggml.bin", 0) == 0, NULL);
    refused("  ...says so", "there is no file at /no/such/ggml.bin");
    check("a language model is not a speech model", aix_speech_load(AIX_TEST_MODEL, 0) == 0, NULL);
    refused("  ...says so", "not a whisper.cpp speech model");
    check("too many threads for speech", aix_speech_load(AIX_TEST_SPEECH, 9999) == 0, NULL);
    refused("  ...says so", "the threads are a number");
    check("no speech model with a handle never given", aix_speech_free(77) == 0, NULL);
    refused("  ...says so", "no speech model is loaded with handle 77");
    check("info of no speech model is empty", aix_speech_info(77)[0] == 0, NULL);
    check("no speech model cannot transcribe", aix_transcribe(77, AIX_TEST_AUDIO, "") == 0, NULL);

    if (!file_exists(AIX_TEST_SPEECH) || !file_exists(AIX_TEST_AUDIO)) {
        printf("SKIP speech: whisper.cpp's test model or recording is not at %s, %s\n", AIX_TEST_SPEECH, AIX_TEST_AUDIO);
        return;
    }
    sp = aix_speech_load(AIX_TEST_SPEECH, 2);
    check("whisper.cpp's test speech model loads", sp > 0, aix_last_error());
    if (sp <= 0) return;
    info = dup(aix_speech_info(sp));
    v = field(info, "type");
    check("its size is tiny", strcmp(v, "tiny") == 0, v);
    free(v);
    v = field(info, "multilingual");
    check("it hears many languages", strcmp(v, "true") == 0, v);
    free(v);
    v = field(info, "threads");
    check("the threads asked for", strcmp(v, "2") == 0, v);
    free(v);
    free(info);

    check("an unknown language is refused", aix_transcribe(sp, AIX_TEST_AUDIO, "language\x1fxx-nope\x1e") == 0, NULL);
    refused("  ...saying so", "whisper.cpp knows no language xx-nope");
    check("translate is true or false", aix_transcribe(sp, AIX_TEST_AUDIO, "translate\x1fmaybe\x1e") == 0, NULL);
    refused("  ...saying so", "the option translate is true or false");
    check("an option that does not exist", aix_transcribe(sp, AIX_TEST_AUDIO, "speed\x1f" "2\x1e") == 0, NULL);
    refused("  ...is named", "there is no option named speed");
    check("no recording", aix_transcribe(sp, "", "") == 0, NULL);
    refused("  ...says so", "no recording was given");

    job = aix_transcribe(sp, AIX_TEST_AUDIO, "language\x1f" "en\x1eprompt\x1f" "Kennedy\x1e");
    check("a recording is transcribed", job > 0, aix_last_error());
    check("a second transcription at once is refused", aix_transcribe(sp, AIX_TEST_AUDIO, "") == 0, NULL);
    refused("  ...saying the model is busy", "already transcribing");
    check("  ...and the transcription finishes", aix_job_wait(job, 120000) == 1, NULL);
    check("  ...done", aix_job_state(job) == 1, aix_job_info(job));
    v = job_field(job, "language");
    check("  ...in the language asked for", strcmp(v, "en") == 0, v);
    free(v);
    v = job_field(job, "promptTokens");
    check("  ...of a recording about 11 seconds long", atoi(v) > 10000 && atoi(v) < 12000, v);
    free(v);
    v = dup(aix_job_text(job));
    check("  ...in lines of start, end and text (or none: this model's weights are placeholders)",
          v[0] == 0 || (strchr(v, '\t') != NULL && v[strlen(v) - 1] == '\n'), v);
    free(v);
    aix_job_free(job);

    job = aix_transcribe(sp, "/no/such/recording.wav", "");
    check("a missing recording starts a job", job > 0, aix_last_error());
    aix_job_wait(job, 20000);
    check("  ...which fails", aix_job_state(job) == 2, NULL);
    v = job_field(job, "error");
    check("  ...saying why", contains(v, "there is no file at /no/such/recording.wav"), v);
    free(v);
    aix_job_free(job);

    job = aix_transcribe(sp, AIX_TEST_MODEL, "");
    aix_job_wait(job, 20000);
    v = job_field(job, "error");
    check("a file that is not a recording fails, saying why", aix_job_state(job) == 2 && contains(v, "not a WAV, MP3 or FLAC"), v);
    free(v);
    aix_job_free(job);

    snprintf(path, sizeof path, "%s/short.wav", AIX_TEST_DIR);
    write_file(path, NULL, 0);
    job = aix_transcribe(sp, path, "");
    aix_job_wait(job, 20000);
    v = job_field(job, "error");
    check("a recording too short to hear fails, saying why", aix_job_state(job) == 2 && contains(v, "shorter than a tenth of a second"), v);
    free(v);
    aix_job_free(job);
    remove(path);

    job = aix_transcribe(sp, AIX_TEST_AUDIO, "");
    check("a transcription is cancelled", job > 0 && aix_job_cancel(job) == 1, NULL);
    aix_job_wait(job, 120000);
    check("  ...and ends", aix_job_state(job) == 3 || aix_job_state(job) == 1, NULL);
    aix_job_free(job);

    job = aix_transcribe(sp, AIX_TEST_AUDIO, "");
    check("a speech model is freed while it transcribes", aix_speech_free(sp) == 1, NULL);
    check("  ...and its job has ended", aix_job_state(job) >= 1, NULL);
    aix_job_free(job);
    check("  ...and the model is gone", aix_speech_info(sp)[0] == 0, NULL);
}

/* ---- the real models, where the environment names them ---- */

static char *lower(const char *s) {
    char *c = dup(s);
    for (char *p = c; *p; p++)
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p - 'A' + 'a');
    return c;
}

static void test_real(void) {
    const char *model = getenv("AIXT_REAL_MODEL");
    const char *embed = getenv("AIXT_REAL_EMBED");
    const char *speech = getenv("AIXT_REAL_SPEECH");
    const char *audio = getenv("AIXT_REAL_AUDIO");
    if (model && *model) {
        int m = aix_model_load(model, 0, 0), job;
        char *text, *v;
        check("REAL: the language model loads", m > 0, aix_last_error());
        if (m > 0) {
            text = run_to_end(m, "Once upon a time, there was a little", "maxTokens\x1f" "48\x1etemperature\x1f" "0\x1e", &job);
            printf("INFO the real model wrote: %s\n", text);
            v = lower(text);
            check("REAL: it writes English", contains(v, " the ") || contains(v, " and ") || contains(v, " was "), text);
            free(v);
            v = job_field(job, "tokensPerSecond");
            printf("INFO at %s tokens a second\n", v);
            free(v);
            aix_job_free(job);
            free(text);
            aix_model_free(m);
        }
    } else {
        printf("SKIP REAL language model: AIXT_REAL_MODEL names none\n");
    }
    if (embed && *embed) {
        int m = aix_model_load(embed, 0, 0);
        check("REAL: the embedding model loads", m > 0, aix_last_error());
        if (m > 0) {
            char *cat = dup(aix_embed(m, "The cat sat on the mat."));
            char *rug = dup(aix_embed(m, "A kitten was lying on a rug."));
            char *money = dup(aix_embed(m, "Quarterly revenue rose five percent."));
            double near = aix_similarity(cat, rug), far = aix_similarity(cat, money);
            char detail[120];
            snprintf(detail, sizeof detail, "cat/rug %.4f, cat/money %.4f", near, far);
            printf("INFO similarity %s\n", detail);
            check("REAL: sentences that mean alike are nearer than ones that do not", near > far, detail);
            free(cat);
            free(rug);
            free(money);
            aix_model_free(m);
        }
    } else {
        printf("SKIP REAL embedding model: AIXT_REAL_EMBED names none\n");
    }
    if (speech && *speech && audio && *audio) {
        int sp = aix_speech_load(speech, 0), job;
        check("REAL: the speech model loads", sp > 0, aix_last_error());
        if (sp > 0) {
            char *text, *low, *first;
            job = aix_transcribe(sp, audio, "");
            check("REAL: the recording is transcribed", job > 0 && aix_job_wait(job, 600000) == 1 && aix_job_state(job) == 1,
                  aix_last_error());
            text = dup(aix_job_text(job));
            printf("INFO it heard:\n%s", text);
            low = lower(text);
            check("REAL: it hears the words", contains(low, "ask not what your country can do for you"), text);
            first = strchr(text, '\t');
            check("REAL: each line is start, end and text", first != NULL && strchr(first + 1, '\t') != NULL, text);
            free(low);
            free(text);
            aix_job_free(job);
            aix_speech_free(sp);
        }
    } else {
        printf("SKIP REAL speech model: AIXT_REAL_SPEECH and AIXT_REAL_AUDIO name none\n");
    }
}

int main(void) {
    int m;
    printf("aixt smoke over %s\n", AIX_TEST_MODEL);
    test_library();
    test_model_refusals();
    m = test_model();
    if (m > 0) {
        test_chat(m);
        test_generate(m);
        test_embed(m);
        test_locale(m);
    }
    test_speech();
    {
        int a = aix_model_load(AIX_TEST_MODEL, 64, 1);
        int b = aix_generate(a, "x", "maxTokens\x1f" "100000\x1e");
        int n = aix_free_all();
        char detail[40];
        snprintf(detail, sizeof detail, "%d", n);
        check("free all frees every model and job", a > 0 && b > 0 && n >= 3, detail);
        check("  ...so the first model's handle is gone", aix_model_info(m)[0] == 0, NULL);
        check("  ...and a job's", aix_job_state(b) == -1, NULL);
        check("  ...and nothing is left to free", aix_free_all() == 0, NULL);
    }
    test_real();
    printf("aixt smoke: %d passed, %d failed\n", g_passed, g_failed);
    return g_failed ? 1 : 0;
}
