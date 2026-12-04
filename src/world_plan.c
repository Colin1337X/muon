#include "world_compile.h"

#include <ctype.h>
#include <errno.h>
#include <limits.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static int exact_count(const Json *value)
{
    if (!cJSON_IsNumber(value) || !(value->valuedouble>=1 && value->valuedouble<=INT_MAX) ||
        value->valuedouble!=(double)value->valueint) return 0;
    return value->valueint;
}

static const Json *deferred_parent(const Json *tasks, const Json *dependencies, const char *ref)
{
    const Json *dependency;
    cJSON_ArrayForEach(dependency,dependencies) {
        const int id=exact_count(dependency);
        char prefix[24];
        snprintf(prefix,sizeof prefix,"task-%d-",id);
        const size_t length=strlen(prefix);
        if (strncmp(ref,prefix,length) || ref[length]<'1' || ref[length]>'9') continue;
        char *end;
        errno=0;
        const long ordinal=strtol(ref+length,&end,10);
        const Json *parent=cJSON_GetArrayItem(tasks,id-1);
        if (!errno && !*end && ordinal>0 && ordinal<=number(parent,"count")) return parent;
    }
    return nullptr;
}

bool wir_task_scope(const char *parent, const char *type, int count)
{
    if (count<1) return false;
    if (!strcmp(type,"layout")) return count==1 && wir_place_leaf(parent);
    if (!strcmp(type,"private-knowledge"))
        return !strcmp(parent,"character") || !strcmp(parent,"npc");
    if (wir_knowledge_task_visibility(type)) return wir_child_type(parent,"rule");
    if (!strcmp(type,"objective"))
        return count==1 && (!strcmp(parent,"character") || !strcmp(parent,"npc") || !strcmp(parent,"organization"));
    return wir_child_type(parent,type);
}

const char *wir_knowledge_task_visibility(const char *type)
{
    if (!strcmp(type,"private-knowledge")) return "private";
    if (!strcmp(type,"public-knowledge")) return "public";
    if (!strcmp(type,"narrator-knowledge")) return "narrator";
    return nullptr;
}

const char *wir_setup_task_group(const char *type)
{
    if (!strcmp(type,"layout")) return "physical";
    if (wir_knowledge_task_visibility(type)) return "knowledge";
    if (!strcmp(type,"objective")) return "entities";
    return nullptr;
}

#define COORDINATES "{\"type\":\"array\",\"items\":{\"type\":\"number\"},\"minItems\":3,\"maxItems\":3}"
#define KNOWLEDGE_SCHEMA(extra) "{\"type\":\"object\",\"properties\":{\"kind\":{\"enum\":[" \
    "\"belief\",\"hearsay\",\"assumption\"" extra "]},\"text\":{\"type\":\"string\"}}," \
    "\"required\":[\"kind\",\"text\"],\"additionalProperties\":false}"
const char *wir_setup_task_schema(const char *type)
{
    if (!strcmp(type,"tier-depth"))
        return "{\"type\":\"object\",\"properties\":{\"depth\":{\"anyOf\":[{\"type\":\"integer\"},{\"enum\":[\"X\"]}]},"
            "\"name\":{\"type\":\"string\",\"minLength\":1,\"maxLength\":70},"
            "\"description\":{\"type\":\"string\",\"minLength\":1,\"maxLength\":85},"
            "\"localDepth\":{\"type\":\"integer\"}},"
            "\"required\":[\"depth\",\"name\",\"description\"],\"additionalProperties\":false}";
    if (!strcmp(type,"exploration-decision"))
        return "{\"type\":\"object\",\"properties\":{\"intent\":{\"enum\":[\"narrate\",\"reveal\",\"enter\"]},"
            "\"exit\":{\"type\":\"string\"},\"evidence\":{\"type\":\"integer\",\"minimum\":0}},"
            "\"required\":[\"intent\",\"exit\",\"evidence\"],"
            "\"additionalProperties\":false}";
    if (!strcmp(type,"layout"))
        return "{\"type\":\"object\",\"properties\":{\"size\":" COORDINATES ","
            "\"objects\":{\"type\":\"array\",\"maxItems\":8,\"items\":{\"type\":\"object\","
            "\"properties\":{\"ref\":{\"type\":\"string\"},\"min\":" COORDINATES ",\"max\":" COORDINATES "},"
            "\"required\":[\"ref\",\"min\",\"max\"],\"additionalProperties\":false}}},"
            "\"required\":[\"size\",\"objects\"],\"additionalProperties\":false}";
    if (wir_knowledge_task_visibility(type))
        return !strcmp(type,"private-knowledge") ? KNOWLEDGE_SCHEMA(",\"memory\",\"observed\"") : KNOWLEDGE_SCHEMA("");
    if (!strcmp(type,"objective"))
        return "{\"type\":\"object\",\"properties\":{\"objective\":{\"type\":\"string\"}},"
            "\"required\":[\"objective\"],\"additionalProperties\":false}";
    return nullptr;
}
#undef COORDINATES
#undef KNOWLEDGE_SCHEMA

static bool task_vector(const Json *vector, double xyz[3])
{
    if (!cJSON_IsArray(vector) || cJSON_GetArraySize(vector)!=3) return false;
    for (int i=0;i<3;++i) {
        const Json *value=cJSON_GetArrayItem(vector,i);
        if (!cJSON_IsNumber(value) || !isfinite(value->valuedouble)) return false;
        xyz[i]=value->valuedouble;
    }
    return true;
}

static bool copy_field(Json *object, const Json *source, const char *key)
{
    Json *copy=cJSON_Duplicate(at(source,key),true);
    if (copy && cJSON_AddItemToObject(object,key,copy)) return true;
    cJSON_Delete(copy);
    return false;
}

