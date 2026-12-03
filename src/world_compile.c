#include "world_compile.h"

#include <ctype.h>
#include <math.h>
#include <stdio.h>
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
    if (other && compare_name(key,other)>0) *entry=(WorldIndexEntry){other,key,value};
    else *entry=(WorldIndexEntry){key,other,value};
    return true;
}

void world_index_close(WorldIndex *index)
{
    free(index->entries);
}

enum {
    WIR_ROOM=WIR_PLACE_ROOM, WIR_CHARACTER, WIR_OBJECT, WIR_NPC, WIR_RULE, WIR_ORGANIZATION,
    WIR_HISTORY, WIR_CURRENCY, WIR_MARKET, WIR_PRICE, WIR_ENVIRONMENT, WIR_RELATIONSHIP, WIR_MATERIAL
};

static const char *const entity_types[]={[WIR_CHARACTER]="character","object","npc","rule","organization","history","currency","market","price",
        "environment","relationship","material"};

static const char *const hierarchy_names[]={"legacy","countries","wilderness","colonies","facilities","aquatic",
    "underground","vessels","aerial","virtual","generic"};
static const char *const hierarchy_places[WIR_HIERARCHIES][WIR_ROOM+1]={
    {"world","","region","","settlement","district","","","building","floor","","room"},
    {"world","continent","country","province","city","district","neighborhood","street","building","floor","wing","room"},
    {"world","landmass","wildland","ecoregion","biome","tract","range","trail","site","stratum","microhabitat","clearing"},
    {"world","system","colony","territory","outpost","sector","habitat-block","corridor","module","deck","bay","compartment"},
    {"world","network","campus","precinct","complex","department","unit","concourse","facility","storey","suite","work-area"},
    {"world","waterscape","basin","waterbody","reef","shelf","shoal","channel","formation","depth-band","pocket","dive-site"},
    {"world","underworld","cave-system","cavern-zone","cavern","grotto","cluster","tunnel","vault","tier","alcove","chamber"},
    {"world","fleet","flotilla","squadron","vessel","superstructure","division","gangway","assembly","platform","block","cabin"},
    {"world","skyscape","airspace","air-region","skyport","air-sector","flight-zone","skyway","dock","terrace","berth","perch"},
    {"world","grid","instance","partition","node","shard","subnet","linkway","process","layer","container","scene"},
    {"world","domain","area","subarea","hub","zone","subzone","route","structure","level","section","location"}
};

static const struct { const char *name; int level; WirHierarchy family; } branch_places[]={
    {"rural-area",WIR_PLACE_REGION,WIR_WILDERNESS},
    {"town",WIR_PLACE_CENTER,WIR_COUNTRIES},{"village",WIR_PLACE_CENTER,WIR_COUNTRIES},
    {"hamlet",WIR_PLACE_CENTER,WIR_COUNTRIES},{"farmstead",WIR_PLACE_BUILDING,WIR_WILDERNESS},
    {"alley",WIR_ROOM,WIR_COUNTRIES},{"market-square",WIR_ROOM,WIR_COUNTRIES},
    {"trailhead",WIR_ROOM,WIR_WILDERNESS},{"field",WIR_ROOM,WIR_WILDERNESS},
    {"bazaar",WIR_PLACE_QUARTER,WIR_COUNTRIES},{"market-stall",WIR_ROOM,WIR_COUNTRIES},
    {"arcade",WIR_PLACE_BUILDING,WIR_COUNTRIES},{"shop",WIR_ROOM,WIR_COUNTRIES},
    {"harbor",WIR_PLACE_DISTRICT,WIR_COUNTRIES},{"promenade",WIR_PLACE_ROUTE,WIR_COUNTRIES},
    {"quay",WIR_ROOM,WIR_COUNTRIES},{"pier",WIR_ROOM,WIR_COUNTRIES},
    {"ridgeline",WIR_PLACE_ROUTE,WIR_WILDERNESS},{"summit",WIR_ROOM,WIR_WILDERNESS},
    {"overlook",WIR_ROOM,WIR_WILDERNESS},{"marsh",WIR_PLACE_DISTRICT,WIR_WILDERNESS},
    {"boardwalk",WIR_ROOM,WIR_WILDERNESS},{"bird-hide",WIR_ROOM,WIR_WILDERNESS},
    {"cave-ledge",WIR_ROOM,WIR_UNDERGROUND},{"cave-pool",WIR_ROOM,WIR_UNDERGROUND},
    {"bridge",WIR_ROOM,WIR_VESSELS},{"engine-room",WIR_ROOM,WIR_VESSELS},
    {"airlock",WIR_ROOM,WIR_COLONIES},{"observation-port",WIR_ROOM,WIR_COLONIES},
    {"courtyard",WIR_ROOM,WIR_FACILITIES},{"workshop",WIR_ROOM,WIR_FACILITIES},
    {"access-point",WIR_ROOM,WIR_VIRTUAL},{"sandbox",WIR_ROOM,WIR_VIRTUAL},
    {"reef-shelf",WIR_ROOM,WIR_AQUATIC},{"blue-hole",WIR_ROOM,WIR_AQUATIC},
    {"landing-pad",WIR_ROOM,WIR_AERIAL},{"viewing-deck",WIR_ROOM,WIR_AERIAL}
};

bool wir_branch_leaf(const char *type)
{
    for (size_t i=0;i<sizeof branch_places/sizeof *branch_places;++i)
        if (branch_places[i].level==WIR_ROOM && !strcmp(type,branch_places[i].name)) return true;
    return false;
}

