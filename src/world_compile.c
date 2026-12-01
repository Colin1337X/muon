#include "world_compile.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static unsigned char folded(unsigned char ch)
{
    return ch>='A' && ch<='Z' ? (unsigned char)(ch+'a'-'A') : ch;
}

static int compare_name(const char *a, const char *b)
{
    while (*a && folded((unsigned char)*a)==folded((unsigned char)*b)) { ++a; ++b; }
    return (int)folded((unsigned char)*a)-(int)folded((unsigned char)*b);
}

static uint64_t hash_name(uint64_t hash, const char *name)
{
    for (; *name; ++name) hash=(hash^folded((unsigned char)*name))*UINT64_C(1099511628211);
    return hash*UINT64_C(1099511628211);
}

bool world_index_open(WorldIndex *index, size_t count)
{
    size_t capacity=8;
    while (count>capacity/2) {
        if (capacity>SIZE_MAX/2) return false;
        capacity*=2;
    }
    if (capacity>SIZE_MAX/sizeof *index->entries) return false;
    index->entries=calloc(capacity,sizeof *index->entries);
    index->mask=capacity-1;
    return index->entries!=nullptr;
}

static WorldIndexEntry *index_slot(const WorldIndex *index, const char *key, const char *other)
{
    if (other && compare_name(key,other)>0) {
        const char *swap=key; key=other; other=swap;
    }
    uint64_t hash=hash_name(UINT64_C(14695981039346656037),key);
    if (other) hash=hash_name(hash,other);
    size_t pos=(size_t)hash & index->mask;
    for (size_t probes=0;probes<=index->mask;++probes) {
        WorldIndexEntry *entry=&index->entries[pos];
        if (!entry->key || (!compare_name(key,entry->key) &&
            ((!other && !entry->other) || (other && entry->other && !compare_name(other,entry->other))))) return entry;
        pos=(pos+1) & index->mask;
    }
    return nullptr;
}

const Json *world_index_find(const WorldIndex *index, const char *key, const char *other)
{
    const WorldIndexEntry *entry=index_slot(index,key,other);
    return entry ? entry->value : nullptr;
}

bool world_index_add(WorldIndex *index, const char *key, const char *other, const Json *value)
{
    WorldIndexEntry *entry=index_slot(index,key,other);
    if (!entry || entry->key) return false;
    if (other && compare_name(key,other)>0) *entry=(WorldIndexEntry){other,key,value};
    else *entry=(WorldIndexEntry){key,other,value};
    return true;
}

void world_index_close(WorldIndex *index)
{
    free(index->entries);
}

static int entity_rank(const char *type)
{
    static const char *const types[]={"world","region","settlement","district","building","floor","room","character","object"};
    for (size_t i=0;i<sizeof types/sizeof *types;++i)
        if (!strcmp(types[i],type)) return (int)i;
    return -1;
}

static bool symbolic(const char *ref)
{
    if (!*ref || strlen(ref)>70) return false;
    for (; *ref; ++ref) if (!isalnum((unsigned char)*ref) && *ref!='_' && *ref!='-') return false;
    return true;
}

static bool display_text(const char *text)
{
    if (!*text) return false;
    for (; *text; ++text)
        if (((unsigned char)*text<32 && *text!='\n' && *text!='\t') || *text==127) return false;
    return true;
}

Json *wir_find(const Json *input, const char *group, const char *ref)
{
    Json *entry;
    cJSON_ArrayForEach(entry,at(input,group)) if (!compare_name(ref,js(entry,"ref"))) return entry;
    return nullptr;
}

bool wir_locked(const Json *entry, const char *field)
{
    const Json *locks=at(entry,"locks");
    return cJSON_IsTrue(at(locks,"all")) || (field ? cJSON_IsTrue(at(locks,field)) : locks && locks->child);
}

static bool editable(const char *group, const char *field)
{
    if (!strcmp(group,"facts"))
        return !strcmp(field,"source") || !strcmp(field,"quote");
    if (!strcmp(group,"sources"))
        return !strcmp(field,"title") || !strcmp(field,"text") || !strcmp(field,"precedence");
    static const char *const fields[]={"name","description","parent","fact","objective","material"};
    for (size_t i=0;i<sizeof fields/sizeof *fields;++i) if (!strcmp(fields[i],field)) return true;
    return false;
}

static bool locks_valid(const Json *entry, const char *group)
{
    const Json *locks=at(entry,"locks"), *lock;
    if (locks && !cJSON_IsObject(locks)) return false;
    cJSON_ArrayForEach(lock,locks)
        if (!cJSON_IsTrue(lock) || (strcmp(lock->string,"all") && !editable(group,lock->string))) return false;
    return true;
}