static bool setup_geometry(Json *record, const Json *document, const Json *room, const Json *entry)
{
    const Json *objects=at(entry,"objects"), *box;
    const char *parent=js(room,"ref");
    double size[3];
    if (cJSON_GetArraySize(entry)!=2 || !task_vector(at(entry,"size"),size) ||
        !cJSON_IsArray(objects) || cJSON_GetArraySize(objects)>8) return false;
    for (int i=0;i<3;++i) if (size[i]<=0) return false;
    cJSON_ArrayForEach(box,at(document,"physical"))
        if (wir_find(document,"entities",js(box,"room"))==room) return false;
    if (!cJSON_AddStringToObject(record,"room",parent)) return false;
    const double origin[3]={0};
    Json *min=cJSON_CreateDoubleArray(origin,3), *max=cJSON_CreateDoubleArray(size,3);
    if (!min || !cJSON_AddItemToObject(record,"min",min)) { cJSON_Delete(min); cJSON_Delete(max); return false; }
    if (!max || !cJSON_AddItemToObject(record,"max",max)) { cJSON_Delete(max); return false; }
    Json *setup=cJSON_AddArrayToObject(record,"setup");
    if (!setup) return false;
    const Json *placed[8], *boxes[8];
    size_t count=0;
    cJSON_ArrayForEach(box,objects) {
        const Json *object=wir_find(document,"entities",js(box,"ref"));
        double lo[3], hi[3];
        if (!cJSON_IsObject(box) || cJSON_GetArraySize(box)!=3 || strcmp(js(object,"type"),"object") ||
            wir_find(document,"entities",js(object,"parent"))!=room ||
            at(object,"carriedBy") || cJSON_IsTrue(at(object,"external")) ||
            !task_vector(at(box,"min"),lo) || !task_vector(at(box,"max"),hi)) return false;
        for (size_t i=0;i<count;++i) if (placed[i]==object) return false;
        placed[count]=object; boxes[count++]=box;
        for (int i=0;i<3;++i) if (lo[i]<0 || hi[i]<=lo[i] || hi[i]>size[i]) return false;
        Json *operation=cJSON_CreateObject();
        if (!operation || !cJSON_AddItemToArray(setup,operation)) { cJSON_Delete(operation); return false; }
        if (!cJSON_AddStringToObject(operation,"neutrino_tool","scene_place") ||
            !cJSON_AddStringToObject(operation,"kind","object") ||
            !cJSON_AddStringToObject(operation,"name",js(object,"name")) ||
            !copy_field(operation,box,"min") || !copy_field(operation,box,"max")) return false;
    }
    for (size_t i=0;i<count;++i) {
        const Json *placement=at(placed[i],"placement");
        if (strcmp(js(placement,"relation"),"beside")) continue;
        const Json *target=wir_find(document,"entities",js(placement,"target"));
        for (size_t j=0;j<count;++j) {
            if (placed[j]!=target) continue;
            double a[3],b[3],c[3],d[3];
            if (!task_vector(at(boxes[i],"min"),a) || !task_vector(at(boxes[i],"max"),b) ||
                !task_vector(at(boxes[j],"min"),c) || !task_vector(at(boxes[j],"max"),d)) return false;
            const bool overlap_x=a[0]<d[0] && c[0]<b[0];
            const bool overlap_y=a[1]<d[1] && c[1]<b[1];
            const bool overlap_z=a[2]<d[2] && c[2]<b[2];
            if ((overlap_x && overlap_y) || !overlap_z) return false;
        }
    }
    return true;
}

Json *wir_setup_task_value(const Json *document, const char *type, const char *parent,
                           const char *ref, const Json *entry)
{
    const Json *scope=wir_find(document,"entities",parent);
    if (!scope || !cJSON_IsObject(entry) || !wir_setup_task_group(type) ||
        !wir_task_scope(js(scope,"type"),type,1)) return nullptr;
    if (!strcmp(type,"objective")) {
        const char *objective=js(entry,"objective");
        if (cJSON_GetArraySize(entry)!=1 || !*objective || strlen(objective)>600 || at(scope,"objective") ||
            cJSON_IsTrue(at(scope,"external")) || wir_locked(scope,"objective")) return nullptr;
        return cJSON_CreateString(objective);
    }
    Json *record=cJSON_CreateObject();
    if (!record || !cJSON_AddStringToObject(record,"ref",ref)) goto invalid;
    if (!strcmp(type,"layout")) {
        if (setup_geometry(record,document,scope,entry)) return record;
    } else {
        const char *kind=js(entry,"kind"), *knowledge=js(entry,"text");
        const char *visibility=wir_knowledge_task_visibility(type);
        const bool private=!strcmp(visibility,"private");
        if (cJSON_GetArraySize(entry)==2 && *knowledge && strlen(knowledge)<=600 &&
            (!strcmp(kind,"belief") || !strcmp(kind,"hearsay") || !strcmp(kind,"assumption") ||
             (private && (!strcmp(kind,"memory") || !strcmp(kind,"observed")))) &&
            cJSON_AddStringToObject(record,"visibility",visibility) &&
            cJSON_AddStringToObject(record,private ? "recipient" : "scope",js(scope,"ref")) &&
            copy_field(record,entry,"kind") && copy_field(record,entry,"text")) return record;
    }
invalid:
    cJSON_Delete(record);
    return nullptr;
}

