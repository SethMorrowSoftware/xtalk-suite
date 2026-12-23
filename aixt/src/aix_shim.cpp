/*
 * aix_shim.cpp - aixt's C shim: llama.cpp (language models) and whisper.cpp
 * (speech to text) behind a flat C ABI that OpenXTalk's LiveCode Builder
 * binding (src/aixt.lcb) can call.
 *
 * THE RULES THIS FILE KEEPS (the xTalk suite's, cited by number):
 *  1. No script runs on a foreign thread. A generation runs on a worker
 *     thread of its own, and the script asks for what it has written so far
 *     (aix_job_take) on its own timer. Nothing here calls back.
 *  2. The exception firewall. Every extern "C" body is AIX_GUARD; nothing
 *     crosses the FFI but a return value.
 *  3. Only text crosses: a prompt in, the words out, small records of
 *     numbers. Model weights stay in the library's memory.
 *  4. Generation-tagged integer handles, checked before use: a handle that
 *     was freed is refused, never reused for something else.
 *
 * Every function is called by the engine on its one thread. The handle
 * tables live on that thread only; a worker owns a shared_ptr to its job
 * and model, so freeing a handle while its worker runs cancels it and waits
 * for it, and nothing is freed under a running thread.
 *
 * Strings returned to the binding live in a buffer of this file until the
 * next call that returns a string: the binding reads each as a Pointer and
 * copies it at once, with the length aix_text_length gives (a model may
 * write a zero byte). Never as a ZString, which the engine would free (the
 * suite's engine note 6.18).
 *
 * A file name arrives as UTF-8 and is opened through ggml_fopen, which on
 * Windows opens it by its wide name, so a model in a folder named in any
 * language loads (llama.cpp opens its files the same way).
 */

#include "gguf.h"
#include "llama.h"
#include "whisper.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <clocale>
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <unordered_set>
#include <vector>

#if defined(_WIN32)
#define AIX_EXPORT __declspec(dllexport)
#else
#define AIX_EXPORT __attribute__((visibility("default")))
#endif
#define AIX_API extern "C" AIX_EXPORT

/* The ABI the binding checks before its first real call. Bump it with any
 * change to a signature or to what a call means, and rebuild every
 * committed library (suite rule 5). */
#define AIX_ABI_VERSION 1
#define AIX_VERSION "0.1.0"
#ifndef AIX_LLAMA_TAG
#define AIX_LLAMA_TAG "unknown"
#endif

/* miniaudio's decoder, compiled in src/aix_audio.c: any WAV, MP3 or FLAC
 * file as 16 kHz mono float, which is what whisper.cpp hears. */
extern "C" int aix_audio_decode_16k(const char *path, float **samples, size_t *count, char *why, size_t why_size);
extern "C" void aix_audio_free(float *samples);

namespace {

/* ---------------------------------------------------------------- errors */

std::string g_error;      // the reason the last failing call gave
std::string g_out;        // the text the last string-returning call gave

struct Refusal : std::runtime_error {
    explicit Refusal(const std::string &what) : std::runtime_error(what) {}
};

[[noreturn]] void refuse(const std::string &why) { throw Refusal(why); }

const char *out(std::string s) {
    g_out = std::move(s);
    return g_out.c_str();
}

/* The body is the macro's variadic tail, so its commas need no brackets. */
#define AIX_GUARD(errval, ...)                                               \
    try {                                                                    \
        g_error.clear();                                                     \
        __VA_ARGS__                                                          \
    } catch (const Refusal &e) {                                             \
        g_error = e.what();                                                  \
        return errval;                                                       \
    } catch (const std::bad_alloc &) {                                       \
        g_error = "out of memory";                                           \
        return errval;                                                       \
    } catch (const std::exception &e) {                                      \
        g_error = std::string("an unexpected error in aixt: ") + e.what();  \
        return errval;                                                       \
    } catch (...) {                                                          \
        g_error = "an unexpected error in aixt";                             \
        return errval;                                                       \
    }

/* llama.cpp reports what went wrong (a file that is not a model, a
 * tensor missing) only to its log. The last error line it logged is kept,
 * so a refusal can say why; nothing is printed. */
std::mutex g_log_mu;
std::string g_log_last;

void on_log(enum ggml_log_level level, const char *text, void *) {
    if (level < GGML_LOG_LEVEL_ERROR || text == nullptr) return;
    std::lock_guard<std::mutex> lk(g_log_mu);
    std::string t(text);
    while (!t.empty() && (t.back() == '\n' || t.back() == '\r')) t.pop_back();
    if (!t.empty()) g_log_last = t;
}

std::string take_log() {
    std::lock_guard<std::mutex> lk(g_log_mu);
    std::string t;
    t.swap(g_log_last);
    return t;
}

std::once_flag g_init_once;

void init_backend() {
    std::call_once(g_init_once, [] {
        llama_log_set(on_log, nullptr);
        whisper_log_set(on_log, nullptr);
        llama_backend_init();
    });
}

/* ------------------------------------------------------------ the tables */

/* Rule 4. A handle is (generation << 12) | (slot + 1): slot 0 is handle
 * 1, a freed slot's generation moves on, so its old handle never matches
 * again. 4095 objects of a kind at once; generations wrap below 2^19 so a
 * handle stays a positive 32-bit integer. */
template <class T> class Table {
  public:
    int add(std::shared_ptr<T> p) {
        size_t i = 0;
        while (i < slots_.size() && slots_[i].obj) i++;
        if (i == slots_.size()) {
            if (slots_.size() >= 4095) refuse("too many open at once (4095)");
            slots_.push_back(Slot());
        }
        slots_[i].obj = std::move(p);
        return (int)((slots_[i].gen << 12) | (uint32_t)(i + 1));
    }
    std::shared_ptr<T> get(int h) const {
        if (h <= 0) return nullptr;
        uint32_t idx = ((uint32_t)h & 0xFFF);
        uint32_t gen = (uint32_t)h >> 12;
        if (idx == 0 || idx > slots_.size()) return nullptr;
        const Slot &s = slots_[idx - 1];
        if (!s.obj || s.gen != gen) return nullptr;
        return s.obj;
    }
    std::shared_ptr<T> remove(int h) {
        std::shared_ptr<T> p = get(h);
        if (!p) return nullptr;
        Slot &s = slots_[((uint32_t)h & 0xFFF) - 1];
        s.obj.reset();
        s.gen = (s.gen + 1) & 0x7FFFF;
        if (s.gen == 0) s.gen = 1;
        return p;
    }
    std::vector<int> handles() const {
        std::vector<int> v;
        for (size_t i = 0; i < slots_.size(); i++)
            if (slots_[i].obj) v.push_back((int)((slots_[i].gen << 12) | (uint32_t)(i + 1)));
        return v;
    }

  private:
    struct Slot {
        uint32_t gen = 1;
        std::shared_ptr<T> obj;
    };
    std::vector<Slot> slots_;
};

/* ----------------------------------------------------------------- model */

struct Model {
    llama_model *model = nullptr;
    llama_context *ctx = nullptr;   // for generation
    llama_context *ectx = nullptr;  // for embeddings, made on first use
    std::mutex mu;                  // held by a job for its whole run
    std::atomic<bool> busy{false};
    std::atomic<bool> *cancel = nullptr;  // the running job's flag, under mu
    int n_ctx = 0;
    int threads = 0;
    std::string path;

