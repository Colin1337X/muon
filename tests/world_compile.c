#include "app.h"
#include "world_compile.h"

#include <limits.h>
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

static bool catalog_example(void)
{
    Json *input=cJSON_Parse("{\"version\":1,\"entities\":["
        "{\"ref\":\"port\",\"type\":\"room\",\"name\":\"Port\",\"description\":\"A port.\"},"
        "{\"ref\":\"lee\",\"type\":\"character\",\"parent\":\"port\",\"name\":\"Lee\",\"description\":\"Traveler.\"},"
        "{\"ref\":\"mara\",\"type\":\"npc\",\"parent\":\"port\",\"name\":\"Mara\",\"description\":\"Merchant.\"},"
        "{\"ref\":\"bond\",\"type\":\"relationship\",\"parent\":\"port\",\"name\":\"Old Friends\",\"description\":\"Trust.\","
        "\"properties\":{\"from\":\"lee\",\"to\":\"mara\",\"score\":40}},"
        "{\"ref\":\"money\",\"type\":\"currency\",\"name\":\"Credits\",\"description\":\"Local money.\"},"
        "{\"ref\":\"market\",\"type\":\"market\",\"parent\":\"port\",\"name\":\"Shop\",\"description\":\"A kiosk.\","
        "\"properties\":{\"currency\":\"money\"}}],"
        "\"start\":{\"minute\":540,\"step\":5,\"weather\":\"Fog\",\"location\":\"port\"}}");
    Json *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"id\":1,\"parent\":0}]}");
    Text error={0}, result={0};
    Json *compiled=wir_compile(input,&error);
    Json *events=world_bootstrap_events(story,1,compiled,&error);
    bool ok=compiled && events;
    if (ok) {
        world_append_events(story,1,events);
        Json *query=cJSON_Parse("{\"query\":\"nwc-6\"}");
        world_inspect(story,1,query,&result);
        Json *state=simulation_state(story,1);
        ok=strstr(str(&result),"currency · nwc-5") && number(state,"clock")==540 && number(state,"step")==5 &&
            number(cJSON_GetArrayItem(at(state,"bonds"),0),"value")==40;
        cJSON_Delete(query); cJSON_Delete(state);
    }
    if (!ok) fprintf(stderr,"World catalog and starting settings: %s\n",str(&error));
    release(&error); release(&result);
    cJSON_Delete(events); cJSON_Delete(compiled); cJSON_Delete(story); cJSON_Delete(input);
    return ok;
}

static bool source_directory_example(void)
{
    Text error={0};
    Json *base=cJSON_Parse(fixture);
    Json *top=wir_source_directory_edit(base,NEUTRINO_WIR_TEST_SOURCE,0,&error);
    Json *nested=wir_source_directory_edit(base,NEUTRINO_WIR_TEST_SOURCE,1,&error);
    const bool success=cJSON_GetArraySize(at(top,"edits"))==1 &&
        cJSON_GetArraySize(at(nested,"edits"))==2 && wir_edit(base,nested,&error) &&
        cJSON_GetArraySize(at(base,"sources"))==3 && wir_source_chunk("hello\n\nworld")==12;
    if (!success) fprintf(stderr,"World source directory fixture: %s\n",str(&error));
    cJSON_Delete(top); cJSON_Delete(nested); cJSON_Delete(base); release(&error);
    return success;
}

static bool task_plan_example(void)
{
    Text error={0};
    Json *base=cJSON_Parse(fixture);
    Json *proposal=cJSON_Parse("{\"tasks\":["
        "{\"parent\":\"library\",\"type\":\"room\",\"count\":2},"
        "{\"parent\":\"hall\",\"type\":\"object\",\"count\":1},"
        "{\"parent\":\"task-1-2\",\"type\":\"npc\",\"count\":1,\"after\":[1,2]}]}");
    Json *plan=wir_task_plan(base,proposal,&error);
    const Json *dependent=cJSON_GetArrayItem(plan,2);
    bool ok=dependent && !wir_task_dependencies_done(plan,dependent);
    if (ok) {
        integer(cJSON_GetArrayItem(plan,0),"completed",2);
        ok=!wir_task_dependencies_done(plan,dependent);
        integer(cJSON_GetArrayItem(plan,1),"completed",1);
        ok=ok && wir_task_dependencies_done(plan,dependent);
    }
    put(cJSON_GetArrayItem(at(proposal,"tasks"),0),"after",cJSON_Parse("[3]"));
    Json *invalid=wir_task_plan(base,proposal,&error);
    ok=ok && !invalid && error.len;
    if (!ok) fprintf(stderr,"World task plan fixture: %s\n",str(&error));
    cJSON_Delete(invalid); cJSON_Delete(plan); cJSON_Delete(proposal); cJSON_Delete(base); release(&error);
    return ok;
}

static bool indexed_branch_example(void)
{
    Json *story=cJSON_Parse("{\"head\":3,\"nodes\":[{\"id\":1,\"parent\":0},{\"id\":2,\"parent\":1},"
        "{\"id\":3,\"parent\":1}],\"world\":{\"rooms\":[{\"name\":\"Harbor\",\"text\":\"A moonlit quay.\","
        "\"aliases\":[\"Landing\"],\"tags\":[\"coast\"]},{\"name\":\"Tower\",\"text\":\"A moonlit signal relay.\"}],"
        "\"links\":[{\"from\":\"Harbor\",\"to\":\"Tower\"}],\"events\":["
        "{\"at\":1,\"type\":\"character\",\"name\":\"Lee\",\"room\":\"Harbor\"},"
        "{\"at\":1,\"type\":\"item\",\"name\":\"Lantern\",\"room\":\"Harbor\"},"
        "{\"at\":2,\"type\":\"take\",\"name\":\"Lantern\",\"actor\":\"Lee\"},"
        "{\"at\":2,\"type\":\"move\",\"actor\":\"Lee\",\"name\":\"Tower\"},"
        "{\"at\":2,\"type\":\"unlink\",\"name\":\"Harbor\",\"room\":\"Tower\"},"
        "{\"at\":3,\"type\":\"itemdelete\",\"name\":\"Lantern\"},"
        "{\"at\":3,\"type\":\"item\",\"name\":\"Lantern\",\"room\":\"Harbor\",\"text\":\"A replacement.\"}]},"
        "\"characterKnowledge\":[{\"recipient\":\"Lee\",\"fact\":\"Private clock signal\",\"anchor\":1}]}");
    Json *left=world_wir(story,2), *right=world_wir(story,3);
    WirCatalog *current=wir_catalog_open(left), *sibling=wir_catalog_open(right);
    const Json *left_item=wir_catalog_entity(current,"nwc-2"), *right_item=wir_catalog_entity(sibling,"nwc-7");
    bool ok=current && sibling && !strcmp(js(left_item,"location"),"Tower") &&
        !strcmp(js(left_item,"owner"),"Lee") && !wir_catalog_entity(current,"nwc-7") &&
        !wir_catalog_entity(sibling,"nwc-2") && !strcmp(js(right_item,"description"),"A replacement.") &&
        !wir_catalog_neighbor(current,"legacy-room-1",0) &&
        !strcmp(js(wir_catalog_neighbor(sibling,"legacy-room-1",0),"name"),"Tower");
    static const struct { const char *query, *contains, *excludes; } cases[]={
        {"alias LANDING","legacy-room-1","legacy-room-2"},
        {"tag coast","Harbor","Tower"},
        {"find moonlit signal","Tower","Harbor"},
        {"find private clock","No matching","Private clock signal"},
        {"location legacy-room-2","Lantern","Harbor"},
        {"owner lee","Lantern","Tower"},
        {"name harbor","legacy-room-1","Tower"}
    };
    for (size_t i=0;i<sizeof cases/sizeof *cases;++i) {
        Text out={0};
        wir_catalog_query(current,cases[i].query,0,&out);
        if (!strstr(str(&out),cases[i].contains) || strstr(str(&out),cases[i].excludes)) {
            fprintf(stderr,"Index query %s returned %s\n",cases[i].query,str(&out));
            ok=false;
        }
        release(&out);
    }
    wir_catalog_close(current); wir_catalog_close(sibling);
    cJSON_Delete(left); cJSON_Delete(right); cJSON_Delete(story);
    return ok;
}

static bool incremental_batch_example(void)
{
    Text error={0};
    Json *document=cJSON_Parse(fixture), *compiled=wir_compile(document,&error);
    Json *canonical=cJSON_Parse("{\"entities\":[{\"ref\":\"taken\",\"type\":\"room\",\"name\":\"Occupied\"}]}");
    WirCatalog *accepted=wir_catalog_open(canonical), *draft=wir_catalog_open(document);
    Json *edits=cJSON_Parse("[{\"op\":\"add\",\"value\":{\"ref\":\"new\",\"type\":\"room\",\"name\":\"Annex\","
        "\"description\":\"A new room.\",\"parent\":\"library\"}},{\"op\":\"add\",\"value\":{\"ref\":\"again\","
        "\"type\":\"room\",\"name\":\"Occupied\",\"description\":\"Duplicate.\",\"parent\":\"library\"}}]");
    bool ok=compiled && draft && accepted;
    if (ok) {
        put(compiled,"wir",document); document=nullptr;
        ok=!wir_append_generated_children(compiled,edits,draft,accepted,0,0,&error) &&
            !wir_find(at(compiled,"wir"),"entities","new") && cJSON_GetArraySize(at(compiled,"rooms"))==2;
        clear(&error);
        cJSON_DeleteItemFromArray(edits,1);
        ok=ok && wir_append_generated_children(compiled,edits,draft,accepted,3,0,&error);
        Json *fresh=wir_compile(at(compiled,"wir"),&error);
        ok=ok && fresh && cJSON_Compare(at(compiled,"rooms"),at(fresh,"rooms"),true);
        cJSON_Delete(fresh);
    }
    if (!ok) fprintf(stderr,"Incremental child batch: %s\n",str(&error));
    wir_catalog_close(accepted); wir_catalog_close(draft);
    cJSON_Delete(canonical); cJSON_Delete(edits); cJSON_Delete(compiled); cJSON_Delete(document);
    release(&error);
    return ok;
}