Json *wir_task_plan(const Json *document, const Json *proposal, Text *error)
{
    const Json *entries=at(proposal,"tasks");
    if (!cJSON_IsObject(proposal) || !proposal->child || proposal->child->next ||
        !cJSON_IsArray(entries) || !entries->child) {
        append(error,"A plan needs a non-empty tasks array."); return nullptr;
    }
    const int total=cJSON_GetArraySize(entries);
    unsigned char *seen=calloc((size_t)total+1,1);
    if (!seen) { append(error,"Could not allocate the dependency index."); return nullptr; }
    Json *tasks=cJSON_CreateArray();
    if (!tasks) { append(error,"Could not allocate the world task plan."); goto invalid; }
    const Json *entry;
    int id=0;
    cJSON_ArrayForEach(entry,entries) {
        ++id;
        const char *parent=js(entry,"parent"), *type=js(entry,"type");
        const int count=exact_count(at(entry,"count"));
        const Json *after=at(entry,"after"), *field;
        if (!cJSON_IsObject(entry) || !*parent || !*type || !count || (after && !cJSON_IsArray(after)) ||
            (at(entry,"focus") && (!*js(entry,"focus") || strlen(js(entry,"focus"))>160)) ||
            cJSON_GetArraySize(entry)!=(after ? 4 : 3)+(at(entry,"focus")!=nullptr)) {
            format(error,"Task %d needs parent, type, count, and an optional after array.",id); goto invalid;
        }
        cJSON_ArrayForEach(field,entry) {
            const char *key=field->string;
            if (strcmp(key,"parent") && strcmp(key,"type") && strcmp(key,"count") && strcmp(key,"after") && strcmp(key,"focus")) {
                format(error,"Unknown task property in task %d.",id); goto invalid;
            }
        }
        cJSON_ArrayForEach(field,after) {
            const int dependency=exact_count(field);
            if (!dependency || dependency>=id || seen[dependency]) {
                format(error,"Task %d has an invalid or repeated prerequisite.",id); goto invalid;
            }
            seen[dependency]=1;
        }
        const Json *scope=wir_find(document,"entities",parent);
        if (!scope) scope=deferred_parent(tasks,after,parent);
        if (!scope || !wir_task_scope(js(scope,"type"),type,count)) {
            format(error,"Task %d cannot place %.*s under %.*s. Use an exact draft reference and a compatible child type.",
                id,32,type,70,parent);
            goto invalid;
        }
        cJSON_ArrayForEach(field,after) seen[field->valueint]=0;
        Json *copy=cJSON_Duplicate(entry,true);
        if (!copy || !cJSON_AddItemToArray(tasks,copy)) {
            cJSON_Delete(copy); append(error,"Could not allocate the world task plan."); goto invalid;
        }
    }
    free(seen);
    return tasks;
invalid:
    free(seen); cJSON_Delete(tasks);
    return nullptr;
}

static bool add_dependency(Json *dependencies, int id)
{
    Json *number=cJSON_CreateNumber(id);
    if (number && cJSON_AddItemToArray(dependencies,number)) return true;
    cJSON_Delete(number);
    return false;
}

static bool add_hierarchy_task(Json *tasks, const char *parent, const char *type, int count, int after)
{
    Json *task=cJSON_CreateObject();
    if (!task || !cJSON_AddItemToArray(tasks,task)) { cJSON_Delete(task); return false; }
    if (!cJSON_AddStringToObject(task,"parent",parent) || !cJSON_AddStringToObject(task,"type",type) ||
        !cJSON_AddNumberToObject(task,"count",count)) return false;
    if (!after) return true;
    Json *dependencies=cJSON_AddArrayToObject(task,"after");
    return dependencies && add_dependency(dependencies,after);
}

static const struct { const char *name; unsigned flag; } plan_modules[]={
    {"layout",WIR_PLAN_LAYOUT},{"knowledge",WIR_PLAN_KNOWLEDGE},{"objectives",WIR_PLAN_OBJECTIVES},
    {"economy",WIR_PLAN_ECONOMY},{"environment",WIR_PLAN_ENVIRONMENT},{"organizations",WIR_PLAN_ORGANIZATIONS},
    {"history",WIR_PLAN_HISTORY},{"relationships",WIR_PLAN_RELATIONSHIPS},
    {"materials",WIR_PLAN_MATERIALS},{"districts",WIR_PLAN_DISTRICTS},
    {"public-knowledge",WIR_PLAN_PUBLIC_KNOWLEDGE},{"narrator-knowledge",WIR_PLAN_NARRATOR_KNOWLEDGE},
    {"inventory",WIR_PLAN_INVENTORY},{"placement",WIR_PLAN_PLACEMENT}
};

bool wir_plan_modules(const char *names, unsigned *modules)
{
    *modules=0;
    if (!strcmp(names,"setup")) { *modules=WIR_PLAN_SETUP; return true; }
    while (*names) {
        const size_t length=strcspn(names,",");
        size_t i=0;
        for (;i<sizeof plan_modules/sizeof *plan_modules;++i)
            if (strlen(plan_modules[i].name)==length && !strncmp(names,plan_modules[i].name,length)) break;
        if (i==sizeof plan_modules/sizeof *plan_modules || (*modules&plan_modules[i].flag)) return false;
        *modules|=plan_modules[i].flag;
        names+=length;
        if (*names) {
            ++names;
            if (!*names) return false;
        }
    }
    return true;
}

void wir_plan_module_names(unsigned modules, Text *out)
{
    bool first=true;
    for (size_t i=0;i<sizeof plan_modules/sizeof *plan_modules;++i) {
        if (!(modules&plan_modules[i].flag)) continue;
        format(out,"%s%s",first ? "" : ", ",plan_modules[i].name);
        first=false;
    }
    if (first) append(out,"none");
}

static bool add_economy(Json *tasks, const char *room, int room_task, WirPlanIds *ids)
{
    const int previous=cJSON_GetArraySize(tasks);
    ids->currency=previous+1;
    ids->stock=previous+2;
    ids->market=previous+3;
    ids->price=previous+4;
    char market[32];
    snprintf(market,sizeof market,"task-%d-1",ids->market);
    return add_hierarchy_task(tasks,room,"currency",1,room_task) &&
        add_hierarchy_task(tasks,room,"object",1,room_task) &&
        add_hierarchy_task(tasks,room,"market",1,ids->currency) &&
        (!room_task || add_dependency(at(tasks->child->prev,"after"),room_task)) &&
        add_hierarchy_task(tasks,market,"price",1,ids->market) &&
        add_dependency(at(tasks->child->prev,"after"),ids->stock);
}

Json *wir_economy_plan(const Json *room, WirPlanIds *ids, Text *error)
{
    *ids=(WirPlanIds){0};
    if (!wir_place_leaf(js(room,"type"))) { append(error,"Choose a navigable draft location."); return nullptr; }
    Json *plan=cJSON_CreateObject(), *tasks=cJSON_AddArrayToObject(plan,"tasks");
    if (tasks && add_economy(tasks,js(room,"ref"),0,ids)) return plan;
    cJSON_Delete(plan);
    append(error,"Could not allocate the economy task plan.");
    return nullptr;
}