bool wir_edit(Json *input, const Json *operation, Text *error)
{
    const char *action=js(operation,"op"), *group=js(operation,"group"), *ref=js(operation,"ref");
    if (!*group) group="entities";
    const bool connections=!strcmp(group,"connections");
    if (!cJSON_IsObject(operation) || (!connections && strcmp(group,"entities") &&
        strcmp(group,"facts") && strcmp(group,"sources"))) {
        append(error,"Choose entities, facts, sources or connections."); return false;
    }
    Json *array=at(input,group), *entry=nullptr;
    if (connections) {
        const char *from=js(operation,"from"), *to=js(operation,"to");
        cJSON_ArrayForEach(entry,array) {
            const char *a=js(entry,"from"), *b=js(entry,"to");
            if ((!compare_name(from,a) && !compare_name(to,b)) ||
                (!compare_name(from,b) && !compare_name(to,a))) break;
        }
    } else entry=wir_find(input,group,ref);
    if (!strcmp(action,"add")) {
        const Json *item=at(operation,"value");
        if (!connections && cJSON_IsObject(item)) entry=wir_find(input,group,js(item,"ref"));
        if (entry || (!connections && !cJSON_IsObject(item))) {
            append(error,"Supply a new record with a unique reference."); return false;
        }
        if (!array) array=cJSON_AddArrayToObject(input,group);
        Json *copy=connections ? cJSON_CreateObject() : cJSON_Duplicate(item,true);
        if (connections) { set(copy,"from",js(operation,"from")); set(copy,"to",js(operation,"to")); }
        if (!cJSON_AddItemToArray(array,copy)) abort();
        return true;
    }
    if (!entry) { append(error,"No matching draft record."); return false; }
    if (!strcmp(action,"remove")) {
        if (wir_locked(entry,nullptr)) { append(error,"This record has locked properties."); return false; }
        cJSON_Delete(cJSON_DetachItemViaPointer(array,entry));
        return true;
    }
    const char *field=js(operation,"field");
    if (connections || (*field && !editable(group,field))) {
        append(error,"That property cannot be edited."); return false;
    }
    if (!strcmp(action,"lock") || !strcmp(action,"unlock")) {
        if (!*field) field="all";
        if (!strcmp(action,"lock")) {
            Json *locks=at(entry,"locks");
            if (!locks) locks=cJSON_AddObjectToObject(entry,"locks");
            put(locks,field,cJSON_CreateTrue());
        } else if (at(entry,"locks")) cJSON_DeleteItemFromObjectCaseSensitive(at(entry,"locks"),field);
        return true;
    }
    const Json *value=at(operation,"value");
    if (!strcmp(action,"set") && *field && (cJSON_IsString(value) || cJSON_IsNull(value) ||
        (!strcmp(field,"precedence") && cJSON_IsNumber(value)))) {
        if (wir_locked(entry,field)) { append(error,"That property is locked."); return false; }
        if (cJSON_IsNull(value)) cJSON_DeleteItemFromObjectCaseSensitive(entry,field);
        else put(entry,field,cJSON_Duplicate(value,true));
        return true;
    }
    append(error,"Choose an add, remove, set, lock or unlock operation.");
    return false;
}