static bool canonical_rename_example(void)
{
    Json *input=cJSON_Parse("{\"version\":1,\"entities\":["
        "{\"ref\":\"coast\",\"type\":\"region\",\"name\":\"Coast\",\"description\":\"A coast.\"},"
        "{\"ref\":\"archive\",\"type\":\"building\",\"parent\":\"coast\",\"name\":\"Archive\","
        "\"description\":\"A library.\",\"aliases\":[\"Library\"],\"fact\":\"record\"},"
        "{\"ref\":\"hall\",\"type\":\"room\",\"parent\":\"archive\",\"name\":\"Hall\",\"description\":\"A hall.\"},"
        "{\"ref\":\"loft\",\"type\":\"floor\",\"parent\":\"archive\",\"name\":\"Loft\","
        "\"description\":\"Upper floor.\",\"locks\":{\"name\":true}}],"
        "\"sources\":[{\"ref\":\"survey\",\"title\":\"Survey\",\"text\":\"The Archive holds maps.\"}],"
        "\"facts\":[{\"ref\":\"record\",\"source\":\"survey\",\"quote\":\"The Archive holds maps.\"}]}");
    Json *story=cJSON_Parse("{\"head\":2,\"nodes\":[{\"id\":1,\"parent\":0},"
        "{\"id\":2,\"parent\":1},{\"id\":3,\"parent\":1},{\"id\":4,\"parent\":2}]}");
    Text error={0}, found={0};
    Json *compiled=wir_compile(input,&error), *events=world_bootstrap_events(story,1,compiled,&error);
    bool ok=compiled && events;
    if (ok) {
        world_append_events(story,1,events);
        const Json *source;
        cJSON_ArrayForEach(source,at(at(story,"world"),"events")) if (!strcmp(js(source,"wirRef"),"archive")) break;
        const char *id=js(source,"nwcId");
        static const char *const invalid_names[]={"Hall","Archive"};
        for (size_t i=0;i<sizeof invalid_names/sizeof *invalid_names;++i) {
            Json *invalid=world_rename_event(story,1,id,invalid_names[i],&error);
            ok=ok && !invalid && error.len;
            cJSON_Delete(invalid); clear(&error);
        }
        for (int head=2;head<=4;head+=2) {
            Json *renames=cJSON_CreateArray();
            Json *event=world_rename_event(story,head,id,head==2 ? "City Archive" : "Royal Archive",&error);
            if (event && cJSON_AddItemToArray(renames,event)) world_append_events(story,head,renames);
            else { cJSON_Delete(event); ok=false; }
            cJSON_Delete(renames);
        }
        Json *branch=world_wir(story,4), *sibling=world_wir(story,3);
        WirCatalog *catalog=wir_catalog_open(branch);
        const Json *entry=wir_catalog_entity(catalog,id);
        wir_catalog_query(catalog,"alias Library",0,&found);
        ok=ok && !strcmp(js(entry,"name"),"Royal Archive") && strstr(str(&found),"Royal Archive") &&
            !strcmp(js(wir_find(sibling,"entities",id),"name"),"Archive") &&
            !strcmp(js(at(entry,"provenance"),"ref"),"survey") &&
            !strcmp(js(wir_catalog_child(catalog,id,0),"parent"),id);
        Json *locked=world_rename_event(story,4,js(wir_catalog_child(catalog,id,1),"ref"),"Unlocked",&error);
        ok=ok && !locked && strstr(str(&error),"locked");
        cJSON_Delete(locked); wir_catalog_close(catalog); cJSON_Delete(branch); cJSON_Delete(sibling);
    }
    if (!ok) fprintf(stderr,"Canonical branch rename fixture: %s\n",str(&error));
    cJSON_Delete(events); cJSON_Delete(compiled); cJSON_Delete(story); cJSON_Delete(input);
    release(&found); release(&error);
    return ok;
}

static bool top_down_example(void)
{
    Text error={0};
    Json *document=cJSON_Parse("{\"version\":1,\"entities\":["
        "{\"ref\":\"world\",\"type\":\"world\",\"name\":\"Orison\",\"description\":\"A planet.\"},"
        "{\"ref\":\"task-6-1\",\"type\":\"room\",\"name\":\"Hall\",\"description\":\"A hall.\"},"
        "{\"ref\":\"task-6-2\",\"type\":\"room\",\"name\":\"Quay\",\"description\":\"A quay.\"}]}");
    WirPlanIds ids={0};
    const Json *world=wir_find(document,"entities","world");
    Json *proposal=wir_top_down_plan(world,3,2,2,0,&ids,&error);
    Json *plan=wir_task_plan(document,proposal,&error);
    bool ok=plan && cJSON_GetArraySize(plan)==8 && ids.rooms==6 &&
        number(cJSON_GetArrayItem(plan,1),"count")==3 &&
        !strcmp(js(cJSON_GetArrayItem(plan,2),"parent"),"task-2-1") &&
        !strcmp(js(cJSON_GetArrayItem(plan,6),"parent"),"task-6-1") &&
        !wir_task_dependencies_done(plan,cJSON_GetArrayItem(plan,6));
    Json *edit=cJSON_Parse("{\"op\":\"connect-chain\",\"roomTask\":6,\"count\":2}");
    ok=ok && wir_edit(document,edit,&error);
    Json *compiled=wir_compile(document,&error);
    ok=ok && compiled && cJSON_GetArraySize(at(compiled,"links"))==1;
    Json *setup=wir_top_down_plan(world,3,2,2,WIR_PLAN_SETUP,&ids,&error);
    Json *extra=wir_task_plan(document,setup,&error);
    const Json *layout=cJSON_GetArrayItem(extra,8), *grant=cJSON_GetArrayItem(extra,10);
    ok=ok && cJSON_GetArraySize(extra)==11 && cJSON_GetArraySize(at(layout,"after"))==2 &&
        !strcmp(js(grant,"parent"),"task-7-2") && !wir_task_dependencies_done(extra,layout);
    cJSON_Delete(extra); cJSON_Delete(setup);
    unsigned modules=0;
    ok=ok && !wir_plan_modules("layout,", &modules) && !wir_plan_modules("layout,layout",&modules) &&
        wir_plan_modules("objectives,economy,organizations,history,environment,relationships",&modules);
    Json *combined=wir_top_down_plan(world,3,2,2,modules,&ids,&error);
    Json *expanded=wir_task_plan(document,combined,&error);
    const Json *price=cJSON_GetArrayItem(expanded,ids.price-1);
    const Json *bond=cJSON_GetArrayItem(expanded,ids.relationship-1);
    ok=ok && cJSON_GetArraySize(expanded)==19 && cJSON_GetArraySize(at(price,"after"))==2 &&
        cJSON_GetArraySize(at(bond,"after"))==2 && !wir_task_dependencies_done(expanded,price);
    cJSON_Delete(expanded); cJSON_Delete(combined);
    Json *materials=wir_top_down_plan(world,3,2,2,WIR_PLAN_MATERIALS|WIR_PLAN_DISTRICTS,&ids,&error);
    Json *outline=cJSON_CreateObject();
    if (!cJSON_AddItemToArray(cJSON_AddArrayToObject(outline,"entities"),cJSON_Duplicate(world,true))) abort();
    Json *district=wir_task_plan(outline,materials,&error);
    ok=ok && cJSON_GetArraySize(district)==10 && ids.rooms==7 && ids.material==9 && ids.furnishing==10 &&
        !strcmp(js(cJSON_GetArrayItem(district,3),"type"),"district");
    cJSON_Delete(district); cJSON_Delete(outline); cJSON_Delete(materials);
    if (!ok) fprintf(stderr,"Top-down hierarchy fixture: %s\n",str(&error));
    cJSON_Delete(compiled); cJSON_Delete(edit); cJSON_Delete(plan);
    cJSON_Delete(proposal); cJSON_Delete(document); release(&error);
    return ok;
}

static bool city_plan_example(void)
{
    Text error={0};
    Json *document=cJSON_Parse("{\"entities\":[{\"ref\":\"city\",\"type\":\"settlement\",\"name\":\"Basin\"}]}");
    const WirCityScale scale={.districts=3,.buildings=2,.floors=2,.rooms=24,.characters=4,.npcs=1};
    WirPlanIds ids={0};
    Json *plan=wir_city_plan(wir_find(document,"entities","city"),scale,WIR_PLAN_MATERIALS,&ids,&error);
    Json *tasks=wir_task_plan(document,plan,&error);
    bool ok=tasks && ids.connects_city && wir_city_room_count(scale)==288 && ids.rooms==4;
    int rooms=0, buildings=0, floors=0, npcs=0;
    const Json *task;
    cJSON_ArrayForEach(task,tasks) {
        const char *type=js(task,"type");
        const int n=number(task,"count");
        if (!strcmp(type,"room")) rooms+=n;
        else if (!strcmp(type,"building")) buildings+=n;
        else if (!strcmp(type,"floor")) floors+=n;
        else if (!strcmp(type,"npc")) npcs+=n;
    }
    ok=ok && rooms==288 && buildings==6 && floors==12 && npcs==3;
    const WirCityScale oversize={.districts=INT_MAX,.buildings=2,.floors=1,.rooms=1,.characters=1};
    ok=ok && !wir_city_room_count(oversize);
    if (!ok) fprintf(stderr,"Multi-district city fixture: %s\n",str(&error));
    cJSON_Delete(tasks); cJSON_Delete(plan); cJSON_Delete(document); release(&error);
    return ok;
}