static bool add_starting_room_tasks(Json *tasks, const Json *root, const char *parent, int previous,
                                    int characters, unsigned modules, WirPlanIds *ids)
{
    ids->party=cJSON_GetArraySize(tasks)+1;
    if (!add_hierarchy_task(tasks,parent,"character",characters,previous)) return false;
    if (modules&WIR_PLAN_MATERIALS) {
        ids->material=cJSON_GetArraySize(tasks)+1;
        if (!add_hierarchy_task(tasks,parent,"material",1,previous)) return false;
    }
    ids->furnishing=cJSON_GetArraySize(tasks)+1;
    if (!add_hierarchy_task(tasks,parent,"object",1,ids->material ? ids->material : previous) ||
        (ids->material && previous && !add_dependency(at(tasks->child->prev,"after"),previous))) return false;
    if (modules&WIR_PLAN_INVENTORY) {
        ids->inventory=cJSON_GetArraySize(tasks)+1;
        if (!add_hierarchy_task(tasks,parent,"object",characters,ids->party) ||
            (previous && !add_dependency(at(tasks->child->prev,"after"),previous))) return false;
    }
    if (modules&WIR_PLAN_PLACEMENT) {
        ids->placement=cJSON_GetArraySize(tasks)+1;
        if (!add_hierarchy_task(tasks,parent,"object",1,ids->furnishing) ||
            (previous && !add_dependency(at(tasks->child->prev,"after"),previous))) return false;
    }
    if ((modules&WIR_PLAN_LAYOUT) && (!add_hierarchy_task(tasks,parent,"layout",1,ids->furnishing) ||
        (previous && !add_dependency(at(tasks->child->prev,"after"),previous)) ||
        (ids->placement && !add_dependency(at(tasks->child->prev,"after"),ids->placement)))) return false;
    if ((modules&WIR_PLAN_ENVIRONMENT) && !add_hierarchy_task(tasks,parent,"environment",1,previous)) return false;
    if ((modules&WIR_PLAN_ECONOMY) && !add_economy(tasks,parent,previous,ids)) return false;
    if (modules&WIR_PLAN_RELATIONSHIPS) {
        ids->relationship=cJSON_GetArraySize(tasks)+1;
        if (!add_hierarchy_task(tasks,parent,"relationship",1,ids->party) ||
            (previous && !add_dependency(at(tasks->child->prev,"after"),previous))) return false;
    }
    const char *history_parent=js(root,"ref");
    int organization=0;
    char group[32];
    if (modules&WIR_PLAN_ORGANIZATIONS) {
        if (!add_hierarchy_task(tasks,history_parent,"organization",1,0)) return false;
        organization=cJSON_GetArraySize(tasks);
        snprintf(group,sizeof group,"task-%d-1",organization);
        history_parent=group;
        if ((modules&WIR_PLAN_OBJECTIVES) && !add_hierarchy_task(tasks,group,"objective",1,organization))
            return false;
    }
    if ((modules&WIR_PLAN_HISTORY) && !add_hierarchy_task(tasks,history_parent,"history",1,organization)) return false;
    if ((modules&WIR_PLAN_PUBLIC_KNOWLEDGE) &&
        !add_hierarchy_task(tasks,parent,"public-knowledge",1,previous)) return false;
    if ((modules&WIR_PLAN_NARRATOR_KNOWLEDGE) &&
        !add_hierarchy_task(tasks,parent,"narrator-knowledge",1,previous)) return false;
    if (modules&(WIR_PLAN_KNOWLEDGE|WIR_PLAN_OBJECTIVES)) {
        if ((uint64_t)characters*2+(unsigned)cJSON_GetArraySize(tasks)>INT_MAX) return false;
        char actor[32];
        for (int i=1;i<=characters;++i) {
            snprintf(actor,sizeof actor,"task-%d-%d",ids->party,i);
            if ((modules&WIR_PLAN_KNOWLEDGE) && !add_hierarchy_task(tasks,actor,"private-knowledge",1,ids->party))
                return false;
            if ((modules&WIR_PLAN_OBJECTIVES) && !add_hierarchy_task(tasks,actor,"objective",1,ids->party))
                return false;
        }
    }
    return true;
}

Json *wir_top_down_plan(const Json *root, int regions, int rooms, int characters, unsigned modules,
                        WirPlanIds *ids, Text *error)
{
    return wir_profile_plan(root,WIR_LEGACY,regions,rooms,characters,modules,ids,error);
}

typedef struct {
    const char *name;
    WirHierarchy family;
    const char *scope;
    const char *cues[5];
    const char *path[3][12];
} BranchRecipe;