    ~Model() {
        if (ectx) llama_free(ectx);
        if (ctx) llama_free(ctx);
        if (model) llama_model_free(model);
    }
};

Table<Model> g_models;

/* A speech model: whisper.cpp's context, one transcription at a time. */
struct Speech {
    whisper_context *ctx = nullptr;
    std::mutex mu;
    std::atomic<bool> busy{false};
    int threads = 0;
    std::string path;

    ~Speech() {
        if (ctx) whisper_free(ctx);
    }
};

Table<Speech> g_speech;

std::shared_ptr<Model> need_model(int h) {
    auto m = g_models.get(h);
    if (!m) refuse("no model is loaded with handle " + std::to_string(h));
    return m;
}

int default_threads() {
    unsigned n = std::thread::hardware_concurrency();
    if (n == 0) n = 4;
    /* Generation is bound by memory bandwidth: past the physical cores more
     * threads only contend. Half the logical processors, at most 8, is the
     * llama.cpp guidance for a machine whose topology is unknown. */
    n = n > 1 ? n / 2 : 1;
    return (int)std::min(8u, std::max(1u, n));
}

std::vector<llama_token> tokenize(const llama_vocab *vocab, const std::string &text, bool add_special) {
    int n = -llama_tokenize(vocab, text.data(), (int32_t)text.size(), nullptr, 0, add_special, true);
    if (n < 0) n = -n;
    std::vector<llama_token> toks((size_t)n);
    if (n > 0) {
        int got = llama_tokenize(vocab, text.data(), (int32_t)text.size(), toks.data(), n, add_special, true);
        if (got < 0) refuse("the text could not be split into tokens");
        toks.resize((size_t)got);
    }
    return toks;
}

std::string piece(const llama_vocab *vocab, llama_token t) {
    char buf[256];
    int n = llama_token_to_piece(vocab, t, buf, sizeof(buf), 0, false);
    if (n < 0) {
        std::string big((size_t)(-n), '\0');
        n = llama_token_to_piece(vocab, t, &big[0], -n, 0, false);
        if (n < 0) return std::string();
        big.resize((size_t)n);
        return big;
    }
    return std::string(buf, (size_t)n);
}

/* Feed tokens into ctx's sequence 0 from position pos, in batches of at
 * most n_batch, asking for logits (or embeddings) of the last token only,
 * or of every token when all_out. Returns llama_process's result. */
int feed(llama_context *ctx, llama_batch_ext *batch, const llama_token *toks, size_t n, llama_pos pos,
         bool all_out) {
    size_t cap = llama_n_batch(ctx);
    if (cap == 0) cap = 512;
    size_t at = 0;
    while (at < n) {
        size_t take = std::min(cap, n - at);
        llama_batch_ext_clear(batch);
        for (size_t i = 0; i < take; i++) {
            int32_t idx = llama_batch_ext_add_token(batch, 0, toks[at + i]);
            if (idx < 0) return -1;
            llama_pos p = pos + (llama_pos)(at + i);
            llama_batch_ext_set_pos(batch, idx, &p);
            if (all_out || at + i == n - 1) llama_batch_ext_set_output_logits(batch, idx, true);
        }
        int r = llama_process(ctx, LLAMA_PROCESS_TYPE_DECODE, batch);
        if (r != 0) return r;
        at += take;
    }
    return 0;
}

/* ------------------------------------------------------------------- job */

enum JobState { JOB_RUNNING = 0, JOB_DONE = 1, JOB_FAILED = 2, JOB_CANCELLED = 3 };

struct Options {
    int max_tokens = 512;
    float temperature = 0.8f;
    int top_k = 40;
    float top_p = 0.95f;
    float min_p = 0.05f;
    float repeat_penalty = 1.1f;
    int repeat_last_n = 64;
    uint32_t seed = 0;
    bool seed_set = false;
    std::vector<std::string> stops;
    std::string grammar;
};

struct Job {
    std::shared_ptr<Model> model;    // a generation's, or
    std::shared_ptr<Speech> speech;  // a transcription's
    std::thread th;
    std::atomic<int> state{JOB_RUNNING};
    std::atomic<bool> cancel{false};
    std::mutex mu;              // guards the strings below
    std::string pending;        // written, not yet taken
    std::string text;           // all of it, released so far
    std::string error;
    std::string reason;         // why it stopped
    std::string language;       // a transcription's language
    int tokens_in = 0;
    std::atomic<int> tokens_out{0};
    double seconds = 0;

