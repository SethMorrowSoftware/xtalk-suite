/*
 * aix_exports.h - the shim's exports, declared as the engine's FFI sees
 * them: plain C. Shared by tests/smoke_test.c and tests/fuzz_test.c. The
 * suite's tools/check-lcb-signatures.py holds src/aixt.lcb to the
 * definitions in src/aix_shim.cpp; a declaration here that disagreed with
 * them would fail the link (C names) or the tests.
 *
 * Every text an export returns lives in ONE buffer of the shim until the
 * next call that returns text: copy it (dup() in the tests) before the next
 * such call, as the binding does. Two of them in one printf is a
 * use-after-free.
 */
#ifndef AIX_EXPORTS_H
#define AIX_EXPORTS_H

int aix_abi_version(void);
const char *aix_library_version(void);
const char *aix_last_error(void);
int aix_text_length(const char *text);
const char *aix_system_info(void);
int aix_free_all(void);

int aix_model_load(const char *path, int context, int threads);
int aix_model_free(int model);
const char *aix_model_info(int model);
int aix_token_count(int model, const char *text);
const char *aix_chat_prompt(int model, const char *messages, const char *tmpl, int add_assistant);
const char *aix_chat_templates(void);
int aix_generate(int model, const char *prompt, const char *options);
const char *aix_embed(int model, const char *text);
double aix_similarity(const char *a, const char *b);

const char *aix_job_take(int job);
const char *aix_job_text(int job);
int aix_job_state(int job);
const char *aix_job_info(int job);
int aix_job_cancel(int job);
int aix_job_wait(int job, int milliseconds);
int aix_job_free(int job);

int aix_speech_load(const char *path, int threads);
int aix_speech_free(int speech);
const char *aix_speech_info(int speech);
int aix_transcribe(int speech, const char *audio_path, const char *options);
const char *aix_speech_languages(void);

#endif