static const BranchRecipe branch_recipes[WIR_BRANCH_COUNT]={
    [WIR_BRANCH_STANDARD]={.name="standard"},
    [WIR_BRANCH_ALLEYS]={"alleys",WIR_COUNTRIES,nullptr,{"alley","alleys","alleyway"},
        {{"continent","country","province","city","district","neighborhood","street"},{"alley"},{nullptr}}},
    [WIR_BRANCH_RURAL]={"rural",WIR_WILDERNESS,"rural-area",{"rural","farmland","countryside"},
        {{"landmass","wildland","rural-area"},{"town","neighborhood","street","market-square"},{"farmstead","field"}}},
    [WIR_BRANCH_TOWN]={"town",WIR_COUNTRIES,"town",{"town","village","hamlet"},
        {{"continent","country","province","town","district","neighborhood","street"},{"alley"},{"building","floor","wing","room"}}},
    [WIR_BRANCH_MARKETS]={"markets",WIR_COUNTRIES,"bazaar",{"bazaar","marketplace","market"},
        {{"continent","country","province","city","district","bazaar"},{"market-stall"},{"arcade","shop"}}},
    [WIR_BRANCH_WATERFRONT]={"waterfront",WIR_COUNTRIES,"harbor",{"waterfront","harbor","harbour"},
        {{"continent","country","province","city","harbor","promenade"},{"quay"},{"pier"}}},
    [WIR_BRANCH_HIGHLANDS]={"highlands",WIR_WILDERNESS,"ridgeline",{"highlands","ridgeline","summit"},
        {{"landmass","wildland","ecoregion","biome","tract","range","ridgeline"},{"summit"},{"overlook"}}},
    [WIR_BRANCH_WETLANDS]={"wetlands",WIR_WILDERNESS,"marsh",{"wetland","marsh","bog"},
        {{"landmass","wildland","ecoregion","biome","marsh"},{"boardwalk"},{"bird-hide"}}},
    [WIR_BRANCH_CAVERNS]={"caverns",WIR_UNDERGROUND,"cavern",{"cavern","stalactite","karst"},
        {{"underworld","cave-system","cavern-zone","cavern","tunnel"},{"cave-ledge"},{"cave-pool"}}},
    [WIR_BRANCH_SHIPBOARD]={"shipboard",WIR_VESSELS,"vessel",{"shipboard","freighter","icebreaker"},
        {{"fleet","flotilla","squadron","vessel","superstructure","platform"},{"bridge"},{"engine-room"}}},
    [WIR_BRANCH_ORBITAL]={"orbital",WIR_COLONIES,nullptr,{"airlock","observatory","docking"},
        {{"system","colony","territory","outpost","sector","habitat-block","corridor","module","deck"},{"airlock"},{"observation-port"}}},
    [WIR_BRANCH_CAMPUS]={"campus",WIR_FACILITIES,"campus",{"campus","university","academy"},
        {{"network","campus","precinct","complex","department","unit","concourse"},{"courtyard"},{"facility","storey","workshop"}}},
    [WIR_BRANCH_NETWORK]={"network",WIR_VIRTUAL,"subnet",{"subnet","sandbox","gateway"},
        {{"grid","instance","partition","node","shard","subnet","linkway"},{"access-point"},{"process","layer","sandbox"}}},
    [WIR_BRANCH_REEFS]={"reefs",WIR_AQUATIC,"reef",{"reef","coral","shoal"},
        {{"waterscape","basin","waterbody","reef","channel"},{"reef-shelf"},{"formation","depth-band","blue-hole"}}},
    [WIR_BRANCH_SKYPORTS]={"skyports",WIR_AERIAL,"skyport",{"skyport","landing","airfield"},
        {{"skyscape","airspace","air-region","skyport","air-sector","skyway"},{"dock","landing-pad"},{"terrace","viewing-deck"}}}
};

bool wir_branch_parse(const char *name, WirBranch *branch)
{
    for (WirBranch i=WIR_BRANCH_STANDARD;i<WIR_BRANCH_COUNT;++i) if (!strcmp(name,branch_recipes[i].name)) {
        *branch=i;
        return true;
    }
    return false;
}

void wir_branch_names(Text *out)
{
    for (WirBranch i=WIR_BRANCH_STANDARD;i<WIR_BRANCH_COUNT;++i)
        format(out,"%s%s",i==WIR_BRANCH_STANDARD ? "" : ", ",branch_recipes[i].name);
}

static bool branch_word(const char *text, const char *word)
{
    const size_t n=strlen(word);
    while (*text) {
        while (*text && !isalnum((unsigned char)*text)) ++text;
        const char *start=text;
        while (isalnum((unsigned char)*text)) ++text;
        const size_t length=(size_t)(text-start);
        if (length!=n && (length!=n+1 || tolower((unsigned char)start[n])!='s')) continue;
        size_t i=0;
        while (i<n && tolower((unsigned char)start[i])==word[i]) ++i;
        if (i==n) return true;
    }
    return false;
}

static bool branch_fits(const BranchRecipe *recipe, const char *root)
{
    if (!*root) return true;
    const char *fork=root;
    for (const char *const *step=recipe->path[0];*step;++step)
        if (wir_child_type(fork,*step)) fork=*step;
    for (size_t lane=1;lane<3 && recipe->path[lane][0];++lane) {
        const char *last=fork;
        for (const char *const *step=recipe->path[lane];*step;++step)
            if (wir_child_type(last,*step)) last=*step;
        if (!wir_place_leaf(last)) return false;
    }
    return !wir_place_leaf(root);
}

static bool branch_family(const BranchRecipe *recipe, WirHierarchy hierarchy)
{
    return hierarchy==WIR_GENERIC || hierarchy==recipe->family ||
        (recipe==&branch_recipes[WIR_BRANCH_RURAL] && hierarchy==WIR_COUNTRIES);
}

static WirBranch branch_from_text(const char *text, const char *scope, WirHierarchy hierarchy)
{
    for (WirBranch i=WIR_BRANCH_ALLEYS;i<WIR_BRANCH_COUNT;++i) {
        const BranchRecipe *recipe=&branch_recipes[i];
        if (!branch_family(recipe,hierarchy)) continue;
        for (size_t j=0;j<sizeof recipe->cues/sizeof *recipe->cues && recipe->cues[j];++j)
            if (branch_word(text,recipe->cues[j]) && branch_fits(recipe,scope)) return i;
    }
    return WIR_BRANCH_STANDARD;
}

WirBranch wir_choose_branch(const Json *scope, WirHierarchy hierarchy, const char *premise)
{
    const char *type=js(scope,"type");
    for (WirBranch i=WIR_BRANCH_ALLEYS;i<WIR_BRANCH_COUNT;++i)
        if (branch_recipes[i].scope && !strcmp(type,branch_recipes[i].scope)) return i;
    if (!strcmp(type,"village") || !strcmp(type,"hamlet")) return WIR_BRANCH_TOWN;
    WirBranch branch=branch_from_text(js(scope,"description"),type,hierarchy);
    if (branch==WIR_BRANCH_STANDARD) branch=branch_from_text(js(scope,"name"),type,hierarchy);
    if (branch==WIR_BRANCH_STANDARD) branch=branch_from_text(premise,type,hierarchy);
    return branch;
}