Json *wir_compile(const Json *input, Text *error)
{
    const Json *entities=at(input,"entities"), *edges=at(input,"connections");
    const Json *sources=at(input,"sources"), *facts=at(input,"facts");
    const int count=cJSON_GetArraySize(entities);
    if (!cJSON_IsObject(input) || !cJSON_IsNumber(at(input,"version")) ||
        at(input,"version")->valuedouble!=1 || !cJSON_IsArray(entities) || !count ||
        (edges && !cJSON_IsArray(edges)) || (sources && !cJSON_IsArray(sources)) ||
        (facts && !cJSON_IsArray(facts))) {
        append(error,"Expected WIR version 1 with entities and an optional connections array.");
        return nullptr;
    }
    if (cJSON_GetArraySize(sources)>WIR_SOURCE_COUNT) {
        append(error,"The source count exceeds 128."); return nullptr;
    }
    WorldIndex refs={0}, documents={0}, evidence={0}, connections={0};
    Json *compiled=nullptr;
    if (!world_index_open(&refs,(size_t)count) ||
        !world_index_open(&documents,(size_t)cJSON_GetArraySize(sources)) ||
        !world_index_open(&evidence,(size_t)cJSON_GetArraySize(facts)) ||
        !world_index_open(&connections,(size_t)cJSON_GetArraySize(edges))) {
        append(error,"Could not allocate the WIR reference index."); goto invalid;
    }
    compiled=cJSON_CreateObject();
    Json *rooms=cJSON_AddArrayToObject(compiled,"rooms"), *actors=cJSON_AddArrayToObject(compiled,"characters");
    Json *links=cJSON_AddArrayToObject(compiled,"links"), *other=cJSON_AddArrayToObject(compiled,"entities");
    const Json *entry;
    size_t source_bytes=0;
    cJSON_ArrayForEach(entry,sources) {
        const char *ref=js(entry,"ref"), *title=js(entry,"title"), *text=js(entry,"text");
        const size_t bytes=strlen(text);
        if (bytes>WIR_SOURCE_TOTAL-source_bytes) { append(error,"Draft sources exceed 4 MiB."); goto invalid; }
        source_bytes+=bytes;
        if (!symbolic(ref) || !display_text(title) || strlen(title)>160 || !bytes || bytes>WIR_SOURCE_BYTES ||
            !locks_valid(entry,"sources") ||
            (at(entry,"precedence") && !cJSON_IsNumber(at(entry,"precedence"))) ||
            !world_index_add(&documents,ref,nullptr,entry)) {
            format(error,"Invalid or duplicate source: %s.",ref); goto invalid;
        }
    }
    cJSON_ArrayForEach(entry,facts) {
        const char *ref=js(entry,"ref"), *quote=js(entry,"quote");
        const Json *source=world_index_find(&documents,js(entry,"source"),nullptr);
        const char *text=js(source,"text"), *match=strstr(text,quote);
        const Json *offset=at(entry,"offset");
        if (offset && cJSON_IsNumber(offset) && offset->valuedouble>=0 &&
            offset->valuedouble<=(double)strlen(text)) {
            const size_t start=(size_t)offset->valuedouble;
            match=offset->valuedouble==(double)start && !strncmp(text+start,quote,strlen(quote)) ? text+start : nullptr;
        } else if (offset) match=nullptr;
        if (!symbolic(ref) || !source || !display_text(quote) || strlen(quote)>600 || !match ||
            !locks_valid(entry,"facts") || !world_index_add(&evidence,ref,nullptr,entry)) {
            format(error,"Fact %s has a duplicate reference or a quote absent from its source.",ref); goto invalid;
        }
    }
    cJSON_ArrayForEach(entry,entities) {
        const char *ref=js(entry,"ref");
        if (!cJSON_IsObject(entry) || !symbolic(ref) || entity_rank(js(entry,"type"))<0 ||
            !display_text(js(entry,"name")) || !display_text(js(entry,"description")) ||
            !locks_valid(entry,"entities") ||
            (at(entry,"objective") && !display_text(js(entry,"objective"))) ||
            (at(entry,"material") && !display_text(js(entry,"material"))) ||
            !world_index_add(&refs,ref,nullptr,entry)) {
            format(error,"Invalid entity or duplicate draft reference: %s.",ref); goto invalid;
        }
    }
    cJSON_ArrayForEach(entry,entities) {
        const char *ref=js(entry,"ref"), *type=js(entry,"type"), *parent=js(entry,"parent");
        const int rank=entity_rank(type);
        const Json *owner=*parent ? world_index_find(&refs,parent,nullptr) : nullptr;
        if ((at(entry,"parent") && !cJSON_IsString(at(entry,"parent"))) ||
            (rank<7 && *parent && (!owner || entity_rank(js(owner,"type"))>=rank)) ||
            (rank>=7 && (!owner || strcmp(js(owner,"type"),"room")))) {
            format(error,"Invalid parent for %s: %s.",ref,parent); goto invalid;
        }
        const Json *fact=world_index_find(&evidence,js(entry,"fact"),nullptr);
        if (at(entry,"fact") && !fact) { format(error,"Unknown source fact for %s.",ref); goto invalid; }
        Json *node=cJSON_CreateObject();
        set(node,"ref",ref); set(node,"type",type); set(node,"name",js(entry,"name"));
        set(node,"description",js(entry,"description"));
        static const char *const metadata[]={"locks","objective","material"};
        for (size_t i=0;i<sizeof metadata/sizeof *metadata;++i)
            if (at(entry,metadata[i])) put(node,metadata[i],cJSON_Duplicate(at(entry,metadata[i]),true));
        if (owner) set(node,"parent",js(owner,"ref"));
        if (rank>=7) set(node,"room",js(owner,"name"));
        if (fact) {
            Json *source=cJSON_CreateObject();
            const Json *document=world_index_find(&documents,js(fact,"source"),nullptr);
            set(source,"ref",js(document,"ref")); set(source,"title",js(document,"title"));
            set(source,"fact",js(fact,"ref")); set(source,"quote",js(fact,"quote"));
            const char *text=js(document,"text"), *quote=js(fact,"quote");
            integer(source,"offset",at(fact,"offset") ? number(fact,"offset") : (int)(strstr(text,quote)-text));
            if (at(fact,"locks")) put(source,"locks",cJSON_Duplicate(at(fact,"locks"),true));
            if (at(document,"precedence")) put(source,"precedence",cJSON_Duplicate(at(document,"precedence"),true));
            put(node,"provenance",source);
        }
        if (!cJSON_AddItemToArray(rank==6 ? rooms : rank==7 ? actors : other,node)) abort();
    }
    cJSON_ArrayForEach(entry,edges) {
        const Json *from=world_index_find(&refs,js(entry,"from"),nullptr);
        const Json *to=world_index_find(&refs,js(entry,"to"),nullptr);
        if (!from || !to || from==to || strcmp(js(from,"type"),"room") || strcmp(js(to,"type"),"room")) {
            format(error,"Invalid connection: %s to %s.",js(entry,"from"),js(entry,"to")); goto invalid;
        }
        if (!world_index_add(&connections,js(from,"ref"),js(to,"ref"),entry)) continue;
        Json *link=cJSON_CreateObject();
        set(link,"from",js(from,"name")); set(link,"to",js(to,"name"));
        set(link,"fromRef",js(from,"ref")); set(link,"toRef",js(to,"ref"));
        if (!cJSON_AddItemToArray(links,link)) abort();
    }
    world_index_close(&refs); world_index_close(&documents); world_index_close(&evidence); world_index_close(&connections);
    return compiled;
invalid:
    cJSON_Delete(compiled);
    world_index_close(&refs); world_index_close(&documents); world_index_close(&evidence); world_index_close(&connections);
    return nullptr;
}