static bool source_plan_example(void)
{
    Json *document=cJSON_Parse("{\"version\":1,\"sourcePolicy\":\"ranked\",\"entities\":["
        "{\"ref\":\"archive\",\"type\":\"building\",\"name\":\"Archive\",\"description\":\"A repository.\"}],"
        "\"sources\":[{\"ref\":\"survey\",\"title\":\"Official survey\",\"precedence\":10,"
        "\"text\":\"The Hall faces east. The Stacks adjoin it. Lee catalogs charts.\"},"
        "{\"ref\":\"ledger\",\"title\":\"Private ledger\",\"text\":\"The blue cabinet has a false back.\"},"
        "{\"ref\":\"rumor\",\"title\":\"Rumor\",\"text\":\"The Hall faces west.\"}],"
        "\"facts\":[{\"ref\":\"hall-east\",\"source\":\"survey\",\"quote\":\"The Hall faces east.\","
        "\"subject\":\"Hall\",\"predicate\":\"orientation\",\"value\":\"east\"},"
        "{\"ref\":\"hall-west\",\"source\":\"rumor\",\"quote\":\"The Hall faces west.\","
        "\"subject\":\"Hall\",\"predicate\":\"orientation\",\"value\":\"west\"},"
        "{\"ref\":\"stacks-fact\",\"source\":\"survey\",\"quote\":\"The Stacks adjoin it.\",\"subject\":\"Stacks\"},"
        "{\"ref\":\"lee-fact\",\"source\":\"survey\",\"quote\":\"Lee catalogs charts.\",\"subject\":\"Lee\"},"
        "{\"ref\":\"secret-fact\",\"source\":\"ledger\",\"quote\":\"The blue cabinet has a false back.\"}]}");
    Json *plan=cJSON_Parse("{\"entries\":[{\"ref\":\"hall\",\"type\":\"room\",\"parent\":\"archive\",\"fact\":\"hall-west\"},"
        "{\"ref\":\"stacks\",\"type\":\"room\",\"parent\":\"archive\",\"fact\":\"stacks-fact\"},"
        "{\"ref\":\"lee\",\"type\":\"character\",\"parent\":\"hall\",\"fact\":\"lee-fact\"},"
        "{\"ref\":\"secret\",\"type\":\"private-knowledge\",\"parent\":\"lee\",\"fact\":\"secret-fact\"}],"
        "\"connections\":[{\"from\":\"hall\",\"to\":\"stacks\"}]}");
    Text error={0};
    Json *trial=cJSON_Duplicate(document,true), *edit=wir_source_plan_edit(trial,plan,&error);
    bool ok=edit && wir_edit(trial,edit,&error) && rejected(trial);
    cJSON_Delete(edit); cJSON_Delete(trial);
    set(at(plan,"entries")->child,"fact","hall-east");
    Json *approved=cJSON_Parse("[\"hall-east\",\"stacks-fact\",\"lee-fact\"]");
    Json *scoped=cJSON_Parse("{\"entries\":[{\"type\":\"room\",\"parent\":0},{\"type\":\"room\",\"parent\":1},"
        "{\"type\":\"character\",\"parent\":1}],\"connections\":[{\"from\":1,\"to\":2}]}");
    Json *proposed=wir_scoped_source_plan(document,scoped,"archive",approved,9,&error);
    Json *outside=wir_scoped_source_plan(document,scoped,"other",approved,9,&error);
    ok=ok && proposed && !outside &&
        !strcmp(js(at(cJSON_GetArrayItem(at(proposed,"edits"),1),"value"),"parent"),"archive");
    cJSON_Delete(proposed); cJSON_Delete(outside); cJSON_Delete(scoped); cJSON_Delete(approved);
    clear(&error);
    approved=cJSON_Parse("[\"hall-east\",\"hall-west\"]");
    Json *review=cJSON_Parse("{\"conflicts\":[{\"first\":2,\"second\":1,"
        "\"reason\":\"The two accounts give opposing orientations for the same hall.\"}]}");
    Json *flag=wir_source_review_edit(document,review,approved,&error);
    ok=ok && flag && wir_edit(document,flag,&error) &&
        !strcmp(js(at(document,"sourceReview")->child,"firstQuote"),"The Hall faces west.");
    cJSON_Delete(flag); cJSON_Delete(approved); cJSON_Delete(review);
    edit=wir_source_plan_edit(document,plan,&error);
    ok=ok && edit && wir_edit(document,edit,&error);
    const Json *entry=wir_find(document,"entities","hall");
    ok=ok && wir_locked(entry,"description") && wir_locked(entry,"fact") &&
        !strcmp(js(entry,"description"),"The Hall faces east.");
    Json *draft=wir_compile(document,&error), *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"id\":1}]}");
    Json *events=draft ? world_bootstrap_events(story,1,draft,&error) : nullptr;
    ok=ok && events && cJSON_GetArraySize(at(draft,"links"))==1;
    if (events) {
        world_append_events(story,1,events);
        Text narrator={0};
        world_context(story,1,&narrator);
        Preview lee={.story=story,.parent=1};
        append(&lee.speaker,"Lee");
        Json *messages=cJSON_CreateArray();
        world_character_messages(&lee,messages);
        const Json *grants=at(story,"characterKnowledge");
        ok=ok && grants && !strcmp(js(grants->child,"sourceRef"),"ledger") &&
            !strstr(str(&narrator),"false back") && strstr(js(messages->child,"content"),"false back");
        cJSON_Delete(messages); release(&lee.speaker); release(&narrator);
    }
    if (!ok) fprintf(stderr,"Source-backed plan fixture: %s\n",str(&error));
    cJSON_Delete(events); cJSON_Delete(story); cJSON_Delete(draft); cJSON_Delete(edit);
    cJSON_Delete(plan); cJSON_Delete(document); release(&error);
    return ok;
}

static bool replacement_example(void)
{
    Json *input=cJSON_Parse(fixture);
    Text error={0};
    bool ok=!wir_replacement_target(input,"hall","new-hall",&error) &&
        !wir_replacement_target(input,"stack","new-stacks",&error);
    clear(&error);
    Json *reply=cJSON_Parse("{\"name\":\"Map Cabinet\",\"description\":\"A cabinet for folded charts.\"}");
    Json *edit=wir_replacement_edit(input,"desk","cabinet",reply,&error);
    ok=ok && edit && wir_edit(input,edit,&error) && !wir_find(input,"entities","desk") &&
        !strcmp(js(wir_find(input,"entities","cabinet"),"parent"),"hall");
    Json *compiled=ok ? wir_compile(input,&error) : nullptr;
    ok=ok && compiled && cJSON_GetArraySize(at(compiled,"links"))==1;
    if (!ok) fprintf(stderr,"Draft replacement fixture: %s\n",str(&error));
    cJSON_Delete(compiled); cJSON_Delete(edit); cJSON_Delete(reply); cJSON_Delete(input);
    release(&error);
    return ok;
}

static bool material_reference_example(void)
{
    Json *source=cJSON_Parse(fixture);
    Json *material=cJSON_Parse("{\"ref\":\"oak\",\"type\":\"material\",\"name\":\"Coastal Oak\","
        "\"description\":\"A local dense hardwood.\",\"properties\":{\"category\":\"wood\"}}");
    if (!cJSON_AddItemToArray(at(source,"entities"),material)) abort();
    put(wir_find(source,"entities","desk"),"properties",cJSON_Parse("{\"material\":\"oak\"}"));
    Text error={0};
    Json *draft=wir_compile(source,&error), *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"id\":1}]}");
    Json *events=draft ? world_bootstrap_events(story,1,draft,&error) : nullptr;
    bool ok=events!=nullptr;
    if (events) {
        world_append_events(story,1,events);
        Json *accepted=world_wir(story,1);
        const Json *entry,*desk=nullptr,*oak=nullptr;
        cJSON_ArrayForEach(entry,at(accepted,"entities")) {
            if (!strcmp(js(entry,"name"),"Desk")) desk=entry;
            if (!strcmp(js(entry,"type"),"material")) oak=entry;
        }
        ok=desk && oak && !strcmp(js(at(desk,"properties"),"material"),js(oak,"ref")) &&
            !strcmp(js(at(oak,"properties"),"category"),"wood") && !at(story,"simLog");
        cJSON_Delete(accepted);
    }
    if (!ok) fprintf(stderr,"Shared material reference fixture: %s\n",str(&error));
    cJSON_Delete(events); cJSON_Delete(story); cJSON_Delete(draft); cJSON_Delete(source); release(&error);
    return ok;
}

static bool generated_setup_example(void)
{
    Json *document=cJSON_Parse(fixture);
    Json *entry=cJSON_Parse("{\"size\":[8,6,4],\"objects\":[{\"ref\":\"desk\","
        "\"min\":[1,2,0],\"max\":[3,3,1]}]}");
    Json *layout=wir_setup_task_value(document,"layout","hall","layout",entry);
    const Json *operation=cJSON_GetArrayItem(at(layout,"setup"),0);
    bool ok=layout && !strcmp(js(operation,"name"),"Desk") && !at(operation,"mass_kg");
    set(cJSON_GetArrayItem(at(entry,"objects"),0),"ref","unknown");
    Json *bad=wir_setup_task_value(document,"layout","hall","bad",entry);
    ok=ok && !bad;
    cJSON_Delete(bad); cJSON_Delete(entry);
    entry=cJSON_Parse("{\"kind\":\"memory\",\"text\":\"The red bell is cracked.\"}");
    Json *knowledge=wir_setup_task_value(document,"private-knowledge","lee","memory",entry);
    ok=ok && knowledge && !strcmp(js(knowledge,"recipient"),"lee") &&
        !strcmp(js(knowledge,"visibility"),"private");
    set(entry,"recipient","hall");
    bad=wir_setup_task_value(document,"private-knowledge","lee","bad",entry);
    ok=ok && !bad;
    cJSON_Delete(bad); cJSON_Delete(entry);
    entry=cJSON_Parse("{\"objective\":\"Reopen the archive before the next tide.\"}");
    Json *objective=wir_setup_task_value(document,"objective","lee","unused",entry);
    Json *lee=wir_find(document,"entities","lee");
    ok=ok && objective && cJSON_AddItemToObject(lee,"objective",objective);
    if (at(lee,"objective")!=objective) cJSON_Delete(objective);
    bad=wir_setup_task_value(document,"objective","lee","unused",entry);
    ok=ok && !bad;
    cJSON_Delete(bad); cJSON_Delete(entry);
    if (layout && knowledge) {
        if (!cJSON_AddItemToArray(cJSON_AddArrayToObject(document,"physical"),layout) ||
            !cJSON_AddItemToArray(cJSON_AddArrayToObject(document,"knowledge"),knowledge)) abort();
        Json *entry=cJSON_Parse("{\"kind\":\"hearsay\",\"text\":\"A tide clock hangs in the hall.\"}");
        Json *public=wir_setup_task_value(document,"public-knowledge","hall","common",entry);
        cJSON_Delete(entry);
        entry=cJSON_Parse("{\"kind\":\"belief\",\"text\":\"A hidden latch opens the floor.\"}");
        Json *hidden=wir_setup_task_value(document,"narrator-knowledge","hall","hidden",entry);
        cJSON_Delete(entry);
        ok=ok && public && hidden && !at(public,"recipient") && !at(hidden,"recipient");
        if (public && !cJSON_AddItemToArray(at(document,"knowledge"),public)) abort();
        if (hidden && !cJSON_AddItemToArray(at(document,"knowledge"),hidden)) abort();
        Text error={0};
        Json *draft=wir_compile(document,&error), *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"id\":1}]}");
        Json *events=draft ? world_bootstrap_events(story,1,draft,&error) : nullptr;
        ok=ok && events;
        if (events) {
            world_append_events(story,1,events);
            const Json *profiles=at(story,"autopilot");
            ok=ok && profiles && !strcmp(js(profiles->child,"objective"),
                "Reopen the archive before the next tide.");
            Json *physical=simulation_state(story,1);
            const Json *room=cJSON_GetArrayItem(at(at(physical,"physics"),"rooms3d"),0);
            ok=ok && cJSON_GetArraySize(at(room,"objects"))==1 &&
                !cJSON_GetArraySize(at(physical,"resolvedParameters"));
            cJSON_Delete(physical);
            Text narrator={0};
            world_context(story,1,&narrator);
            Preview perspective={.story=story,.parent=1};
            append(&perspective.speaker,"Lee");
            Json *messages=cJSON_CreateArray();
            world_character_messages(&perspective,messages);
            const char *prompt=js(messages->child,"content");
            ok=ok && !strstr(str(&narrator),"red bell") && strstr(prompt,"red bell") &&
                strstr(str(&narrator),"tide clock") && strstr(prompt,"tide clock") &&
                strstr(str(&narrator),"hidden latch") && !strstr(prompt,"hidden latch");
            cJSON_Delete(messages); release(&perspective.speaker); release(&narrator);
        }
        cJSON_Delete(events); cJSON_Delete(story); cJSON_Delete(draft); release(&error);
    } else {
        cJSON_Delete(layout); cJSON_Delete(knowledge);
    }
    if (!ok) fprintf(stderr,"Generated geometry or private knowledge failed validation.\n");
    cJSON_Delete(document);
    return ok;
}