    ~Job() {
        cancel = true;
        if (th.joinable()) th.join();
    }
};

Table<Job> g_jobs;

std::shared_ptr<Job> need_job(int h) {
    auto j = g_jobs.get(h);
    if (!j) refuse("no job has handle " + std::to_string(h));
    return j;
}

/* How many bytes at the end of s are the start of a UTF-8 character whose
 * remaining bytes have not been written yet. Those are held back so the
 * script never receives half a character. */
size_t incomplete_utf8_tail(const std::string &s) {
    size_t n = s.size();
    for (size_t back = 1; back <= 4 && back <= n; back++) {
        unsigned char c = (unsigned char)s[n - back];
        if ((c & 0xC0) == 0x80) continue;      // a continuation byte
        size_t need = (c & 0x80) == 0 ? 1 : (c & 0xE0) == 0xC0 ? 2 : (c & 0xF0) == 0xE0 ? 3 : (c & 0xF8) == 0xF0 ? 4 : 1;
        return need > back ? back : 0;
    }
    return 0;
}

/* s[from, to) as valid UTF-8: a byte that does not begin or continue a
 * well-formed character (a model can write any byte) becomes U+FFFD, and
 * a zero byte is left out, so the script always receives text it can show
 * (found by the fuzz test: the test model wrote its <0x00> token). */
std::string valid_utf8(const std::string &s, size_t from, size_t to) {
    std::string o;
    o.reserve(to - from);
    size_t i = from;
    while (i < to) {
        unsigned char c = (unsigned char)s[i];
        size_t n = c < 0x80 ? 1 : (c >= 0xC2 && c <= 0xDF) ? 2 : (c >= 0xE0 && c <= 0xEF) ? 3 : (c >= 0xF0 && c <= 0xF4) ? 4 : 0;
        bool ok = n > 0 && i + n <= to;
        for (size_t k = 1; ok && k < n; k++) ok = ((unsigned char)s[i + k] & 0xC0) == 0x80;
        if (ok && n == 3) {
            unsigned char d = (unsigned char)s[i + 1];
            ok = !(c == 0xE0 && d < 0xA0) && !(c == 0xED && d >= 0xA0);   // overlong, surrogate
        } else if (ok && n == 4) {
            unsigned char d = (unsigned char)s[i + 1];
            ok = !(c == 0xF0 && d < 0x90) && !(c == 0xF4 && d >= 0x90);   // overlong, past U+10FFFF
        }
        if (ok && c == 0) {
            i++;   // a zero byte (a model's <0x00> token) ends a C string: left out
        } else if (ok) {
            o.append(s, i, n);
            i += n;
        } else {
            o += "\xEF\xBF\xBD";
            i++;
        }
    }
    return o;
}

/* The length of the longest end of s that is the start of a stop text:
 * held back, because the next token may complete the stop. */
size_t partial_stop_tail(const std::string &s, const std::vector<std::string> &stops) {
    size_t best = 0;
    for (const std::string &stop : stops) {
        for (size_t k = std::min(stop.size() - 1, s.size()); k > best; k--) {
            if (s.compare(s.size() - k, k, stop, 0, k) == 0) {
                best = k;
                break;
            }
        }
    }
    return best;
}

bool abort_cb(void *data) { return ((std::atomic<bool> *)data)->load(); }

void run_generation(std::shared_ptr<Job> job, std::string prompt, Options opt) {
    auto t0 = std::chrono::steady_clock::now();
    Model &m = *job->model;
    std::lock_guard<std::mutex> lk(m.mu);
    llama_sampler *smpl = nullptr;
    llama_batch_ext *batch = nullptr;
    std::string produced;   // every byte generated, stops included
    size_t released = 0;    // how much of produced has been released
    std::string why = "end";
    try {
        const llama_vocab *vocab = llama_model_get_vocab(m.model);
        llama_memory_clear(llama_get_memory(m.ctx), true);
        llama_set_abort_callback(m.ctx, abort_cb, &job->cancel);
        std::vector<llama_token> toks = tokenize(vocab, prompt, true);
        job->tokens_in = (int)toks.size();
        if (toks.empty()) refuse("the prompt is empty");
        if ((int)toks.size() >= m.n_ctx)
            refuse("the prompt is " + std::to_string(toks.size()) + " tokens, and the model was loaded with room for " +
                   std::to_string(m.n_ctx) + ": load it with a larger context or shorten the prompt");
        batch = llama_batch_ext_init(m.ctx);
        if (!batch) refuse("llama.cpp could not make a batch");

        auto sp = llama_sampler_chain_default_params();
        smpl = llama_sampler_chain_init(sp);
        if (!opt.grammar.empty()) {
            llama_sampler *g = llama_sampler_init_grammar(vocab, opt.grammar.c_str(), "root");
            if (!g) {
                std::string l = take_log();
                refuse("the grammar could not be read" + (l.empty() ? std::string() : ": " + l));
            }
            llama_sampler_chain_add(smpl, g);
        }
        if (opt.repeat_penalty != 1.0f && opt.repeat_last_n != 0)
            llama_sampler_chain_add(smpl, llama_sampler_init_penalties(llama_vocab_n_tokens(vocab), opt.repeat_last_n,
                                                                       opt.repeat_penalty, 0.0f, 0.0f));
        if (opt.temperature <= 0.0f) {
            llama_sampler_chain_add(smpl, llama_sampler_init_greedy());
        } else {
            if (opt.top_k > 0) llama_sampler_chain_add(smpl, llama_sampler_init_top_k(opt.top_k));
            if (opt.top_p < 1.0f) llama_sampler_chain_add(smpl, llama_sampler_init_top_p(opt.top_p, 1));
            if (opt.min_p > 0.0f) llama_sampler_chain_add(smpl, llama_sampler_init_min_p(opt.min_p, 1));
            llama_sampler_chain_add(smpl, llama_sampler_init_temp(opt.temperature));
            llama_sampler_chain_add(smpl, llama_sampler_init_dist(opt.seed_set ? opt.seed : LLAMA_DEFAULT_SEED));
        }

        int r = feed(m.ctx, batch, toks.data(), toks.size(), 0, false);
        if (r == 2 || job->cancel) {
            why = "cancelled";
        } else if (r != 0) {
            std::string l = take_log();
            refuse("llama.cpp could not read the prompt (" + std::to_string(r) + ")" + (l.empty() ? "" : ": " + l));
        }
        llama_pos pos = (llama_pos)toks.size();
        while (why == "end") {
            if (job->cancel) { why = "cancelled"; break; }
            if (job->tokens_out >= opt.max_tokens) { why = "length"; break; }
            if (pos >= m.n_ctx) { why = "context"; break; }
            llama_token t = llama_sampler_sample(smpl, m.ctx, -1);
            if (llama_vocab_is_eog(vocab, t)) break;
            job->tokens_out++;
            produced += piece(vocab, t);
            /* A stop text ends the answer, and is not part of it. */
            size_t cut = std::string::npos;
            for (const std::string &s : opt.stops) {
                size_t at = produced.find(s, released > s.size() ? released - s.size() : 0);
                if (at != std::string::npos && at < cut) cut = at;
            }
            size_t upto;
            if (cut != std::string::npos) {
                produced.resize(cut);
                upto = produced.size();
                why = "stop";
            } else {
                size_t hold = std::max(incomplete_utf8_tail(produced), partial_stop_tail(produced, opt.stops));
                upto = produced.size() - hold;
            }
            if (upto > released) {
                std::string chunk = valid_utf8(produced, released, upto);
                std::lock_guard<std::mutex> jl(job->mu);
                job->pending += chunk;
                job->text += chunk;
                released = upto;
            }
            if (why != "end") break;
            r = feed(m.ctx, batch, &t, 1, pos, false);
            if (r == 2 || job->cancel) { why = "cancelled"; break; }
            if (r == 1) { why = "context"; break; }
            if (r != 0) {
                std::string l = take_log();
                refuse("llama.cpp stopped generating (" + std::to_string(r) + ")" + (l.empty() ? "" : ": " + l));
            }
            pos++;
        }
        /* What was held back as a possible stop, or as half a character,
         * is released at the end (an unfinished character is dropped). */
        if (why != "stop" && released < produced.size()) {
            std::string chunk = valid_utf8(produced, released, produced.size() - incomplete_utf8_tail(produced));
            std::lock_guard<std::mutex> jl(job->mu);
            job->pending += chunk;
            job->text += chunk;
        }
        if (why == "end") why = "done";
    } catch (const Refusal &e) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = e.what();
        why = "error";
    } catch (const std::bad_alloc &) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = "out of memory";
        why = "error";
    } catch (const std::exception &e) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = std::string("an unexpected error in aixt: ") + e.what();
        why = "error";
    } catch (...) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = "an unexpected error in aixt";
        why = "error";
    }
    llama_set_abort_callback(m.ctx, nullptr, nullptr);
    if (smpl) llama_sampler_free(smpl);
    if (batch) llama_batch_ext_free(batch);
    {
        std::lock_guard<std::mutex> jl(job->mu);
        job->reason = why;
        job->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
    m.busy = false;
    job->state = why == "error" ? JOB_FAILED : why == "cancelled" ? JOB_CANCELLED : JOB_DONE;
}

/* ---------------------------------------------------------- transcribing */

