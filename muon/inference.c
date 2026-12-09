#include "neutrino.h"

#include <emscripten.h>
#include <stdlib.h>
#include <string.h>

struct Inference {
    Text text, reasoning, error;
    InferenceMetrics metrics;
    uint64_t started;
    bool done;
};

enum { MAX_OUTPUT_BYTES = 2 * 1024 * 1024 };

uint64_t monotonic_ms(void) { return (uint64_t)emscripten_get_now(); }
void pause_ms(unsigned milliseconds) { (void)milliseconds; }

EM_JS(void, dispatch_job, (Inference *job, const char *json), {
    Module.muonInference.start(job, JSON.parse(UTF8ToString(json)));
});
EM_JS(void, cancel_job, (Inference *job), { Module.muonInference.cancel(job); });

EMSCRIPTEN_KEEPALIVE int muon_inference_delta(Inference *job, const char *text, const char *reasoning)
{
    if (job->done) return 0;
    if (strlen(text) > MAX_OUTPUT_BYTES - job->text.len ||
        strlen(reasoning) > MAX_OUTPUT_BYTES - job->reasoning.len) {
        append(&job->error, "The model response exceeds Muon's output limit.");
        job->done = true;
        return 0;
    }
    if (*text && !job->metrics.has_ttft) {
        job->metrics.ttft_ms = monotonic_ms() - job->started;
        job->metrics.has_ttft = true;
    }
    append(&job->text, text);
    append(&job->reasoning, reasoning);
    return 1;
}

EMSCRIPTEN_KEEPALIVE void muon_inference_end(Inference *job, const char *error, int clean,
                                            int input_tokens, int output_tokens)
{
    if (job->done) return;
    append(&job->error, error);
    job->metrics.clean_stop = clean;
    job->metrics.prompt_tokens = input_tokens;
    job->metrics.completion_tokens = output_tokens;
    const uint64_t elapsed = monotonic_ms() - job->started;
    if (elapsed > job->metrics.ttft_ms && output_tokens > 0)
        job->metrics.tokens_per_second = 1000.0 * output_tokens / (double)(elapsed - job->metrics.ttft_ms);
    job->done = true;
}

static Inference *start(const char *role, const Json *messages, RequestOptions options)
{
    Inference *job = calloc(1, sizeof(*job));
    Json *request = cJSON_CreateObject();
    if (!job || !request) { free(job); cJSON_Delete(request); return nullptr; }
    set(request, "role", role);
    if (messages) put(request, "messages", cJSON_CreateArrayReference(messages->child));
    if (options.max_tokens > 0) integer(request, "maxTokens", options.max_tokens);
    if (options.timeout_ms > 0) integer(request, "timeout", options.timeout_ms);
    if (options.json_schema) put(request, "schema", cJSON_Parse(options.json_schema));
    char *json = cJSON_PrintUnformatted(request);
    cJSON_Delete(request);
    if (!json) { free(job); return nullptr; }
    job->started = monotonic_ms();
    dispatch_job(job, json);
    cJSON_free(json);
    return job;
}

Inference *inference_start(const char *endpoint, const char *key, const char *role, const Json *messages)
{
    return start(role, messages, (RequestOptions){0});
}
Inference *inference_request(const char *endpoint, const char *key, const char *model,
                             const Json *messages, RequestOptions options)
{
    return start(model, messages, options);
}
Inference *inference_world_task(const char *endpoint, const char *key, const Json *messages,
                                const char *type, int count, int output)
{
    return start("world-compiler", messages, (RequestOptions){.max_tokens = output});
}
Inference *inference_probe(const char *endpoint, const char *key)
{
    return start("probe", nullptr, (RequestOptions){0});
}
Inference *inference_models(const char *endpoint, const char *key) { return nullptr; }
Inference *inference_provider(const char *endpoint, const char *key, const Json *settings) { return nullptr; }
Inference *session_request(const char *url, const char *path, const char *password, const char *admin,
                           const Json *settings) { return nullptr; }

static void mirror(Text *target, const Text *value)
{
    if (target->len == value->len && !strcmp(str(target), str(value))) return;
    clear(target);
    append_n(target, str(value), value->len);
}

bool inference_read(Inference *job, Text *out, Text *reasoning, Text *error)
{
    mirror(out, &job->text);
    mirror(reasoning, &job->reasoning);
    mirror(error, &job->error);
    return job->done;
}
InferenceMetrics inference_metrics(Inference *job) { return job->metrics; }
bool inference_contains_key(const Inference *job, const char *text) { return false; }
void inference_cancel(Inference *job)
{
    cancel_job(job);
    if (!job->done) append(&job->error, "Generation cancelled.");
    job->done = true;
}
void inference_free(Inference *job)
{
    if (!job) return;
    cancel_job(job);
    release(&job->text);
    release(&job->reasoning);
    release(&job->error);
    free(job);
}