static bool ranked_source_example(void)
{
    Text error={0};
    Json *document=cJSON_Parse(fixture);
    Json *first=wir_find(document,"facts","layout");
    set(first,"subject","Hall"); set(first,"predicate","belongs to"); set(first,"value","Library");
    cJSON_AddItemToArray(at(document,"sources"),cJSON_Parse(
        "{\"ref\":\"ledger\",\"title\":\"Ledger\",\"precedence\":10,\"text\":\"The hall belongs to the city.\"}"));
    cJSON_AddItemToArray(at(document,"facts"),cJSON_Parse(
        "{\"ref\":\"city\",\"source\":\"ledger\",\"quote\":\"The hall belongs to the city.\","
        "\"subject\":\"hall\",\"predicate\":\"belongs to\",\"value\":\"City\"}"));
    bool ok=edited(document,"{\"op\":\"source-policy\",\"value\":\"ranked\"}") && rejected(document);
    Json *hall=wir_find(document,"entities","hall");
    set(hall,"fact","city");
    Json *compiled=wir_compile(document,&error);
    ok=ok && compiled && !strcmp(js(at(wir_find(compiled,"rooms","hall"),"provenance"),"ref"),"ledger") &&
        cJSON_GetArraySize(at(document,"facts"))==2;
    cJSON_Delete(compiled);
    integer(wir_find(document,"sources","ledger"),"precedence",0);
    ok=ok && rejected(document);
    ok=ok && edited(document,"{\"op\":\"lock\",\"group\":\"facts\",\"ref\":\"layout\"}") && rejected(document);
    set(hall,"fact","layout");
    compiled=wir_compile(document,&error);
    ok=ok && compiled;
    if (!ok) fprintf(stderr,"Ranked source policy fixture: %s\n",str(&error));
    cJSON_Delete(compiled); cJSON_Delete(document); release(&error);
    return ok;
}

static size_t json_allocations_left;

static bool append_rename(Json *story, int head, const char *ref, const char *name, Text *error)
{
    Json *event=world_rename_event(story,head,ref,name,error), *staged=cJSON_CreateArray();
    const bool ready=event && cJSON_AddItemToArray(staged,event);
    if (ready) world_append_events(story,head,staged);
    else cJSON_Delete(event);
    cJSON_Delete(staged);
    return ready;
}

static bool runtime_rename_example(void)
{
    Text error={0};
    Json *document=cJSON_Parse(fixture);
    put(document,"knowledge",cJSON_Parse("[{\"ref\":\"id-note\",\"recipient\":\"lee\",\"text\":\"A sealed grant.\"}]"));
    put(document,"physical",cJSON_Parse("[{\"ref\":\"geometry\",\"room\":\"hall\",\"min\":[0,0,0],"
        "\"max\":[6,6,6],\"setup\":[{\"neutrino_tool\":\"scene_place\",\"name\":\"Desk\","
        "\"kind\":\"object\",\"min\":[1,1,0],\"max\":[2,2,1]}]}]"));
    Json *compiled=wir_compile(document,&error);
    Json *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"id\":1,\"parent\":0,\"role\":\"user\","
        "\"addressed\":\"Lee\",\"content\":\"An old private question.\"},"
        "{\"id\":2,\"parent\":1},{\"id\":3,\"parent\":1},{\"id\":4,\"parent\":2}]}");
    Json *events=world_bootstrap_events(story,1,compiled,&error);
    bool ok=compiled && events;
    if (ok) {
        world_append_events(story,1,events);
        const Json *event;
        cJSON_ArrayForEach(event,at(at(story,"world"),"events")) if (!strcmp(js(event,"wirRef"),"hall")) break;
        const char *hall_id=js(event,"nwcId");
        cJSON_ArrayForEach(event,at(at(story,"world"),"events")) if (!strcmp(js(event,"wirRef"),"lee")) break;
        const char *lee_id=js(event,"nwcId");
        cJSON_ArrayForEach(event,at(at(story,"world"),"events")) if (!strcmp(js(event,"wirRef"),"desk")) break;
        const char *desk_id=js(event,"nwcId");
        cJSON_AddItemToArray(at(story,"characterKnowledge"),cJSON_Parse(
            "{\"anchor\":1,\"recipient\":\"Lee\",\"fact\":\"A legacy grant.\"}"));
        Json *cast=cJSON_Parse("{\"neutrino_tool\":\"stat\",\"actor\":\"Lee\",\"metric\":\"thirst\",\"value\":42}");
        simulation_bootstrap_append(story,1,cast);
        cJSON_Delete(cast);
        ok=append_rename(story,2,hall_id,"Reading Hall",&error) &&
            append_rename(story,2,lee_id,"Rowan",&error) && append_rename(story,2,desk_id,"Map Desk",&error);
        Json *reuse=cJSON_Parse("{\"action\":\"create\",\"name\":\"Lee\",\"room\":\"Reading Hall\","
            "\"description\":\"A different person.\"}");
        ok=ok && world_character_tool(story,4,reuse);
        cJSON_Delete(reuse);
        Json *branch=world_wir(story,4), *sibling=world_wir(story,3);
        WirCatalog *index=wir_catalog_open(branch);
        const Json *peer=wir_catalog_neighbor(index,hall_id,0);
        ok=ok && !strcmp(js(wir_catalog_entity(index,hall_id),"name"),"Reading Hall") &&
            !strcmp(js(wir_catalog_entity(index,desk_id),"name"),"Map Desk") &&
            !strcmp(js(wir_catalog_entity(index,lee_id),"location"),"Reading Hall") &&
            !strcmp(js(peer,"name"),"Stacks") && !strcmp(js(wir_find(sibling,"entities",hall_id),"name"),"Hall");
        wir_catalog_close(index);
        cJSON_Delete(branch); cJSON_Delete(sibling);
        Json *sim=simulation_state(story,4);
        const Json *physical=at(sim,"physics"), *layout=cJSON_GetArrayItem(at(physical,"rooms3d"),0);
        ok=ok && !strcmp(js(physical,"active3d"),"Reading Hall") &&
            !strcmp(js(cJSON_GetArrayItem(at(layout,"objects"),0),"name"),"Map Desk") &&
            !strcmp(js(cJSON_GetArrayItem(at(sim,"cast"),0),"actor"),"Rowan");
        cJSON_Delete(sim);
        for (int i=0;i<2;++i) {
            Preview perspective={.story=story,.parent=4,.autopilot_planning=true};
            append(&perspective.speaker,i ? "Lee" : "Rowan");
            Json *messages=cJSON_CreateArray();
            world_character_messages(&perspective,messages);
            const char *system=js(messages->child,"content");
            const char *turn=js(cJSON_GetArrayItem(messages,1),"content");
            ok=ok && (!!strstr(system,"A sealed grant.")==!i) && (!!strstr(system,"A legacy grant.")==!i) &&
                (!!strstr(turn,"An old private question.")==!i);
            cJSON_Delete(messages); release(&perspective.speaker);
        }
        Json *unlink=cJSON_Parse("{\"action\":\"disconnect\",\"name\":\"Reading Hall\",\"room\":\"Stacks\"}");
        ok=ok && world_edit(story,4,unlink);
        cJSON_Delete(unlink);
        branch=world_wir(story,4);
        index=wir_catalog_open(branch);
        ok=ok && !wir_catalog_neighbor(index,hall_id,0);
        wir_catalog_close(index); cJSON_Delete(branch);
    }
    if (!ok) fprintf(stderr,"Runtime rename and private identity fixture: %s\n",str(&error));
    cJSON_Delete(events); cJSON_Delete(compiled); cJSON_Delete(document); cJSON_Delete(story); release(&error);
    return ok;
}

static void *budgeted_json_alloc(size_t bytes)
{
    if (!json_allocations_left) return nullptr;
    --json_allocations_left;
    return malloc(bytes);
}

static bool snapshot_allocation_example(void)
{
    cJSON_Hooks hooks={.malloc_fn=budgeted_json_alloc,.free_fn=free};
    const char *path=NEUTRINO_WIR_TEST_SOURCE "/snapshot-test.workspace";
    Workspace ws={.root=cJSON_Parse("{\"config\":{\"apiKey\":\"test-only\",\"model\":\"gemma\"},"
        "\"profiles\":[{\"name\":\"local\",\"api_key\":\"test-only\"}],\"scratchpad\":\"Before\"}"),
        .path=path,.dirty=true,.draft_epoch="fixture",.draft_sequence=1};
    if (!ws.root || !workspace_save(&ws)) { cJSON_Delete(ws.root); return false; }
    set(ws.root,"scratchpad","After");
    char *baseline=read_file(path);
    bool ok=baseline!=nullptr, failed=false, saved=false;
    for (size_t limit=0;ok && limit<128 && !saved;++limit) {
        json_allocations_left=limit;
        ws.dirty=true;
        cJSON_InitHooks(&hooks);
        saved=workspace_save(&ws);
        cJSON_InitHooks(nullptr);
        char *content=read_file(path);
        if (!saved) {
            failed=true;
            ok=ws.dirty && content && !strcmp(content,baseline);
        } else ok=!ws.dirty && content && strstr(content,"After") && !strstr(content,"test-only");
        free(content);
    }
    ok=ok && failed && saved && !strcmp(js(at(ws.root,"config"),"apiKey"),"test-only");
    if (!ok) fputs("Workspace snapshot allocation failed to keep the last durable save.\n",stderr);
    free(baseline); cJSON_Delete(ws.root);
    remove(path);
    return ok;
}