struct SpeechOptions {
    std::string language = "auto";
    bool translate = false;
    std::string prompt;
};

std::string ms_text(int64_t centiseconds) { return std::to_string(centiseconds * 10); }

/* whisper.cpp calls this on the worker thread as each piece of speech is
 * written: each becomes a line "start TAB end TAB text" (milliseconds). */
void on_segment(whisper_context *ctx, whisper_state *, int n_new, void *data) {
    Job *job = (Job *)data;
    int n = whisper_full_n_segments(ctx);
    std::string lines;
    for (int i = n - n_new; i < n; i++) {
        if (i < 0) continue;
        const char *t = whisper_full_get_segment_text(ctx, i);
        std::string text = t ? t : "";
        for (char &c : text)
            if (c == '\t' || c == '\n' || c == '\r') c = ' ';
        size_t a = text.find_first_not_of(' ');
        text = a == std::string::npos ? std::string() : text.substr(a);
        std::string line = ms_text(whisper_full_get_segment_t0(ctx, i)) + "\t" + ms_text(whisper_full_get_segment_t1(ctx, i)) +
                           "\t" + valid_utf8(text, 0, text.size() - incomplete_utf8_tail(text)) + "\n";
        lines += line;
        job->tokens_out++;
    }
    std::lock_guard<std::mutex> lk(job->mu);
    job->pending += lines;
    job->text += lines;
}

bool on_encoder_begin(whisper_context *, whisper_state *, void *data) { return !((Job *)data)->cancel.load(); }

bool on_abort(void *data) { return ((Job *)data)->cancel.load(); }

void run_transcription(std::shared_ptr<Job> job, std::string audio, SpeechOptions opt) {
    auto t0 = std::chrono::steady_clock::now();
    Speech &sp = *job->speech;
    std::lock_guard<std::mutex> lk(sp.mu);
    std::string why = "done";
    float *pcm = nullptr;
    size_t count = 0;
    try {
        char err[256] = {0};
        if (aix_audio_decode_16k(audio.c_str(), &pcm, &count, err, sizeof err) != 0) refuse(err);
        if (count < 1600) refuse("the recording is shorter than a tenth of a second");
        job->tokens_in = (int)(count / 16);   // its length in milliseconds
        whisper_full_params wp = whisper_full_default_params(WHISPER_SAMPLING_GREEDY);
        wp.n_threads = sp.threads;
        wp.print_progress = false;
        wp.print_realtime = false;
        wp.print_timestamps = false;
        wp.print_special = false;
        wp.translate = opt.translate;
        wp.language = opt.language.c_str();
        wp.detect_language = false;
        wp.initial_prompt = opt.prompt.empty() ? nullptr : opt.prompt.c_str();
        wp.new_segment_callback = on_segment;
        wp.new_segment_callback_user_data = job.get();
        wp.encoder_begin_callback = on_encoder_begin;
        wp.encoder_begin_callback_user_data = job.get();
        wp.abort_callback = on_abort;
        wp.abort_callback_user_data = job.get();
        int r = whisper_full(sp.ctx, wp, pcm, (int)count);
        if (job->cancel) why = "cancelled";
        else if (r != 0) {
            std::string l = take_log();
            refuse("whisper.cpp could not transcribe the recording (" + std::to_string(r) + ")" + (l.empty() ? "" : ": " + l));
        }
        int lang = whisper_full_lang_id(sp.ctx);
        const char *ls = lang >= 0 ? whisper_lang_str(lang) : nullptr;
        std::lock_guard<std::mutex> jl(job->mu);
        job->language = ls ? ls : "";
    } catch (const Refusal &e) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = e.what();
        why = "error";
    } catch (const std::bad_alloc &) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = "out of memory";
        why = "error";
    } catch (const std::exception &e) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = std::string("an unexpected error in aixt: ") + e.what();
        why = "error";
    } catch (...) {
        std::lock_guard<std::mutex> jl(job->mu);
        job->error = "an unexpected error in aixt";
        why = "error";
    }
    if (pcm) aix_audio_free(pcm);
    {
        std::lock_guard<std::mutex> jl(job->mu);
        job->reason = why;
        job->seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    }
    sp.busy = false;
    job->state = why == "error" ? JOB_FAILED : why == "cancelled" ? JOB_CANCELLED : JOB_DONE;
}

/* Options arrive as records "name" US "value" RS (0x1F, 0x1E), the
 * binding's encoding of a script array, so a value may hold any text. */
std::vector<std::pair<std::string, std::string>> records(const char *s) {
    std::vector<std::pair<std::string, std::string>> v;
    if (!s) return v;
    std::string all(s), rec;
    size_t at = 0;
    while (at <= all.size()) {
        size_t end = all.find('\x1e', at);
        if (end == std::string::npos) end = all.size();
        rec = all.substr(at, end - at);
        if (!rec.empty()) {
            size_t us = rec.find('\x1f');
            if (us == std::string::npos) v.emplace_back(rec, std::string());
            else v.emplace_back(rec.substr(0, us), rec.substr(us + 1));
        }
        at = end + 1;
    }
    return v;
}

/* Numbers cross the ABI as text with a "." for the decimal point, whatever the
 * process's locale says. strtod and printf follow LC_NUMERIC, and an engine
 * built on GTK may leave the user's in place: under a German one "0.8" stops
 * at the "." (so temperature 0.8 was "not a number") and an embedding was
 * written "0,12,0,34", twice the items it holds. So the point is swapped on
 * the way in and on the way out, and under the "C" locale nothing changes. */
std::string decimal_point() {
    const struct lconv *lc = std::localeconv();
    return (lc && lc->decimal_point && lc->decimal_point[0]) ? lc->decimal_point : ".";
}

/* strtod over text that writes its point as ".": true and the number when it
 * read at least a digit, with *rest the offset in `text` where it stopped. The
 * locale's own point is never read as one: "0,8" stops at the comma in every
 * locale, as it does in "C". */
bool read_number(const std::string &text, double *out, size_t *rest) {
    const std::string point = decimal_point();
    if (point == ".") {
        char *end = nullptr;
        *out = std::strtod(text.c_str(), &end);
        *rest = (size_t)(end - text.c_str());
        return end != text.c_str();
    }
    std::string local = text.substr(0, text.find(point));
    size_t dot = local.find('.');
    if (dot != std::string::npos) local.replace(dot, 1, point);
    char *end = nullptr;
    *out = std::strtod(local.c_str(), &end);
    size_t used = (size_t)(end - local.c_str());
    /* back to an offset in the caller's text: past the point, the two differ
     * by the point's length less the one of "." */
    if (dot != std::string::npos && used > dot) used -= point.size() - 1;
    *rest = used;
    return end != local.c_str();
}

/* snprintf of one double with `format`, the point written as ".". */
std::string write_number(const char *format, double d) {
    char buf[64];
    std::snprintf(buf, sizeof buf, format, d);
    std::string s = buf;
    const std::string point = decimal_point();
    if (point != ".") {
        size_t at = s.find(point);
        if (at != std::string::npos) s.replace(at, point.size(), ".");
    }
    return s;
}

