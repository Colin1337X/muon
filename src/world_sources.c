#include "world_compile.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

size_t wir_source_chunk(const char *data)
{
    enum { CHUNK_BYTES = 4800 };
    size_t length=0;
    while (length<CHUNK_BYTES && data[length]) ++length;
    if (length<CHUNK_BYTES || !data[length]) return length;
    for (size_t i=length;i>CHUNK_BYTES/2;--i)
        if (data[i-1]=='\n' && (data[i-2]=='\n' ||
            (data[i-2]=='\r' && data[i-3]=='\n'))) return i;
    for (size_t i=length;i>CHUNK_BYTES/2;--i) if (data[i-1]=='\n') return i;
    while (length && ((unsigned char)data[length]&0xc0)==0x80) --length;
    return length ? length : CHUNK_BYTES;
}

static const char *source_format(const char *name)
{
    const char *extension=strrchr(name,'.');
    char lower[10];
    if (!extension) return nullptr;
    const size_t length=strlen(extension);
    if (length>=sizeof lower) return nullptr;
    for (size_t i=0;i<=length;++i) lower[i]=(char)tolower((unsigned char)extension[i]);
    if (!strcmp(lower,".txt")) return "text";
    if (!strcmp(lower,".md") || !strcmp(lower,".markdown")) return "markdown";
    return !strcmp(lower,".json") ? "json" : nullptr;
}

Json *wir_source_file_edit(const char *ref, const char *name, const char *data, Text *error)
{
    const char *kind=source_format(name);
    if (!kind) {
        append(error,"Select a plain text, Markdown, or JSON source file."); return nullptr;
    }
    const size_t bytes=strlen(data);
    if (!bytes || bytes>WIR_SOURCE_BYTES) {
        append(error,"Source files must contain between 1 byte and 256 KiB."); return nullptr;
    }
    if (!strcmp(kind,"json")) {
        Json *parsed=cJSON_ParseWithOpts(data,nullptr,true);
        const bool valid=cJSON_IsArray(parsed) || cJSON_IsObject(parsed);
        cJSON_Delete(parsed);
        if (!valid) { append(error,"The source file must contain a JSON object or array."); return nullptr; }
    }
    Json *op=cJSON_CreateObject(), *entry=cJSON_AddObjectToObject(op,"value");
    if (!entry || !cJSON_AddStringToObject(op,"op","add") || !cJSON_AddStringToObject(op,"group","sources") ||
        !cJSON_AddStringToObject(entry,"ref",ref) || !cJSON_AddStringToObject(entry,"title",name) ||
        !cJSON_AddStringToObject(entry,"text",data) || !cJSON_AddStringToObject(entry,"format",kind)) {
        cJSON_Delete(op); append(error,"Could not allocate the source import."); return nullptr;
    }
    return op;
}

typedef struct {
    const Json *document;
    Json *operations;
    Text *error;
    size_t bytes;
    int count, ordinal;
} SourceDirectory;

static bool add_directory_source(const char *path, const char *name, void *opaque)
{
    SourceDirectory *dir=opaque;
    if (!source_format(name)) return true;
    if (dir->count>=WIR_SOURCE_COUNT) { append(dir->error,"The source count exceeds 128."); return false; }
    if (dir->bytes>=WIR_SOURCE_TOTAL) { append(dir->error,"Draft sources exceed 4 MiB."); return false; }
    size_t limit=WIR_SOURCE_TOTAL-dir->bytes;
    if (limit>WIR_SOURCE_BYTES) limit=WIR_SOURCE_BYTES;
    char *data=read_text(path,limit);
    if (!data) { format(dir->error,"Could not read %s within the source limits.",name); return false; }
    char ref[24];
    do snprintf(ref,sizeof ref,"source-%d",++dir->ordinal); while (wir_find(dir->document,"sources",ref));
    Json *op=wir_source_file_edit(ref,name,data,dir->error);
    if (op && !cJSON_AddItemToArray(dir->operations,op)) {
        cJSON_Delete(op); op=nullptr;
        append(dir->error,"Could not allocate the source directory import.");
    }
    if (op) {
        dir->bytes+=strlen(data);
        ++dir->count;
    }
    free(data);
    return op!=nullptr;
}

Json *wir_source_directory_edit(const Json *document, const char *path, unsigned depth, Text *error)
{
    Json *batch=cJSON_CreateObject();
    SourceDirectory imported={.document=document,.operations=cJSON_AddArrayToObject(batch,"edits"),.error=error};
    if (!imported.operations || !cJSON_AddStringToObject(batch,"op","batch")) {
        cJSON_Delete(batch); append(error,"Could not allocate the source directory import."); return nullptr;
    }
    const Json *source;
    cJSON_ArrayForEach(source,at(document,"sources")) {
        imported.bytes+=strlen(js(source,"text"));
        ++imported.count;
    }
    if (depth>4 || !workspace_visit_files(path,depth,4096,add_directory_source,&imported)) {
        if (!error->len) append(error,"Could not enumerate the selected source directory.");
    } else if (!imported.operations->child) append(error,"No supported files in the selected directory scope.");
    else return batch;
    cJSON_Delete(batch);
    return nullptr;
}