static bool allocation_recovery_example(void)
{
    cJSON_Hooks hooks={.malloc_fn=budgeted_json_alloc,.free_fn=free};
    Text error={0};
    Json *document=cJSON_Parse(fixture);
    put(document,"knowledge",cJSON_Parse("[{\"ref\":\"note\",\"recipient\":\"lee\",\"fact\":\"layout\"}]"));
    put(document,"physical",cJSON_Parse("[{\"ref\":\"geometry\",\"room\":\"hall\","
        "\"min\":[0,0,0],\"max\":[6,6,6]}]"));
    put(document,"start",cJSON_Parse("{\"minute\":540,\"location\":\"hall\",\"weather\":\"Mist\"}"));
    Json *compiled=nullptr;
    bool ok=true;
    size_t limit=0;
    for (;limit<1000 && !compiled;++limit) {
        clear(&error);
        json_allocations_left=limit;
        cJSON_InitHooks(&hooks);
        compiled=wir_compile(document,&error);
        cJSON_InitHooks(nullptr);
        ok=ok && (compiled || strstr(str(&error),"allocate")!=nullptr);
    }
    if (!ok || !compiled) {
        fprintf(stderr,"World compilation fault recovery at allocation %zu: %s\n",limit,str(&error));
        cJSON_Delete(compiled); cJSON_Delete(document); release(&error); return false;
    }
    put(compiled,"wir",document);
    Json *snapshot=cJSON_Duplicate(compiled,true);
    const char *replacement="A sheltered hall with windows.";
    bool completed=false;
    for (limit=0;limit<24 && !completed;++limit) {
        clear(&error);
        json_allocations_left=limit;
        cJSON_InitHooks(&hooks);
        completed=wir_update_description(compiled,"hall",replacement,&error);
        cJSON_InitHooks(nullptr);
        if (!completed) ok=ok && error.len && cJSON_Compare(compiled,snapshot,true);
    }
    ok=ok && completed && !strcmp(js(wir_find(document,"entities","hall"),"description"),replacement) &&
        !strcmp(js(wir_find(compiled,"rooms","hall"),"description"),replacement);
    cJSON_Delete(snapshot);
    snapshot=cJSON_Duplicate(compiled,true);

    Json *accepted=cJSON_Parse("{\"entities\":[]}");
    WirCatalog *draft_index=wir_catalog_open(document), *accepted_index=wir_catalog_open(accepted);
    Json *edits=cJSON_Parse("[{\"op\":\"add\",\"value\":{\"ref\":\"clerk\",\"type\":\"npc\","
        "\"parent\":\"hall\",\"name\":\"Clerk\",\"description\":\"A clerk.\"}}]");
    completed=false;
    for (limit=0;limit<128 && !completed;++limit) {
        clear(&error);
        json_allocations_left=limit;
        cJSON_InitHooks(&hooks);
        completed=wir_append_generated_children(compiled,edits,draft_index,accepted_index,0,0,&error);
        cJSON_InitHooks(nullptr);
        if (!completed) ok=ok && error.len && cJSON_Compare(compiled,snapshot,true);
    }
    ok=ok && completed && wir_find(compiled,"npcs","clerk");
    Json *branch=cJSON_Parse("{\"head\":0,\"nodes\":[]}"), *stage=nullptr;
    Json *unchanged=cJSON_Duplicate(branch,true);
    for (limit=0;ok && limit<1500 && !stage;++limit) {
        clear(&error);
        json_allocations_left=limit;
        cJSON_InitHooks(&hooks);
        stage=world_bootstrap_events(branch,0,compiled,&error);
        cJSON_InitHooks(nullptr);
        ok=cJSON_Compare(branch,unchanged,true) && (stage || error.len);
    }
    bool accepted_events=false;
    for (limit=0;ok && stage && limit<1500 && !accepted_events;++limit) {
        Json *candidate=cJSON_Duplicate(branch,true), *batch=cJSON_Duplicate(stage,true);
        Workspace tx={0};
        json_allocations_left=limit;
        cJSON_InitHooks(&hooks);
        const int anchor=story_try_push(&tx,candidate,0,"assistant","Accepted");
        accepted_events=anchor && world_append_events(candidate,anchor,batch);
        cJSON_InitHooks(nullptr);
        ok=cJSON_Compare(branch,unchanged,true) &&
            (!accepted_events || (at(candidate,"simLog") && at(candidate,"characterKnowledge") &&
                cJSON_GetArraySize(at(at(candidate,"world"),"events"))>0));
        cJSON_Delete(candidate); cJSON_Delete(batch);
    }
    ok=ok && stage && accepted_events;
    cJSON_Delete(branch); cJSON_Delete(unchanged); cJSON_Delete(stage);
    Json *proposed=cJSON_Parse("{\"tasks\":[{\"parent\":\"library\",\"type\":\"room\",\"count\":1},"
        "{\"parent\":\"task-1-1\",\"type\":\"object\",\"count\":1,\"after\":[1]}]}");
    Json *plan=nullptr, *source=nullptr;
    for (limit=0;limit<128 && (!plan || !source);++limit) {
        if (!plan) {
            clear(&error);
            json_allocations_left=limit;
            cJSON_InitHooks(&hooks);
            plan=wir_task_plan(document,proposed,&error);
            cJSON_InitHooks(nullptr);
            ok=ok && (plan || strstr(str(&error),"allocate")!=nullptr);
        }
        if (!source) {
            clear(&error);
            json_allocations_left=limit;
            cJSON_InitHooks(&hooks);
            source=wir_source_file_edit("p","plan.md","A source document.",&error);
            cJSON_InitHooks(nullptr);
            ok=ok && (source || strstr(str(&error),"allocate")!=nullptr);
        }
    }
    ok=ok && cJSON_GetArraySize(plan)==2 && !strcmp(js(at(source,"value"),"text"),"A source document.");
    if (!ok) fprintf(stderr,"World draft fault recovery: %s\n",str(&error));
    wir_catalog_close(draft_index); wir_catalog_close(accepted_index);
    cJSON_Delete(snapshot); cJSON_Delete(compiled); cJSON_Delete(accepted); cJSON_Delete(edits);
    cJSON_Delete(proposed); cJSON_Delete(plan); cJSON_Delete(source); release(&error);
    return ok;
}

static bool draft_disk_recovery(void)
{
    const char *path=NEUTRINO_WIR_TEST_SOURCE "/journal-test.workspace";
    const char *log=NEUTRINO_WIR_TEST_SOURCE "/journal-test.workspace.nwc-journal";
    Workspace ws={0};
    bool ok=write_file(path,"{\"records\":[],\"config\":{}}",true) && workspace_open(&ws,path,true);
    if (!ok) return false;
    Json *story=story_add(&ws,"Journal fixture",nullptr);
    char id[96];
    snprintf(id,sizeof id,"%s",js(story,"id"));
    Json *draft=cJSON_Parse("{\"version\":2,\"origin\":\"0000000000000001\","
        "\"wirBase\":{\"version\":1,\"entities\":[{\"ref\":\"hall\",\"type\":\"room\","
        "\"name\":\"Hall\",\"description\":\"Old.\"}]},\"patches\":[],\"journal\":[],"
        "\"batches\":1,\"taskReportedTokens\":0,\"taskInputUsed\":20,\"taskOutputUsed\":50,\"taskTimeUsedMs\":10,"
        "\"tasks\":[{\"type\":\"object\",\"parent\":\"hall\",\"count\":1}]}");
    put(story,"bootstrapDraft",draft);
    memset(ws.draft_epoch,'a',sizeof ws.draft_epoch-1);
    ws.dirty=true;
    ok=workspace_save(&ws);
    Json *edit=cJSON_Parse("{\"op\":\"set\",\"ref\":\"hall\",\"field\":\"description\",\"value\":\"New.\"}");
    if (!cJSON_AddItemToArray(at(draft,"patches"),edit) ||
        !cJSON_AddItemToArray(at(draft,"journal"),cJSON_Parse("{\"operation\":\"edit\"}"))) abort();
    ok=ok && workspace_append_draft(&ws,story,"",draft,edit,false);
    edit=cJSON_Parse("{\"op\":\"batch\",\"task\":1,\"amount\":1,\"edits\":[{\"op\":\"add\",\"value\":"
        "{\"ref\":\"task-1-1\",\"type\":\"object\",\"name\":\"Desk\",\"description\":\"A desk.\",\"parent\":\"hall\"}}]}");
    if (!cJSON_AddItemToArray(at(draft,"patches"),edit) ||
        !cJSON_AddItemToArray(at(draft,"journal"),cJSON_Parse("{\"operation\":\"generate task batch\"}"))) abort();
    integer(at(draft,"tasks")->child,"completed",1);
    integer(draft,"batches",2); integer(draft,"taskReportedTokens",30);
    integer(draft,"taskInputUsed",16); integer(draft,"taskOutputUsed",14); integer(draft,"taskTimeUsedMs",91);
    ok=ok && workspace_append_draft(&ws,story,"",draft,edit,false);
    workspace_close(&ws);
    char *intact=ok ? read_file(log) : nullptr;
    Text damaged={0};
    if (intact) append(&damaged,intact);
    append(&damaged,"truncated frame");
    ok=intact && write_file(log,str(&damaged),true) && workspace_open(&ws,path,true);
    free(intact); release(&damaged);
    if (!ok) return false;
    story=story_find(&ws,id);
    draft=at(story,"bootstrapDraft");
    Json *portable=workspace_snapshot(&ws);
    ok=ws.draft_log_recovered && ws.draft_sequence==2 &&
        cJSON_GetArraySize(at(draft,"patches"))==2 && !at(portable,"nwcJournal") &&
        number(at(draft,"tasks")->child,"completed")==1 && number(draft,"taskInputUsed")==16 &&
        number(draft,"taskOutputUsed")==14 && number(draft,"taskTimeUsedMs")==91;
    cJSON_Delete(portable);
    ws.dirty=true;
    ok=ok && workspace_save(&ws);
    workspace_close(&ws);
    if (!ok || !workspace_open(&ws,path,false)) return false;
    draft=at(story_find(&ws,id),"bootstrapDraft");
    ok=!ws.draft_log_recovered && !ws.draft_log_bytes &&
        cJSON_GetArraySize(at(draft,"patches"))==2;
    workspace_close(&ws);
    return ok;
}

static bool player_action_example(void)
{
    Json *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"parent\":0},{\"parent\":0}],\"world\":{\"events\":["
        "{\"at\":0,\"type\":\"room\",\"name\":\"Relay\"},{\"at\":0,\"type\":\"room\",\"name\":\"Quarters\"},"
        "{\"at\":0,\"type\":\"item\",\"name\":\"Copper Key\",\"room\":\"Relay\"},"
        "{\"at\":0,\"type\":\"item\",\"name\":\"Writing Desk\",\"room\":\"Relay\"},"
        "{\"at\":0,\"type\":\"item\",\"name\":\"Remote Table\",\"room\":\"Quarters\"},"
        "{\"at\":0,\"type\":\"character\",\"name\":\"Mara Vale\",\"room\":\"Relay\"}]}}");
    static const struct { const char *input, *command; } examples[]={
        {"I put the copper key onto the writing desk.","/place \"Copper Key\" on \"Writing Desk\""},
        {"Please place \"Copper Key\" next to Writing Desk!","/place \"Copper Key\" beside \"Writing Desk\""},
        {"I pick up the Copper Key.","/take Copper Key"},
        {"I hand Copper Key to Mara Vale.","/give Copper Key | Mara Vale"},
        {"I walk into Quarters.","/go Quarters"},
        {"Look at the Writing Desk","/inspect Writing Desk"},
        {"I put Copper Key on Remote Table.","/place \"Copper Key\" on \"Remote Table\""},
        {"I could put the Copper Key on the Writing Desk.",nullptr},
        {"I put the Copper Key on the Writing Desk and wait for Mara.",nullptr},
        {"I put Copper Key on Writing Desk?",nullptr},
        {"@Mara Vale: Put Copper Key on the Writing Desk.",nullptr}
    };
    Text command={0};
    bool ok=true;
    for (size_t i=0;i<sizeof examples/sizeof *examples;++i) {
        clear(&command);
        const bool matched=world_natural_command(story,examples[i].input,&command);
        ok=ok && matched==(examples[i].command!=nullptr) &&
            (!matched || !strcmp(examples[i].command,str(&command)));
    }
    Json *op=cJSON_Parse("{\"action\":\"place\",\"name\":\"Copper Key\",\"relation\":\"on\",\"target\":\"Writing Desk\"}");
    ok=ok && !world_place(story,1,"Copper Key","on","Remote Table") &&
        world_edit(story,1,op) && !world_place(story,1,"Writing Desk","under","Copper Key");
    Json *compound=world_natural_placement(story,"I put the Copper Key on the Writing Desk and listen.");
    Json *dialogue=world_natural_placement(story,"I ask Mara to put the Copper Key on the Writing Desk and listen.");
    const int events=cJSON_GetArraySize(at(at(story,"world"),"events"));
    ok=ok && compound && !dialogue && !strcmp(js(compound,"target"),"Writing Desk") &&
        world_edit(story,1,compound) && cJSON_GetArraySize(at(at(story,"world"),"events"))==events;
    Json *active=world_wir(story,1), *sibling=world_wir(story,2);
    const Json *item;
    cJSON_ArrayForEach(item,at(active,"entities")) if (!strcmp(js(item,"name"),"Copper Key")) break;
    ok=ok && !strcmp(js(item,"target"),"Writing Desk") && !strcmp(js(item,"relation"),"on");
    cJSON_ArrayForEach(item,at(sibling,"entities")) if (!strcmp(js(item,"name"),"Copper Key")) break;
    ok=ok && item && !*js(item,"target");
    cJSON_Delete(active); cJSON_Delete(sibling); cJSON_Delete(op); cJSON_Delete(story);
    cJSON_Delete(compound); cJSON_Delete(dialogue);
    release(&command);
    return ok;
}