double number(const std::string &name, const std::string &v, double lo, double hi) {
    double d = 0;
    size_t end = 0;
    bool read = read_number(v, &d, &end);
    while (end < v.size() && v[end] == ' ') end++;
    if (!read || end != v.size() || !std::isfinite(d))
        refuse("the option " + name + " is not a number: " + v);
    if (d < lo || d > hi)
        refuse("the option " + name + " is " + write_number("%g", d) + ", outside " + write_number("%g", lo) +
               " to " + write_number("%g", hi));
    return d;
}

Options parse_options(const char *s) {
    Options o;
    for (auto &kv : records(s)) {
        const std::string &k = kv.first, &v = kv.second;
        if (k == "maxTokens") o.max_tokens = (int)number(k, v, 1, 1000000);
        else if (k == "temperature") o.temperature = (float)number(k, v, 0, 10);
        else if (k == "topK") o.top_k = (int)number(k, v, 0, 1000000);
        else if (k == "topP") o.top_p = (float)number(k, v, 0, 1);
        else if (k == "minP") o.min_p = (float)number(k, v, 0, 1);
        else if (k == "repeatPenalty") o.repeat_penalty = (float)number(k, v, 0.01, 10);
        else if (k == "repeatLastN") o.repeat_last_n = (int)number(k, v, 0, 100000);
        else if (k == "seed") { o.seed = (uint32_t)number(k, v, 0, 4294967294.0); o.seed_set = true; }
        else if (k == "stop") {
            size_t at = 0;
            while (at <= v.size()) {
                size_t end = v.find('\n', at);
                if (end == std::string::npos) end = v.size();
                std::string one = v.substr(at, end - at);
                if (!one.empty() && one.back() == '\r') one.pop_back();
                if (!one.empty()) o.stops.push_back(one);
                at = end + 1;
            }
        } else if (k == "grammar") o.grammar = v;
        else refuse("there is no option named " + k +
                    " (maxTokens, temperature, topK, topP, minP, repeatPenalty, repeatLastN, seed, stop, grammar)");
    }
    return o;
}

std::string fmt_float(double d) { return write_number("%.7g", d); }

std::vector<double> parse_vector(const char *s) {
    std::vector<double> v;
    if (!s) return v;
    const char *p = s;
    while (*p) {
        /* one item at a time, so that no locale's point can join two */
        const char *comma = std::strchr(p, ',');
        const std::string item = comma ? std::string(p, (size_t)(comma - p)) : std::string(p);
        double d = 0;
        size_t end = 0;
        if (!read_number(item, &d, &end) || !std::isfinite(d)) refuse("a vector is numbers separated by commas");
        while (end < item.size() && item[end] == ' ') end++;
        if (end != item.size()) refuse("a vector is numbers separated by commas");
        v.push_back(d);
        p += item.size();
        if (*p == ',') p++;
    }
    return v;
}

}  // namespace

/* ================================================================ the ABI */

AIX_API int aix_abi_version(void) { return AIX_ABI_VERSION; }

AIX_API const char *aix_library_version(void) {
    AIX_GUARD(out(""), {
        return out(std::string("aixt " AIX_VERSION " (llama.cpp " AIX_LLAMA_TAG ", whisper.cpp ") + whisper_version() + ")");
    })
}

AIX_API const char *aix_last_error(void) {
    /* Not guarded: it must not clear what it reports. */
    try {
        return out(g_error);
    } catch (...) {
        return "";
    }
}

/* How many bytes the text at p holds: the last returned text's own length
 * when p is it (that text may hold a zero byte), otherwise up to its first
 * zero byte. */
AIX_API int aix_text_length(const char *p) {
    try {
        if (p == nullptr) return 0;
        if (p == g_out.c_str()) return (int)std::min(g_out.size(), (size_t)0x7FFFFFFF);
        return (int)std::min(std::strlen(p), (size_t)0x7FFFFFFF);
    } catch (...) {
        return 0;
    }
}

AIX_API const char *aix_system_info(void) {
    AIX_GUARD(out(""), {
        init_backend();
        return out(llama_print_system_info());
    })
}

/* llama.cpp checks a model file's structure and refuses most damage with a
 * reason, but a vocabulary that names one token twice reaches an assert in
 * its loader (llama-vocab.cpp: GGML_ASSERT(id_to_token.size() ==
 * token_to_id.size())), which ends the process. The fuzz test found it with
 * one changed byte. So the token list is read first, with ggml's own GGUF
 * reader (metadata only, no tensors), and a repeated token is refused here.
 * A file whose metadata that reader cannot read is refused too: llama.cpp
 * would read it with the same reader and fail the same way. */
static void check_vocabulary(const char *path) {
    gguf_init_params gp;
    gp.no_alloc = true;
    gp.ctx = nullptr;
    std::unique_ptr<gguf_context, void (*)(gguf_context *)> g(gguf_init_from_file(path, gp), gguf_free);
    if (!g) {
        std::string l = take_log();
        refuse("the model file is damaged: its header could not be read" + (l.empty() ? std::string() : " (" + l + ")"));
    }
    int64_t k = gguf_find_key(g.get(), "tokenizer.ggml.tokens");
    if (k < 0 || gguf_get_kv_type(g.get(), k) != GGUF_TYPE_ARRAY || gguf_get_arr_type(g.get(), k) != GGUF_TYPE_STRING)
        return;   // llama.cpp refuses these itself, with a reason
    size_t n = gguf_get_arr_n(g.get(), k);
    std::unordered_set<std::string> seen;
    seen.reserve(n);
    for (size_t i = 0; i < n; i++) {
        const char *t = gguf_get_arr_str(g.get(), k, i);
        if (!seen.insert(t ? std::string(t) : std::string()).second)
            refuse("the model file is damaged: its vocabulary names token " + std::to_string(i) + " twice");
    }
}

/* A model from a .gguf file. pContext is the room in tokens for a prompt
 * and its answer together (0: 4096, or the model's own if smaller);
 * pThreads 0 picks for this machine. */
