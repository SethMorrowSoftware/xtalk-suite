/*
 * fuzz_test.c - random calls, in random order, with random arguments,
 * against the aixt shim.
 *
 * A prompt is whatever a user typed, a model or a recording is whatever
 * file a script was pointed at, and a stack can call anything in any order
 * while a job is still writing on its thread. This test draws calls at
 * random from every export: prompts, chat messages, options and vectors of
 * random bytes (broken UTF-8, the record separators, the ChatML markers,
 * grammar fragments), handles that are live, stale or made up, jobs taken,
 * waited on, cancelled and freed at random moments, models freed under a
 * running job, damaged model files (cut short, bytes changed in the header
 * and the key-value table), and recordings that are noise or no sound
 * file at all. What it holds:
 *
 *   - nothing crashes, reads out of bounds, races or leaks (the lane runs
 *     it under ASan/UBSan, where each of those ends the run);
 *   - every call answers in its range: a handle or 0, a count or -1, a job
 *     state from 0 to 3, a similarity from -1 to 1;
 *   - a refused call left a reason, and a call that worked left none;
 *   - every text the shim returns is as long as aix_text_length says, and
 *     what a job wrote is UTF-8 (a token can end inside a letter: the shim
 *     holds the bytes back until the letter is whole);
 *   - every job ends within its time, and what was taken from it, piece
 *     by piece, is what its whole text says;
 *   - between rounds, the control call still writes the same answer for
 *     the same seed (the state one call leaves does not poison the next).
 *
 *     aixt_fuzz [seed [iterations]]      one seed
 *     aixt_fuzz                          seeds 1 to 3, 400 iterations each
 *
 * A seed draws the same calls on every platform (its own generator, no
 * rand()), as far as the clock allows: following a job takes as many
 * steps as its thread needs, so those steps draw from a generator of their
 * own, but whether a model is still busy with a job left running when the
 * next call comes is the clock's to say, and a refusal there changes what
 * follows. Every failure prints the seed and the call it came in.
 */
#include "aix_exports.h"

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#ifdef _WIN32
#include <process.h>
#define fuzz_pid() _getpid()
#else
#include <unistd.h>
#define fuzz_pid() getpid()
#endif

#ifndef AIX_TEST_MODEL
#define AIX_TEST_MODEL "tests/fixtures/tiny.gguf"
#endif
#ifndef AIX_TEST_SPEECH
#define AIX_TEST_SPEECH ""
#endif
#ifndef AIX_TEST_AUDIO
#define AIX_TEST_AUDIO ""
#endif
#ifndef AIX_TEST_DIR
#define AIX_TEST_DIR "."
#endif

static int s_failed = 0;
static int s_held = 0;
static uint64_t s_state = 1;
static uint64_t s_seed = 0;
static int s_call = 0;

#define HOLD(cond, ...)                                                        \
    do {                                                                       \
        s_held++;                                                              \
        if (!(cond)) {                                                         \
            s_failed++;                                                        \
            printf("FAIL seed %llu call %d, line %d: ", (unsigned long long)s_seed, s_call, __LINE__); \
            printf(__VA_ARGS__);                                               \
            printf(" [last error: %.300s]\n", aix_last_error());               \
            fflush(stdout);                                                    \
        }                                                                      \
    } while (0)

