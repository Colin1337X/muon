#pragma once

#include "neutrino.h"

typedef struct {
    const char *key, *other;
    const Json *value;
} WorldIndexEntry;

typedef struct {
    WorldIndexEntry *entries;
    size_t mask;
} WorldIndex;

enum { WIR_SOURCE_BYTES = 256*1024, WIR_SOURCE_TOTAL = 4*1024*1024, WIR_SOURCE_COUNT = 128 };

bool world_index_open(WorldIndex *index, size_t count);
const Json *world_index_find(const WorldIndex *index, const char *key, const char *other);
bool world_index_add(WorldIndex *index, const char *key, const char *other, const Json *value);
void world_index_close(WorldIndex *index);
Json *wir_compile(const Json *input, Text *error);
Json *wir_find(const Json *input, const char *group, const char *ref);
bool wir_locked(const Json *entry, const char *field);
bool wir_edit(Json *input, const Json *operation, Text *error);
bool wir_update_description(Json *compiled, const char *ref, const char *description, Text *error);
bool wir_child_type(const char *parent, const char *child);
size_t wir_source_chunk(const char *data);
Json *wir_source_file_edit(const char *ref, const char *name, const char *data, Text *error);
Json *wir_source_directory_edit(const Json *document, const char *path, unsigned depth, Text *error);
Json *wir_task_plan(const Json *document, const Json *proposal, Text *error);
bool wir_task_dependencies_done(const Json *tasks, const Json *task);
void wir_inspect(const Json *input, const char *query, Text *out);
void wir_inspect_page(const Json *input, const char *query, size_t offset, Text *out);