AIX_API int aix_model_load(const char *path, int context, int threads) {
    AIX_GUARD(0, {
        if (!path || !*path) refuse("no file was given");
        if (context < 0 || context > 1048576) refuse("the context is a number of tokens from 1 to 1048576, or 0");
        if (threads < 0 || threads > 512) refuse("the threads are a number from 1 to 512, or 0");
        {
            FILE *f = ggml_fopen(path, "rb");
            if (!f) refuse(std::string("there is no file at ") + path);
            char magic[4] = {0, 0, 0, 0};
            size_t got = std::fread(magic, 1, 4, f);
            std::fclose(f);
            if (got != 4 || std::memcmp(magic, "GGUF", 4) != 0)
                refuse("this is not a GGUF model file (llama.cpp's format; most models on Hugging Face have a GGUF version)");
        }
        init_backend();
        take_log();
        check_vocabulary(path);
        take_log();
        auto m = std::make_shared<Model>();
        m->path = path;
        llama_model_params mp = llama_model_default_params();
        mp.n_gpu_layers = 0;
        m->model = llama_model_load_from_file(path, mp);
        if (!m->model) {
            std::string l = take_log();
            refuse("the model could not be loaded" + (l.empty() ? std::string() : ": " + l));
        }
        int train = llama_model_n_ctx_train(m->model);
        int want = context > 0 ? context : 4096;
        if (context == 0 && train > 0 && train < want) want = train;
        m->n_ctx = want;
        m->threads = threads > 0 ? threads : default_threads();
        llama_context_params cp = llama_context_default_params();
        cp.n_ctx = (uint32_t)m->n_ctx;
        cp.n_batch = (uint32_t)std::min(m->n_ctx, 512);
        cp.n_ubatch = cp.n_batch;
        cp.n_seq_max = 1;
        cp.n_threads = m->threads;
        cp.n_threads_batch = m->threads;
        m->ctx = llama_init_from_model(m->model, cp);
        if (!m->ctx) {
            std::string l = take_log();
            refuse("the model loaded, but there was not memory for a context of " + std::to_string(m->n_ctx) +
                   " tokens" + (l.empty() ? std::string() : ": " + l));
        }
        m->n_ctx = (int)llama_n_ctx(m->ctx);
        return g_models.add(m);
    })
}

AIX_API int aix_model_free(int model) {
    AIX_GUARD(0, {
        auto m = g_models.remove(model);
        if (!m) refuse("no model is loaded with handle " + std::to_string(model));
        /* A job still running on it is stopped, and waited for, here: the
         * model's memory is freed when the last of them lets it go. */
        for (int h : g_jobs.handles()) {
            auto j = g_jobs.get(h);
            if (j && j->model == m) {
                j->cancel = true;
                if (j->th.joinable()) j->th.join();
            }
        }
        return 1;
    })
}

/* name TAB value lines: what a stack needs to show or check a model. */
AIX_API const char *aix_model_info(int model) {
    AIX_GUARD(out(""), {
        auto m = need_model(model);
        char desc[256] = {0};
        llama_model_desc(m->model, desc, sizeof desc);
        std::string s;
        s += "description\t" + std::string(desc) + "\n";
        char name[256] = {0};
        if (llama_model_meta_val_str(m->model, "general.name", name, sizeof name) > 0)
            s += "name\t" + std::string(name) + "\n";
        else
            s += "name\t\n";
        s += "parameters\t" + std::to_string(llama_model_n_params(m->model)) + "\n";
        s += "bytes\t" + std::to_string(llama_model_size(m->model)) + "\n";
        s += "context\t" + std::to_string(m->n_ctx) + "\n";
        s += "trainedContext\t" + std::to_string(llama_model_n_ctx_train(m->model)) + "\n";
        s += "embeddingSize\t" + std::to_string(llama_model_n_embd(m->model)) + "\n";
        s += "vocabulary\t" + std::to_string(llama_vocab_n_tokens(llama_model_get_vocab(m->model))) + "\n";
        s += "threads\t" + std::to_string(m->threads) + "\n";
        const char *t = llama_model_chat_template(m->model, nullptr);
        s += std::string("chatTemplate\t") + (t ? "true" : "false") + "\n";
        s += std::string("busy\t") + (m->busy ? "true" : "false");
        return out(s);
    })
}

AIX_API int aix_token_count(int model, const char *text) {
    AIX_GUARD(-1, {
        auto m = need_model(model);
        return (int)tokenize(llama_model_get_vocab(m->model), text ? text : "", false).size();
    })
}

/* The prompt a chat model expects for a conversation: messages are
 * records role US content RS. pTemplate names one of llama.cpp's built-in
 * templates, or is empty for the model's own (ChatML if it has none). */
AIX_API const char *aix_chat_prompt(int model, const char *messages, const char *tmpl_name, int add_assistant) {
    AIX_GUARD(out(""), {
        auto m = need_model(model);
        auto recs = records(messages);
        if (recs.empty()) refuse("there are no messages");
        std::vector<llama_chat_message> msgs;
        for (auto &r : recs) {
            if (r.first != "system" && r.first != "user" && r.first != "assistant")
                refuse("a message's role is system, user or assistant, not " + r.first);
            msgs.push_back({r.first.c_str(), r.second.c_str()});
        }
        const char *tmpl = nullptr;
        std::string want = tmpl_name ? tmpl_name : "";
        if (!want.empty()) tmpl = want.c_str();
        else tmpl = llama_model_chat_template(m->model, nullptr);
        if (!tmpl) tmpl = "chatml";
        std::vector<char> buf(4096);
        int n = llama_chat_apply_template(tmpl, msgs.data(), msgs.size(), add_assistant != 0, buf.data(), (int32_t)buf.size());
        if (n > (int)buf.size()) {
            buf.resize((size_t)n + 1);
            n = llama_chat_apply_template(tmpl, msgs.data(), msgs.size(), add_assistant != 0, buf.data(), (int32_t)buf.size());
        }
        if (n < 0) {
            if (!want.empty()) refuse("llama.cpp has no chat template named " + want);
            refuse("the model's chat template is not one llama.cpp knows: name one, such as chatml, llama3 or phi3");
        }
        /* Some templates fold a system message into the first user message
         * (gemma, for one), so a system message alone writes nothing: an
         * empty prompt is refused here, not handed on as if it worked
         * (found by the fuzz test). */
        if (n == 0) refuse("the chat template wrote nothing for these messages: give it a user message");
        return out(std::string(buf.data(), (size_t)n));
    })
}

/* The template names llama.cpp knows, a line each. */
AIX_API const char *aix_chat_templates(void) {
    AIX_GUARD(out(""), {
        int n = llama_chat_builtin_templates(nullptr, 0);
        std::vector<const char *> names((size_t)std::max(n, 0));
        if (n > 0) llama_chat_builtin_templates(names.data(), names.size());
        std::string s;
        for (const char *t : names) {
            if (!s.empty()) s += "\n";
            s += t;
        }
        return out(s);
    })
}

/* Start writing an answer to pPrompt on a thread of its own. Returns a
 * job handle; aix_job_take gives what it has written so far. One job at a
 * time per model. */
AIX_API int aix_generate(int model, const char *prompt, const char *options) {
    AIX_GUARD(0, {
        auto m = need_model(model);
        Options opt = parse_options(options);
        if (!prompt || !*prompt) refuse("the prompt is empty");
        /* A grammar is read here, on the caller's thread, so a mistake in
         * it is this call's refusal and not a job that fails later. */
        if (!opt.grammar.empty()) {
            take_log();
            llama_sampler *g = llama_sampler_init_grammar(llama_model_get_vocab(m->model), opt.grammar.c_str(), "root");
            if (!g) {
                std::string l = take_log();
                refuse("the grammar could not be read" + (l.empty() ? std::string() : ": " + l));
            }
            llama_sampler_free(g);
        }
        bool was = false;
        if (!m->busy.compare_exchange_strong(was, true))
            refuse("the model is already writing an answer: wait for its job to finish, or cancel it");
        auto j = std::make_shared<Job>();
        j->model = m;
        int h;
        try {
            h = g_jobs.add(j);
            j->th = std::thread(run_generation, j, std::string(prompt), opt);
        } catch (...) {
            m->busy = false;
            throw;
        }
        return h;
    })
}

