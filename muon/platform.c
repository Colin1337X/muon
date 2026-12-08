#include "app.h"
#include "parallel.h"
#include "ray.h"

#include <emscripten.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>

EM_JS(int, random_fill, (void *bytes, size_t size), {
    for (let offset = 0; offset < size; offset += 65536) {
        crypto.getRandomValues(HEAPU8.subarray(bytes + offset, bytes + Math.min(offset + 65536, size)));
    }
    return 1;
});

bool system_random_bytes(void *bytes, size_t size) { return random_fill(bytes, size); }

bool credential_token(Text *token)
{
    unsigned char bytes[32];
    if (!system_random_bytes(bytes, sizeof bytes)) return false;
    static const char hex[] = "0123456789abcdef";
    char encoded[64];
    for (size_t i = 0; i < sizeof bytes; ++i) {
        encoded[2*i] = hex[bytes[i] >> 4];
        encoded[2*i+1] = hex[bytes[i] & 15];
    }
    append_n(token, encoded, sizeof encoded);
    return true;
}

EM_JS(int, save_begin, (), { return Module.muonStorage.begin(); });
EM_JS(int, save_bytes, (const char *data, size_t length), {
    return Module.muonStorage.write(HEAPU8.subarray(data, data + length));
});
EM_JS(int, save_end, (int commit), { return Module.muonStorage.end(commit); });

static ssize_t save_chunk(void *cookie, const char *data, size_t length)
{
    (void)cookie;
    if (save_bytes(data, length)) return (ssize_t)length;
    errno = EIO;
    return -1;
}

bool muon_workspace_write(bool (*write)(FILE *, const void *), const void *value)
{
    if (!save_begin()) return false;
    FILE *file = fopencookie(nullptr, "w", (cookie_io_functions_t){.write = save_chunk});
    bool ok = file && write(file, value) && fflush(file) == 0;
    if (file && fclose(file)) ok = false;
    return save_end(ok);
}

static Text *scheduler_trace;
Parallel *parallel_open(ParallelWorkload workload, uint64_t work, size_t units)
{
    return nullptr;
}
unsigned parallel_count(const Parallel *group) { return 1; }
unsigned parallel_override(void) { return 1; }
bool parallel_set_workers(const char *mode) { return !strcmp(mode, "auto") || !strcmp(mode, "1"); }
void parallel_mode(Text *out) { append(out, "One WASM worker"); }
Text *parallel_trace_to(Text *out)
{
    Text *previous = scheduler_trace;
    scheduler_trace = out;
    return previous;
}
void parallel_trace_serial(ParallelWorkload workload, const char *reason)
{
    if (scheduler_trace) format(scheduler_trace, "WASM worker: %s\n", reason);
}
void parallel_run(Parallel *group, size_t count, ParallelRange range, void *context)
{
    if (count) range(context, 0, count);
}
void parallel_close(Parallel *group) {}
EM_ASYNC_JS(int, muon_trace, (const float *rays, size_t count, float *hits), {
    return Module.muonRays(HEAPF32.subarray(rays / 4, rays / 4 + count * 12), count, hits);
});

bool ray_gpu(const float *rays, size_t count, float *hits) { return muon_trace(rays, count, hits); }
bool flow_pressure_gpu(int resolution, const double weights[3], const double *rhs, double *pressure, int sweeps)
{
    return false;
}

/* These symbols are referenced by shared native command handlers. Browser IPC
   exposes workspace routes only and filters native connection commands. */
Browser *browser_open_local(int *port) { return nullptr; }
void browser_close(Browser *web) {}
void browser_use_password(Browser *web, PasswordVerifier *password) {}
Gateway *local_gateway_open(const char *password, const char *admin, const char *profiles, int *port) { return nullptr; }
void gateway_poll(Gateway *gateway) {}
void gateway_close(Gateway *gateway) {}
bool password_verify(PasswordVerifier *verifier, const char *password) { return false; }
bool password_cached(const PasswordVerifier *verifier, const char *password) { return false; }
bool credentials_prepare(LocalCredentials *auth, const char *admin, const char *connection) { return false; }
bool credentials_save(const LocalCredentials *auth, const char *path) { return false; }
const char *credentials_rotate(LocalCredentials *auth, const char *path, const char *admin, const char *connection)
{
    return "Use Muon's browser controls.";
}

bool session_host(const char *url) { return false; }
int session_http(const char *url, const char *path, const char *password, const char *admin,
                 const Text *input, Text *output) { return 0; }
