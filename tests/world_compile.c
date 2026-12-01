#include "app.h"
#include "world_compile.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static const char fixture[]=
    "{\"version\":1,\"entities\":["
    "{\"ref\":\"desk\",\"type\":\"object\",\"parent\":\"hall\",\"name\":\"Desk\",\"description\":\"An oak desk.\"},"
    "{\"ref\":\"hall\",\"type\":\"room\",\"parent\":\"library\",\"name\":\"Hall\",\"description\":\"A hall.\",\"fact\":\"layout\"},"
    "{\"ref\":\"library\",\"type\":\"building\",\"name\":\"Library\",\"description\":\"A library.\"},"
    "{\"ref\":\"stack\",\"type\":\"room\",\"name\":\"Stacks\",\"description\":\"Book stacks.\"},"
    "{\"ref\":\"lee\",\"type\":\"character\",\"parent\":\"hall\",\"name\":\"Lee\",\"description\":\"Keeps the archive.\"}],"
    "\"connections\":[{\"from\":\"hall\",\"to\":\"stack\"},{\"from\":\"stack\",\"to\":\"hall\"}],"
    "\"sources\":[{\"ref\":\"map\",\"title\":\"Survey\",\"text\":\"The hall belongs to the library.\"}],"
    "\"facts\":[{\"ref\":\"layout\",\"source\":\"map\",\"quote\":\"The hall belongs to the library.\"}]}";

static bool rejected(Json *input)
{
    Text error={0};
    Json *draft=wir_compile(input,&error);
    const bool ok=!draft && error.len;
    cJSON_Delete(draft); release(&error);
    return ok;
}

static bool edited(Json *input, const char *operation)
{
    Text error={0};
    Json *op=cJSON_Parse(operation);
    const bool success=wir_edit(input,op,&error);
    cJSON_Delete(op);
    release(&error);
    return success;
}

int world_compiler_test(void)
{
    int failures=0;
    Text error={0};
    Json *input=cJSON_Parse(fixture), *draft=wir_compile(input,&error);
    Json *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"id\":1,\"parent\":0}]}");
    Json *staged=draft ? world_bootstrap_events(story,1,draft,&error) : nullptr;
    if (!staged || cJSON_GetArraySize(staged)!=6) ++failures;
    else {
        world_append_events(story,1,staged);
        Json *accepted=world_wir(story,1), *before=world_wir(story,0);
        Text inspect={0};
        wir_inspect(accepted,"nwc-1",&inspect);
        if (cJSON_GetArraySize(at(accepted,"entities"))!=6 ||
            cJSON_GetArraySize(at(before,"entities")) ||
            !strstr(str(&inspect),"Survey") || !strstr(str(&inspect),"Library")) ++failures;
        cJSON_Delete(accepted); cJSON_Delete(before); release(&inspect);
    }
    Json *entities=at(input,"entities");
    Json *hall=cJSON_GetArrayItem(entities,1), *library=cJSON_GetArrayItem(entities,2);
    set(library,"parent","hall");
    if (!rejected(input)) ++failures;
    cJSON_DeleteItemFromObjectCaseSensitive(library,"parent");
    set(hall,"ref","DESK");
    if (!rejected(input)) ++failures;
    set(hall,"ref","hall");
    if (!edited(input,"{\"op\":\"lock\",\"ref\":\"HALL\",\"field\":\"description\"}") ||
        edited(input,"{\"op\":\"set\",\"ref\":\"hall\",\"field\":\"description\",\"value\":\"Another hall.\"}") ||
        edited(input,"{\"op\":\"remove\",\"ref\":\"hall\"}") ||
        !edited(input,"{\"op\":\"set\",\"ref\":\"hall\",\"field\":\"name\",\"value\":\"Reading Hall\"}") ||
        !edited(input,"{\"op\":\"lock\",\"group\":\"facts\",\"ref\":\"layout\"}") ||
        edited(input,"{\"op\":\"set\",\"group\":\"facts\",\"ref\":\"layout\",\"field\":\"quote\",\"value\":\"Another quote.\"}"))
        ++failures;
    Json *revision=wir_compile(input,&error);
    const Json *renamed=wir_find(revision,"rooms","hall");
    if (!renamed || strcmp(js(renamed,"name"),"Reading Hall") ||
        !wir_locked(renamed,"description") || !at(at(renamed,"provenance"),"locks") ||
        strcmp(js(cJSON_GetArrayItem(at(revision,"characters"),0),"room"),"Reading Hall"))
        ++failures;
    cJSON_Delete(revision);
    if (!edited(input,"{\"op\":\"unlock\",\"group\":\"facts\",\"ref\":\"layout\"}") ||
        !edited(input,"{\"op\":\"set\",\"group\":\"facts\",\"ref\":\"layout\",\"field\":\"quote\",\"value\":\"This is absent.\"}"))
        ++failures;
    if (!rejected(input)) ++failures;
    cJSON_Delete(staged); cJSON_Delete(story); cJSON_Delete(draft); cJSON_Delete(input); release(&error);
    if (failures) fprintf(stderr,"World compiler failed %d assertions.\n",failures);
    return failures!=0;
}

int world_compiler_scaling(void)
{
    const int sizes[]={100,1000,10000,100000};
    puts("entities,compile_ms,validate_ms,index_lookup_us,linear_lookup_us");
    for (size_t sample=0;sample<sizeof sizes/sizeof *sizes;++sample) {
        const int n=sizes[sample];
        Json *input=cJSON_CreateObject(), *entries=cJSON_AddArrayToObject(input,"entities");
        integer(input,"version",1);
        for (int i=0;i<n;++i) {
            char key[32]; snprintf(key,sizeof key,"room-%d",i);
            Json *entry=cJSON_CreateObject();
            set(entry,"ref",key); set(entry,"name",key); set(entry,"type","room");
            set(entry,"description","A room.");
            if (!cJSON_AddItemToArray(entries,entry)) abort();
        }
        Text error={0};
        clock_t start=clock();
        Json *draft=wir_compile(input,&error);
        clock_t compiled=clock();
        Json *story=cJSON_Parse("{\"head\":0,\"nodes\":[]}");
        Json *staged=draft ? world_bootstrap_events(story,0,draft,&error) : nullptr;
        clock_t validated=clock();
        if (!staged || cJSON_GetArraySize(staged)!=n) abort();
        WorldIndex keys={0};
        if (!world_index_open(&keys,(size_t)n)) abort();
        const Json *entry, *last=entries->child->prev;
        cJSON_ArrayForEach(entry,entries) world_index_add(&keys,js(entry,"ref"),nullptr,entry);
        const char *key=js(last,"ref");
        clock_t lookup=clock();
        for (int i=0;i<100000;++i) if (world_index_find(&keys,key,nullptr)!=last) abort();
        clock_t indexed=clock();
        for (int i=0;i<100;++i) {
            cJSON_ArrayForEach(entry,entries) if (!strcmp(js(entry,"ref"),key)) break;
            if (entry!=last) abort();
        }
        clock_t linear=clock();
        printf("%d,%.3f,%.3f,%.3f,%.3f\n",n,1000.0*(compiled-start)/CLOCKS_PER_SEC,
               1000.0*(validated-compiled)/CLOCKS_PER_SEC,
               10.0*(indexed-lookup)/CLOCKS_PER_SEC,10000.0*(linear-indexed)/CLOCKS_PER_SEC);
        world_index_close(&keys); cJSON_Delete(staged); cJSON_Delete(story);
        cJSON_Delete(draft); cJSON_Delete(input); release(&error);
    }
    return 0;
}