/* What the job has written since the last take (UTF-8). */
AIX_API const char *aix_job_take(int job) {
    AIX_GUARD(out(""), {
        auto j = need_job(job);
        std::string s;
        {
            std::lock_guard<std::mutex> lk(j->mu);
            s.swap(j->pending);
        }
        return out(s);
    })
}

/* Everything the job has written. */
AIX_API const char *aix_job_text(int job) {
    AIX_GUARD(out(""), {
        auto j = need_job(job);
        std::lock_guard<std::mutex> lk(j->mu);
        return out(j->text);
    })
}

/* 0 writing, 1 done, 2 failed, 3 cancelled; -1 for no such job. */
AIX_API int aix_job_state(int job) {
    AIX_GUARD(-1, { return need_job(job)->state.load(); })
}

/* name TAB value lines: state, reason (done, length, stop, context,
 * cancelled, error, or empty while running), error, promptTokens,
 * tokens, seconds, tokensPerSecond. */
AIX_API const char *aix_job_info(int job) {
    AIX_GUARD(out(""), {
        auto j = need_job(job);
        int st = j->state.load();
        std::lock_guard<std::mutex> lk(j->mu);
        static const char *names[] = {"running", "done", "failed", "cancelled"};
        std::string s;
        s += std::string("state\t") + names[st] + "\n";
        s += "reason\t" + (st == JOB_RUNNING ? std::string() : j->reason) + "\n";
        s += "error\t" + j->error + "\n";
        s += "promptTokens\t" + std::to_string(j->tokens_in) + "\n";
        s += "tokens\t" + std::to_string(j->tokens_out.load()) + "\n";
        s += "seconds\t" + (st == JOB_RUNNING ? std::string() : fmt_float(j->seconds)) + "\n";
        double tps = (st != JOB_RUNNING && j->seconds > 0) ? j->tokens_out.load() / j->seconds : 0;
        s += "tokensPerSecond\t" + (st == JOB_RUNNING ? std::string() : fmt_float(tps)) + "\n";
        s += "language\t" + j->language;
        return out(s);
    })
}

/* Ask the job to stop; it stops within a token (or a slice of the
 * prompt), and its state becomes cancelled. */
AIX_API int aix_job_cancel(int job) {
    AIX_GUARD(0, {
        auto j = need_job(job);
        j->cancel = true;
        return 1;
    })
}

/* Wait up to pMilliseconds for the job to finish; 1 if it has. */
AIX_API int aix_job_wait(int job, int milliseconds) {
    AIX_GUARD(-1, {
        auto j = need_job(job);
        if (milliseconds < 0 || milliseconds > 3600000) refuse("the wait is 0 to 3600000 milliseconds");
        auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(milliseconds);
        while (j->state.load() == JOB_RUNNING) {
            if (std::chrono::steady_clock::now() >= until) return 0;
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }
        return 1;
    })
}

/* Free a job, cancelling it first if it is still writing. */
AIX_API int aix_job_free(int job) {
    AIX_GUARD(0, {
        auto j = g_jobs.remove(job);
        if (!j) refuse("no job has handle " + std::to_string(job));
        j->cancel = true;
        if (j->th.joinable()) j->th.join();
        return 1;
    })
}

/* The meaning of pText as numbers, for search by meaning: comma-separated,
 * scaled to length 1 so a dot product is the cosine similarity. Best from
 * an embedding model (nomic-embed, bge, e5 and the like); a chat model
 * gives the mean of its last layer. */
AIX_API const char *aix_embed(int model, const char *text) {
    AIX_GUARD(out(""), {
        auto m = need_model(model);
        if (!text || !*text) refuse("there is no text");
        /* busy is set by aix_generate on this thread before its worker
         * starts, and cleared by the worker as it finishes, still holding
         * the model's lock: so a model that is not busy is at most a moment
         * from free, and the lock below waits only for that moment. */
        if (m->busy) refuse("the model is writing an answer: wait for its job to finish");
        std::lock_guard<std::mutex> lk(m->mu);
        if (!m->ectx) {
            llama_context_params cp = llama_context_default_params();
            cp.n_ctx = (uint32_t)std::min(m->n_ctx, 8192);
            cp.n_batch = cp.n_ctx;
            cp.n_ubatch = cp.n_ctx;
            cp.n_seq_max = 1;
            cp.n_threads = m->threads;
            cp.n_threads_batch = m->threads;
            cp.embeddings = true;
            cp.pooling_type = LLAMA_POOLING_TYPE_UNSPECIFIED;
            m->ectx = llama_init_from_model(m->model, cp);
            if (m->ectx && llama_pooling_type(m->ectx) == LLAMA_POOLING_TYPE_NONE) {
                llama_free(m->ectx);
                cp.pooling_type = LLAMA_POOLING_TYPE_MEAN;
                m->ectx = llama_init_from_model(m->model, cp);
            }
            if (!m->ectx) {
                std::string l = take_log();
                refuse("there was not memory to embed with this model" + (l.empty() ? std::string() : ": " + l));
            }
        }
        const llama_vocab *vocab = llama_model_get_vocab(m->model);
        std::vector<llama_token> toks = tokenize(vocab, text, true);
        if (toks.empty()) refuse("there is no text");
        if (toks.size() > llama_n_ctx(m->ectx))
            refuse("the text is " + std::to_string(toks.size()) + " tokens, longer than the " +
                   std::to_string(llama_n_ctx(m->ectx)) + " this model can embed at once: split it");
        llama_memory_t mem = llama_get_memory(m->ectx);
        if (mem) llama_memory_clear(mem, true);
        llama_batch_ext *batch = llama_batch_ext_init(m->ectx);
        if (!batch) refuse("llama.cpp could not make a batch");
        int r = feed(m->ectx, batch, toks.data(), toks.size(), 0, true);
        llama_batch_ext_free(batch);
        if (r != 0) {
            std::string l = take_log();
            refuse("llama.cpp could not embed the text (" + std::to_string(r) + ")" + (l.empty() ? "" : ": " + l));
        }
        const float *e = llama_get_embeddings_seq(m->ectx, 0);
        if (!e) refuse("the model gave no embedding");
        int n = llama_model_n_embd_out(m->model);
        if (n <= 0) n = llama_model_n_embd(m->model);
        double norm = 0;
        for (int i = 0; i < n; i++) norm += (double)e[i] * e[i];
        norm = std::sqrt(norm);
        if (norm == 0) norm = 1;
        std::string s;
        s.reserve((size_t)n * 12);
        for (int i = 0; i < n; i++) {
            if (i) s += ",";
            s += fmt_float(e[i] / norm);
        }
        return out(s);
    })
}

/* The cosine similarity of two vectors from aix_embed (or any two lists of
 * numbers of one length): 1 is the same meaning, 0 unrelated. */