void wir_branch_children(const char *parent, Text *out)
{
    for (size_t i=0;i<sizeof branch_places/sizeof *branch_places;++i)
        if (wir_child_type(parent,branch_places[i].name)) format(out," %s",branch_places[i].name);
}

const char *wir_hierarchy_name(WirHierarchy hierarchy) { return hierarchy_names[hierarchy]; }
const char *wir_hierarchy_type(WirHierarchy hierarchy, int level) { return hierarchy_places[hierarchy][level]; }

WirHierarchy wir_hierarchy_for_type(const char *type)
{
    for (size_t i=0;i<sizeof branch_places/sizeof *branch_places;++i)
        if (!strcmp(type,branch_places[i].name)) return branch_places[i].family;
    if (*type)
        for (WirHierarchy h=WIR_COUNTRIES;h<WIR_HIERARCHIES;++h)
            for (int level=1;level<=WIR_ROOM;++level)
                if (!strcmp(type,hierarchy_places[h][level]) && strcmp(type,hierarchy_places[WIR_LEGACY][level]))
                    return h;
    return WIR_LEGACY;
}

static WirHierarchy describe_hierarchy(const char *description)
{
    static const char *const cues[WIR_GENERIC-WIR_COUNTRIES][18]={
        [WIR_COUNTRIES-WIR_COUNTRIES]={"country","city","capital","province","continent","kingdom","municipal","town","district","street","urban","metropolis","village","cities"},
        [WIR_WILDERNESS-WIR_COUNTRIES]={"wilderness","wildland","forest","jungle","swamp","desert","alpine","tundra","savanna","wetland","biome","ravine","mountain","woodland","nature"},
        [WIR_COLONIES-WIR_COUNTRIES]={"colony","orbital","spacecraft","starship","spaceship","asteroid","lunar","martian","airlock","pressurized","spaceport","terraform","offworld","planetary","habitat","outpost","colonies"},
        [WIR_FACILITIES-WIR_COUNTRIES]={"campus","laboratory","hospital","university","factory","facility","airport","warehouse","school","museum","industrial","institution","complex","concourse"},
        [WIR_AQUATIC-WIR_COUNTRIES]={"underwater","pelagic","seabed","oceanic","reef","aquatic","marine","ocean","lake","lagoon","estuary","submarine","archipelago","shoal"},
        [WIR_UNDERGROUND-WIR_COUNTRIES]={"subterranean","underground","dungeon","catacomb","cavern","cave","mine","tunnel","grotto","karst","bunker","excavation","undercity","sinkhole"},
        [WIR_VESSELS-WIR_COUNTRIES]={"naval","ship","flotilla","ferry","vessel","sailing","schooner","barge","freighter","icebreaker","fleet","yacht"},
        [WIR_AERIAL-WIR_COUNTRIES]={"airborne","airship","aerial","skyport","skyscape","airspace","aircraft","zeppelin","balloon","cloud"},
        [WIR_VIRTUAL-WIR_COUNTRIES]={"virtual","cyberspace","digital","metaverse","datacenter","simulation","server","networked","avatar","synthetic"}
    };
    unsigned scores[WIR_GENERIC-WIR_COUNTRIES]={0};
    while (*description) {
        while (*description && !isalnum((unsigned char)*description)) ++description;
        const char *word=description;
        while (isalnum((unsigned char)*description)) ++description;
        const size_t length=(size_t)(description-word);
        if (!length) break;
        for (size_t i=0;i<sizeof scores/sizeof *scores;++i) for (size_t j=0;j<18 && cues[i][j];++j) {
            const size_t n=strlen(cues[i][j]);
            if (length!=n && (length!=n+1 || tolower((unsigned char)word[n])!='s')) continue;
            size_t k=0;
            while (k<n && tolower((unsigned char)word[k])==cues[i][j][k]) ++k;
            if (k==n) scores[i]+=j<5 ? 3 : 1;
        }
    }
    size_t selected=0;
    for (size_t i=1;i<sizeof scores/sizeof *scores;++i) if (scores[i]>scores[selected]) selected=i;
    return scores[selected] ? (WirHierarchy)(WIR_COUNTRIES+selected) : WIR_HIERARCHIES;
}

WirHierarchy wir_choose_hierarchy(const WirCatalog *catalog, const Json *scope, const char *premise,
                                  WirHierarchy preference)
{
    int depth=0;
    for (const Json *entry=scope;entry && depth<=WIR_PLACE_ROOM;entry=wir_catalog_entity(catalog,js(entry,"parent")),++depth) {
        const char *type=js(entry,"type");
        WirHierarchy family=wir_hierarchy_for_type(type);
        if (family==WIR_GENERIC) continue;
        if (family!=WIR_LEGACY || !strcmp(type,"region") || !strcmp(type,"settlement")) return family;
    }
    if (preference<WIR_HIERARCHIES) return preference;
    WirHierarchy inferred=describe_hierarchy(js(scope,"description"));
    if (inferred==WIR_HIERARCHIES) inferred=describe_hierarchy(js(scope,"name"));
    if (inferred==WIR_HIERARCHIES) inferred=describe_hierarchy(premise);
    return inferred==WIR_HIERARCHIES ? WIR_GENERIC : inferred;
}

void wir_geography_schema(Text *out)
{
    for (WirHierarchy h=WIR_LEGACY;h<WIR_HIERARCHIES;++h)
        for (int level=WIR_PLACE_MACRO;level<=WIR_PLACE_ROOM;++level) {
            const char *type=wir_hierarchy_type(h,level);
            if (!*type || (h!=WIR_LEGACY && !strcmp(type,wir_hierarchy_type(WIR_LEGACY,level)))) continue;
            format(out,"\"%s\",",type);
        }
    for (size_t i=0;i<sizeof branch_places/sizeof *branch_places;++i)
        format(out,"\"%s\",",branch_places[i].name);
}