const char *wir_branch_next(WirBranch branch, const char *parent)
{
    const BranchRecipe *recipe=&branch_recipes[branch];
    for (size_t lane=0;lane<3;++lane)
        for (const char *const *step=recipe->path[lane];*step;++step)
            if (wir_child_type(parent,*step)) return *step;
    return nullptr;
}

void wir_branch_context(WirHierarchy hierarchy, Text *out)
{
    append(out,"\nUse locally appropriate branches. A rural-area may contain a town, village, hamlet, or farmstead. "
        "A trail may end at a trailhead. Navigable places can link across branches.");
    for (WirBranch i=WIR_BRANCH_ALLEYS;i<WIR_BRANCH_COUNT;++i) {
        const BranchRecipe *recipe=&branch_recipes[i];
        if (!branch_family(recipe,hierarchy)) continue;
        const char *fork="";
        for (const char *const *step=recipe->path[0];*step;++step) fork=*step;
        format(out,"\n%s at %s:",recipe->name,fork);
        for (size_t lane=1;lane<3 && recipe->path[lane][0];++lane) {
            if (lane>1) append(out," or");
            for (const char *const *step=recipe->path[lane];*step;++step)
                format(out,"%s %s",step==recipe->path[lane] ? "" : " →",*step);
        }
    }
}

typedef struct { const char *type; char ref[71]; int task; } PathEnd;

static bool append_path(Json *tasks, PathEnd *end, const char *const *types, int areas, int places)
{
    for (;*types;++types) {
        const char *type=*types;
        if (!wir_child_type(end->type,type)) continue;
        const int count=wir_place_leaf(type) ? places : wir_place_level(type)==WIR_PLACE_AREA ? areas : 1;
        if (!add_hierarchy_task(tasks,end->ref,type,count,end->task)) return false;
        end->task=cJSON_GetArraySize(tasks);
        snprintf(end->ref,sizeof end->ref,"task-%d-1",end->task);
        end->type=type;
    }
    return true;
}

Json *wir_branched_plan(const Json *root, WirHierarchy hierarchy, WirBranch branch, int regions, int rooms,
                        int characters, unsigned modules, WirPlanIds *ids, Text *error)
{
    if (branch==WIR_BRANCH_STANDARD)
        return wir_profile_plan(root,hierarchy,regions,rooms,characters,modules,ids,error);
    const char *type=js(root,"type");
    if (!*js(root,"ref") || wir_place_leaf(type) || regions<1 || rooms<1 || characters<1 ||
        ((modules&WIR_PLAN_RELATIONSHIPS) && characters<2)) {
        append(error,"Choose a geographic scope and compatible location and character counts.");
        return nullptr;
    }
    const BranchRecipe *recipe=&branch_recipes[branch];
    const bool split=rooms>1 && recipe->path[2][0];
    Json *plan=cJSON_CreateObject(), *tasks=cJSON_AddArrayToObject(plan,"tasks");
    *ids=(WirPlanIds){.connects_city=split};
    PathEnd fork={.type=type};
    snprintf(fork.ref,sizeof fork.ref,"%s",js(root,"ref"));
    if (!tasks) goto memory;
    if (!strcmp(type,"world")) {
        if (!add_hierarchy_task(tasks,fork.ref,"rule",1,0)) goto memory;
        fork.task=1;
    }
    if (!append_path(tasks,&fork,recipe->path[0],regions,rooms)) goto memory;
    PathEnd start=fork;
    if (!append_path(tasks,&start,recipe->path[1],regions,split ? rooms-rooms/2 : rooms)) goto memory;
    if (!wir_place_leaf(start.type)) goto invalid;
    ids->rooms=start.task;
    if (split) {
        if (!append_path(tasks,&fork,recipe->path[2],regions,rooms/2)) goto memory;
        if (!wir_place_leaf(fork.type)) goto invalid;
    }
    if (!add_starting_room_tasks(tasks,root,start.ref,start.task,characters,modules,ids)) goto memory;
    return plan;
invalid:
    append(error,"That branch does not fit the selected geographic scope.");
    cJSON_Delete(plan);
    return nullptr;
memory:
    append(error,"Could not allocate the branched generation plan.");
    cJSON_Delete(plan);
    return nullptr;
}

Json *wir_profile_plan(const Json *root, WirHierarchy hierarchy, int regions, int rooms, int characters,
                       unsigned modules, WirPlanIds *ids, Text *error)
{
    if (hierarchy==WIR_TIERS)
        return wir_tier_plan(root,WIR_DEFAULT_TIERS,regions,rooms,characters,modules,ids,error);
    const char *type=js(root,"type");
    if (!*js(root,"ref") || (!wir_place_leaf(type) && !wir_child_type(type,"room")) ||
        regions<1 || rooms<1 || characters<1) {
        append(error,"Choose a geographic scope and positive region, room, and character counts.");
        return nullptr;
    }
    if ((modules&WIR_PLAN_RELATIONSHIPS) && characters<2) {
        append(error,"The relationships module needs at least two controllable characters.");
        return nullptr;
    }
    *ids=(WirPlanIds){0};
    Json *plan=cJSON_CreateObject(), *tasks=cJSON_AddArrayToObject(plan,"tasks");
    if (!tasks) goto memory;
    const char *parent=js(root,"ref");
    char generated[32];
    int previous=0;
    if (!strcmp(type,"world")) {
        if (!add_hierarchy_task(tasks,parent,"rule",1,0)) goto memory;
        previous=1;
    }
    for (int level=1;level<=WIR_PLACE_ROOM;++level) {
        const char *child=wir_hierarchy_type(hierarchy,level);
        if (!*child || !wir_child_type(type,child) ||
            (hierarchy==WIR_LEGACY && level==WIR_PLACE_DISTRICT && !(modules&WIR_PLAN_DISTRICTS))) continue;
        const int count=level==WIR_PLACE_AREA ? regions : level==WIR_PLACE_ROOM ? rooms : 1;
        if (!add_hierarchy_task(tasks,parent,child,count,previous)) goto memory;
        previous=cJSON_GetArraySize(tasks);
        snprintf(generated,sizeof generated,"task-%d-1",previous);
        parent=generated;
        type=child;
        if (wir_place_leaf(child)) ids->rooms=previous;
    }
    if (!add_starting_room_tasks(tasks,root,parent,previous,characters,modules,ids)) goto memory;
    return plan;
memory:
    cJSON_Delete(plan);
    append(error,"Could not allocate the hierarchical generation plan.");
    return nullptr;
}

