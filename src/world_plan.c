#include "world_compile.h"

#include <errno.h>
#include <limits.h>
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
            cJSON_GetArraySize(entry)!=(after ? 4 : 3)) {
            format(error,"Task %d needs parent, type, count, and an optional after array.",id); goto invalid;
        }
        cJSON_ArrayForEach(field,entry) {
            const char *key=field->string;
            if (strcmp(key,"parent") && strcmp(key,"type") && strcmp(key,"count") && strcmp(key,"after")) {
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
        if (!scope || !wir_child_type(js(scope,"type"),type)) {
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

static bool add_hierarchy_task(Json *tasks, const char *parent, const char *type, int count, int after)
{
    Json *task=cJSON_CreateObject();
    if (!task || !cJSON_AddItemToArray(tasks,task)) { cJSON_Delete(task); return false; }
    if (!cJSON_AddStringToObject(task,"parent",parent) || !cJSON_AddStringToObject(task,"type",type) ||
        !cJSON_AddNumberToObject(task,"count",count)) return false;
    if (!after) return true;
    Json *dependencies=cJSON_AddArrayToObject(task,"after"), *id=cJSON_CreateNumber(after);
    if (dependencies && id && cJSON_AddItemToArray(dependencies,id)) return true;
    cJSON_Delete(id);
    return false;
}

Json *wir_top_down_plan(const Json *root, int regions, int rooms, int characters, int *room_task, Text *error)
{
    const char *type=js(root,"type");
    if (!*js(root,"ref") || (strcmp(type,"room") && !wir_child_type(type,"room")) ||
        regions<1 || rooms<1 || characters<1) {
        append(error,"Choose a geographic scope and positive region, room, and character counts.");
        return nullptr;
    }
    Json *plan=cJSON_CreateObject(), *tasks=cJSON_AddArrayToObject(plan,"tasks");
    if (!tasks) goto memory;
    const char *parent=js(root,"ref");
    char generated[32];
    static const char *const stages[]={"region","settlement","building","floor","room"};
    int previous=0;
    *room_task=0;
    if (!strcmp(type,"world")) {
        if (!add_hierarchy_task(tasks,parent,"rule",1,0)) goto memory;
        previous=1;
    }
    for (size_t i=0;i<sizeof stages/sizeof *stages;++i) {
        const char *child=stages[i];
        if (!wir_child_type(type,child)) continue;
        const int count=!strcmp(child,"region") ? regions : !strcmp(child,"room") ? rooms : 1;
        if (!add_hierarchy_task(tasks,parent,child,count,previous)) goto memory;
        previous=cJSON_GetArraySize(tasks);
        snprintf(generated,sizeof generated,"task-%d-1",previous);
        parent=generated;
        type=child;
        if (!strcmp(child,"room")) *room_task=previous;
    }
    if (!add_hierarchy_task(tasks,parent,"character",characters,previous) ||
        !add_hierarchy_task(tasks,parent,"object",1,previous)) goto memory;
    return plan;
memory:
    cJSON_Delete(plan);
    append(error,"Could not allocate the hierarchical generation plan.");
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
