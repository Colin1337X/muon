#include "world_compile.h"

#include <ctype.h>
#include <math.h>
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
    if (!index->entries) return nullptr;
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

bool world_index_set(WorldIndex *index, const char *key, const char *other, const Json *value)
{
    WorldIndexEntry *entry=index_slot(index,key,other);
    if (!entry) return false;
    if (!entry->key) return world_index_add(index,key,other,value);
    entry->value=value;
    return true;
}

void world_index_close(WorldIndex *index)
{
    free(index->entries);
}

enum {
    WIR_ROOM=6, WIR_CHARACTER, WIR_OBJECT, WIR_NPC, WIR_RULE, WIR_ORGANIZATION,
    WIR_HISTORY, WIR_CURRENCY, WIR_MARKET, WIR_PRICE, WIR_ENVIRONMENT, WIR_RELATIONSHIP
};

static int entity_rank(const char *type)
{
    static const char *const types[]={"world","region","settlement","district","building","floor",
        "room","character","object","npc","rule","organization","history","currency","market","price",
        "environment","relationship"};
    for (size_t i=0;i<sizeof types/sizeof *types;++i)
        if (!strcmp(types[i],type)) return (int)i;
    return -1;
}

bool wir_child_type(const char *parent, const char *child)
{
    const int upper=entity_rank(parent), lower=entity_rank(child);
    if (upper<0 || lower<0) return false;
    if (lower<=WIR_ROOM) return lower>upper;
    if (lower<=WIR_NPC) return upper==WIR_ROOM;
    if (lower==WIR_PRICE) return upper==WIR_MARKET;
    return upper<=WIR_ROOM || (lower==WIR_HISTORY && upper==WIR_ORGANIZATION);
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

bool wir_runtime_name(const char *text)
{
    if (!*text || strlen(text)>70) return false;
    for (;*text;++text)
        if ((unsigned char)*text<32 || (unsigned char)*text==127 || *text=='|' || *text=='@') return false;
    return true;
}


Json *wir_find(const Json *input, const char *group, const char *ref)
{
    Json *entry;
    cJSON_ArrayForEach(entry,at(input,group)) if (!compare_name(ref,js(entry,"ref"))) return entry;
    return nullptr;
}

bool wir_update_description(Json *compiled, const char *ref, const char *description, Text *error)
{
    Json *entry=wir_find(at(compiled,"wir"),"entities",ref);
    if (!entry || cJSON_IsTrue(at(entry,"external"))) {
        append(error,"Choose a new entity from this draft."); return false;
    }
    if (wir_locked(entry,"description")) {
        append(error,"That property is locked."); return false;
    }
    if (!display_text(description) || strlen(description)>600) {
        append(error,"Use a description of 1 to 600 bytes."); return false;
    }
    const int rank=entity_rank(js(entry,"type"));
    const char *group=rank==WIR_ROOM ? "rooms" : rank==WIR_CHARACTER ? "characters" :
        rank==WIR_NPC ? "npcs" : "entities";
    Json *projected=wir_find(compiled,group,ref);
    if (!projected) { append(error,"The compiled entity could not be found."); return false; }
    set(entry,"description",description);
    set(projected,"description",description);
    return true;
}

bool wir_locked(const Json *entry, const char *field)
{
    const Json *locks=at(entry,"locks");
    return cJSON_IsTrue(at(locks,"all")) || (field ? cJSON_IsTrue(at(locks,field)) : locks && locks->child);
}

static bool editable(const char *group, const char *field)
{
    if (!strcmp(group,"facts"))
        return !strcmp(field,"source") || !strcmp(field,"quote") || !strcmp(field,"subject") ||
            !strcmp(field,"predicate") || !strcmp(field,"value");
    if (!strcmp(group,"sources"))
        return !strcmp(field,"title") || !strcmp(field,"text") || !strcmp(field,"precedence");
    if (!strcmp(group,"knowledge"))
        return !strcmp(field,"recipient") || !strcmp(field,"fact") || !strcmp(field,"text") ||
            !strcmp(field,"kind") || !strcmp(field,"visibility");
    if (!strcmp(group,"physical")) return !strcmp(field,"room") || !strcmp(field,"min") ||
        !strcmp(field,"max") || !strcmp(field,"setup") || !strcmp(field,"resolve");
    static const char *const fields[]={"name","description","parent","fact","objective","material",
        "carriedBy","worn","placement","properties","aliases","tags"};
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

static bool labels_valid(const Json *labels)
{
    if (!labels) return true;
    if (!cJSON_IsArray(labels) || cJSON_GetArraySize(labels)>32) return false;
    const Json *label;
    cJSON_ArrayForEach(label,labels) {
        if (!cJSON_IsString(label) || strlen(label->valuestring)>70 || !display_text(label->valuestring)) return false;
        for (const Json *prior=labels->child;prior!=label;prior=prior->next)
            if (!compare_name(prior->valuestring,label->valuestring)) return false;
    }
    return true;
}

bool wir_edit(Json *input, const Json *operation, Text *error)
{
    const char *action=js(operation,"op"), *group=js(operation,"group"), *ref=js(operation,"ref");
    if (!strcmp(action,"start") && cJSON_IsObject(operation)) {
        const Json *settings=at(operation,"value");
        if (cJSON_IsObject(settings)) put(input,"start",cJSON_Duplicate(settings,true));
        else if (cJSON_IsNull(settings)) cJSON_DeleteItemFromObjectCaseSensitive(input,"start");
        else { append(error,"Provide starting settings or null."); return false; }
        return true;
    }
    if (!strcmp(action,"batch") && cJSON_IsObject(operation)) {
        const Json *edits=at(operation,"edits"), *edit;
        if (!cJSON_IsArray(edits)) {
            append(error,"An edit batch must contain an operations array."); return false;
        }
        cJSON_ArrayForEach(edit,edits) {
            if (!strcmp(js(edit,"op"),"batch")) { append(error,"Nested edit batches are invalid."); return false; }
            if (!wir_edit(input,edit,error)) return false;
        }
        return true;
    }
    if (!*group) group="entities";
    const bool connections=!strcmp(group,"connections");
    if (!cJSON_IsObject(operation) || (!connections && strcmp(group,"entities") &&
        strcmp(group,"facts") && strcmp(group,"sources") && strcmp(group,"knowledge") && strcmp(group,"physical"))) {
        append(error,"Choose entities, facts, sources, knowledge, physical or connections."); return false;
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
    if (cJSON_IsTrue(at(entry,"external"))) {
        append(error,"An accepted scope cannot be edited in an expansion draft."); return false;
    }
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
        (!strcmp(group,"physical") && cJSON_IsArray(value)) ||
        (!strcmp(group,"physical") && !strcmp(field,"resolve") && cJSON_IsBool(value)) ||
        (!strcmp(group,"entities") && !strcmp(field,"placement") && cJSON_IsObject(value)) ||
        (!strcmp(group,"entities") && !strcmp(field,"properties") && cJSON_IsObject(value)) ||
        (!strcmp(group,"entities") && (!strcmp(field,"aliases") || !strcmp(field,"tags")) && cJSON_IsArray(value)) ||
        (!strcmp(group,"entities") && !strcmp(field,"worn") && cJSON_IsBool(value)) ||
        (!strcmp(field,"precedence") && cJSON_IsNumber(value)))) {
        if (wir_locked(entry,field)) { append(error,"That property is locked."); return false; }
        if (cJSON_IsNull(value)) cJSON_DeleteItemFromObjectCaseSensitive(entry,field);
        else put(entry,field,cJSON_Duplicate(value,true));
        return true;
    }
    append(error,"Choose an add, remove, set, lock or unlock operation.");
    return false;
}

static bool placement_acyclic(const Json *entities, const WorldIndex *refs, Text *error)
{
    unsigned char *marks=nullptr;
    const Json *entry;
    cJSON_ArrayForEach(entry,entities) {
        if (!at(entry,"placement")) continue;
        if (!marks) marks=calloc(refs->mask+1,1);
        if (!marks) { append(error,"Could not allocate the placement index."); return false; }
        const Json *cursor=entry;
        while (at(cursor,"placement")) {
            const WorldIndexEntry *slot=index_slot(refs,js(cursor,"ref"),nullptr);
            const size_t i=(size_t)(slot-refs->entries);
            if (marks[i]==1) {
                format(error,"Object placement contains a cycle at %s.",js(cursor,"ref"));
                free(marks); return false;
            }
            if (marks[i]==2) break;
            marks[i]=1;
            cursor=world_index_find(refs,js(at(cursor,"placement"),"target"),nullptr);
        }
        cursor=entry;
        while (at(cursor,"placement")) {
            const WorldIndexEntry *slot=index_slot(refs,js(cursor,"ref"),nullptr);
            const size_t i=(size_t)(slot-refs->entries);
            if (marks[i]!=1) break;
            marks[i]=2;
            cursor=world_index_find(refs,js(at(cursor,"placement"),"target"),nullptr);
        }
    }
    free(marks);
    return true;
}

typedef struct {
    int rank;
    const char *name;
    double min,max;
    int target;
} PropertyRule;

/* A negative target describes a scalar property, with min/max selecting
   numeric values and a negative maximum selecting display text. */
static const PropertyRule property_rules[]={
    {WIR_RULE,"value",0,-1,-1},
    {WIR_ORGANIZATION,"mandate",0,-1,-1},
    {WIR_HISTORY,"minute",0,9007199254740991.0,-1},
    {WIR_HISTORY,"account",0,-1,-1},
    {WIR_CURRENCY,"unit",0,-1,-1},
    {WIR_MARKET,"currency",0,0,WIR_CURRENCY},
    {WIR_PRICE,"amount",0,1e15,-1},
    {WIR_PRICE,"item",0,0,WIR_OBJECT},
    {WIR_PRICE,"currency",0,0,WIR_CURRENCY},
    {WIR_ENVIRONMENT,"weather",0,-1,-1},
    {WIR_ENVIRONMENT,"temperatureK",0.01,10000,-1},
    {WIR_ENVIRONMENT,"relativeHumidity",0,1,-1},
    {WIR_ENVIRONMENT,"illuminanceLux",0,1e9,-1},
    {WIR_CHARACTER,"organization",0,0,WIR_ORGANIZATION},
    {WIR_NPC,"organization",0,0,WIR_ORGANIZATION},
    {WIR_RELATIONSHIP,"from",0,0,WIR_CHARACTER},
    {WIR_RELATIONSHIP,"to",0,0,WIR_CHARACTER},
    {WIR_RELATIONSHIP,"score",-100,100,-1}
};

static bool compile_properties(const Json *entry, Json *node, int rank, const WorldIndex *refs)
{
    const Json *properties=at(entry,"properties"), *field;
    if (!properties) return true;
    if (!cJSON_IsObject(properties)) return false;
    if (rank==WIR_RELATIONSHIP) {
        const char *from=js(properties,"from"), *to=js(properties,"to");
        if ((*from && !compare_name(from,to)) || (at(properties,"score") && (!*from || !*to))) return false;
    }
    Json *identities=nullptr, *names=nullptr;
    cJSON_ArrayForEach(field,properties) {
        const PropertyRule *rule=nullptr;
        for (size_t i=0;i<sizeof property_rules/sizeof *property_rules;++i)
            if (property_rules[i].rank==rank && !strcmp(property_rules[i].name,field->string)) {
                rule=&property_rules[i]; break;
            }
        if (!rule) return false;
        if (rule->target>=0) {
            if (!cJSON_IsString(field)) return false;
            const Json *target=world_index_find(refs,field->valuestring,nullptr);
            const int kind=entity_rank(js(target,"type"));
            if (kind!=rule->target && !(rule->target==WIR_CHARACTER && kind==WIR_NPC)) return false;
            if (!identities) identities=cJSON_AddObjectToObject(node,"propertyRefs");
            set(identities,field->string,js(target,"ref"));
            if (rank==WIR_RELATIONSHIP) {
                if (!names) names=cJSON_AddObjectToObject(node,"participants");
                set(names,field->string,js(target,"name"));
            }
        } else if (rule->max<0) {
            if (!cJSON_IsString(field) || !display_text(field->valuestring) || strlen(field->valuestring)>600) return false;
        } else if (!cJSON_IsNumber(field) || !(field->valuedouble>=rule->min && field->valuedouble<=rule->max) ||
                   ((rank==WIR_HISTORY || rank==WIR_RELATIONSHIP) &&
                    floor(field->valuedouble)!=field->valuedouble)) return false;
    }
    put(node,"properties",cJSON_Duplicate(properties,true));
    return true;
}

static bool compile_start(const Json *start, Json *compiled, const WorldIndex *refs)
{
    if (!start) return true;
    if (!cJSON_IsObject(start)) return false;
    Json *resolved=cJSON_CreateObject();
    const Json *field;
    cJSON_ArrayForEach(field,start) {
        if (!strcmp(field->string,"minute") || !strcmp(field->string,"step")) {
            const double value=field->valuedouble;
            if (!cJSON_IsNumber(field) || !(value>=0 && value<=9007199254740991.0) || floor(value)!=value) break;
            put(resolved,field->string,cJSON_Duplicate(field,false));
        } else if (!strcmp(field->string,"location")) {
            const Json *room=world_index_find(refs,js(start,"location"),nullptr);
            if (strcmp(js(room,"type"),"room")) break;
            set(resolved,"location",js(room,"name"));
        } else if (!strcmp(field->string,"weather")) {
            if (!cJSON_IsString(field) || !display_text(field->valuestring) || strlen(field->valuestring)>600) break;
            set(resolved,"weather",field->valuestring);
        } else break;
    }
    if (field) { cJSON_Delete(resolved); return false; }
    put(compiled,"start",resolved);
    return true;
}

Json *wir_compile(const Json *input, Text *error)
{
    const Json *entities=at(input,"entities"), *edges=at(input,"connections");
    const Json *sources=at(input,"sources"), *facts=at(input,"facts");
    const Json *knowledge=at(input,"knowledge");
    const Json *physical=at(input,"physical");
    const int count=cJSON_GetArraySize(entities);
    if (!cJSON_IsObject(input) || !cJSON_IsNumber(at(input,"version")) ||
        at(input,"version")->valuedouble!=1 || !cJSON_IsArray(entities) || !count ||
        (edges && !cJSON_IsArray(edges)) || (sources && !cJSON_IsArray(sources)) ||
        (facts && !cJSON_IsArray(facts)) || (knowledge && !cJSON_IsArray(knowledge)) ||
        (physical && !cJSON_IsArray(physical))) {
        append(error,"Expected WIR version 1 with entities and an optional connections array.");
        return nullptr;
    }
    if (cJSON_GetArraySize(sources)>WIR_SOURCE_COUNT) {
        append(error,"The source count exceeds 128."); return nullptr;
    }
    WorldIndex refs={0}, documents={0}, evidence={0}, connections={0}, grants={0}, layouts={0};
    Json *compiled=nullptr;
    if (!world_index_open(&refs,(size_t)count) ||
        !world_index_open(&documents,(size_t)cJSON_GetArraySize(sources)) ||
        !world_index_open(&evidence,(size_t)cJSON_GetArraySize(facts)) ||
        !world_index_open(&connections,(size_t)cJSON_GetArraySize(edges)) ||
        !world_index_open(&grants,(size_t)cJSON_GetArraySize(knowledge)) ||
        !world_index_open(&layouts,(size_t)cJSON_GetArraySize(physical))) {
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
        const char *const metadata[]={"subject","predicate","value"};
        for (size_t i=0;i<sizeof metadata/sizeof *metadata;++i) {
            const char *field=js(entry,metadata[i]);
            if (at(entry,metadata[i]) && (!display_text(field) || strlen(field)>200)) {
                format(error,"Invalid %s in source fact %s.",metadata[i],ref); goto invalid;
            }
        }
    }
    cJSON_ArrayForEach(entry,entities) {
        const char *ref=js(entry,"ref");
        if (!cJSON_IsObject(entry) || !symbolic(ref) || entity_rank(js(entry,"type"))<0 ||
            !display_text(js(entry,"name")) || !display_text(js(entry,"description")) ||
            !locks_valid(entry,"entities") ||
            !labels_valid(at(entry,"aliases")) || !labels_valid(at(entry,"tags")) ||
            (at(entry,"external") && !cJSON_IsBool(at(entry,"external"))) ||
            (at(entry,"objective") && !display_text(js(entry,"objective"))) ||
            (at(entry,"material") && !display_text(js(entry,"material"))) ||
            !world_index_add(&refs,ref,nullptr,entry)) {
            format(error,"Invalid entity or duplicate draft reference: %s.",ref); goto invalid;
        }
    }
    cJSON_ArrayForEach(entry,entities) {
        const char *ref=js(entry,"ref"), *type=js(entry,"type"), *parent=js(entry,"parent");
        const int rank=entity_rank(type);
        const bool local=rank>WIR_ROOM && rank<=WIR_NPC;
        if (cJSON_IsTrue(at(entry,"external"))) {
            if ((strncmp(ref,"nwc-",4) && strncmp(ref,"legacy-room-",12)) || rank>WIR_ROOM || *parent ||
                at(entry,"placement") || at(entry,"carriedBy") || at(entry,"worn")) {
                format(error,"Invalid accepted scope: %s.",ref); goto invalid;
            }
            Json *scopes=at(compiled,"externals");
            if (!scopes) scopes=cJSON_AddArrayToObject(compiled,"externals");
            if (!cJSON_AddItemToArray(scopes,cJSON_Duplicate(entry,true))) abort();
            continue;
        }
        const Json *owner=*parent ? world_index_find(&refs,parent,nullptr) : nullptr;
        if ((at(entry,"parent") && !cJSON_IsString(at(entry,"parent"))) ||
            (*parent && (!owner || !wir_child_type(js(owner,"type"),type))) ||
            ((local || rank==WIR_PRICE) && !owner)) {
            format(error,"Invalid parent for %s: %s.",ref,parent); goto invalid;
        }
        const Json *fact=world_index_find(&evidence,js(entry,"fact"),nullptr);
        if (at(entry,"fact") && !fact) { format(error,"Unknown source fact for %s.",ref); goto invalid; }
        Json *node=cJSON_CreateObject();
        set(node,"ref",ref); set(node,"type",type); set(node,"name",js(entry,"name"));
        set(node,"description",js(entry,"description"));
        static const char *const metadata[]={"locks","objective","material","aliases","tags"};
        for (size_t i=0;i<sizeof metadata/sizeof *metadata;++i)
            if (at(entry,metadata[i])) put(node,metadata[i],cJSON_Duplicate(at(entry,metadata[i]),true));
        if (owner) {
            set(node,"parent",js(owner,"ref"));
            if (cJSON_IsTrue(at(owner,"external"))) put(node,"externalParent",cJSON_CreateTrue());
        }
        if (local) set(node,"room",js(owner,"name"));
        if (!compile_properties(entry,node,rank,&refs)) {
            format(error,"Invalid properties for %s.",ref); cJSON_Delete(node); goto invalid;
        }
        const Json *placement=at(entry,"placement"), *worn=at(entry,"worn"), *carrier=at(entry,"carriedBy");
        if (placement || worn || carrier) {
            const Json *holder=world_index_find(&refs,js(entry,"carriedBy"),nullptr);
            const Json *target=world_index_find(&refs,js(placement,"target"),nullptr);
            const char *relation=js(placement,"relation");
            const bool compatible=!compare_name(parent,js(holder,"parent"));
            const int holder_rank=entity_rank(js(holder,"type"));
            if (rank!=WIR_OBJECT || (worn && (!carrier || !cJSON_IsBool(worn))) ||
                (carrier && ((holder_rank!=WIR_CHARACTER && holder_rank!=WIR_NPC) || !compatible || placement)) ||
                (placement && (!cJSON_IsObject(placement) || entity_rank(js(target,"type"))!=WIR_OBJECT ||
                    target==entry || at(target,"carriedBy") || compare_name(parent,js(target,"parent")) ||
                    (strcmp(relation,"in") && strcmp(relation,"on") && strcmp(relation,"under") &&
                        strcmp(relation,"beside"))))) {
                format(error,"Invalid inventory or placement for %s.",ref); cJSON_Delete(node); goto invalid;
            }
            if (carrier) {
                set(node,"holder",js(holder,"name")); set(node,"holderRef",js(holder,"ref"));
                put(node,"worn",cJSON_CreateBool(cJSON_IsTrue(worn)));
            } else if (placement) {
                set(node,"target",js(target,"name")); set(node,"targetRef",js(target,"ref"));
                set(node,"relation",relation);
            }
        }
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
        Json *bucket=rank==WIR_ROOM ? rooms : rank==WIR_CHARACTER ? actors : other;
        if (rank==WIR_NPC) {
            bucket=at(compiled,"npcs");
            if (!bucket) bucket=cJSON_AddArrayToObject(compiled,"npcs");
        }
        if (!cJSON_AddItemToArray(bucket,node)) abort();
    }
    if (!placement_acyclic(entities,&refs,error)) goto invalid;
    if (!compile_start(at(input,"start"),compiled,&refs)) {
        append(error,"Invalid starting clock, weather, or location."); goto invalid;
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
        if (cJSON_IsTrue(at(from,"external"))) put(link,"externalFrom",cJSON_CreateTrue());
        if (cJSON_IsTrue(at(to,"external"))) put(link,"externalTo",cJSON_CreateTrue());
        if (!cJSON_AddItemToArray(links,link)) abort();
    }
    cJSON_ArrayForEach(entry,knowledge) {
        const char *ref=js(entry,"ref"), *kind=js(entry,"kind");
        const char *visibility=js(entry,"visibility");
        const bool private=!*visibility || !strcmp(visibility,"private");
        const Json *recipient=world_index_find(&refs,js(entry,"recipient"),nullptr);
        const Json *fact=world_index_find(&evidence,js(entry,"fact"),nullptr);
        const char *text=fact ? js(fact,"quote") : js(entry,"text");
        if (!symbolic(ref) || (at(entry,"visibility") && !cJSON_IsString(at(entry,"visibility"))) ||
            (at(entry,"kind") && !cJSON_IsString(at(entry,"kind"))) ||
            (!private && strcmp(visibility,"public") && strcmp(visibility,"narrator")) ||
            (private ? !recipient || (strcmp(js(recipient,"type"),"character") && strcmp(js(recipient,"type"),"npc")) :
                at(entry,"recipient")!=nullptr) ||
            (at(entry,"fact") && (!fact || at(entry,"text"))) || !display_text(text) || strlen(text)>1200 ||
            (*kind && strcmp(kind,"belief") && strcmp(kind,"memory") && strcmp(kind,"hearsay") &&
                strcmp(kind,"observed") && strcmp(kind,"fact") && strcmp(kind,"assumption")) ||
            !locks_valid(entry,"knowledge") || !world_index_add(&grants,ref,nullptr,entry)) {
            format(error,"Invalid knowledge record: %s.",ref); goto invalid;
        }
        Json *list=at(compiled,"knowledge");
        if (!list) list=cJSON_AddArrayToObject(compiled,"knowledge");
        Json *grant=cJSON_CreateObject();
        set(grant,"ref",ref); set(grant,"visibility",private ? "private" : visibility);
        if (private) {
            set(grant,"recipient",js(recipient,"name")); set(grant,"recipientRef",js(recipient,"ref"));
        }
        set(grant,"fact",text);
        set(grant,"kind",*kind ? kind : fact ? "hearsay" : "belief");
        set(grant,"source",fact ? "world compiler source" : "world compiler draft");
        if (fact) {
            set(grant,"sourceRef",js(fact,"source")); set(grant,"factRef",js(fact,"ref"));
        }
        if (at(entry,"locks")) put(grant,"locks",cJSON_Duplicate(at(entry,"locks"),true));
        if (!cJSON_AddItemToArray(list,grant)) abort();
    }
    cJSON_ArrayForEach(entry,physical) {
        const char *ref=js(entry,"ref");
        const Json *room=world_index_find(&refs,js(entry,"room"),nullptr), *setup=at(entry,"setup");
        if (!symbolic(ref) || strcmp(js(room,"type"),"room") || !locks_valid(entry,"physical") ||
            (setup && !cJSON_IsArray(setup)) || !cJSON_IsArray(at(entry,"min")) ||
            (at(entry,"resolve") && !cJSON_IsBool(at(entry,"resolve"))) ||
            !cJSON_IsArray(at(entry,"max")) || !world_index_add(&layouts,ref,nullptr,entry)) {
            format(error,"Invalid physical room definition: %s.",ref); goto invalid;
        }
        Json *list=at(compiled,"physical");
        if (!list) list=cJSON_AddArrayToObject(compiled,"physical");
        Json *layout=cJSON_Duplicate(entry,true);
        set(layout,"name",js(room,"name"));
        if (!cJSON_AddItemToArray(list,layout)) abort();
    }
    world_index_close(&refs); world_index_close(&documents); world_index_close(&evidence); world_index_close(&connections);
    world_index_close(&grants); world_index_close(&layouts);
    return compiled;
invalid:
    cJSON_Delete(compiled);
    world_index_close(&refs); world_index_close(&documents); world_index_close(&evidence); world_index_close(&connections);
    world_index_close(&grants); world_index_close(&layouts);
    return nullptr;
}

void wir_render_entry(const Json *input, const Json *entry, const Json *parent, bool details, Text *out)
{
    const char *ref=js(entry,"ref");
    format(out,"%s · %s · %s%s%s\n",ref,js(entry,"type"),js(entry,"name"),
           parent ? " · in " : "",js(parent,"name"));
    if (!details) return;
    const Json *source=at(entry,"provenance");
    if (*js(entry,"description")) format(out,"  %s\n",js(entry,"description"));
    const int rank=entity_rank(js(entry,"type"));
    if (rank>=0 && rank<=WIR_NPC) {
        int detail=rank<2 ? 0 : rank<4 ? 1 : rank<6 ? 2 : 3;
        if (rank==WIR_ROOM) {
            const Json *layout;
            cJSON_ArrayForEach(layout,at(input,"physical"))
                if (!compare_name(ref,js(layout,"room"))) { detail=4; break; }
            const int stored=number(entry,"detailLevel");
            if (!at(input,"version") && (stored==4 || stored==5)) detail=stored;
        }
        format(out,"  Detail level %d\n",detail);
    }
    if (cJSON_IsTrue(at(entry,"external"))) append(out,"  Accepted scope\n");
    if (wir_locked(entry,nullptr)) append(out,"  Locked properties\n");
    if (*js(entry,"objective")) format(out,"  Objective: %s\n",js(entry,"objective"));
    if (*js(entry,"material")) format(out,"  Material: %s\n",js(entry,"material"));
    if (*js(entry,"location")) format(out,"  Current location: %s\n",js(entry,"location"));
    if (*js(entry,"owner")) format(out,"  Current holder: %s\n",js(entry,"owner"));
    if (*js(entry,"target")) format(out,"  Placement: %s %s\n",js(entry,"relation"),js(entry,"target"));
    const Json *property;
    cJSON_ArrayForEach(property,at(entry,"properties")) {
        if (cJSON_IsString(property)) format(out,"  %s · %s\n",property->string,property->valuestring);
        else if (cJSON_IsNumber(property)) format(out,"  %s · %.9g\n",property->string,property->valuedouble);
    }
    if (!source) {
        const Json *fact=wir_find(input,"facts",js(entry,"fact"));
        const Json *document=fact ? wir_find(input,"sources",js(fact,"source")) : nullptr;
        if (document) format(out,"  Source: %s · %s\n",js(document,"title"),js(fact,"quote"));
    }
    if (source) format(out,"  Source: %s · %s\n",js(source,"title"),js(source,"quote"));
    if (*js(entry,"from")) format(out,"  Connects %s and %s\n",js(entry,"from"),js(entry,"to"));
}

void wir_inspect_page(const Json *input, const char *query, size_t offset, Text *out)
{
    WirCatalog *catalog=wir_catalog_open(input);
    wir_catalog_query(catalog,query,offset,out);
    wir_catalog_close(catalog);
}

void wir_inspect(const Json *input, const char *query, Text *out)
{
    wir_inspect_page(input,query,0,out);
}

static bool named_child(const WirCatalog *catalog, const char *name, const char *type, int rank)
{
    if (rank==WIR_NPC || rank==WIR_CHARACTER)
        return wir_catalog_has_name(catalog,name,"character") || wir_catalog_has_name(catalog,name,"npc");
    return wir_catalog_has_name(catalog,name,type);
}

bool wir_append_generated_children(Json *draft, const Json *edits, const WirCatalog *draft_index,
                                   const WirCatalog *accepted, int room_target, int party_target, Text *error)
{
    Json *document=at(draft,"wir"), *entities=at(document,"entities");
    const int count=cJSON_GetArraySize(edits);
    if (!draft_index || !accepted || !cJSON_IsArray(entities) || !cJSON_IsArray(edits) || !count) {
        append(error,"The draft or accepted index is unavailable."); return false;
    }
    WorldIndex refs={0}, names={0};
    Json *raw=cJSON_CreateArray(), *normalized=cJSON_CreateArray();
    Json *bucket=nullptr;
    const char *bucket_name=nullptr;
    const Json *edit;
    bool ok=false;
    if (!world_index_open(&refs,(size_t)count) || !world_index_open(&names,(size_t)count)) {
        append(error,"Could not allocate the batch index."); goto done;
    }
    cJSON_ArrayForEach(edit,edits) {
        const Json *entry=at(edit,"value");
        const char *ref=js(entry,"ref"), *type=js(entry,"type"), *name=js(entry,"name");
        const char *description=js(entry,"description");
        const int rank=entity_rank(type);
        const Json *parent=wir_catalog_entity(draft_index,js(entry,"parent"));
        const bool external=cJSON_IsTrue(at(parent,"external"));
        const Json *scope=external ? wir_catalog_entity(accepted,js(parent,"ref")) : parent;
        if (strcmp(js(edit,"op"),"add") || at(edit,"group") || !cJSON_IsObject(entry) ||
            cJSON_GetArraySize(entry)!=5 || rank<WIR_ROOM || rank>WIR_NPC ||
            !symbolic(ref) || !wir_runtime_name(name) || !display_text(description) || strlen(description)>600 ||
            !scope || !wir_child_type(js(scope,"type"),type) ||
            (external && (strcmp(js(scope,"name"),js(parent,"name")) ||
                strcmp(js(scope,"description"),js(parent,"description")) ||
                strcmp(js(scope,"type"),js(parent,"type"))))) {
            format(error,"Invalid generated child or parent for %s.",ref); goto done;
        }
        if (wir_catalog_entity(draft_index,ref) || !world_index_add(&refs,ref,nullptr,entry) ||
            named_child(draft_index,name,type,rank) || named_child(accepted,name,type,rank) ||
            !world_index_add(&names,name,nullptr,entry)) {
            format(error,"Duplicate generated name or reference for %s.",name); goto done;
        }
        const char *group=rank==WIR_ROOM ? "rooms" : rank==WIR_CHARACTER ? "characters" :
            rank==WIR_NPC ? "npcs" : "entities";
        Json *destination=at(draft,group);
        if ((!cJSON_IsArray(destination) && (destination || rank!=WIR_NPC)) ||
            (bucket_name && strcmp(bucket_name,group))) {
            append(error,"Generated batches must use one entity type."); goto done;
        }
        bucket=destination;
        bucket_name=group;
        const int target=rank==WIR_ROOM ? room_target : rank==WIR_CHARACTER ? party_target : 0;
        if (target && count>target-cJSON_GetArraySize(bucket)) {
            append(error,"The batch exceeds the requested room or character count."); goto done;
        }
        Json *node=cJSON_Duplicate(entry,true);
        set(node,"parent",js(parent,"ref"));
        if (external) put(node,"externalParent",cJSON_CreateTrue());
        if (rank>WIR_ROOM) set(node,"room",js(scope,"name"));
        if (!cJSON_AddItemToArray(raw,cJSON_Duplicate(entry,true)) ||
            !cJSON_AddItemToArray(normalized,node)) abort();
    }
    if (!bucket) bucket=cJSON_AddArrayToObject(draft,bucket_name);
    while (raw->child)
        if (!cJSON_AddItemToArray(entities,cJSON_DetachItemViaPointer(raw,raw->child))) abort();
    while (normalized->child)
        if (!cJSON_AddItemToArray(bucket,cJSON_DetachItemViaPointer(normalized,normalized->child))) abort();
    ok=true;
done:
    cJSON_Delete(raw); cJSON_Delete(normalized);
    world_index_close(&refs); world_index_close(&names);
    return ok;
}