static int entity_rank(const char *type)
{
    if (!strcmp(type,"room")) return WIR_ROOM;
    for (size_t i=WIR_CHARACTER;i<sizeof entity_types/sizeof *entity_types;++i)
        if (!strcmp(entity_types[i],type)) return (int)i;
    for (size_t i=0;i<sizeof branch_places/sizeof *branch_places;++i)
        if (!strcmp(type,branch_places[i].name)) return branch_places[i].level;
    if (*type)
        for (WirHierarchy h=WIR_LEGACY;h<WIR_HIERARCHIES;++h)
            for (int level=WIR_PLACE_WORLD;level<=WIR_ROOM;++level)
                if (!strcmp(type,hierarchy_places[h][level])) return level;
    return -1;
}

int wir_place_level(const char *type)
{
    const int level=entity_rank(type);
    return level<=WIR_ROOM ? level : -1;
}

bool wir_place_leaf(const char *type) { return entity_rank(type)==WIR_ROOM; }

bool wir_child_type(const char *parent, const char *child)
{
    const int upper=entity_rank(parent), lower=entity_rank(child);
    if (upper<0 || lower<0) return false;
    if (lower<=WIR_ROOM) {
        const WirHierarchy a=wir_hierarchy_for_type(parent), b=wir_hierarchy_for_type(child);
        const bool rural_boundary=(!strcmp(parent,"rural-area") &&
            (!strcmp(child,"town") || !strcmp(child,"village") || !strcmp(child,"hamlet"))) ||
            (a==WIR_COUNTRIES && upper<=WIR_PLACE_AREA && !strcmp(child,"rural-area"));
        return lower>upper && (rural_boundary || a==WIR_LEGACY || b==WIR_LEGACY ||
            a==WIR_GENERIC || b==WIR_GENERIC || a==b);
    }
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

static bool store_value(Json *record, const char *key, Json *value)
{
    const bool stored=value && (at(record,key) ? cJSON_ReplaceItemInObjectCaseSensitive(record,key,value) :
        cJSON_AddItemToObject(record,key,value));
    if (!stored) cJSON_Delete(value);
    return stored;
}

static bool append_value(Json *array, Json *value)
{
    if (value && cJSON_AddItemToArray(array,value)) return true;
    cJSON_Delete(value);
    return false;
}

static bool allocation_error(Text *error)
{
    append(error,"Could not allocate the world compiler operation.");
    return false;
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
    Json *old=at(entry,"description"), *projected_old=at(projected,"description");
    if (!cJSON_IsString(old) || !cJSON_IsString(projected_old)) {
        append(error,"The compiled entity could not be found."); return false;
    }
    Json *next=cJSON_CreateString(description), *projected_next=cJSON_CreateString(description);
    if (!next || !projected_next) {
        cJSON_Delete(next); cJSON_Delete(projected_next); return allocation_error(error);
    }
    next->string=projected_next->string=(char *)"description";
    next->type|=cJSON_StringIsConst;
    projected_next->type|=cJSON_StringIsConst;
    cJSON_ReplaceItemViaPointer(entry,old,next);
    cJSON_ReplaceItemViaPointer(projected,projected_old,projected_next);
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
            !strcmp(field,"kind") || !strcmp(field,"visibility") || !strcmp(field,"scope");
    if (!strcmp(group,"physical")) return !strcmp(field,"room") || !strcmp(field,"min") ||
        !strcmp(field,"max") || !strcmp(field,"setup") || !strcmp(field,"resolve");
    static const char *const fields[]={"name","description","parent","fact","objective","material",
        "carriedBy","worn","placement","properties","aliases","tags"};
    for (size_t i=0;i<sizeof fields/sizeof *fields;++i) if (!strcmp(fields[i],field)) return true;
    return false;
}

typedef struct {
    size_t children, connections, bindings, grants, layouts;
} DraftReferences;

static DraftReferences draft_references(const Json *input, const Json *entity)
{
    const char *ref=js(entity,"ref"), *type=js(entity,"type"), *name=js(entity,"name");
    static const char *const properties[]={"organization","currency","item","from","to","material"};
    DraftReferences result={0};
    const Json *record;
    cJSON_ArrayForEach(record,at(input,"entities")) {
        if (record==entity) continue;
        if (!compare_name(ref,js(record,"parent"))) ++result.children;
        if (!compare_name(ref,js(record,"carriedBy")) ||
            !compare_name(ref,js(at(record,"placement"),"target"))) ++result.bindings;
        for (size_t i=0;i<sizeof properties/sizeof *properties;++i)
            if (!compare_name(ref,js(at(record,"properties"),properties[i]))) ++result.bindings;
    }
    if (!compare_name(ref,js(at(input,"start"),"location"))) ++result.bindings;
    cJSON_ArrayForEach(record,at(input,"connections"))
        if (!compare_name(ref,js(record,"from")) || !compare_name(ref,js(record,"to"))) ++result.connections;
    cJSON_ArrayForEach(record,at(input,"knowledge"))
        if (!compare_name(ref,js(record,"recipient")) || !compare_name(ref,js(record,"scope"))) ++result.grants;
    cJSON_ArrayForEach(record,at(input,"physical")) {
        if (!compare_name(ref,js(record,"room"))) { ++result.layouts; continue; }
        if (strcmp(type,"object") && strcmp(type,"character") && strcmp(type,"npc")) continue;
        const Json *op;
        bool used=false;
        cJSON_ArrayForEach(op,at(record,"setup")) {
            const Json *field;
            cJSON_ArrayForEach(field,op) {
                if (cJSON_IsString(field) && !compare_name(name,field->valuestring)) { used=true; break; }
            }
            if (used) { ++result.layouts; break; }
        }
    }
    return result;
}

void wir_draft_references(const Json *input, const Json *entity, Text *out)
{
    if (!entity) return;
    const DraftReferences found=draft_references(input,entity);
    format(out,"%zu direct children · %zu traversal links · %zu state references · %zu knowledge grants · %zu layouts\n",
        found.children,found.connections,found.bindings,found.grants,found.layouts);
}

const Json *wir_replacement_target(const Json *input, const char *ref, const char *replacement, Text *error)
{
    const Json *entity=wir_find(input,"entities",ref);
    if (!entity || !symbolic(replacement) || wir_find(input,"entities",replacement)) {
        append(error,"Choose a draft entity and an unused symbolic reference for its replacement."); return nullptr;
    }
    if (cJSON_IsTrue(at(entity,"external")) || wir_locked(entity,nullptr) || at(entity,"fact")) {
        append(error,"The entity is accepted, locked, or source-backed. Choose an unprotected draft entry."); return nullptr;
    }
    if (at(entity,"properties") || at(entity,"carriedBy") || at(entity,"placement")) {
        append(error,"Resolve the entity's typed properties or inventory placement before replacing it."); return nullptr;
    }
    const DraftReferences found=draft_references(input,entity);
    if (found.children || found.connections || found.bindings || found.grants || found.layouts) {
        append(error,"Reassign dependent records explicitly before replacing this identity.\n");
        wir_draft_references(input,entity,error);
        return nullptr;
    }
    return entity;
}

Json *wir_replacement_edit(const Json *input, const char *ref, const char *replacement,
                           const Json *entry, Text *error)
{
    const Json *entity=wir_replacement_target(input,ref,replacement,error);
    if (!entity) return nullptr;
    const char *name=js(entry,"name"), *description=js(entry,"description");
    if (!cJSON_IsObject(entry) || cJSON_GetArraySize(entry)!=2 || !wir_runtime_name(name) ||
        !compare_name(name,js(entity,"name")) || !display_text(description) || strlen(description)>600) {
        append(error,"The replacement needs a different name and a description of up to 600 bytes."); return nullptr;
    }
    Json *batch=cJSON_CreateObject(), *edits=cJSON_AddArrayToObject(batch,"edits");
    if (!edits || !cJSON_AddStringToObject(batch,"op","batch")) goto memory;
    Json *remove=cJSON_CreateObject();
    if (!append_value(edits,remove) || !cJSON_AddStringToObject(remove,"op","remove") ||
        !cJSON_AddStringToObject(remove,"ref",js(entity,"ref"))) goto memory;
    Json *add=cJSON_CreateObject();
    if (!append_value(edits,add) || !cJSON_AddStringToObject(add,"op","add")) goto memory;
    Json *node=cJSON_AddObjectToObject(add,"value");
    const char *parent=js(entity,"parent");
    if (!node || !cJSON_AddStringToObject(node,"ref",replacement) ||
        !cJSON_AddStringToObject(node,"type",js(entity,"type")) ||
        (*parent && !cJSON_AddStringToObject(node,"parent",parent)) ||
        !cJSON_AddStringToObject(node,"name",name) || !cJSON_AddStringToObject(node,"description",description)) goto memory;
    return batch;
memory:
    cJSON_Delete(batch);
    allocation_error(error);
    return nullptr;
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
    if (!strcmp(action,"connect-chain")) {
        const Json *task=at(operation,"roomTask"), *count=at(operation,"count");
        if (!cJSON_IsNumber(task) || task->valueint<1 || task->valuedouble!=task->valueint ||
            !cJSON_IsNumber(count) || count->valueint<2 || count->valuedouble!=count->valueint ||
            count->valueint>cJSON_GetArraySize(at(input,"entities"))) {
            append(error,"A traversal chain requires an existing generated room batch.");
            return false;
        }
        Json *pending=cJSON_CreateArray();
        if (!pending) return allocation_error(error);
        for (int i=1;i<count->valueint;++i) {
            char from[45], to[45];
            snprintf(from,sizeof from,"task-%d-%d",task->valueint,i);
            snprintf(to,sizeof to,"task-%d-%d",task->valueint,i+1);
            Json *edge=cJSON_CreateObject();
            if (!append_value(pending,edge) || !cJSON_AddStringToObject(edge,"from",from) ||
                !cJSON_AddStringToObject(edge,"to",to)) {
                cJSON_Delete(pending); return allocation_error(error);
            }
        }
        Json *edges=at(input,"connections");
        if (!edges) return store_value(input,"connections",pending) || allocation_error(error);
        if (!cJSON_IsArray(edges)) {
            cJSON_Delete(pending); append(error,"The current traversal list is invalid."); return false;
        }
        while (pending->child) cJSON_AddItemToArray(edges,cJSON_DetachItemViaPointer(pending,pending->child));
        cJSON_Delete(pending);
        return true;
    }
    if (!strcmp(action,"source-policy")) {
        const char *policy=js(operation,"value");
        if (strcmp(policy,"ranked") && strcmp(policy,"manual")) {
            append(error,"Choose manual or ranked source conflict resolution.");
            return false;
        }
        return store_value(input,"sourcePolicy",cJSON_CreateString(policy)) || allocation_error(error);
    }
    if (!strcmp(action,"source-review")) {
        const Json *records=at(operation,"value"), *record;
        if (!cJSON_IsArray(records) || cJSON_GetArraySize(records)>120) {
            append(error,"Supply a bounded array of source conflict reviews."); return false;
        }
        cJSON_ArrayForEach(record,records) {
            const Json *first=wir_find(input,"facts",js(record,"first"));
            const Json *second=wir_find(input,"facts",js(record,"second"));
            const char *reason=js(record,"reason");
            if (!first || !second || first==second || !display_text(reason) || strlen(reason)>600 ||
                strcmp(js(first,"quote"),js(record,"firstQuote")) || strcmp(js(second,"quote"),js(record,"secondQuote"))) {
                append(error,"The source review does not match the current evidence."); return false;
            }
        }
        return store_value(input,"sourceReview",cJSON_Duplicate(records,true)) || allocation_error(error);
    }
    if (!strcmp(action,"start") && cJSON_IsObject(operation)) {
        const Json *settings=at(operation,"value");
        if (cJSON_IsObject(settings)) {
            if (!store_value(input,"start",cJSON_Duplicate(settings,true))) return allocation_error(error);
        }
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
        Json *copy=connections ? cJSON_CreateObject() : cJSON_Duplicate(item,true);
        if (connections && (!cJSON_AddStringToObject(copy,"from",js(operation,"from")) ||
                            !cJSON_AddStringToObject(copy,"to",js(operation,"to")))) {
            cJSON_Delete(copy); return allocation_error(error);
        }
        if (array) {
            if (!append_value(array,copy)) return allocation_error(error);
        } else {
            array=cJSON_CreateArray();
            if (!append_value(array,copy)) { cJSON_Delete(array); return allocation_error(error); }
            if (!store_value(input,group,array)) return allocation_error(error);
        }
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
            if (locks) {
                if (!store_value(locks,field,cJSON_CreateTrue())) return allocation_error(error);
            } else {
                locks=cJSON_CreateObject();
                if (!store_value(locks,field,cJSON_CreateTrue())) {
                    cJSON_Delete(locks); return allocation_error(error);
                }
                if (!store_value(entry,"locks",locks)) return allocation_error(error);
            }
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
        else if (!store_value(entry,field,cJSON_Duplicate(value,true))) return allocation_error(error);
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
    {WIR_MATERIAL,"category",0,-1,-1},
    {WIR_OBJECT,"material",0,0,WIR_MATERIAL},
    {WIR_CHARACTER,"organization",0,0,WIR_ORGANIZATION},
    {WIR_NPC,"organization",0,0,WIR_ORGANIZATION},
    {WIR_RELATIONSHIP,"from",0,0,WIR_CHARACTER},
    {WIR_RELATIONSHIP,"to",0,0,WIR_CHARACTER},
    {WIR_RELATIONSHIP,"score",-100,100,-1}
};

bool wir_generation_property_schema(const char *type, Text *schema)
{
    const int rank=entity_rank(type);
    if (rank<WIR_RULE) return false;
    append(schema,"{\"type\":\"object\",\"properties\":{");
    bool first=true;
    for (size_t i=0;i<sizeof property_rules/sizeof *property_rules;++i) {
        const PropertyRule *rule=&property_rules[i];
        if (rank!=rule->rank) continue;
        format(schema,"%s\"%s\":{",first ? "" : ",",rule->name);
        first=false;
        if (rule->target>=0 || rule->max<0) append(schema,"\"type\":\"string\"}");
        else format(schema,"\"type\":\"%s\",\"minimum\":%.16g,\"maximum\":%.16g}",
            rank==WIR_HISTORY || rank==WIR_RELATIONSHIP ? "integer" : "number",rule->min,rule->max);
    }
    append(schema,"},\"required\":[");
    first=true;
    for (size_t i=0;i<sizeof property_rules/sizeof *property_rules;++i) {
        const PropertyRule *rule=&property_rules[i];
        if (rank!=rule->rank) continue;
        format(schema,"%s\"%s\"",first ? "" : ",",rule->name);
        first=false;
    }
    append(schema,"],\"additionalProperties\":false}");
    return true;
}

bool wir_generation_properties_valid(const char *type, const Json *properties)
{
    const int rank=entity_rank(type);
    if (rank<WIR_RULE || !cJSON_IsObject(properties)) return false;
    int expected=0;
    for (size_t i=0;i<sizeof property_rules/sizeof *property_rules;++i) {
        const PropertyRule *rule=&property_rules[i];
        if (rank!=rule->rank) continue;
        if (!at(properties,rule->name)) return false;
        ++expected;
    }
    return cJSON_GetArraySize(properties)==expected;
}

const char *wir_generation_reference_type(const char *type, size_t index)
{
    const int rank=entity_rank(type);
    if (rank<WIR_RULE) return nullptr;
    bool seen[sizeof entity_types/sizeof *entity_types]={0};
    for (size_t i=0;i<sizeof property_rules/sizeof *property_rules;++i) {
        const PropertyRule *rule=&property_rules[i];
        if (rank!=rule->rank || rule->target<0 || seen[rule->target]) continue;
        seen[rule->target]=true;
        if (!index) return entity_types[rule->target];
        --index;
    }
    if (rank==WIR_RELATIONSHIP && !index) return "npc";
    return nullptr;
}

static bool compile_properties(const Json *entry, Json *node, int rank, const WorldIndex *refs, Text *error)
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
            if (!store_value(identities,field->string,cJSON_CreateString(js(target,"ref")))) return allocation_error(error);
            if (rank==WIR_RELATIONSHIP) {
                if (!names) names=cJSON_AddObjectToObject(node,"participants");
                if (!store_value(names,field->string,cJSON_CreateString(js(target,"name")))) return allocation_error(error);
            }
        } else if (rule->max<0) {
            if (!cJSON_IsString(field) || !display_text(field->valuestring) || strlen(field->valuestring)>600) return false;
        } else if (!cJSON_IsNumber(field) || !(field->valuedouble>=rule->min && field->valuedouble<=rule->max) ||
                   ((rank==WIR_HISTORY || rank==WIR_RELATIONSHIP) &&
                    floor(field->valuedouble)!=field->valuedouble)) return false;
    }
    return store_value(node,"properties",cJSON_Duplicate(properties,true)) || allocation_error(error);
}