Json *wir_tier_plan(const Json *root, int depth, int areas, int rooms, int characters,
                   unsigned modules, WirPlanIds *ids, Text *error)
{
    return wir_tier_plan_choices(root,depth,areas,rooms,characters,modules,nullptr,ids,error);
}

static bool focus_task(Json *tasks, const char *focus)
{
    return !*focus || cJSON_AddStringToObject(tasks->child->prev,"focus",focus);
}

Json *wir_tier_plan_choices(const Json *root, int depth, int areas, int rooms, int characters,
                           unsigned modules, const Json *choices, WirPlanIds *ids, Text *error)
{
    const char *type=js(root,"type");
    const bool pocket=!strcmp(type,WIR_DEPTH_X_TYPE);
    const int level=pocket ? 0 : wir_place_level(type), next=level+1;
    const char *ref=js(root,"ref");
    if (!*ref || level<0 || depth<1 || depth>WIR_TIER_LIMIT ||
        areas<1 || rooms<1 || characters<1 ||
        ((modules&WIR_PLAN_RELATIONSHIPS) && characters<2)) {
        append(error,"Choose a place, a valid tier depth, and compatible counts.");
        return nullptr;
    }
    const bool leaf=wir_place_leaf(type);
    const bool subdivide=!leaf && level>=0 && next<=depth;
    const bool branchable=subdivide || choices;
    const int branches=branchable ? (areas<rooms ? areas : rooms) : 1;
    uint64_t path_tasks=(uint64_t)branches*(subdivide ? (uint64_t)(depth-next)+1 : 1);
    if (choices) {
        if (leaf || level<0 || !cJSON_IsArray(choices) || cJSON_GetArraySize(choices)!=branches) {
            append(error,"The tier choices must cover each developed branch."); return nullptr;
        }
        path_tasks=0;
        const Json *entry;
        cJSON_ArrayForEach(entry,choices) {
            const int last=exact_count(at(entry,"depth"));
            const bool unranked=!strcmp(js(entry,"depth"),"X");
            const Json *local=at(entry,"localDepth");
            const int interior=number(entry,"localDepth");
            if ((!unranked && (last<(subdivide ? next : depth) || last>depth)) ||
                (local && (!cJSON_IsNumber(local) || local->valuedouble!=interior ||
                interior<0 || interior>depth || (!unranked && interior))) ||
                !*js(entry,"focus") || strlen(js(entry,"focus"))>160) {
                append(error,"A branch depth or focus is outside the allowed range."); return nullptr;
            }
            path_tasks+=unranked ? (uint64_t)interior+2 : subdivide ? (uint64_t)(last-next)+2 : 1;
        }
    }
    if (path_tasks+(uint64_t)characters*2+32>INT_MAX) {
        append(error,"The tier plan exceeds the supported task index range.");
        return nullptr;
    }
    *ids=(WirPlanIds){.connects_city=branches>1};
    Json *plan=cJSON_CreateObject(), *tasks=cJSON_AddArrayToObject(plan,"tasks");
    if (!tasks) goto memory;
    int fork=0;
    char kind[WIR_TIER_NAME_SIZE];
    if (!pocket && level==WIR_PLACE_WORLD) {
        if (!add_hierarchy_task(tasks,ref,"rule",1,0)) goto memory;
        fork=1;
    }
    if (subdivide && !choices) {
        wir_tier_name(kind,next);
        if (!add_hierarchy_task(tasks,ref,kind,areas,fork)) goto memory;
        ++fork;
    }
    int count_tasks=fork;
    char starting[71];
    snprintf(starting,sizeof starting,"%s",ref);
    const Json *entry=choices ? choices->child : nullptr;
    if (!leaf) for (int branch=0;branch<branches;++branch) {
        char parent[71];
        int dependency=fork;
        const char *focus=js(entry,"focus");
        const bool unranked=!strcmp(js(entry,"depth"),"X");
        const int last=unranked ? number(entry,"localDepth") : entry ? number(entry,"depth") : depth;
        if (entry && (subdivide || unranked)) {
            if (!unranked) wir_tier_name(kind,next);
            if (!add_hierarchy_task(tasks,ref,unranked ? WIR_DEPTH_X_TYPE : kind,1,fork) ||
                !focus_task(tasks,focus)) goto memory;
            dependency=++count_tasks;
            snprintf(parent,sizeof parent,"task-%d-1",dependency);
        } else if (subdivide) snprintf(parent,sizeof parent,"task-%d-%d",fork,branch+1);
        else snprintf(parent,sizeof parent,"%s",ref);
        for (int tier=unranked ? 0 : next;(subdivide || unranked) && tier<last;) {
            wir_tier_name(kind,++tier);
            if (!add_hierarchy_task(tasks,parent,kind,1,dependency) || !focus_task(tasks,focus)) goto memory;
            dependency=++count_tasks;
            snprintf(parent,sizeof parent,"task-%d-1",dependency);
        }
        const int count=rooms/branches+(branch<rooms%branches);
        if (!add_hierarchy_task(tasks,parent,"location",count,dependency) || !focus_task(tasks,focus)) goto memory;
        ++count_tasks;
        if (!ids->rooms) {
            ids->rooms=count_tasks;
            snprintf(starting,sizeof starting,"task-%d-1",ids->rooms);
        }
        if (entry) entry=entry->next;
    }
    if (choices && subdivide && areas>branches) {
        wir_tier_name(kind,next);
        if (!add_hierarchy_task(tasks,ref,kind,areas-branches,fork)) goto memory;
    }
    if (!add_starting_room_tasks(tasks,root,starting,ids->rooms,characters,modules,ids)) goto memory;
    return plan;
memory:
    cJSON_Delete(plan);
    append(error,"Could not allocate the tier plan.");
    return nullptr;
}