static bool discovery_context_example(void)
{
    Json *story=cJSON_Parse("{\"head\":5,\"nodes\":["
        "{\"id\":1,\"parent\":0,\"role\":\"assistant\",\"content\":\"The coal chute rattles in the cellar.\"},"
        "{\"id\":2,\"parent\":1,\"role\":\"assistant\",\"content\":\"The cellar ladder is rotten.\"},"
        "{\"id\":3,\"parent\":2,\"role\":\"assistant\",\"content\":\"The bookcase has wheels set in hidden rails.\"},"
        "{\"id\":4,\"parent\":3,\"role\":\"user\",\"content\":\"I claim there is a secret tunnel behind the desk.\"},"
        "{\"id\":5,\"parent\":4,\"role\":\"assistant\",\"content\":\"A draft seeps around the bookcase.\"}],"
        "\"world\":{\"events\":[{\"at\":1,\"type\":\"room\",\"name\":\"Cellar\"},"
        "{\"at\":2,\"type\":\"room\",\"name\":\"Library\",\"text\":\"A reading room lined with shelves.\"},"
        "{\"at\":2,\"type\":\"move\",\"name\":\"Library\"},"
        "{\"at\":2,\"type\":\"item\",\"name\":\"Bookcase\",\"room\":\"Library\",\"text\":\"Scuffs lead toward a seam in the wall.\"}]}}");
    Text context={0};
    const bool ok=world_discovery_context(story,5,&context) && strstr(str(&context),"Room: Library") &&
        strstr(str(&context),"Scuffs lead toward a seam") && strstr(str(&context),"hidden rails") &&
        strstr(str(&context),"A draft seeps") && !strstr(str(&context),"coal chute") &&
        !strstr(str(&context),"cellar ladder") && !strstr(str(&context),"secret tunnel");
    release(&context);
    cJSON_Delete(story);
    return ok;
}

static bool hierarchy_profiles(void)
{
    static const char *const names[WIR_GENERIC-WIR_COUNTRIES+1][WIR_PLACE_ROOM]={
        {"continent","country","province","city","district","neighborhood","street","building","floor","wing","room"},
        {"landmass","wildland","ecoregion","biome","tract","range","trail","site","stratum","microhabitat","clearing"},
        {"system","colony","territory","outpost","sector","habitat-block","corridor","module","deck","bay","compartment"},
        {"network","campus","precinct","complex","department","unit","concourse","facility","storey","suite","work-area"},
        {"waterscape","basin","waterbody","reef","shelf","shoal","channel","formation","depth-band","pocket","dive-site"},
        {"underworld","cave-system","cavern-zone","cavern","grotto","cluster","tunnel","vault","tier","alcove","chamber"},
        {"fleet","flotilla","squadron","vessel","superstructure","division","gangway","assembly","platform","block","cabin"},
        {"skyscape","airspace","air-region","skyport","air-sector","flight-zone","skyway","dock","terrace","berth","perch"},
        {"grid","instance","partition","node","shard","subnet","linkway","process","layer","container","scene"},
        {"domain","area","subarea","hub","zone","subzone","route","structure","level","section","location"}
    };
    Text error={0};
    bool ok=true;
    for (WirHierarchy h=WIR_COUNTRIES;h<=WIR_GENERIC;++h) {
        Json *world=cJSON_Parse("{\"ref\":\"world\",\"type\":\"world\",\"name\":\"Horizon\"}");
        WirPlanIds ids={0};
        Json *proposal=wir_profile_plan(world,h,3,4,2,0,&ids,&error);
        const Json *tasks=at(proposal,"tasks");
        for (int i=0;i<WIR_PLACE_ROOM;++i) {
            const char *type=names[h-WIR_COUNTRIES][i];
            const Json *task=cJSON_GetArrayItem(tasks,i+1);
            ok=ok && wir_place_level(type)==i+1 && !strcmp(js(task,"type"),type);
        }
        ok=ok && ids.rooms==WIR_PLACE_ROOM+1 && number(cJSON_GetArrayItem(tasks,ids.rooms-1),"count")==4;
        ok=ok && number(cJSON_GetArrayItem(tasks,WIR_PLACE_AREA),"count")==3;
        set(world,"type",names[h-WIR_COUNTRIES][WIR_PLACE_CENTER-1]);
        Json *city=wir_city_plan(world,(WirCityScale){2,2,2,4,2,1},0,&ids,&error);
        ok=ok && ids.connects_city && !strcmp(js(cJSON_GetArrayItem(at(city,"tasks"),ids.rooms-1),"type"),
            names[h-WIR_COUNTRIES][WIR_PLACE_ROOM-1]);
        cJSON_Delete(city);
        cJSON_Delete(proposal); cJSON_Delete(world);
    }
    ok=ok && wir_child_type("region","settlement") && !wir_child_type("country","outpost") &&
        wir_child_type("trail","site") && wir_child_type("corridor","module") &&
        wir_child_type("city","building") && wir_child_type("stratum","room") && wir_child_type("floor","room");
    Json *mixed=cJSON_Parse("{\"version\":1,\"entities\":["
        "{\"ref\":\"world\",\"type\":\"world\",\"name\":\"Horizon\",\"description\":\"A wide world.\"},"
        "{\"ref\":\"colony\",\"type\":\"colony\",\"name\":\"New Dawn\",\"description\":\"A colony.\",\"parent\":\"world\"},"
        "{\"ref\":\"wild\",\"type\":\"wildland\",\"name\":\"Silver Wood\",\"description\":\"A forest.\",\"parent\":\"world\"},"
        "{\"ref\":\"room\",\"type\":\"compartment\",\"name\":\"Lounge\",\"description\":\"A quiet compartment.\",\"parent\":\"colony\"},"
        "{\"ref\":\"clearing\",\"type\":\"clearing\",\"name\":\"Hilltop\",\"description\":\"A grassy clearing.\",\"parent\":\"wild\"},"
        "{\"ref\":\"actor\",\"type\":\"character\",\"name\":\"Mara\",\"description\":\"A traveler.\",\"parent\":\"clearing\"}],"
        "\"connections\":[{\"from\":\"room\",\"to\":\"clearing\"}],\"start\":{\"location\":\"room\"}}");
    Json *compiled=wir_compile(mixed,&error);
    WirCatalog *catalog=wir_catalog_open(mixed);
    ok=ok && compiled && catalog &&
        wir_choose_hierarchy(catalog,wir_catalog_entity(catalog,"room"),WIR_COUNTRIES)==WIR_COLONIES &&
        wir_choose_hierarchy(catalog,wir_catalog_entity(catalog,"wild"),WIR_COUNTRIES)==WIR_WILDERNESS &&
        wir_choose_hierarchy(catalog,wir_catalog_entity(catalog,"wild"),WIR_HIERARCHIES)==WIR_TIERS &&
        wir_choose_hierarchy(nullptr,nullptr,WIR_WILDERNESS)==WIR_WILDERNESS;
    Json *story=cJSON_Parse("{\"head\":0,\"nodes\":[]}");
    Json *events=compiled ? world_bootstrap_events(story,0,compiled,&error) : nullptr;
    const bool accepted=events && world_append_events(story,0,events);
    Json *move=cJSON_Parse("{\"action\":\"move\",\"name\":\"Hilltop\"}");
    Json *projection=accepted ? world_wir(story,0) : nullptr;
    Text here={0};
    const Json *entities=at(projection,"entities"), *place;
    bool typed=false;
    cJSON_ArrayForEach(place,entities)
        if (!strcmp(js(place,"name"),"Lounge") && !strcmp(js(place,"type"),"compartment")) { typed=true; break; }
    const bool moved=accepted && world_edit(story,0,move) && !strcmp(world_room(story,0,&here),"Hilltop");
    if (!accepted || !typed || !moved)
        fprintf(stderr,"Mixed hierarchy navigation failed (accepted %d, projected type %d, moved %d): %s\n",
            accepted,typed,moved,str(&error));
    ok=ok && accepted && typed && moved;
    release(&here);
    cJSON_Delete(projection); cJSON_Delete(move); cJSON_Delete(events); cJSON_Delete(story);
    wir_catalog_close(catalog); cJSON_Delete(compiled); cJSON_Delete(mixed);
    release(&error);
    return ok;
}