static bool source_fields(const Json *entry, const char *const *fields, size_t count)
{
    if (!cJSON_IsObject(entry)) return false;
    const Json *field;
    cJSON_ArrayForEach(field,entry) {
        size_t i=0;
        for (;i<count;++i) if (!strcmp(field->string,fields[i])) break;
        if (i==count || at(entry,fields[i])!=field || !cJSON_IsString(field)) return false;
    }
    return true;
}

static Json *add_source_record(Json *edits, const char *group)
{
    Json *op=cJSON_CreateObject();
    if (!op || !cJSON_AddItemToArray(edits,op)) { cJSON_Delete(op); return nullptr; }
    if (!cJSON_AddStringToObject(op,"op","add") || !cJSON_AddStringToObject(op,"group",group)) return nullptr;
    return op;
}

Json *wir_source_plan_edit(const Json *document, const Json *proposal, Text *error)
{
    const Json *entries=at(proposal,"entries"), *connections=at(proposal,"connections");
    if (!cJSON_IsObject(proposal) || !cJSON_IsArray(entries) || !entries->child ||
        (connections && !cJSON_IsArray(connections)) || cJSON_GetArraySize(proposal)!=(connections ? 2 : 1)) {
        append(error,"Supply nonempty entries and optional connections arrays."); return nullptr;
    }
    const Json *facts=at(document,"facts"), *fact;
    WorldIndex registry={0};
    Json *batch=cJSON_CreateObject(), *edits=cJSON_AddArrayToObject(batch,"edits");
    if (!edits || !cJSON_AddStringToObject(batch,"op","batch") ||
        !world_index_open(&registry,(size_t)cJSON_GetArraySize(facts))) goto memory;
    cJSON_ArrayForEach(fact,facts)
        if (!world_index_add(&registry,js(fact,"ref"),nullptr,fact)) goto memory;
    const char *const entry_fields[]={"ref","type","name","parent","fact"};
    const Json *entry;
    cJSON_ArrayForEach(entry,entries) {
        const char *ref=js(entry,"ref"), *type=js(entry,"type"), *parent=js(entry,"parent"), *cite=js(entry,"fact");
        const bool private=!strcmp(type,"private-knowledge");
        fact=world_index_find(&registry,cite,nullptr);
        const char *name=at(entry,"name") ? js(entry,"name") : js(fact,"subject");
        if (!source_fields(entry,entry_fields,sizeof entry_fields/sizeof *entry_fields) || !*ref || !*type ||
            !fact || (private ? !*parent || at(entry,"name") : !wir_runtime_name(name))) {
            format(error,"Source entry %.70s needs a valid type, reference, approved fact and name or recipient.",ref);
            goto invalid;
        }
        Json *op=add_source_record(edits,private ? "knowledge" : "entities");
        Json *record=cJSON_AddObjectToObject(op,"value");
        if (!record || !cJSON_AddStringToObject(record,"ref",ref) ||
            !cJSON_AddStringToObject(record,"fact",js(fact,"ref"))) goto memory;
        Json *locks=cJSON_AddObjectToObject(record,"locks");
        if (!locks || !cJSON_AddTrueToObject(locks,"fact")) goto memory;
        if (private) {
            if (!cJSON_AddStringToObject(record,"visibility","private") ||
                !cJSON_AddStringToObject(record,"recipient",parent) ||
                !cJSON_AddStringToObject(record,"kind","hearsay")) goto memory;
        } else if (!cJSON_AddStringToObject(record,"type",type) || !cJSON_AddStringToObject(record,"name",name) ||
            (*parent && !cJSON_AddStringToObject(record,"parent",parent)) ||
            !cJSON_AddStringToObject(record,"description",js(fact,"quote")) ||
            !cJSON_AddTrueToObject(locks,"description")) goto memory;
    }
    const char *const edge_fields[]={"from","to"};
    cJSON_ArrayForEach(entry,connections) {
        if (!source_fields(entry,edge_fields,2) || !*js(entry,"from") || !*js(entry,"to")) {
            append(error,"Each connection needs from and to references."); goto invalid;
        }
        Json *op=add_source_record(edits,"connections");
        if (!op || !cJSON_AddStringToObject(op,"from",js(entry,"from")) ||
            !cJSON_AddStringToObject(op,"to",js(entry,"to"))) goto memory;
    }
    world_index_close(&registry);
    return batch;
memory:
    append(error,"Could not allocate the source-backed world plan.");
invalid:
    world_index_close(&registry);
    cJSON_Delete(batch);
    return nullptr;
}