int wir_city_room_count(WirCityScale scale)
{
    if (scale.districts<1 || scale.buildings<1 || scale.floors<1 || scale.rooms<1) return 0;
    const uint64_t buildings=(uint64_t)scale.districts*(unsigned)scale.buildings;
    if (buildings>INT_MAX) return 0;
    const uint64_t floors=buildings*(unsigned)scale.floors;
    if (floors>INT_MAX) return 0;
    const uint64_t rooms=floors*(unsigned)scale.rooms;
    return rooms<=INT_MAX ? (int)rooms : 0;
}

Json *wir_city_plan(const Json *settlement, WirCityScale scale, unsigned modules,
                   WirPlanIds *ids, Text *error)
{
    *ids=(WirPlanIds){.connects_city=true};
    const char *scope=js(settlement,"type");
    const WirHierarchy hierarchy=wir_hierarchy_for_type(scope);
    const char *quarter=wir_hierarchy_type(hierarchy,WIR_PLACE_QUARTER);
    const char *route=wir_hierarchy_type(hierarchy,WIR_PLACE_ROUTE);
    const char *section=wir_hierarchy_type(hierarchy,WIR_PLACE_SECTION);
    if (wir_place_level(scope)!=WIR_PLACE_CENTER || !wir_city_room_count(scale) ||
        scale.characters<1 || scale.npcs<0 ||
        ((modules&WIR_PLAN_RELATIONSHIPS) && scale.characters<2)) {
        append(error,"Choose a city, settlement or comparable center in its hierarchy with compatible counts.");
        return nullptr;
    }
    const uint64_t buildings=(uint64_t)scale.districts*(unsigned)scale.buildings;
    const uint64_t topology=1+(2u+(*quarter!=0)+(*route!=0))*(uint64_t)scale.districts+
        buildings+buildings*(unsigned)scale.floors*(1u+(*section!=0));
    if (topology+(uint64_t)scale.characters*2+32>INT_MAX) {
        append(error,"The city plan exceeds the supported task index range."); return nullptr;
    }
    Json *plan=cJSON_CreateObject(), *tasks=cJSON_AddArrayToObject(plan,"tasks");
    if (!tasks || !add_hierarchy_task(tasks,js(settlement,"ref"),wir_hierarchy_type(hierarchy,WIR_PLACE_DISTRICT),scale.districts,0))
        goto memory;
    int next_id=1;
    for (int district=1;district<=scale.districts;++district) {
        char parent[32];
        snprintf(parent,sizeof parent,"task-1-%d",district);
        int dependency=1;
        if (*quarter) {
            if (!add_hierarchy_task(tasks,parent,quarter,1,dependency)) goto memory;
            dependency=++next_id;
            snprintf(parent,sizeof parent,"task-%d-1",dependency);
        }
        if (*route) {
            if (!add_hierarchy_task(tasks,parent,route,1,dependency)) goto memory;
            dependency=++next_id;
            snprintf(parent,sizeof parent,"task-%d-1",dependency);
        }
        if (!add_hierarchy_task(tasks,parent,wir_hierarchy_type(hierarchy,WIR_PLACE_BUILDING),scale.buildings,dependency)) goto memory;
        const int buildings_task=++next_id, first_rooms=next_id+2+(*section!=0);
        for (int building=1;building<=scale.buildings;++building) {
            snprintf(parent,sizeof parent,"task-%d-%d",buildings_task,building);
            if (!add_hierarchy_task(tasks,parent,wir_hierarchy_type(hierarchy,WIR_PLACE_LEVEL),scale.floors,buildings_task))
                goto memory;
            const int floors_task=++next_id;
            for (int floor=1;floor<=scale.floors;++floor) {
                snprintf(parent,sizeof parent,"task-%d-%d",floors_task,floor);
                dependency=floors_task;
                if (*section) {
                    if (!add_hierarchy_task(tasks,parent,section,1,dependency)) goto memory;
                    dependency=++next_id;
                    snprintf(parent,sizeof parent,"task-%d-1",dependency);
                }
                if (!add_hierarchy_task(tasks,parent,wir_hierarchy_type(hierarchy,WIR_PLACE_ROOM),scale.rooms,dependency)) goto memory;
                ++next_id;
            }
        }
        if (!ids->rooms) ids->rooms=first_rooms;
        if (scale.npcs) {
            snprintf(parent,sizeof parent,"task-%d-1",first_rooms);
            if (!add_hierarchy_task(tasks,parent,"npc",scale.npcs,first_rooms)) goto memory;
            ++next_id;
        }
    }
    char start[32];
    snprintf(start,sizeof start,"task-%d-1",ids->rooms);
    if (!add_starting_room_tasks(tasks,settlement,start,ids->rooms,scale.characters,modules,ids)) goto memory;
    return plan;
memory:
    cJSON_Delete(plan);
    append(error,"Could not allocate the city task plan.");
    return nullptr;
}

static bool dependency_done(const Json *tasks, const Json *reference)
{
    const int id=exact_count(reference);
    const Json *dependency=id ? cJSON_GetArrayItem(tasks,id-1) : nullptr;
    return dependency && number(dependency,"count")>0 && number(dependency,"completed")>=number(dependency,"count");
}

bool wir_task_dependencies_done(const Json *tasks, const Json *task)
{
    const Json *after=at(task,"after"), *dependency;
    if (!after || (cJSON_IsNumber(after) && !after->valuedouble)) return true;
    if (!cJSON_IsArray(after)) return dependency_done(tasks,after);
    cJSON_ArrayForEach(dependency,after) if (!dependency_done(tasks,dependency)) return false;
    return true;
}