static bool branched_hierarchies(void)
{
    Json *world=cJSON_Parse("{\"version\":1,\"entities\":[{\"ref\":\"world\",\"type\":\"world\","
        "\"name\":\"Frontier\",\"description\":\"A wide setting.\"}]}");
    const Json *root=wir_find(world,"entities","world");
    Text error={0};
    bool ok=wir_child_type("wildland","rural-area") && wir_child_type("rural-area","village") &&
        wir_child_type("rural-area","hamlet") && wir_child_type("street","alley") &&
        wir_place_leaf("alley") && wir_place_leaf("field") && wir_place_leaf("trailhead") &&
        wir_choose_branch(root,WIR_GENERIC,"A rural frontier with towns.")==WIR_BRANCH_RURAL &&
        wir_choose_branch(root,WIR_COUNTRIES,"A city of narrow alleys.")==WIR_BRANCH_ALLEYS &&
        wir_choose_branch(root,WIR_COLONIES,"An orbital station with an airlock.")==WIR_BRANCH_ORBITAL &&
        wir_choose_branch(root,WIR_AQUATIC,"An underwater town.")==WIR_BRANCH_STANDARD;
    const WirBranch branches[]={WIR_BRANCH_ALLEYS,WIR_BRANCH_RURAL,WIR_BRANCH_TOWN,WIR_BRANCH_MARKETS,
        WIR_BRANCH_WATERFRONT,WIR_BRANCH_HIGHLANDS,WIR_BRANCH_WETLANDS,WIR_BRANCH_CAVERNS,WIR_BRANCH_SHIPBOARD,
        WIR_BRANCH_ORBITAL,WIR_BRANCH_CAMPUS,WIR_BRANCH_NETWORK,WIR_BRANCH_REEFS,WIR_BRANCH_SKYPORTS};
    const char *const first[]={"alley","market-square","alley","market-stall","quay","summit","boardwalk",
        "cave-ledge","bridge","airlock","courtyard","access-point","reef-shelf","landing-pad"};
    const char *const second[]={"","field","room","shop","pier","overlook","bird-hide","cave-pool","engine-room",
        "observation-port","workshop","sandbox","blue-hole","viewing-deck"};
    for (size_t i=0;i<sizeof branches/sizeof *branches;++i) {
        WirPlanIds ids={0};
        Json *plan=wir_branched_plan(root,WIR_GENERIC,branches[i],3,5,2,WIR_PLAN_LAYOUT,&ids,&error);
        Json *tasks=plan ? wir_task_plan(world,plan,&error) : nullptr;
        const Json *task,*start=cJSON_GetArrayItem(tasks,ids.rooms-1);
        int leaves=0,total=0;
        cJSON_ArrayForEach(task,tasks) if (wir_place_leaf(js(task,"type"))) {
            if (leaves==1 && strcmp(js(task,"type"),second[i])) ok=false;
            ++leaves;
            total+=number(task,"count");
        }
        ok=ok && tasks && !strcmp(js(start,"type"),first[i]) && total==5 && leaves==(i ? 2 : 1) &&
            ids.connects_city==(i!=0);
        cJSON_Delete(tasks); cJSON_Delete(plan);
    }
    if (!ok) fprintf(stderr,"Branched hierarchy plan failed: %s\n",str(&error));
    release(&error);
    cJSON_Delete(world);
    return ok;
}

static bool neutral_tiers(void)
{
    Json *world=cJSON_Parse("{\"version\":1,\"entities\":[{\"ref\":\"world\",\"type\":\"world\","
        "\"name\":\"Frontier\",\"description\":\"An orbital colony beside a giant ice cavern.\"}]}");
    const Json *root=wir_find(world,"entities","world");
    Text error={0};
    WirPlanIds ids={0};
    Json *plan=wir_tier_plan(root,3,3,8,2,WIR_PLAN_LAYOUT,&ids,&error);
    Json *tasks=plan ? wir_task_plan(world,plan,&error) : nullptr;
    int locations=0, chains=0;
    const Json *task;
    cJSON_ArrayForEach(task,tasks) if (!strcmp(js(task,"type"),"location")) {
        locations+=number(task,"count");
        ++chains;
    }
    const bool ok=tasks && ids.connects_city && locations==8 && chains==3 &&
        !strcmp(js(cJSON_GetArrayItem(tasks,1),"type"),"tier-1") &&
        wir_place_level("tier-10")==10 && !wir_place_leaf("tier-4") && wir_place_leaf("location") &&
        wir_child_type("tier-1","tier-7") && wir_child_type("tier-1","location") &&
        wir_child_type("country","tier-4") && !wir_child_type("tier-7","tier-4") &&
        wir_place_level("tier-24")==24 && !wir_place_leaf("tier-11") &&
        wir_child_type("tier-11","tier-24") && wir_child_type("tier-24","location") &&
        !wir_child_type("tier-24","tier-11") && !wir_child_type("tier-24","character") &&
        !wir_child_type("location","tier-24") && wir_place_level("tier-024")<0 &&
        wir_place_level("tier-2147483648")<0;
    Json *deep=wir_tier_plan(root,24,1,2,1,0,&ids,&error);
    Json *deep_tasks=deep ? wir_task_plan(world,deep,&error) : nullptr;
    const bool deep_ok=deep_tasks && !strcmp(js(cJSON_GetArrayItem(deep_tasks,24),"type"),"tier-24") &&
        !strcmp(js(cJSON_GetArrayItem(deep_tasks,ids.rooms-1),"type"),"location");
    Json *choices=cJSON_Parse("[{\"depth\":1,\"focus\":\"Open plaza\"},{\"depth\":3,\"focus\":\"Nested archive\"}]");
    Json *varied=wir_tier_plan_choices(root,4,3,2,1,0,choices,&ids,&error);
    Json *varied_tasks=varied ? wir_task_plan(world,varied,&error) : nullptr;
    const Json *entry;
    int shallow=0,nested=0,spare=0;
    cJSON_ArrayForEach(entry,varied_tasks) {
        const char *type=js(entry,"type"), *focus=js(entry,"focus");
        if (wir_tier_number(type)) {
            if (!strcmp(focus,"Open plaza")) ++shallow;
            else if (!strcmp(focus,"Nested archive")) ++nested;
            else ++spare;
        }
    }
    Json *over=wir_tier_plan_choices(root,2,3,2,1,0,choices,&ids,&error);
    const bool varied_ok=varied_tasks && shallow==1 && nested==3 && spare==1 && !over;
    Json *unranked=cJSON_Parse("[{\"depth\":1,\"focus\":\"Open plaza\"},"
        "{\"depth\":\"X\",\"focus\":\"Pocket universe\"}]");
    Json *mixed=wir_tier_plan_choices(root,1,2,2,1,0,unranked,&ids,&error);
    Json *mixed_tasks=mixed ? wir_task_plan(world,mixed,&error) : nullptr;
    Json *pocket_world=cJSON_Parse("{\"version\":1,\"entities\":["
        "{\"ref\":\"world\",\"type\":\"world\",\"name\":\"World\",\"description\":\"A world.\"},"
        "{\"ref\":\"edge\",\"type\":\"tier-1\",\"parent\":\"world\",\"name\":\"The Edge\",\"description\":\"An edge.\"},"
        "{\"ref\":\"pocket\",\"type\":\"tier-x\",\"parent\":\"edge\",\"name\":\"Elsewhere\",\"description\":\"A pocket universe.\"},"
        "{\"ref\":\"entry\",\"type\":\"location\",\"parent\":\"pocket\",\"name\":\"Portal Landing\",\"description\":\"A landing.\"}]}");
    Json *pocket=wir_compile(pocket_world,&error);
    Text shown={0};
    wir_inspect_page(pocket_world,"type tier-x",0,&shown);
    Json *edge=wir_find(pocket_world,"entities","edge");
    Json *at_cap=wir_tier_plan_choices(edge,1,2,2,1,0,unranked,&ids,&error);
    Json *cap_tasks=at_cap ? wir_task_plan(pocket_world,at_cap,&error) : nullptr;
    const bool unranked_ok=mixed_tasks && !strcmp(js(cJSON_GetArrayItem(mixed_tasks,3),"type"),WIR_DEPTH_X_TYPE) &&
        !strcmp(js(cJSON_GetArrayItem(mixed_tasks,4),"parent"),"task-4-1") &&
        cap_tasks && !strcmp(js(cJSON_GetArrayItem(cap_tasks,0),"parent"),"edge") &&
        !strcmp(js(cJSON_GetArrayItem(cap_tasks,1),"type"),WIR_DEPTH_X_TYPE) &&
        pocket && strstr(str(&shown),"Depth X") &&
        !wir_tier_number(WIR_DEPTH_X_TYPE) && wir_place_level(WIR_DEPTH_X_TYPE)<0 &&
        !wir_child_type("location",WIR_DEPTH_X_TYPE) && wir_child_type(WIR_DEPTH_X_TYPE,"tier-1");
    if (!ok || !deep_ok || !varied_ok || !unranked_ok)
        fprintf(stderr,"Neutral tier plan failed: %s\n",str(&error));
    cJSON_Delete(cap_tasks); cJSON_Delete(at_cap); release(&shown);
    cJSON_Delete(pocket); cJSON_Delete(pocket_world);
    cJSON_Delete(mixed_tasks); cJSON_Delete(mixed); cJSON_Delete(unranked);
    cJSON_Delete(over); cJSON_Delete(varied_tasks); cJSON_Delete(varied); cJSON_Delete(choices);
    cJSON_Delete(deep_tasks); cJSON_Delete(deep);
    cJSON_Delete(tasks); cJSON_Delete(plan); cJSON_Delete(world); release(&error);
    return ok && deep_ok && varied_ok && unranked_ok;
}

static bool dimension_perspective(void)
{
    Json *input=cJSON_Parse("{\"version\":1,\"entities\":["
        "{\"ref\":\"world\",\"type\":\"world\",\"name\":\"Surface\",\"description\":\"The outside world.\"},"
        "{\"ref\":\"port\",\"type\":\"location\",\"parent\":\"world\",\"name\":\"Portal\",\"description\":\"Outside.\"},"
        "{\"ref\":\"pocket\",\"type\":\"tier-x\",\"parent\":\"world\",\"name\":\"Mirror\",\"description\":\"A pocket universe.\"},"
        "{\"ref\":\"interior\",\"type\":\"tier-1\",\"parent\":\"pocket\",\"name\":\"Silver Shore\",\"description\":\"An interior tier.\"},"
        "{\"ref\":\"dock\",\"type\":\"location\",\"parent\":\"interior\",\"name\":\"Dock\",\"description\":\"Inside.\"}],"
        "\"connections\":[{\"from\":\"port\",\"to\":\"dock\"}]}");
    Json *story=cJSON_Parse("{\"head\":1,\"nodes\":[{\"id\":1}]}");
    Text error={0}, orientation={0};
    Json *draft=wir_compile(input,&error);
    Json *events=draft ? world_bootstrap_events(story,1,draft,&error) : nullptr;
    Json *choices=cJSON_Parse("[{\"depth\":\"X\",\"focus\":\"Mirror\",\"localDepth\":2}]");
    WirPlanIds ids={0};
    Json *plan=wir_tier_plan_choices(wir_find(input,"entities","world"),3,1,1,1,0,choices,&ids,&error);
    Json *tasks=plan ? wir_task_plan(input,plan,&error) : nullptr;
    bool ok=tasks && !strcmp(js(cJSON_GetArrayItem(tasks,2),"type"),"tier-1") &&
        !strcmp(js(cJSON_GetArrayItem(tasks,3),"type"),"tier-2") &&
        events && world_append_events(story,1,events);
    Json *move=cJSON_Parse("{\"action\":\"move\",\"name\":\"Dock\"}");
    Json *new_room=cJSON_Parse("{\"action\":\"room\",\"name\":\"Boathouse\",\"description\":\"A new local room.\"}");
    for (int inside=0;inside<=2 && ok;++inside) {
        if (inside==1) ok=world_edit(story,1,move) && world_edit(story,1,new_room);
        else if (inside==2) { set(move,"name","Portal"); ok=world_edit(story,1,move); }
        clear(&orientation);
        Json *document=world_wir_view(story,1,&orientation);
        WirCatalog *catalog=wir_catalog_open(document);
        const Json *root=wir_catalog_type(catalog,"world",0), *other=wir_catalog_type(catalog,WIR_DEPTH_X_TYPE,0);
        const bool local=inside==1;
        ok=ok && !strcmp(js(root,"name"),local ? "Mirror" : "Surface") &&
            !strcmp(js(other,"name"),local ? "Surface" : "Mirror") &&
            (wir_catalog_type(catalog,"tier-1",0)!=nullptr)==local &&
            (wir_catalog_room(catalog,"Portal")!=nullptr)==!local &&
            (wir_catalog_room(catalog,"Boathouse")!=nullptr)==local;
        if (local) ok=ok && strstr(str(&orientation),"Root · Mirror") && strstr(str(&orientation),"Depth X · Outside · Surface");
        wir_catalog_close(catalog);
        cJSON_Delete(document);
    }
    set(wir_find(input,"entities","pocket"),"parent","interior");
    Json *cycle=wir_compile(input,&error);
    ok=ok && !cycle && strstr(str(&error),"cyclic parent chain");
    if (!ok) fprintf(stderr,"Dimension perspective failed: %s\n",str(&error));
    cJSON_Delete(cycle); cJSON_Delete(new_room); cJSON_Delete(move); cJSON_Delete(tasks); cJSON_Delete(plan);
    cJSON_Delete(choices); cJSON_Delete(events); cJSON_Delete(draft); cJSON_Delete(story); cJSON_Delete(input);
    release(&orientation); release(&error);
    return ok;
}

