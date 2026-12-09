#pragma once

#include "neutrino.h"
#include <limits.h>

typedef struct {
    const char *key, *other;
    const Json *value;
} WorldIndexEntry;

typedef struct {
    WorldIndexEntry *entries;
    size_t mask;
} WorldIndex;
typedef struct WirCatalog WirCatalog;

enum { WIR_SOURCE_BYTES = 256*1024, WIR_SOURCE_TOTAL = 4*1024*1024, WIR_SOURCE_COUNT = 128 };

bool world_index_open(WorldIndex *index, size_t count);
const Json *world_index_find(const WorldIndex *index, const char *key, const char *other);
bool world_index_add(WorldIndex *index, const char *key, const char *other, const Json *value);
bool world_index_set(WorldIndex *index, const char *key, const char *other, const Json *value);
void world_index_close(WorldIndex *index);
Json *wir_compile(const Json *input, Text *error);
Json *wir_find(const Json *input, const char *group, const char *ref);
bool wir_locked(const Json *entry, const char *field);
bool wir_edit(Json *input, const Json *operation, Text *error);
bool wir_update_description(Json *compiled, const char *ref, const char *description, Text *error);
void wir_draft_references(const Json *input, const Json *entity, Text *out);
const Json *wir_replacement_target(const Json *input, const char *ref, const char *replacement, Text *error);
Json *wir_replacement_edit(const Json *input, const char *ref, const char *replacement,
                           const Json *entry, Text *error);
bool wir_child_type(const char *parent, const char *child);
typedef enum { WIR_LEGACY, WIR_COUNTRIES, WIR_WILDERNESS, WIR_COLONIES, WIR_FACILITIES,
               WIR_AQUATIC, WIR_UNDERGROUND, WIR_VESSELS, WIR_AERIAL, WIR_VIRTUAL,
               WIR_GENERIC, WIR_TIERS, WIR_HIERARCHIES } WirHierarchy;
enum { WIR_PLACE_WORLD, WIR_PLACE_MACRO, WIR_PLACE_AREA, WIR_PLACE_REGION, WIR_PLACE_CENTER,
       WIR_PLACE_DISTRICT, WIR_PLACE_QUARTER, WIR_PLACE_ROUTE, WIR_PLACE_BUILDING, WIR_PLACE_LEVEL,
       WIR_PLACE_SECTION, WIR_PLACE_ROOM };
enum { WIR_DEFAULT_TIERS=4 };
#define WIR_TIER_LIMIT (INT_MAX-1)
#define WIR_DEPTH_X_TYPE "tier-x"
enum { WIR_DEFAULT_TIER_MAX=10, WIR_TIER_NAME_SIZE=16 };
int wir_tier_number(const char *type);
void wir_tier_name(char out[WIR_TIER_NAME_SIZE], int tier);
const char *wir_display_type(const char *type);
const Json *wir_catalog_room(const WirCatalog *catalog, const char *name);
int wir_place_level(const char *type);
bool wir_place_leaf(const char *type);
typedef enum { WIR_BRANCH_STANDARD, WIR_BRANCH_ALLEYS, WIR_BRANCH_RURAL, WIR_BRANCH_TOWN,
    WIR_BRANCH_MARKETS, WIR_BRANCH_WATERFRONT, WIR_BRANCH_HIGHLANDS, WIR_BRANCH_WETLANDS,
    WIR_BRANCH_CAVERNS, WIR_BRANCH_SHIPBOARD, WIR_BRANCH_ORBITAL, WIR_BRANCH_CAMPUS,
    WIR_BRANCH_NETWORK, WIR_BRANCH_REEFS, WIR_BRANCH_SKYPORTS, WIR_BRANCH_COUNT } WirBranch;
bool wir_branch_parse(const char *name, WirBranch *branch);
void wir_branch_names(Text *out);
WirBranch wir_choose_branch(const Json *scope, WirHierarchy hierarchy, const char *premise);
const char *wir_branch_next(WirBranch branch, const char *parent);
void wir_branch_context(WirHierarchy hierarchy, Text *out);
bool wir_branch_leaf(const char *type);
void wir_branch_children(const char *parent, Text *out);
const char *wir_hierarchy_name(WirHierarchy hierarchy);
const char *wir_hierarchy_type(WirHierarchy hierarchy, int level);
WirHierarchy wir_hierarchy_for_type(const char *type);
WirHierarchy wir_choose_hierarchy(const WirCatalog *catalog, const Json *scope, WirHierarchy preference);
bool wir_runtime_name(const char *text);
bool wir_generation_property_schema(const char *type, Text *schema);
bool wir_generation_properties_valid(const char *type, const Json *properties);
const char *wir_generation_reference_type(const char *type, size_t index);
bool wir_append_generated_children(Json *draft, const Json *edits, const WirCatalog *draft_index,
                                   const WirCatalog *accepted, int room_target, int party_target, Text *error);