AIX_API double aix_similarity(const char *a, const char *b) {
    AIX_GUARD(0.0, {
        std::vector<double> x = parse_vector(a), y = parse_vector(b);
        if (x.empty() || x.size() != y.size())
            refuse("the two vectors are not the same length (" + std::to_string(x.size()) + " and " +
                   std::to_string(y.size()) + ")");
        double dot = 0, nx = 0, ny = 0;
        for (size_t i = 0; i < x.size(); i++) {
            dot += x[i] * y[i];
            nx += x[i] * x[i];
            ny += y[i] * y[i];
        }
        if (nx == 0 || ny == 0) return 0.0;
        return dot / (std::sqrt(nx) * std::sqrt(ny));
    })
}

/* Free every job and model: the binding's unload, and a stack's tidy-up. */
AIX_API int aix_free_all(void) {
    AIX_GUARD(0, {
        int n = 0;
        for (int h : g_jobs.handles()) {
            auto j = g_jobs.remove(h);
            if (j) {
                j->cancel = true;
                if (j->th.joinable()) j->th.join();
                n++;
            }
        }
        for (int h : g_models.handles())
            if (g_models.remove(h)) n++;
        for (int h : g_speech.handles())
            if (g_speech.remove(h)) n++;
        return n;
    })
}

/* ============================================================ speech */

/* A whisper.cpp model (ggml-*.bin, from the whisper.cpp project). */
AIX_API int aix_speech_load(const char *path, int threads) {
    AIX_GUARD(0, {
        if (!path || !*path) refuse("no file was given");
        if (threads < 0 || threads > 512) refuse("the threads are a number from 1 to 512, or 0");
        {
            FILE *f = ggml_fopen(path, "rb");
            if (!f) refuse(std::string("there is no file at ") + path);
            unsigned char magic[4] = {0, 0, 0, 0};
            size_t got = std::fread(magic, 1, 4, f);
            std::fclose(f);
            /* whisper.cpp's ggml files begin with the number 0x67676d6c
             * ("ggml") written little-endian. */
            if (got != 4 || std::memcmp(magic, "lmgg", 4) != 0)
                refuse("this is not a whisper.cpp speech model (a ggml-*.bin file from the whisper.cpp project)");
        }
        init_backend();
        take_log();
        auto sp = std::make_shared<Speech>();
        sp->path = path;
        sp->threads = threads > 0 ? threads : default_threads();
        whisper_context_params cp = whisper_context_default_params();
        cp.use_gpu = false;
        cp.flash_attn = false;
        /* whisper.cpp's own file loader opens the name with std::ifstream,
         * which on Windows reads it in the ANSI code page; this loader reads
         * the same bytes from a file opened by its UTF-8 name. */
        FILE *mf = ggml_fopen(path, "rb");
        if (!mf) refuse(std::string("there is no file at ") + path);
        whisper_model_loader loader;
        loader.context = mf;
        loader.read = [](void *ctx, void *output, size_t read_size) -> size_t {
            return std::fread(output, 1, read_size, (FILE *)ctx);
        };
        loader.eof = [](void *ctx) -> bool { return std::feof((FILE *)ctx) != 0; };
        loader.close = [](void *ctx) { std::fclose((FILE *)ctx); };
        sp->ctx = whisper_init_with_params(&loader, cp);
        if (!sp->ctx) {
            std::string l = take_log();
            refuse("the speech model could not be loaded" + (l.empty() ? std::string() : ": " + l));
        }
        return g_speech.add(sp);
    })
}

AIX_API int aix_speech_free(int speech) {
    AIX_GUARD(0, {
        auto sp = g_speech.remove(speech);
        if (!sp) refuse("no speech model is loaded with handle " + std::to_string(speech));
        for (int h : g_jobs.handles()) {
            auto j = g_jobs.get(h);
            if (j && j->speech == sp) {
                j->cancel = true;
                if (j->th.joinable()) j->th.join();
            }
        }
        return 1;
    })
}

/* name TAB value lines about a speech model. */
AIX_API const char *aix_speech_info(int speech) {
    AIX_GUARD(out(""), {
        auto sp = g_speech.get(speech);
        if (!sp) refuse("no speech model is loaded with handle " + std::to_string(speech));
        std::string s;
        s += std::string("type\t") + whisper_model_type_readable(sp->ctx) + "\n";
        s += std::string("multilingual\t") + (whisper_is_multilingual(sp->ctx) ? "true" : "false") + "\n";
        s += "threads\t" + std::to_string(sp->threads) + "\n";
        s += std::string("busy\t") + (sp->busy ? "true" : "false");
        return out(s);
    })
}

/* Start writing down what is said in a recording (WAV, MP3 or FLAC), on a
 * thread of its own. Returns a job handle; aix_job_take gives each new
 * piece as a line "start TAB end TAB text", in milliseconds. Options:
 * language (a code such as en or de, or auto), translate (true writes it
 * in English), prompt (words to expect: names, terms). */
AIX_API int aix_transcribe(int speech, const char *audio_path, const char *options) {
    AIX_GUARD(0, {
        auto sp = g_speech.get(speech);
        if (!sp) refuse("no speech model is loaded with handle " + std::to_string(speech));
        if (!audio_path || !*audio_path) refuse("no recording was given");
        SpeechOptions opt;
        for (auto &kv : records(options)) {
            const std::string &k = kv.first, &v = kv.second;
            if (k == "language") {
                std::string l = v.empty() ? "auto" : v;
                if (l != "auto" && whisper_lang_id(l.c_str()) < 0) refuse("whisper.cpp knows no language " + l);
                opt.language = l;
            } else if (k == "translate") {
                if (v != "true" && v != "false") refuse("the option translate is true or false");
                opt.translate = v == "true";
            } else if (k == "prompt") {
                opt.prompt = v;
            } else {
                refuse("there is no option named " + k + " (language, translate, prompt)");
            }
        }
        if (!whisper_is_multilingual(sp->ctx) && opt.language != "auto" && opt.language != "en")
            refuse("this speech model hears English only (its name ends in .en): load a multilingual one");
        if (!whisper_is_multilingual(sp->ctx)) opt.language = "en";
        bool was = false;
        if (!sp->busy.compare_exchange_strong(was, true))
            refuse("the speech model is already transcribing: wait for its job to finish, or cancel it");
        auto j = std::make_shared<Job>();
        j->speech = sp;
        int h;
        try {
            h = g_jobs.add(j);
            j->th = std::thread(run_transcription, j, std::string(audio_path), opt);
        } catch (...) {
            sp->busy = false;
            throw;
        }
        return h;
    })
}

/* The languages whisper.cpp knows: code TAB name, a line each. */
AIX_API const char *aix_speech_languages(void) {
    AIX_GUARD(out(""), {
        std::string s;
        for (int i = 0; i <= whisper_lang_max_id(); i++) {
            const char *code = whisper_lang_str(i);
            const char *name = whisper_lang_str_full(i);
            if (!code) continue;
            if (!s.empty()) s += "\n";
            s += std::string(code) + "\t" + (name ? name : "");
        }
        return out(s);
    })
}