/* splitmix64: small, good enough, and the same everywhere. */
static uint64_t next(void)
{
    uint64_t z = (s_state += 0x9E3779B97F4A7C15ull);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

static int below(int n) { return n <= 0 ? 0 : (int)(next() % (uint64_t)n); }

static void *need(void *p)
{
    if (!p) {
        fprintf(stderr, "out of memory\n");
        exit(2);
    }
    return p;
}

/* A copy of a text the shim returned, by the length it reports. */
static char *copy_text(const char *p)
{
    int n = aix_text_length(p);
    HOLD(p != NULL && n >= 0 && (size_t)n == strlen(p), "a text is %d bytes by aix_text_length", n);
    if (!p || n < 0) n = 0;
    char *c = (char *)need(malloc((size_t)n + 1));
    if (n > 0) memcpy(c, p, (size_t)n);
    c[n] = 0;
    return c;
}

static int has_error(void) { return aix_last_error()[0] != 0; }

static int valid_utf8(const char *s)
{
    const unsigned char *p = (const unsigned char *)s;
    while (*p) {
        int n = *p < 0x80 ? 0 : (*p & 0xE0) == 0xC0 ? 1 : (*p & 0xF0) == 0xE0 ? 2 : (*p & 0xF8) == 0xF0 ? 3 : -1;
        if (n < 0 || (n == 1 && *p < 0xC2) || (n == 3 && *p > 0xF4)) return 0;
        p++;
        for (int i = 0; i < n; i++, p++)
            if ((*p & 0xC0) != 0x80) return 0;
    }
    return 1;
}

/* ------------------------------------------------------------ random text */

struct buf {
    char *p;
    size_t n, cap;
};

static void put(struct buf *b, const char *s, size_t n)
{
    if (b->n + n + 1 > b->cap) {
        b->cap = (b->n + n + 1) * 2;
        b->p = (char *)need(realloc(b->p, b->cap));
    }
    memcpy(b->p + b->n, s, n);
    b->n += n;
    b->p[b->n] = 0;
}

static void puts_(struct buf *b, const char *s) { put(b, s, strlen(s)); }

static const char *const k_pieces[] = {
    "the ", "cat ", "a", " ", "\n", "\r\n", "\t", "<|im_start|>", "<|im_end|>", "<s>", "</s>", "<unk>",
    "user", "assistant", "system", "\x1e", "\x1f", "\xC3\xA9", "\xE2\x82\xAC", "\xF0\x9F\x98\x80",
    "\xCE\xA9", "\xC3", "\xE2\x82", "\xF0\x9F", "\x80", "\xFF", "root ::= ", "\"yes\"", " | ", "[a-z]+",
    "(", ")", "*", "::=", "{{", "}}", "{%", "%}", "0", "-1", "1e309", "nan", ",", ",,", "0.5",
};

/* Random text up to about max bytes, never with a zero byte inside. */
static char *random_text(int max)
{
    struct buf b = { 0 };
    puts_(&b, "");
    int target = below(max + 1);
    while ((int)b.n < target) {
        switch (below(4)) {
        case 0: {
            char c = (char)(1 + below(255));
            put(&b, &c, 1);
            break;
        }
        case 1: {
            char c = (char)('a' + below(26));
            put(&b, &c, 1);
            break;
        }
        default:
            puts_(&b, k_pieces[below((int)(sizeof k_pieces / sizeof k_pieces[0]))]);
        }
    }
    return b.p;
}

static void record(struct buf *b, const char *name, const char *value)
{
    puts_(b, name);
    puts_(b, "\x1f");
    puts_(b, value);
    puts_(b, "\x1e");
}

/* Options for aix_generate: mostly sensible, sometimes not. maxTokens is
 * nearly always there and small, so a run is seconds, not minutes. */
static char *random_options(void)
{
    struct buf b = { 0 };
    puts_(&b, "");
    char num[64];
    if (below(12) != 0) {
        snprintf(num, sizeof num, "%d", 1 + below(40));
        record(&b, "maxTokens", num);
    }
    static const char *const names[] = { "temperature", "topK", "topP", "minP", "repeatPenalty",
                                         "repeatLastN", "seed", "stop", "grammar" };
    int n = below(5);
    for (int i = 0; i < n; i++) {
        const char *name = names[below(9)];
        if (below(30) == 0) name = "noSuchOption";
        char *v = NULL;
        switch (below(6)) {
        case 0: snprintf(num, sizeof num, "%g", (double)below(2000) / 100.0 - 2.0); break;
        case 1: snprintf(num, sizeof num, "%d", below(100)); break;
        case 2: snprintf(num, sizeof num, "%.3f", (double)below(1000) / 1000.0); break;
        case 3: v = random_text(20); break;
        case 4:
            if (strcmp(name, "grammar") == 0) {
                static const char *const g[] = { "root ::= \"yes\" | \"no\"", "root ::= [a-z]+", "root ::= (",
                                                 "root ::= \"a\" root", "not a grammar", "root ::= [^\\x00]*" };
                snprintf(num, sizeof num, "%s", g[below(6)]);
            } else {
                snprintf(num, sizeof num, "%s", below(2) ? "e" : "a\nb\n\n");
            }
            break;
        default: num[0] = 0;
        }
        record(&b, name, v ? v : num);
        free(v);
    }
    return b.p;
}

static char *random_messages(void)
{
    struct buf b = { 0 };
    puts_(&b, "");
    int n = below(5);
    static const char *const roles[] = { "system", "user", "assistant", "user", "nobody", "" };
    for (int i = 0; i < n; i++) {
        char *t = random_text(60);
        if (below(10) == 0) {
            puts_(&b, t); /* a record with no separator at all */
            puts_(&b, "\x1e");
        } else {
            record(&b, roles[below(6)], t);
        }
        free(t);
    }
    return b.p;
}

static char *random_vector(void)
{
    struct buf b = { 0 };
    puts_(&b, "");
    int n = below(6);
    for (int i = 0; i < n; i++) {
        char num[40];
        if (i) puts_(&b, ",");
        switch (below(8)) {
        case 0: puts_(&b, "x"); break;
        case 1: puts_(&b, "1e400"); break;
        case 2: puts_(&b, ""); break;
        default: snprintf(num, sizeof num, "%g", (double)below(2001) / 1000.0 - 1.0); puts_(&b, num);
        }
    }
    return b.p;
}

/* ------------------------------------------------------------------ files */

static unsigned char *s_model = NULL; /* tiny.gguf's bytes */
static size_t s_model_len = 0;

static unsigned char *slurp(const char *path, size_t *len)
{
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    unsigned char *p = (unsigned char *)need(malloc(n > 0 ? (size_t)n : 1));
    size_t got = fread(p, 1, (size_t)n, f);
    fclose(f);
    *len = got;
    return p;
}

static void spill(const char *path, const unsigned char *p, size_t n)
{
    FILE *f = fopen(path, "wb");
    if (!f) {
        printf("FAIL: cannot write %s\n", path);
        exit(1);
    }
    if (n) fwrite(p, 1, n, f);
    fclose(f);
}

static char s_damaged_model[1024];
static char s_damaged_audio[1024];

/* A model cut short, or with bytes changed before its tensors start (the
 * header, the key-value table, the tensor table: what llama.cpp's reader
 * checks), or nothing like a model. Loading it must be refused, or work. */
static void damaged_model(void)
{
    size_t n = s_model_len;
    unsigned char *p = (unsigned char *)need(malloc(n));
    memcpy(p, s_model, n);
    switch (below(4)) {
    case 0: n = (size_t)below((int)n); break;
    case 1: {
        /* the tables end before the tensors' data: the first 48 KB here */
        size_t span = n < 49152 ? n : 49152;
        int k = 1 + below(4);
        for (int i = 0; i < k; i++) {
            size_t at = (size_t)below((int)span);
            p[at] = (unsigned char)next();
        }
        break;
    }
    case 2: {
        /* a number in the key-value table made huge */
        size_t at = 24 + (size_t)below(2000);
        if (at + 8 <= n) memset(p + at, 0xFF, 1 + below(8));
        break;
    }
    default:
        n = (size_t)below(4096);
        for (size_t i = 0; i < n; i++) p[i] = (unsigned char)next();
        if (n >= 4 && below(2)) memcpy(p, "GGUF", 4);
    }
    spill(s_damaged_model, p, n);
    free(p);
}

static void damaged_audio(void)
{
    size_t n = (size_t)below(64000);
    unsigned char *p = (unsigned char *)need(malloc(n + 44));
    for (size_t i = 0; i < n + 44; i++) p[i] = (unsigned char)next();
    if (below(2)) {
        /* a WAV header that claims whatever it likes */
        memcpy(p, "RIFF", 4);
        memcpy(p + 8, "WAVEfmt ", 8);
        if (below(2)) memcpy(p + 36, "data", 4);
    }
    spill(s_damaged_audio, p, n + 44);
    free(p);
}

/* ------------------------------------------------------------------ state */

#define MAX_LIVE 4
static int s_models[MAX_LIVE];
static int s_jobs[MAX_LIVE];
static int s_dead[64]; /* handles once live, now freed */
static int s_ndead = 0;
static int s_speech = 0;
static char *s_control = NULL; /* the control call's answer, seed 1 */

static void buried(int h)
{
    if (h > 0) s_dead[s_ndead++ % 64] = h;
}

static int some_handle(const int *live)
{
    switch (below(6)) {
    case 0: return 0;
    case 1: return -1 - below(5);
    case 2: return s_ndead ? s_dead[below(s_ndead < 64 ? s_ndead : 64)] : 7;
    case 3: return (int)(next() & 0x7FFFFFFF);
    default: return live[below(MAX_LIVE)];
    }
}

static int load_model(void)
{
    int context = below(3) ? 0 : 32 + below(600);
    int threads = 1 + below(2);
    int h = aix_model_load(AIX_TEST_MODEL, context, threads);
    HOLD(h > 0 && !has_error(), "the test model loads (%d)", h);
    return h;
}

/* Follow a job to its end: waits and takes at random, a cancel now and
 * then, and the pieces taken must add up to the whole text. */
static void follow_job(int job, int must_cancel, const char *already)
{
    struct buf taken = { 0 };
    puts_(&taken, already ? already : "");
    int cancel_at = must_cancel ? below(3) : below(4) == 0 ? below(5) : -1;
    /* How many steps a job takes depends on the clock, so its waits come
     * from a generator of their own, seeded once from the main one: the
     * calls after it are drawn the same whatever the clock did. */
    uint64_t main_state = s_state;
    s_state = next();
    uint64_t resume = main_state + 0x9E3779B97F4A7C15ull;
    int ended = 0;
    for (int step = 0; step < 4000 && !ended; step++) {
        if (step == cancel_at) HOLD(aix_job_cancel(job) == 1, "a live job can be cancelled");
        int w = aix_job_wait(job, below(3) ? below(20) : 0);
        HOLD(w == 0 || w == 1, "a wait answers 0 or 1, not %d", w);
        int st = aix_job_state(job);
        HOLD(st >= 0 && st <= 3, "a job's state is 0 to 3, not %d", st);
        char *t = copy_text(aix_job_take(job));
        HOLD(!has_error(), "a take of a live job works");
        HOLD(valid_utf8(t), "a take is UTF-8 (%d bytes)", (int)strlen(t));
        puts_(&taken, t);
        free(t);
        if (st != 0) {
            /* one more take: a job may write its last piece as it ends */
            t = copy_text(aix_job_take(job));
            puts_(&taken, t);
            free(t);
            ended = 1;
        }
    }
    if (!ended) {
        HOLD(aix_job_wait(job, 60000) == 1, "a job ends within its time");
        char *t = copy_text(aix_job_take(job));
        puts_(&taken, t);
        free(t);
    }
    char *whole = copy_text(aix_job_text(job));
    HOLD(strcmp(whole, taken.p) == 0, "what was taken (%d bytes) is the whole text (%d bytes)", (int)taken.n,
         (int)strlen(whole));
    HOLD(valid_utf8(whole), "a job's text is UTF-8");
    char *info = copy_text(aix_job_info(job));
    HOLD(strncmp(info, "state\t", 6) == 0 && strstr(info, "\nreason\t") != NULL && strstr(info, "\ntokens\t") != NULL,
         "a job's info has its fields");
    int st = aix_job_state(job);
    HOLD(st == 1 || st == 2 || st == 3, "an ended job is done, failed or cancelled (%d)", st);
    if (st == 2) HOLD(strstr(info, "\nerror\t\n") == NULL, "a failed job says why");
    free(info);
    free(whole);
    free(taken.p);
    s_state = resume;
}

static void follow(int job) { follow_job(job, 0, NULL); }

/* A job left running in a slot: what other calls took from it is kept
 * beside it, so following it to its end can still add up to its text. */
static struct buf s_taken[MAX_LIVE];

static void forget_slot(int slot)
{
    s_jobs[slot] = 0;
    free(s_taken[slot].p);
    s_taken[slot].p = NULL;
    s_taken[slot].n = s_taken[slot].cap = 0;
}

static void follow_slot(int slot)
{
    follow_job(s_jobs[slot], 0, s_taken[slot].p);
}

/* The same prompt, options and seed write the same words: run between
 * rounds, it shows no call left the model in a state that changes them. */
static void control(int model)
{
    const char *opts = "maxTokens\x1f" "24\x1e" "seed\x1f" "7\x1e" "temperature\x1f" "0.8\x1e";
    int job = aix_generate(model, "<|im_start|>user\nhello<|im_end|>\n<|im_start|>assistant\n", opts);
    HOLD(job > 0, "control: the job starts");
    if (job <= 0) return;
    HOLD(aix_job_wait(job, 60000) == 1, "control: the job ends");
    char *t = copy_text(aix_job_text(job));
    HOLD(aix_job_state(job) == 1, "control: the job is done");
    if (!s_control) s_control = t;
    else {
        HOLD(strcmp(t, s_control) == 0, "control: the same words as the first time");
        free(t);
    }
    HOLD(aix_job_free(job) == 1, "control: the job is freed");
}

/* --------------------------------------------------------------- the calls */

static void one_call(void)
{
    int m = some_handle(s_models);
    switch (below(16)) {
    case 0: {
        char *t = random_text(below(8) ? 200 : 2000);
        int n = aix_token_count(m, t);
        HOLD(n >= -1, "a count is -1 or more (%d)", n);
        HOLD((n == -1) == has_error(), "a token count is refused (-1) exactly when it says why");
        free(t);
        break;
    }
    case 1: {
        char *msgs = random_messages();
        static const char *const tmpl[] = { "", "", "chatml", "llama3", "phi3", "gemma", "no-such-template", "{{" };
        /* drawn one by one: the order a compiler evaluates arguments in is its own */
        const char *name = tmpl[below(8)];
        int assistant = below(2);
        char *p = copy_text(aix_chat_prompt(m, msgs, name, assistant));
        HOLD((p[0] == 0) == has_error(), "a chat prompt is empty exactly when refused");
        free(p);
        free(msgs);
        break;
    }
    case 2:
    case 3:
    case 4: {
        char *prompt = random_text(below(10) ? 120 : 1200);
        char *opts = random_options();
        int job = aix_generate(m, prompt, opts);
        HOLD(job >= 0, "a job is a handle or 0 (%d)", job);
        HOLD((job == 0) == has_error(), "a job is refused (0) exactly when it says why");
        if (job > 0) {
            /* while it writes, the model takes no second job and no embedding */
            if (below(3) == 0 && aix_job_state(job) == 0) {
                int again = aix_generate(m, "x", "maxTokens\x1f" "1\x1e");
                if (again > 0) {
                    /* the first had already ended between the two calls */
                    HOLD(aix_job_state(job) != 0, "a second job while one writes is refused");
                    follow(again);
                    aix_job_free(again);
                } else {
                    HOLD(has_error(), "a second job's refusal says why");
                }
            }
            int slot = below(MAX_LIVE);
            if (s_jobs[slot] > 0 && below(2)) {
                follow_slot(slot);
                aix_job_free(s_jobs[slot]);
                buried(s_jobs[slot]);
                forget_slot(slot);
            }
            if (s_jobs[slot] == 0 && below(3) == 0) {
                s_jobs[slot] = job; /* left running, for the other calls to meet */
            } else {
                follow(job);
                HOLD(aix_job_free(job) == 1, "a job is freed");
                buried(job);
            }
        }
        free(opts);
        free(prompt);
        break;
    }
    case 5: {
        char *t = random_text(below(8) ? 100 : 900);
        char *v = copy_text(aix_embed(m, t));
        HOLD((v[0] == 0) == has_error(), "an embedding is empty exactly when refused");
        if (v[0]) {
            double s = aix_similarity(v, v);
            HOLD(!has_error() && fabs(s - 1.0) < 1e-4, "a vector is its own twin (%g)", s);
        }
        free(v);
        free(t);
        break;
    }
    case 6: {
        char *a = random_vector(), *b = below(2) ? random_vector() : NULL;
        double s = aix_similarity(a, b ? b : a);
        HOLD(isfinite(s) && s >= -1.000001 && s <= 1.000001, "a similarity is -1 to 1 (%g)", s);
        free(a);
        free(b);
        break;
    }
    case 7: {
        int j = below(2) ? some_handle(s_jobs) : some_handle(s_models);
        switch (below(7)) {
        case 0: {
            char *t = copy_text(aix_job_take(j));
            for (int i = 0; i < MAX_LIVE; i++)
                if (s_jobs[i] == j && j > 0) puts_(&s_taken[i], t);
            free(t);
            break;
        }
        case 1: { char *t = copy_text(aix_job_text(j)); free(t); break; }
        case 2: {
            int st = aix_job_state(j);
            HOLD(st >= -1 && st <= 3, "a state is -1 to 3 (%d)", st);
            break;
        }
        case 3: { char *t = copy_text(aix_job_info(j)); free(t); break; }
        case 4: {
            int c = aix_job_cancel(j);
            HOLD((c == 0 || c == 1) && (c == 0) == has_error(), "a cancel answers 0 with a reason, or 1 (%d)", c);
            break;
        }
        case 5: {
            int w = aix_job_wait(j, below(2) ? below(5) : -below(5));
            HOLD(w >= -1 && w <= 1, "a wait answers -1, 0 or 1 (%d)", w);
            break;
        }
        default: {
            int live = 0;
            for (int i = 0; i < MAX_LIVE; i++)
                if (s_jobs[i] == j && j > 0) {
                    live = 1;
                    forget_slot(i);
                }
            int r = aix_job_free(j);
            HOLD(r == live, "a job is freed exactly when it was live (%d)", r);
            if (r) buried(j);
        }
        }
        break;
    }
    case 8: {
        char *t = copy_text(aix_model_info(m));
        HOLD((t[0] == 0) == has_error(), "a model's info is empty exactly when refused");
        free(t);
        break;
    }
    case 9: {
        /* free a model, perhaps under its own running job, and load another */
        int slot = below(MAX_LIVE);
        if (s_models[slot] > 0) {
            HOLD(aix_model_free(s_models[slot]) == 1, "a live model is freed");
            buried(s_models[slot]);
            for (int i = 0; i < MAX_LIVE; i++)
                if (s_jobs[i] > 0) {
                    /* its job, if it had one, ends: failed or cancelled */
                    HOLD(aix_job_wait(s_jobs[i], 60000) == 1, "a job ends when its model goes");
                }
        }
        s_models[slot] = load_model();
        break;
    }
    case 10: {
        damaged_model();
        int h = aix_model_load(s_damaged_model, 0, 1);
        HOLD(h >= 0 && (h == 0) == has_error(), "a damaged model is refused with a reason, or loads (%d)", h);
        if (h > 0) {
            int job = aix_generate(h, "hello", "maxTokens\x1f" "4\x1e");
            if (job > 0) {
                follow(job);
                aix_job_free(job);
            }
            HOLD(aix_model_free(h) == 1, "a damaged model that loaded is freed");
        }
        break;
    }
    case 11: {
        static const char *const bad[] = { "", "/no/such/file.gguf", AIX_TEST_DIR, AIX_TEST_AUDIO };
        const char *path = bad[below(4)];
        int context = below(3) - 1;
        int threads = below(600) - 50;
        int h = aix_model_load(path, context, threads);
        HOLD(h == 0 && has_error(), "a model that is not one is refused with a reason");
        break;
    }
    case 12: {
        /* speech: real recordings and damaged ones, options at random. The
         * test speech model's weights are placeholders, so on the real
         * recording it writes nonsense until its limit: half a minute of
         * one core, so here that job is always cancelled (the smoke test
         * runs one to its end). */
        if (!s_speech || below(2)) break;
        const char *path = AIX_TEST_AUDIO;
        int real = 1;
        if (below(3)) {
            real = 0;
            damaged_audio();
            path = s_damaged_audio;
        }
        struct buf o = { 0 };
        puts_(&o, "");
        static const char *const lang[] = { "en", "auto", "fr", "xx", "" };
        if (below(2)) record(&o, "language", lang[below(5)]);
        if (below(3) == 0) record(&o, "translate", below(2) ? "true" : "maybe");
        if (below(3) == 0) {
            char *t = random_text(40);
            record(&o, "prompt", t);
            free(t);
        }
        if (below(10) == 0) record(&o, "speed", "2");
        int sp = below(5) ? s_speech : some_handle(s_models);
        int job = aix_transcribe(sp, path, o.p);
        HOLD(job >= 0 && (job == 0) == has_error(), "a transcription is a job or refused with a reason (%d)", job);
        if (job > 0) {
            follow_job(job, real, NULL);
            HOLD(aix_job_free(job) == 1, "a transcription job is freed");
        }
        free(o.p);
        break;
    }
    case 13: {
        int h = below(2) ? s_speech : some_handle(s_models);
        char *t = copy_text(aix_speech_info(h));
        HOLD((t[0] == 0) == has_error(), "a speech model's info is empty exactly when refused");
        free(t);
        break;
    }
    case 14: {
        char *t = copy_text(below(2) ? aix_speech_languages() : below(2) ? aix_chat_templates() : aix_system_info());
        HOLD(t[0] != 0 && !has_error(), "the lists answer");
        free(t);
        break;
    }
    default: {
        /* a job left running meets the end of its round */
        int slot = below(MAX_LIVE);
        if (s_jobs[slot] > 0) {
            follow_slot(slot);
            HOLD(aix_job_free(s_jobs[slot]) == 1, "a running job is freed");
            buried(s_jobs[slot]);
            forget_slot(slot);
        }
    }
    }
}

static void run(uint64_t seed, int iterations)
{
    s_state = s_seed = seed;
    s_call = 0;
    for (int i = 0; i < MAX_LIVE; i++) {
        s_models[i] = i < 2 ? load_model() : 0;
        s_jobs[i] = 0;
    }
    for (int i = 0; i < iterations; i++) {
        s_call = i + 1;
        one_call();
        if (i % 50 == 0) {
            int c = aix_model_load(AIX_TEST_MODEL, 0, 1);
            control(c);
            aix_model_free(c);
        }
    }
    if (below(2)) {
        /* free_all with jobs still running */
        HOLD(aix_free_all() >= 0, "free_all answers");
    } else {
        for (int i = 0; i < MAX_LIVE; i++) {
            if (s_jobs[i] > 0) {
                follow_slot(i);
                aix_job_free(s_jobs[i]);
            }
            if (s_models[i] > 0) aix_model_free(s_models[i]);
        }
    }
    for (int i = 0; i < MAX_LIVE; i++) {
        s_models[i] = 0;
        forget_slot(i);
    }
    if (s_speech) {
        aix_speech_free(s_speech);
        s_speech = 0;
    }
}

int main(int argc, char **argv)
{
    HOLD(aix_abi_version() == 1, "the shim's ABI is 1");
    s_model = slurp(AIX_TEST_MODEL, &s_model_len);
    if (!s_model || s_model_len < 1024) {
        printf("FAIL: no test model at %s\n", AIX_TEST_MODEL);
        return 1;
    }
    /* Named by the process: two runs at once (ctest -j, a sweep of seeds)
     * must not rewrite a file the other has mapped, which ends it with
     * SIGBUS inside llama.cpp, as two sweeps sharing one name did. */
    snprintf(s_damaged_model, sizeof s_damaged_model, "%s/fuzz-model-%d.gguf", AIX_TEST_DIR, (int)fuzz_pid());
    snprintf(s_damaged_audio, sizeof s_damaged_audio, "%s/fuzz-audio-%d.wav", AIX_TEST_DIR, (int)fuzz_pid());
    uint64_t first = 1, last = 3;
    int iterations = 400;
    if (argc > 1) first = last = strtoull(argv[1], NULL, 10);
    if (argc > 2) iterations = atoi(argv[2]);
    for (uint64_t seed = first; seed <= last; seed++) {
        if (AIX_TEST_SPEECH[0]) {
            s_speech = aix_speech_load(AIX_TEST_SPEECH, 0);
            HOLD(s_speech > 0, "the test speech model loads");
        }
        run(seed, iterations);
        printf("seed %llu: %d held so far, %d failed\n", (unsigned long long)seed, s_held, s_failed);
        fflush(stdout);
    }
    HOLD(aix_free_all() == 0, "nothing survived the rounds");
    remove(s_damaged_model);
    remove(s_damaged_audio);
    free(s_model);
    free(s_control);
    printf("aixt fuzz: %d held, %d failed (%s)\n", s_held, s_failed, aix_library_version());
    return s_failed == 0 ? 0 : 1;
}