static bool compile_start(const Json *start, Json *compiled, const WorldIndex *refs, Text *error)
{
    if (!start) return true;
    if (!cJSON_IsObject(start)) return false;
    Json *resolved=cJSON_AddObjectToObject(compiled,"start");
    if (!resolved) return allocation_error(error);
    const Json *field;
    cJSON_ArrayForEach(field,start) {
        if (!strcmp(field->string,"minute") || !strcmp(field->string,"step")) {
            const double value=field->valuedouble;
            if (!cJSON_IsNumber(field) || !(value>=0 && value<=9007199254740991.0) || floor(value)!=value) break;
            if (!store_value(resolved,field->string,cJSON_Duplicate(field,false))) return allocation_error(error);
        } else if (!strcmp(field->string,"location")) {
            const Json *room=world_index_find(refs,js(start,"location"),nullptr);
            if (!wir_place_leaf(js(room,"type"))) break;
            if (!store_value(resolved,"location",cJSON_CreateString(js(room,"name")))) return allocation_error(error);
        } else if (!strcmp(field->string,"weather")) {
            if (!cJSON_IsString(field) || !display_text(field->valuestring) || strlen(field->valuestring)>600) break;
            if (!store_value(resolved,"weather",cJSON_CreateString(field->valuestring))) return allocation_error(error);
        } else break;
    }
    return !field;
}