void wir_inspect(const Json *input, const char *query, Text *out)
{
    const Json *entry, *entities=at(input,"entities");
    WorldIndex refs={0};
    if (!world_index_open(&refs,(size_t)cJSON_GetArraySize(entities))) { append(out,"Index allocation failed.\n"); return; }
    cJSON_ArrayForEach(entry,entities) world_index_add(&refs,js(entry,"ref"),nullptr,entry);
    const bool exact=*query && world_index_find(&refs,query,nullptr);
    int total=0;
    cJSON_ArrayForEach(entry,entities) {
        const char *ref=js(entry,"ref"), *parent=js(entry,"parent");
        if (*query && (exact ? compare_name(ref,query) && compare_name(parent,query) :
            compare_name(js(entry,"type"),query) && compare_name(js(entry,"name"),query))) continue;
        if (++total<=20) {
            const Json *owner=*parent ? world_index_find(&refs,parent,nullptr) : nullptr;
            format(out,"%s · %s · %s%s%s\n",ref,js(entry,"type"),js(entry,"name"),
                   owner ? " · in " : "",js(owner,"name"));
            if (exact && !compare_name(ref,query)) {
                const Json *source=at(entry,"provenance");
                if (*js(entry,"description")) format(out,"  %s\n",js(entry,"description"));
                if (wir_locked(entry,nullptr)) append(out,"  Locked properties\n");
                if (*js(entry,"objective")) format(out,"  Objective: %s\n",js(entry,"objective"));
                if (*js(entry,"material")) format(out,"  Material: %s\n",js(entry,"material"));
                if (!source) {
                    const Json *fact=wir_find(input,"facts",js(entry,"fact"));
                    const Json *document=fact ? wir_find(input,"sources",js(fact,"source")) : nullptr;
                    if (document) format(out,"  Source: %s · %s\n",js(document,"title"),js(fact,"quote"));
                }
                if (source) format(out,"  Source: %s · %s\n",js(source,"title"),js(source,"quote"));
                if (*js(entry,"from")) format(out,"  Connects %s and %s\n",js(entry,"from"),js(entry,"to"));
            }
        }
    }
    if (!total) append(out,"No matching entities.\n");
    else if (total>20) format(out,"Showing 20 of %d. Filter by type, exact name, or parent reference.\n",total);
    world_index_close(&refs);
}