size_t wir_source_chunk(const char *data);
Json *wir_source_file_edit(const char *ref, const char *name, const char *data, Text *error);
Json *wir_source_directory_edit(const Json *document, const char *path, unsigned depth, Text *error);
Json *wir_source_plan_edit(const Json *document, const Json *proposal, Text *error);
Json *wir_scoped_source_plan(const Json *document, const Json *proposal, const char *scope,
                             const Json *approved, int task, Text *error);
Json *wir_source_review_edit(const Json *document, const Json *proposal, const Json *approved, Text *error);
Json *wir_task_plan(const Json *document, const Json *proposal, Text *error);
bool wir_task_scope(const char *parent, const char *type, int count);
const char *wir_setup_task_group(const char *type);
const char *wir_knowledge_task_visibility(const char *type);
const char *wir_setup_task_schema(const char *type);
Json *wir_setup_task_value(const Json *document, const char *type, const char *parent,
                           const char *ref, const Json *entry);
enum {
    WIR_PLAN_LAYOUT=1, WIR_PLAN_KNOWLEDGE=2, WIR_PLAN_OBJECTIVES=4, WIR_PLAN_ECONOMY=8,
    WIR_PLAN_ENVIRONMENT=16, WIR_PLAN_ORGANIZATIONS=32, WIR_PLAN_HISTORY=64, WIR_PLAN_RELATIONSHIPS=128,
    WIR_PLAN_MATERIALS=256, WIR_PLAN_DISTRICTS=512,
    WIR_PLAN_PUBLIC_KNOWLEDGE=1024, WIR_PLAN_NARRATOR_KNOWLEDGE=2048,
    WIR_PLAN_INVENTORY=4096, WIR_PLAN_PLACEMENT=8192,
    WIR_PLAN_SETUP=WIR_PLAN_LAYOUT|WIR_PLAN_KNOWLEDGE,
    WIR_PLAN_ALL=WIR_PLAN_SETUP|WIR_PLAN_OBJECTIVES|WIR_PLAN_ECONOMY|WIR_PLAN_ENVIRONMENT|
        WIR_PLAN_ORGANIZATIONS|WIR_PLAN_HISTORY|WIR_PLAN_RELATIONSHIPS|WIR_PLAN_MATERIALS|WIR_PLAN_DISTRICTS|
        WIR_PLAN_PUBLIC_KNOWLEDGE|WIR_PLAN_NARRATOR_KNOWLEDGE|WIR_PLAN_INVENTORY|WIR_PLAN_PLACEMENT
};
typedef struct {
    int rooms, party, currency, stock, market, price, relationship, material, furnishing;
    int inventory, placement;
    bool connects_city;
} WirPlanIds;
typedef struct {
    int districts, buildings, floors, rooms, characters, npcs;
} WirCityScale;
bool wir_plan_modules(const char *names, unsigned *modules);
void wir_plan_module_names(unsigned modules, Text *out);
Json *wir_top_down_plan(const Json *root, int regions, int rooms, int characters, unsigned modules,
                        WirPlanIds *ids, Text *error);
Json *wir_profile_plan(const Json *root, WirHierarchy hierarchy, int regions, int rooms, int characters,
                       unsigned modules, WirPlanIds *ids, Text *error);
Json *wir_tier_plan(const Json *root, int depth, int areas, int rooms, int characters,
                   unsigned modules, WirPlanIds *ids, Text *error);
Json *wir_tier_plan_choices(const Json *root, int maximum, int areas, int rooms, int characters,
                           unsigned modules, const Json *choices, WirPlanIds *ids, Text *error);
Json *wir_branched_plan(const Json *root, WirHierarchy hierarchy, WirBranch branch, int regions, int rooms,
                        int characters, unsigned modules, WirPlanIds *ids, Text *error);
Json *wir_economy_plan(const Json *room, WirPlanIds *ids, Text *error);
int wir_city_room_count(WirCityScale scale);
Json *wir_city_plan(const Json *settlement, WirCityScale scale, unsigned modules,
                   WirPlanIds *ids, Text *error);
bool wir_task_dependencies_done(const Json *tasks, const Json *task);
void wir_inspect(const Json *input, const char *query, Text *out);
void wir_inspect_page(const Json *input, const char *query, size_t offset, Text *out);
WirCatalog *wir_catalog_open(const Json *document);
void wir_catalog_close(WirCatalog *catalog);
const Json *wir_catalog_entity(const WirCatalog *catalog, const char *ref);
const Json *wir_catalog_child(const WirCatalog *catalog, const char *parent, size_t index);
const Json *wir_catalog_type(const WirCatalog *catalog, const char *type, size_t index);
const Json *wir_catalog_neighbor(const WirCatalog *catalog, const char *room, size_t index);
bool wir_catalog_has_name(const WirCatalog *catalog, const char *name, const char *type);
void wir_catalog_query(WirCatalog *catalog, const char *query, size_t offset, Text *out);
void wir_render_entry(const Json *document, const Json *entry, const Json *parent, bool details, Text *out);