typedef struct {
    const Json *fact;
    double precedence;
    bool locked;
} SourceClaim;

static int claim_group(const SourceClaim *a, const SourceClaim *b)
{
    const int subject=compare_name(js(a->fact,"subject"),js(b->fact,"subject"));
    return subject ? subject : compare_name(js(a->fact,"predicate"),js(b->fact,"predicate"));
}

static int claim_priority(const SourceClaim *a, const SourceClaim *b)
{
    if (a->locked!=b->locked) return a->locked ? -1 : 1;
    if (a->locked) return 0;
    return (a->precedence<b->precedence)-(a->precedence>b->precedence);
}

static int compare_claim(const void *first, const void *second)
{
    const SourceClaim *a=first,*b=second;
    const int group=claim_group(a,b);
    return group ? group : claim_priority(a,b);
}

static bool index_source_conflicts(const Json *facts, const WorldIndex *sources, WorldIndex *blocked)
{
    const size_t count=(size_t)cJSON_GetArraySize(facts);
    if (count<2) return true;
    if (count>SIZE_MAX/sizeof(SourceClaim) || !world_index_open(blocked,count)) return false;
    SourceClaim *claims=malloc(count*sizeof *claims);
    if (!claims) return false;
    size_t used=0;
    const Json *fact;
    cJSON_ArrayForEach(fact,facts) {
        if (!*js(fact,"subject") || !*js(fact,"predicate") || !*js(fact,"value")) continue;
        const Json *source=world_index_find(sources,js(fact,"source"),nullptr);
        const Json *priority=at(source,"precedence");
        claims[used++]=(SourceClaim){fact,priority ? priority->valuedouble : 0,wir_locked(fact,nullptr)};
    }
    qsort(claims,used,sizeof *claims,compare_claim);
    for (size_t first=0;first<used;) {
        const char *value=js(claims[first].fact,"value");
        size_t end=first+1;
        bool tied=false;
        while (end<used && !claim_group(&claims[first],&claims[end])) {
            if (!claim_priority(&claims[first],&claims[end]) &&
                compare_name(value,js(claims[end].fact,"value"))) tied=true;
            ++end;
        }
        for (size_t i=first;i<end;++i)
            if (tied || compare_name(value,js(claims[i].fact,"value")))
                world_index_add(blocked,js(claims[i].fact,"ref"),nullptr,claims[i].fact);
        first=end;
    }
    free(claims);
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
    const Json *source_policy=at(input,"sourcePolicy");
    const bool ranked=!strcmp(js(input,"sourcePolicy"),"ranked");
    if (source_policy && !ranked && strcmp(js(input,"sourcePolicy"),"manual")) {
        append(error,"Choose manual or ranked source conflict resolution.");
        return nullptr;
    }
    WorldIndex refs={0}, documents={0}, evidence={0}, connections={0}, grants={0}, layouts={0}, blocked={0};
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
    if (!rooms || !actors || !links || !other) goto memory;
    const Json *entry;
    size_t source_bytes=0;
    cJSON_ArrayForEach(entry,sources) {
        const char *ref=js(entry,"ref"), *title=js(entry,"title"), *text=js(entry,"text");
        const size_t bytes=strlen(text);
        if (bytes>WIR_SOURCE_TOTAL-source_bytes) { append(error,"Draft sources exceed 4 MiB."); goto invalid; }
        source_bytes+=bytes;
        if (!symbolic(ref) || !display_text(title) || strlen(title)>160 || !bytes || bytes>WIR_SOURCE_BYTES ||
            !locks_valid(entry,"sources") ||
            (at(entry,"precedence") && (!cJSON_IsNumber(at(entry,"precedence")) ||
                !isfinite(at(entry,"precedence")->valuedouble))) ||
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
    if (ranked && !index_source_conflicts(facts,&documents,&blocked)) goto memory;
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
            if (!append_value(scopes,cJSON_Duplicate(entry,true))) goto memory;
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
        if (fact && world_index_find(&blocked,js(fact,"ref"),nullptr)) {
            format(error,"Source conflict blocks fact %s for %s under the ranked policy.",js(fact,"ref"),ref);
            goto invalid;
        }
        Json *bucket=rank==WIR_ROOM ? rooms : rank==WIR_CHARACTER ? actors : other;
        if (rank==WIR_NPC) {
            bucket=at(compiled,"npcs");
            if (!bucket) bucket=cJSON_AddArrayToObject(compiled,"npcs");
        }
        Json *node=cJSON_CreateObject();
        if (!append_value(bucket,node) || !cJSON_AddStringToObject(node,"ref",ref) ||
            !cJSON_AddStringToObject(node,"type",type) ||
            !cJSON_AddStringToObject(node,"name",js(entry,"name")) ||
            !cJSON_AddStringToObject(node,"description",js(entry,"description"))) goto memory;
        static const char *const metadata[]={"locks","objective","material","aliases","tags"};
        for (size_t i=0;i<sizeof metadata/sizeof *metadata;++i)
            if (at(entry,metadata[i]) && !store_value(node,metadata[i],cJSON_Duplicate(at(entry,metadata[i]),true)))
                goto memory;
        if (owner) {
            if (!cJSON_AddStringToObject(node,"parent",js(owner,"ref")) ||
                (cJSON_IsTrue(at(owner,"external")) && !cJSON_AddTrueToObject(node,"externalParent"))) goto memory;
        }
        if (local && !cJSON_AddStringToObject(node,"room",js(owner,"name"))) goto memory;
        if (!compile_properties(entry,node,rank,&refs,error)) {
            if (!error->len) format(error,"Invalid properties for %s.",ref);
            goto invalid;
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
                format(error,"Invalid inventory or placement for %s.",ref); goto invalid;
            }
            if (carrier) {
                if (!cJSON_AddStringToObject(node,"holder",js(holder,"name")) ||
                    !cJSON_AddStringToObject(node,"holderRef",js(holder,"ref")) ||
                    !cJSON_AddBoolToObject(node,"worn",cJSON_IsTrue(worn))) goto memory;
            } else if (placement) {
                if (!cJSON_AddStringToObject(node,"target",js(target,"name")) ||
                    !cJSON_AddStringToObject(node,"targetRef",js(target,"ref")) ||
                    !cJSON_AddStringToObject(node,"relation",relation)) goto memory;
            }
        }
        if (fact) {
            Json *source=cJSON_AddObjectToObject(node,"provenance");
            const Json *document=world_index_find(&documents,js(fact,"source"),nullptr);
            const char *text=js(document,"text"), *quote=js(fact,"quote");
            if (!cJSON_AddStringToObject(source,"ref",js(document,"ref")) ||
                !cJSON_AddStringToObject(source,"title",js(document,"title")) ||
                !cJSON_AddStringToObject(source,"fact",js(fact,"ref")) ||
                !cJSON_AddStringToObject(source,"quote",quote) ||
                !cJSON_AddNumberToObject(source,"offset",at(fact,"offset") ? number(fact,"offset") : (int)(strstr(text,quote)-text)) ||
                (at(fact,"locks") && !store_value(source,"locks",cJSON_Duplicate(at(fact,"locks"),true))) ||
                (at(document,"precedence") && !store_value(source,"precedence",cJSON_Duplicate(at(document,"precedence"),true))))
                goto memory;
        }
    }
    if (!placement_acyclic(entities,&refs,error)) goto invalid;
    if (!compile_start(at(input,"start"),compiled,&refs,error)) {
        if (!error->len) append(error,"Invalid starting clock, weather, or location.");
        goto invalid;
    }
    cJSON_ArrayForEach(entry,edges) {
        const Json *from=world_index_find(&refs,js(entry,"from"),nullptr);
        const Json *to=world_index_find(&refs,js(entry,"to"),nullptr);
        if (!from || !to || from==to || !wir_place_leaf(js(from,"type")) || !wir_place_leaf(js(to,"type"))) {
            format(error,"Invalid connection: %s to %s.",js(entry,"from"),js(entry,"to")); goto invalid;
        }
        if (!world_index_add(&connections,js(from,"ref"),js(to,"ref"),entry)) continue;
        Json *link=cJSON_CreateObject();
        if (!append_value(links,link) ||
            !cJSON_AddStringToObject(link,"from",js(from,"name")) ||
            !cJSON_AddStringToObject(link,"to",js(to,"name")) ||
            !cJSON_AddStringToObject(link,"fromRef",js(from,"ref")) ||
            !cJSON_AddStringToObject(link,"toRef",js(to,"ref")) ||
            (cJSON_IsTrue(at(from,"external")) && !cJSON_AddTrueToObject(link,"externalFrom")) ||
            (cJSON_IsTrue(at(to,"external")) && !cJSON_AddTrueToObject(link,"externalTo"))) goto memory;
    }
    cJSON_ArrayForEach(entry,knowledge) {
        const char *ref=js(entry,"ref"), *kind=js(entry,"kind");
        const char *visibility=js(entry,"visibility");
        const bool private=!*visibility || !strcmp(visibility,"private");
        const Json *recipient=world_index_find(&refs,js(entry,"recipient"),nullptr);
        const Json *scope=world_index_find(&refs,js(entry,"scope"),nullptr);
        const int scope_rank=entity_rank(js(scope,"type"));
        const Json *fact=world_index_find(&evidence,js(entry,"fact"),nullptr);
        const char *text=fact ? js(fact,"quote") : js(entry,"text");
        if (fact && world_index_find(&blocked,js(fact,"ref"),nullptr)) {
            format(error,"Source conflict blocks fact %s for knowledge %s under the ranked policy.",js(fact,"ref"),ref);
            goto invalid;
        }
        if (!symbolic(ref) || (at(entry,"visibility") && !cJSON_IsString(at(entry,"visibility"))) ||
            (at(entry,"kind") && !cJSON_IsString(at(entry,"kind"))) ||
            (!private && strcmp(visibility,"public") && strcmp(visibility,"narrator")) ||
            (private ? !recipient || (strcmp(js(recipient,"type"),"character") && strcmp(js(recipient,"type"),"npc")) :
                at(entry,"recipient")!=nullptr) ||
            (at(entry,"scope") && (private || scope_rank<0 || scope_rank>WIR_ROOM)) ||
            (at(entry,"fact") && (!fact || at(entry,"text"))) || !display_text(text) || strlen(text)>1200 ||
            (*kind && strcmp(kind,"belief") && strcmp(kind,"memory") && strcmp(kind,"hearsay") &&
                strcmp(kind,"observed") && strcmp(kind,"fact") && strcmp(kind,"assumption")) ||
            !locks_valid(entry,"knowledge") || !world_index_add(&grants,ref,nullptr,entry)) {
            format(error,"Invalid knowledge record: %s.",ref); goto invalid;
        }
        Json *list=at(compiled,"knowledge");
        if (!list) list=cJSON_AddArrayToObject(compiled,"knowledge");
        Json *grant=cJSON_CreateObject();
        if (!append_value(list,grant) ||
            !cJSON_AddStringToObject(grant,"ref",ref) ||
            !cJSON_AddStringToObject(grant,"visibility",private ? "private" : visibility) ||
            (private && (!cJSON_AddStringToObject(grant,"recipient",js(recipient,"name")) ||
                         !cJSON_AddStringToObject(grant,"recipientRef",js(recipient,"ref")))) ||
            (scope && (!cJSON_AddStringToObject(grant,"scopeRef",js(scope,"ref")) ||
                (cJSON_IsTrue(at(scope,"external")) && !cJSON_AddTrueToObject(grant,"externalScope")))) ||
            !cJSON_AddStringToObject(grant,"fact",text) ||
            !cJSON_AddStringToObject(grant,"kind",*kind ? kind : fact ? "hearsay" : "belief") ||
            !cJSON_AddStringToObject(grant,"source",fact ? "world compiler source" : "world compiler draft") ||
            (fact && (!cJSON_AddStringToObject(grant,"sourceRef",js(fact,"source")) ||
                      !cJSON_AddStringToObject(grant,"factRef",js(fact,"ref")))) ||
            (at(entry,"locks") && !store_value(grant,"locks",cJSON_Duplicate(at(entry,"locks"),true)))) goto memory;
    }
    cJSON_ArrayForEach(entry,physical) {
        const char *ref=js(entry,"ref");
        const Json *room=world_index_find(&refs,js(entry,"room"),nullptr), *setup=at(entry,"setup");
        if (!symbolic(ref) || !wir_place_leaf(js(room,"type")) || !locks_valid(entry,"physical") ||
            (setup && !cJSON_IsArray(setup)) || !cJSON_IsArray(at(entry,"min")) ||
            (at(entry,"resolve") && !cJSON_IsBool(at(entry,"resolve"))) ||
            !cJSON_IsArray(at(entry,"max")) || !world_index_add(&layouts,ref,nullptr,entry)) {
            format(error,"Invalid physical room definition: %s.",ref); goto invalid;
        }
        Json *list=at(compiled,"physical");
        if (!list) list=cJSON_AddArrayToObject(compiled,"physical");
        Json *layout=cJSON_Duplicate(entry,true);
        if (!append_value(list,layout) ||
            !store_value(layout,"name",cJSON_CreateString(js(room,"name")))) goto memory;
    }
    world_index_close(&refs); world_index_close(&documents); world_index_close(&evidence); world_index_close(&connections);
    world_index_close(&grants); world_index_close(&layouts); world_index_close(&blocked);
    return compiled;
memory:
    allocation_error(error);
invalid:
    cJSON_Delete(compiled);
    world_index_close(&refs); world_index_close(&documents); world_index_close(&evidence); world_index_close(&connections);
    world_index_close(&grants); world_index_close(&layouts); world_index_close(&blocked);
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
    if (!raw || !normalized) { allocation_error(error); goto done; }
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
        if (!append_value(normalized,node) ||
            !store_value(node,"parent",cJSON_CreateString(js(parent,"ref"))) ||
            (external && !cJSON_AddTrueToObject(node,"externalParent")) ||
            (rank>WIR_ROOM && !cJSON_AddStringToObject(node,"room",js(scope,"name"))) ||
            !append_value(raw,cJSON_Duplicate(entry,true))) { allocation_error(error); goto done; }
    }
    if (!bucket) bucket=cJSON_AddArrayToObject(draft,bucket_name);
    if (!bucket) { allocation_error(error); goto done; }
    /* The validated arrays are independent, so moving existing nodes needs no allocations. */
    while (raw->child) cJSON_AddItemToArray(entities,cJSON_DetachItemViaPointer(raw,raw->child));
    while (normalized->child) cJSON_AddItemToArray(bucket,cJSON_DetachItemViaPointer(normalized,normalized->child));
    ok=true;
done:
    cJSON_Delete(raw); cJSON_Delete(normalized);
    world_index_close(&refs); world_index_close(&names);
    return ok;
}
