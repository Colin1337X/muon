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

static bool approved_fact(const Json *approved, const char *ref)
{
    const Json *candidate;
    cJSON_ArrayForEach(candidate,approved)
        if (cJSON_IsString(candidate) && !strcmp(candidate->valuestring,ref)) return true;
    return false;
}

static const char *approved_reference(const Json *approved, const Json *value)
{
    if (cJSON_IsNumber(value) && value->valueint>=1 && value->valuedouble==value->valueint) {
        const Json *ref=cJSON_GetArrayItem(approved,value->valueint-1);
        return cJSON_IsString(ref) ? ref->valuestring : "";
    }
    return cJSON_IsString(value) && approved_fact(approved,value->valuestring) ? value->valuestring : "";
}

static int source_slot(const Json *value, int low, int high)
{
    return cJSON_IsNumber(value) && value->valueint>=low && value->valueint<=high &&
        value->valuedouble==value->valueint ? value->valueint : -1;
}

Json *wir_scoped_source_plan(const Json *document, const Json *proposal, const char *scope,
                             const Json *approved, int task, Text *error)
{
    const Json *slots=at(proposal,"entries"), *connections=at(proposal,"connections"), *entry;
    const Json *root=wir_find(document,"entities",scope);
    const int count=cJSON_GetArraySize(approved);
    if (!root || task<1 || count<1 || count>16 || !cJSON_IsObject(proposal) || !cJSON_IsArray(slots) ||
        cJSON_GetArraySize(slots)!=count ||
        (connections && (!cJSON_IsArray(connections) || cJSON_GetArraySize(connections)>count*(count-1)/2)) ||
        cJSON_GetArraySize(proposal)!=(connections ? 2 : 1)) {
        append(error,"Return one entry or skip for each approved fact in the requested scope."); return nullptr;
    }
    Json *resolved=cJSON_CreateObject(), *entries=cJSON_AddArrayToObject(resolved,"entries");
    Json *result=nullptr;
    if (!entries) goto memory;
    int ordinal=0;
    cJSON_ArrayForEach(entry,slots) {
        ++ordinal;
        const Json *selected=cJSON_GetArrayItem(approved,ordinal-1), *name=at(entry,"name");
        const char *type=js(entry,"type");
        int parent=source_slot(at(entry,"parent"),0,count);
        if (!strcmp(type,"skip") && parent==0 && cJSON_IsObject(entry) && cJSON_GetArraySize(entry)==2) continue;
        const Json *destination=parent>0 && parent!=ordinal ? cJSON_GetArrayItem(slots,parent-1) : root;
        if (parent>0 && !wir_child_type(js(destination,"type"),type) && wir_child_type(js(root,"type"),type))
            parent=0;
        if (!cJSON_IsObject(entry) || cJSON_GetArraySize(entry)!=(name ? 3 : 2) ||
            (name && !cJSON_IsString(name)) || !cJSON_IsString(selected) ||
            parent<0 || parent==ordinal || !wir_child_type(js(parent ? destination : root,"type"),type)) {
            format(error,"Entry %d (%s) needs a compatible parent number. Use 0 for the root or a room's "
                "entry number for a character, NPC, or object.",ordinal,type);
            goto done;
        }
        char ref[32], parent_ref[32];
        snprintf(ref,sizeof ref,"task-%d-%d",task,ordinal);
        snprintf(parent_ref,sizeof parent_ref,"task-%d-%d",task,parent);
        Json *record=cJSON_CreateObject();
        if (!record || !cJSON_AddItemToArray(entries,record)) { cJSON_Delete(record); goto memory; }
        if (!cJSON_AddStringToObject(record,"ref",ref) || !cJSON_AddStringToObject(record,"type",type) ||
            !cJSON_AddStringToObject(record,"parent",parent ? parent_ref : scope) ||
            !cJSON_AddStringToObject(record,"fact",selected->valuestring) ||
            (name && !cJSON_AddStringToObject(record,"name",name->valuestring))) goto memory;
    }
    if (connections && connections->child) {
        Json *edges=cJSON_AddArrayToObject(resolved,"connections");
        if (!edges) goto memory;
        cJSON_ArrayForEach(entry,connections) {
            const int from=source_slot(at(entry,"from"),1,count), to=source_slot(at(entry,"to"),1,count);
            if (from<1 || to<1 || from==to ||
                !wir_place_leaf(js(cJSON_GetArrayItem(slots,from-1),"type")) ||
                !wir_place_leaf(js(cJSON_GetArrayItem(slots,to-1),"type"))) {
                append(error,"Connections must join two distinct room entry numbers."); goto done;
            }
            char first[32], second[32];
            snprintf(first,sizeof first,"task-%d-%d",task,from);
            snprintf(second,sizeof second,"task-%d-%d",task,to);
            Json *edge=cJSON_CreateObject();
            if (!edge || !cJSON_AddItemToArray(edges,edge)) { cJSON_Delete(edge); goto memory; }
            if (!cJSON_AddStringToObject(edge,"from",first) || !cJSON_AddStringToObject(edge,"to",second)) goto memory;
        }
    }
    result=wir_source_plan_edit(document,resolved,error);
    goto done;
memory:
    append(error,"Could not allocate the scoped source plan.");
done:
    cJSON_Delete(resolved);
    return result;
}

Json *wir_source_review_edit(const Json *document, const Json *proposal, const Json *approved, Text *error)
{
    const Json *conflicts=at(proposal,"conflicts"), *row;
    const int n=cJSON_GetArraySize(approved);
    if (!cJSON_IsObject(proposal) || cJSON_GetArraySize(proposal)!=1 || !cJSON_IsArray(conflicts) ||
        n<2 || n>16 || cJSON_GetArraySize(conflicts)>n*(n-1)/2) {
        append(error,"Return one conflicts array with at most one review per fact pair."); return nullptr;
    }
    Json *op=cJSON_CreateObject(), *entries=cJSON_AddArrayToObject(op,"value");
    if (!entries || !cJSON_AddStringToObject(op,"op","source-review")) goto memory;
    cJSON_ArrayForEach(row,conflicts) {
        const char *first=approved_reference(approved,at(row,"first"));
        const char *second=approved_reference(approved,at(row,"second"));
        const char *reason=js(row,"reason");
        const Json *a=wir_find(document,"facts",first), *b=wir_find(document,"facts",second);
        if (!cJSON_IsObject(row) || cJSON_GetArraySize(row)!=3 || !a || !b || a==b || !*reason || strlen(reason)>600) {
            append(error,"Each review needs two distinct approved facts and a concise reason."); goto invalid;
        }
        const Json *prior;
        cJSON_ArrayForEach(prior,entries) {
            if ((!strcmp(first,js(prior,"first")) && !strcmp(second,js(prior,"second"))) ||
                (!strcmp(first,js(prior,"second")) && !strcmp(second,js(prior,"first")))) {
                append(error,"Return each conflicting pair once."); goto invalid;
            }
        }
        Json *record=cJSON_CreateObject();
        if (!record || !cJSON_AddItemToArray(entries,record)) { cJSON_Delete(record); goto memory; }
        if (!cJSON_AddStringToObject(record,"first",first) || !cJSON_AddStringToObject(record,"second",second) ||
            !cJSON_AddStringToObject(record,"reason",reason) || !cJSON_AddStringToObject(record,"firstQuote",js(a,"quote")) ||
            !cJSON_AddStringToObject(record,"secondQuote",js(b,"quote"))) goto memory;
    }
    return op;
memory:
    append(error,"Could not allocate the source conflict review.");
invalid:
    cJSON_Delete(op);
    return nullptr;
}
