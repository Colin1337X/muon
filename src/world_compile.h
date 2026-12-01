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
void wir_inspect(const Json *input, const char *query, Text *out);