int world_compiler_test(void)
{
    int failures=!catalog_example()+!source_directory_example()+!task_plan_example()+!draft_disk_recovery()+
        !indexed_branch_example()+!incremental_batch_example()+!canonical_rename_example()+
        !runtime_rename_example()+!top_down_example()+!ranked_source_example()+!allocation_recovery_example()+
        !generated_setup_example()+!source_plan_example()+!replacement_example()+!material_reference_example()+
        !snapshot_allocation_example()+!city_plan_example()+!player_action_example()+!discovery_context_example()+
        !hierarchy_profiles()+!branched_hierarchies()+!neutral_tiers()+!dimension_perspective();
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
        Json *expansion=cJSON_Parse("{\"version\":1,\"entities\":["
            "{\"ref\":\"nwc-6\",\"type\":\"building\",\"name\":\"Library\",\"description\":\"A library.\",\"external\":true},"
            "{\"ref\":\"nwc-1\",\"type\":\"room\",\"name\":\"Hall\",\"description\":\"A hall.\",\"external\":true},"
            "{\"ref\":\"attic\",\"type\":\"room\",\"name\":\"Attic\",\"description\":\"A loft.\",\"parent\":\"nwc-6\"}],"
            "\"connections\":[{\"from\":\"attic\",\"to\":\"nwc-1\"}]}");
        Json *expanded=wir_compile(expansion,&error);
        Json *hidden=world_bootstrap_events(story,0,expanded,&error);
        clear(&error);
        Json *visible=world_bootstrap_events(story,1,expanded,&error);
        if (!expanded || hidden || cJSON_GetArraySize(visible)!=2 ||
            edited(expansion,"{\"op\":\"set\",\"ref\":\"nwc-6\",\"field\":\"name\",\"value\":\"Elsewhere\"}"))
            ++failures;
        if (visible) {
            world_append_events(story,1,visible);
            Json *after=world_wir(story,1);
            const Json *entities=at(after,"entities");
            if (cJSON_GetArraySize(entities)!=8 ||
                strcmp(js(wir_find(after,"entities","nwc-7"),"parent"),"nwc-6") ||
                strcmp(js(wir_find(after,"entities","nwc-8"),"to"),"nwc-1")) ++failures;
            cJSON_Delete(after);
        }
        cJSON_Delete(visible); cJSON_Delete(hidden); cJSON_Delete(expanded); cJSON_Delete(expansion);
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
    put(input,"knowledge",cJSON_Parse("[{\"ref\":\"secret\",\"recipient\":\"lee\",\"text\":\"The sealed ledger opens at dusk.\"},"
        "{\"ref\":\"notice\",\"visibility\":\"public\",\"kind\":\"fact\",\"text\":\"The harbor closes today.\"},"
        "{\"ref\":\"background\",\"visibility\":\"narrator\",\"kind\":\"fact\",\"text\":\"The storm turns west.\"}]"));
    put(input,"physical",cJSON_Parse("[{\"ref\":\"hall-layout\",\"room\":\"hall\",\"min\":[0,0,0],\"max\":[8,6,4],"
        "\"resolve\":true,\"setup\":[{\"neutrino_tool\":\"scene_place\",\"name\":\"Desk\",\"kind\":\"object\",\"min\":[1,2,0],\"max\":[3,3,1]},"
        "{\"neutrino_tool\":\"scene_body\",\"name\":\"Desk\",\"mass_kg\":\"EBTI\"}]}]"));
    Json *visitor=cJSON_Parse("{\"ref\":\"visitor\",\"type\":\"npc\",\"parent\":\"hall\",\"name\":\"Mara\",\"description\":\"Visitor.\"}");
    Json *badge=cJSON_Parse("{\"ref\":\"badge\",\"type\":\"object\",\"parent\":\"hall\",\"name\":\"Badge\",\"description\":\"A brass badge.\","
        "\"carriedBy\":\"lee\",\"worn\":true}");
    if (!cJSON_AddItemToArray(entities,visitor) || !cJSON_AddItemToArray(entities,badge)) abort();
    Json *private_draft=wir_compile(input,&error);
    Json *private_story=cJSON_Parse("{\"head\":1,\"simUncertainty\":\"nominal\",\"nodes\":[{\"id\":1,\"parent\":0}]}");
    Json *private_events=world_bootstrap_events(private_story,1,private_draft,&error);
    if (!private_draft || cJSON_GetArraySize(private_events)!=15 ||
        cJSON_GetArraySize(at(private_draft,"characters"))!=1 || cJSON_GetArraySize(at(private_draft,"npcs"))!=1) {
        fprintf(stderr,"Private knowledge and physical initialization fixture: %s\n",str(&error));
        ++failures;
    }
    else {
        world_append_events(private_story,1,private_events);
        Text state={0};
        world_inspect(private_story,1,nullptr,&state);
        if (!strstr(str(&state),"Item: Badge · Worn by Lee") || !strstr(str(&state),"Character: Mara in Hall")) ++failures;
        release(&state);
        Json *physical=simulation_state(private_story,1), *previous=simulation_state(private_story,0);
        const Json *settings=at(physical,"physics");
        if (strcmp(js(settings,"active3d"),"Hall") ||
            cJSON_GetArraySize(at(cJSON_GetArrayItem(at(settings,"rooms3d"),0),"objects"))!=1 ||
            cJSON_GetArraySize(at(physical,"resolvedParameters"))!=1 ||
            at(at(previous,"physics"),"rooms3d")) ++failures;
        cJSON_Delete(physical); cJSON_Delete(previous);
        Json *accepted=world_wir(private_story,1);
        world_wir_detail(private_story,1,accepted,"nwc-1");
        if (number(wir_find(accepted,"entities","nwc-1"),"detailLevel")!=4) ++failures;
        cJSON_Delete(accepted);
        Text narrator={0};
        world_context(private_story,1,&narrator);
        if (strstr(str(&narrator),"sealed ledger") || !strstr(str(&narrator),"harbor closes") ||
            !strstr(str(&narrator),"storm turns west")) ++failures;
        release(&narrator);
        for (int i=0;i<3;++i) {
            Preview perspective={.story=private_story,.parent=i==2 ? 0 : 1};
            append(&perspective.speaker,i==1 ? "Mara" : "Lee");
            Json *messages=cJSON_CreateArray();
            world_character_messages(&perspective,messages);
            const char *content=js(messages->child,"content");
            const bool seen=strstr(content,"sealed ledger")!=nullptr;
            const bool public_notice=strstr(content,"harbor closes")!=nullptr;
            if (seen!=(i==0) || public_notice!=(i<2) || strstr(content,"storm turns west")) ++failures;
            cJSON_Delete(messages); release(&perspective.speaker);
        }
    }
    cJSON_Delete(private_events); cJSON_Delete(private_story); cJSON_Delete(private_draft);
    cJSON_DeleteItemFromObjectCaseSensitive(badge,"carriedBy");
    cJSON_DeleteItemFromObjectCaseSensitive(badge,"worn");
    Json *desk=cJSON_GetArrayItem(entities,0);
    put(desk,"placement",cJSON_Parse("{\"target\":\"badge\",\"relation\":\"beside\"}"));
    put(badge,"placement",cJSON_Parse("{\"target\":\"desk\",\"relation\":\"on\"}"));
    if (!rejected(input)) ++failures;
    cJSON_DeleteItemFromObjectCaseSensitive(desk,"placement");
    cJSON_Delete(cJSON_DetachItemViaPointer(entities,badge));
    cJSON_Delete(cJSON_DetachItemViaPointer(entities,visitor));
    cJSON_DeleteItemFromObjectCaseSensitive(input,"knowledge");
    cJSON_DeleteItemFromObjectCaseSensitive(input,"physical");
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
    puts("entities,compile_ms,validate_ms,index_lookup_us,linear_lookup_us,description_edit_ms,catalog_ms,text_index_ms,warm_query_us");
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
        put(draft,"wir",input);
        input=nullptr;
        const clock_t edit=clock();
        if (!wir_update_description(draft,key,"An updated room.",&error)) abort();
        const clock_t edited=clock();
        WirCatalog *catalog=wir_catalog_open(at(draft,"wir"));
        const clock_t catalogued=clock();
        Text query={0}, results={0};
        format(&query,"find room %d",n-1);
        wir_catalog_query(catalog,str(&query),0,&results);
        const clock_t text_indexed=clock();
        if (!strstr(str(&results),key)) abort();
        for (int i=0;i<1000;++i) {
            clear(&results);
            wir_catalog_query(catalog,str(&query),0,&results);
        }
        const clock_t searched=clock();
        printf("%d,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f,%.3f\n",n,1000.0*(compiled-start)/CLOCKS_PER_SEC,
               1000.0*(validated-compiled)/CLOCKS_PER_SEC,10.0*(indexed-lookup)/CLOCKS_PER_SEC,
               10000.0*(linear-indexed)/CLOCKS_PER_SEC,1000.0*(edited-edit)/CLOCKS_PER_SEC,
               1000.0*(catalogued-edited)/CLOCKS_PER_SEC,1000.0*(text_indexed-catalogued)/CLOCKS_PER_SEC,
               1000.0*(searched-text_indexed)/CLOCKS_PER_SEC);
        release(&query); release(&results); wir_catalog_close(catalog);
        world_index_close(&keys); cJSON_Delete(staged); cJSON_Delete(story);
        cJSON_Delete(draft); cJSON_Delete(input); release(&error);
    }
    return 0;
}
