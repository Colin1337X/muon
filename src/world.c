#include "app.h"
#include "world_compile.h"

#include <ctype.h>
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static bool equal_name(const char *a, const char *b)
{
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { a++; b++; }
    return !*a && !*b;
}

static Json *named(const Json *items, const char *name)
{
    if (!*name) return NULL;
    Json *item;
    cJSON_ArrayForEach(item, items)
        if (equal_name(js(item, "name"), name)) return item;
    return NULL;
}

static Json *array(Json *object, const char *key)
{
    Json *value = at(object, key);
    if (!cJSON_IsArray(value)) put(object, key, value = cJSON_CreateArray());
    return value;
}

static Json *world_object(Json *story)
{
    Json *world = at(story, "world");
    if (!cJSON_IsObject(world)) put(story, "world", world = cJSON_CreateObject());
    return world;
}

static const char *default_room(const Json *story)
{
    return js(cJSON_GetArrayItem(at(at(story, "world"), "rooms"), 0), "name");
}

static bool *path_ids(const Json *story, int head, int *count)
{
    const Json *nodes = at(story, "nodes");
    *count = cJSON_GetArraySize(nodes);
    bool *visible = calloc((size_t)*count + 1, sizeof(*visible));
    int *parents = calloc((size_t)*count + 1, sizeof(*parents));
    if (!visible || !parents) { free(visible); free(parents); return nullptr; }
    int index = 1;
    Json *node;
    cJSON_ArrayForEach(node, nodes) {
        int parent = number(node, "parent");
        parents[index] = parent >= 0 && parent < index ? parent : 0;
        index++;
    }
    visible[0] = true;
    for (int id = head; id >= 1 && id <= *count; id = parents[id]) visible[id] = true;
    free(parents);
    return visible;
}

static bool link_matches(const Json *link, const char *a, const char *b);

static const char *actor_room(const Json *state, const char *actor)
{
    const char *room = *actor ? js(named(at(state,"party"),actor),"room") : js(state,"default_room");
    return *room ? room : js(cJSON_GetArrayItem(at(state,"rooms"),0),"name");
}

static const char *resolve_actor(const Json *state, const Json *args)
{
    if (!at(args,"actor")) return js(state,"active");
    if (!cJSON_IsString(at(args,"actor"))) return nullptr;
    const char *actor = js(args,"actor");
    if (!strcmp(actor,"@default")) return "";
    const Json *member = named(at(state,"party"),actor);
    return member ? js(member,"name") : nullptr;
}

static bool held_by(const Json *item, const char *actor)
{
    return cJSON_IsTrue(at(item,"carried")) && equal_name(js(item,"owner"),actor);
}

static bool item_near(const Json *item, const char *room)
{
    return item && *room && !cJSON_IsTrue(at(item,"carried")) && equal_name(js(item,"room"),room);
}

static void rename_field(Json *record, const char *field, const char *old, const char *name)
{
    if (equal_name(js(record,field),old)) set(record,field,name);
}

static const char *runtime_bucket(const char *kind)
{
    if (!strcmp(kind,"room")) return "rooms";
    if (!strcmp(kind,"character")) return "party";
    if (!strcmp(kind,"npc")) return "npc";
    if (!strcmp(kind,"object")) return "item";
    return nullptr;
}

static bool room_placement(const Json *entry, const char *location)
{
    if (at(entry,"targetIsRoom")) return cJSON_IsTrue(at(entry,"targetIsRoom"));
    return !*js(entry,"nwcTarget") && !strcmp(js(entry,"relation"),"in") &&
        equal_name(js(entry,"target"),js(entry,location));
}

static bool replay_field(Json *record, const char *field, const char *old, const char *name)
{
    return !equal_name(js(record,field),old) || json_store(record,field,cJSON_CreateString(name));
}

static bool replay_rename(Json *state, const Json *event)
{
    const char *kind=js(event,"kind"), *bucket=runtime_bucket(kind);
    const char *old=js(event,"previousName"), *name=js(event,"name");
    if (!bucket || !*old || !wir_runtime_name(name)) return true;
    Json *items=at(state,bucket), *entry=named(items,old), *other=named(items,name);
    if (!entry || (other && other!=entry)) return true;
    const bool actor=!strcmp(kind,"character") || !strcmp(kind,"npc");
    if (!json_store(entry,"name",cJSON_CreateString(name))) return false;
    if (!strcmp(kind,"room")) {
        if (!replay_field(state,"default_room",old,name)) return false;
        cJSON_ArrayForEach(entry,at(state,"links")) {
            if (!replay_field(entry,"from",old,name) || !replay_field(entry,"to",old,name)) return false;
        }
        cJSON_ArrayForEach(entry,at(state,"item"))
            if (room_placement(entry,"room") && !replay_field(entry,"target",old,name)) return false;
        static const char *const subjects[]={"party","npc","item"};
        for (size_t i=0;i<sizeof subjects/sizeof *subjects;++i)
            cJSON_ArrayForEach(entry,at(state,subjects[i]))
                if (!replay_field(entry,"room",old,name)) return false;
    } else if (actor) {
        if (!strcmp(kind,"character") && !replay_field(state,"active",old,name)) return false;
        cJSON_ArrayForEach(entry,at(state,"item")) if (!replay_field(entry,"owner",old,name)) return false;
    } else {
        cJSON_ArrayForEach(entry,items)
            if (!room_placement(entry,"room") && !replay_field(entry,"target",old,name)) return false;
    }
    return true;
}

static bool replay(Json *state, const Json *event)
{
    const char *type = js(event, "type"), *name = js(event, "name");
    const char *actor = js(event,"actor");
    if (!strcmp(type,"entity_rename")) return replay_rename(state,event);
    else if (!strcmp(type,"character")) {
        Json *party = at(state,"party");
        if (!named(party,name)) return json_push(party,cJSON_Duplicate(event,true));
    } else if (!strcmp(type,"character_switch")) return json_store(state,"active",cJSON_CreateString(name));
    else if (!strcmp(type, "move")) {
        Json *member = named(at(state,"party"),actor);
        if (member) return json_store(member,"room",cJSON_CreateString(name));
        if (!*actor) return json_store(state,"default_room",cJSON_CreateString(name));
    }
    else if (!strcmp(type,"weather")) return json_store(state,"weather",cJSON_CreateString(js(event,"text")));
    else if (!strcmp(type, "room")) {
        Json *rooms = at(state, "rooms"), *room = named(rooms, name);
        if (!room) {
            room = cJSON_CreateObject();
            if (!json_push(rooms,room) || !cJSON_AddStringToObject(room,"name",name)) return false;
        }
        const char *kind=js(event,"wirType");
        return (!wir_place_leaf(kind) || json_store(room,"wirType",cJSON_CreateString(kind))) &&
            json_store(room,"text",cJSON_CreateString(js(event,"text"))) &&
            (*js(state,"default_room") || json_store(state,"default_room",cJSON_CreateString(name)));
    } else if (!strcmp(type, "roomdelete")) {
        Json *rooms = at(state, "rooms"), *room = named(rooms, name);
        if (room) cJSON_Delete(cJSON_DetachItemViaPointer(rooms, room));
    } else if (!strcmp(type, "link") || !strcmp(type, "unlink")) {
        Json *links = at(state, "links"), *link;
        const char *to = js(event, "room");
        cJSON_ArrayForEach(link, links)
            if (link_matches(link, name, to)) break;
        if (link && !strcmp(type, "unlink"))
            cJSON_Delete(cJSON_DetachItemViaPointer(links, link));
        if (!link && !strcmp(type, "link")) {
            link = cJSON_CreateObject();
            return json_push(links,link) && cJSON_AddStringToObject(link,"from",name) &&
                cJSON_AddStringToObject(link,"to",to) &&
                (!*js(event,"exploration") || cJSON_AddStringToObject(link,"exploration",js(event,"exploration")));
        }
    } else if (!strcmp(type, "itemdelete") || !strcmp(type, "npcdelete")) {
        Json *items = at(state, *type == 'i' ? "item" : "npc"), *item = named(items, name);
        if (item) cJSON_Delete(cJSON_DetachItemViaPointer(items, item));
    } else if (!strcmp(type, "npcplace") || !strcmp(type, "itemplace")) {
        Json *items = at(state, *type == 'i' ? "item" : "npc"), *item = named(items, name);
        if (!item) {
            item = cJSON_CreateObject();
            if (!json_push(items,item) || !cJSON_AddStringToObject(item,"name",name)) return false;
        }
        return (!*js(event,"text") || json_store(item,"text",cJSON_CreateString(js(event,"text")))) &&
            json_store(item,"room",cJSON_CreateString(js(event,"room"))) &&
            (*type!='i' || (json_store(item,"carried",cJSON_CreateFalse()) &&
             json_store(item,"worn",cJSON_CreateFalse()) && json_store(item,"owner",cJSON_CreateString(""))));
    }
    else if (!strcmp(type, "item") || !strcmp(type, "npc")) {
        Json *bucket = at(state, type);
        if (*name && !named(bucket,name)) return json_push(bucket,cJSON_Duplicate(event,true));
    } else if (!strcmp(type,"placement")) {
        Json *item = named(at(state,"item"),name);
        if (item) {
            cJSON_DeleteItemFromObjectCaseSensitive(item,"nwcTarget");
            return json_store(item,"room",cJSON_CreateString(js(event,"room"))) &&
                json_store(item,"relation",cJSON_CreateString(js(event,"relation"))) &&
                json_store(item,"target",cJSON_CreateString(js(event,"text"))) &&
                json_store(item,"targetIsRoom",cJSON_CreateBool(at(event,"targetIsRoom") ?
                cJSON_IsTrue(at(event,"targetIsRoom")) : !strcmp(js(event,"relation"),"in") &&
                equal_name(js(event,"text"),js(event,"room")))) &&
                json_store(item,"owner",cJSON_CreateString("")) &&
                json_store(item,"carried",cJSON_CreateFalse()) && json_store(item,"worn",cJSON_CreateFalse());
        }
    } else if (!strcmp(type, "take") || !strcmp(type, "drop")) {
        Json *item = named(at(state, "item"), name);
        if (item) {
            cJSON_DeleteItemFromObjectCaseSensitive(item,"relation");
            cJSON_DeleteItemFromObjectCaseSensitive(item,"target");
            const bool taking=!strcmp(type,"take");
            return json_store(item,"carried",cJSON_CreateBool(taking)) &&
                json_store(item,"owner",cJSON_CreateString(taking ? actor : "")) &&
                (taking || (json_store(item,"worn",cJSON_CreateFalse()) &&
                 json_store(item,"room",cJSON_CreateString(js(event,"room")))));
        }
    } else if (!strcmp(type, "wear") || !strcmp(type, "remove")) {
        Json *item = named(at(state, "item"), name);
        if (cJSON_IsTrue(at(item,"carried"))) return json_store(item,"worn",cJSON_CreateBool(!strcmp(type,"wear")));
    } else if (!strcmp(type, "itemedit")) {
        Json *item = named(at(state, "item"), name);
        if (item) return json_store(item,"text",cJSON_CreateString(js(event,"text")));
    } else if (!strcmp(type,"give")) {
        Json *item = named(at(state,"item"),name);
        if (item) return json_store(item,"owner",cJSON_CreateString(js(event,"text"))) &&
            json_store(item,"worn",cJSON_CreateFalse());
    }
    return true;
}
static const char *item_state(const Json *item, const char *nearby)
{
    return cJSON_IsTrue(at(item, "worn")) ? "Worn" : cJSON_IsTrue(at(item, "carried")) ? "Carried" : nearby;
}
static Json *world_state(const Json *story, int head);
static void describe_world(const Json *state, Text *out);
static void describe_dimension(const Json *story, int head, const Json *state, Text *out);
static void inventory_panel(App *a, const char *filter)
{
    bool held = !strcmp(filter, "held"), worn = !strcmp(filter, "worn"), nearby = !strcmp(filter, "nearby");
    if (*filter && !held && !worn && !nearby) {
        app_status(a, "Use /inventory [held|worn|nearby].");
        return;
    }
    Json *state = world_state(a->story, number(a->story, "head"));
    const char *room = js(state, "room");
    app_info(a, "Inventory");
    format(&a->info, "%s · %s\n\n", *room ? room : "No current room", *filter ? filter : "All available items");
    int shown = 0;
    Json *item;
    cJSON_ArrayForEach(item, at(state, "item")) {
        bool being_carried = held_by(item,js(state,"active"));
        bool being_worn = being_carried && cJSON_IsTrue(at(item, "worn"));
        bool within_reach = item_near(item,room);
        if (!(held ? being_carried && !being_worn : worn ? being_worn :
              nearby ? within_reach : being_carried || within_reach)) continue;
        format(&a->info, "%s · %s\n%s\n\n", item_state(item, "Nearby"), js(item, "name"), js(item, "text"));
        shown++;
    }
    if (!shown) append(&a->info, "No items in this view.\n\n");
    append(&a->info, "/inspect ITEM   /take ITEM   /wear ITEM   /remove ITEM   /drop ITEM");
    cJSON_Delete(state);
}

static Json *world_state(const Json *story, int head)
{
    Json *state = cJSON_CreateObject();
    bool *visible=nullptr;
    const Json *world = at(story,"world"), *rooms = at(world,"rooms"), *links = at(world,"links");
    if (!json_store(state,"rooms",cJSON_IsArray(rooms) ? cJSON_Duplicate(rooms,true) : cJSON_CreateArray()) ||
        !json_store(state,"links",cJSON_IsArray(links) ? cJSON_Duplicate(links,true) : cJSON_CreateArray()) ||
        !cJSON_AddArrayToObject(state,"item") || !cJSON_AddArrayToObject(state,"npc") ||
        !cJSON_AddArrayToObject(state,"party") || !cJSON_AddArrayToObject(state,"events") ||
        !cJSON_AddStringToObject(state,"default_room",default_room(story))) goto failed;
    Json *events = at(at(story, "world"), "events");
    if (events && events->child) {
        int count = 0;
        visible=path_ids(story,head,&count);
        if (!visible) goto failed;
        Json *event;
        int ordinal = 0;
        cJSON_ArrayForEach(event, events) {
            ++ordinal;
            int anchor = number(event, "at");
            if (anchor < 0 || anchor > count || !visible[anchor]) continue;
            if (!replay(state,event)) goto failed;
            if (!strcmp(js(event,"type"),"character")) {
                Json *member = named(at(state,"party"),js(event,"name"));
                if (member && !number(member,"id") && !json_store(member,"id",cJSON_CreateNumber(ordinal))) goto failed;
            }
            const char *type=js(event,"type");
            if (!strcmp(type,"character") || !strcmp(type,"npc") || !strcmp(type,"npcplace")) {
                Json *member=named(at(state,!strcmp(type,"character") ? "party" : "npc"),js(event,"name"));
                if (member && !*js(member,"entityRef")) {
                    char ref[32];
                    snprintf(ref,sizeof ref,"nwc-%d",ordinal);
                    if (!json_store(member,"entityRef",cJSON_CreateString(*js(event,"nwcId") ? js(event,"nwcId") : ref)))
                        goto failed;
                }
            }
            if (!cJSON_AddItemReferenceToArray(at(state,"events"),event)) goto failed;
        }
    }
    if (!cJSON_AddStringToObject(state,"room",actor_room(state,js(state,"active")))) goto failed;
    free(visible);
    return state;
failed:
    free(visible);
    cJSON_Delete(state);
    return nullptr;
}

Json *world_occupied_rooms(const Json *story, int head)
{
    Json *state=world_state(story,head), *rooms=cJSON_CreateObject();
    if (!state || !rooms) goto failed;
    const char *active=js(state,"room");
    if (*active && named(at(state,"rooms"),active) && !cJSON_AddTrueToObject(rooms,active)) goto failed;
    const Json *member;
    cJSON_ArrayForEach(member,at(state,"party")) {
        const char *name=actor_room(state,js(member,"name"));
        const Json *room=named(at(state,"rooms"),name);
        const char *canonical=js(room,"name");
        if (room && !at(rooms,canonical) && !cJSON_AddTrueToObject(rooms,canonical)) goto failed;
    }
    cJSON_Delete(state);
    return rooms;
failed:
    cJSON_Delete(state);
    cJSON_Delete(rooms);
    return nullptr;
}

Json *world_party(const Json *story, int head)
{
    Json *state = world_state(story,head);
    Json *party = at(state,"party"), *member;
    const char *fallback=js(cJSON_GetArrayItem(at(state,"rooms"),0),"name");
    cJSON_ArrayForEach(member,party) {
        const char *name = js(member,"name");
        if (!*js(member,"room")) set(member,"room",fallback);
        put(member,"perspective",cJSON_CreateBool(equal_name(name,js(state,"active"))));
    }
    cJSON_DetachItemFromObjectCaseSensitive(state,"party");
    cJSON_Delete(state);
    return party;
}

void world_actor_context(const Json *story, int head, const char *name, Text *out)
{
    Json *state = world_state(story,head);
    const Json *member = named(at(state,"party"),name);
    if (member) {
        Text room = {0};
        append(&room,actor_room(state,name));
        set(state,"active",name);
        set(state,"room",str(&room));
        describe_dimension(story,head,state,out);
        describe_world(state,out);
        release(&room);
    }
    cJSON_Delete(state);
}

static bool link_matches(const Json *link, const char *a, const char *b)
{
    const char *from = js(link, "from"), *to = js(link, "to");
    return (equal_name(from, a) && equal_name(to, b)) || (equal_name(from, b) && equal_name(to, a));
}

static bool linked(const Json *world, const char *a, const char *b)
{
    Json *link;
    cJSON_ArrayForEach(link, at(world, "links")) if (link_matches(link, a, b)) return true;
    return false;
}

static bool valid_name(const char *text)
{
    return wir_runtime_name(text);
}

static char *trim(char *text)
{
    while (isspace((unsigned char)*text)) text++;
    char *end = text + strlen(text);
    while (end > text && isspace((unsigned char)end[-1])) *--end = 0;
    return text;
}

static void describe_world(const Json *state, Text *out)
{
    const char *room = js(state, "room");
    const char *active = js(state,"active");
    const Json *member = named(at(state,"party"),active);
    if (member) format(out,"Active character: %s — %s\n",js(member,"name"),js(member,"text"));
    if (!*room) return;
    Json *r = named(at(state, "rooms"), room);
    const char *kind=js(r,"wirType");
    if (!*kind) kind="room";
    format(out,"%c",toupper((unsigned char)*kind));
    for (const char *c=kind+1;*c;++c) format(out,"%c",*c=='-' ? ' ' : *c);
    format(out, ": %s\n%s\n", room, js(r, "text"));
    if (*js(state, "weather")) format(out, "Weather: %s\n", js(state, "weather"));
    Json *link, *item;
    int count = 0;
    cJSON_ArrayForEach(link, at(state, "links")) {
        if (out->len > 10000) break;
        const char *from = js(link, "from"), *to = js(link, "to");
        if (equal_name(from, room) || equal_name(to, room))
            format(out, "%s%s", count++ ? ", " : "Exits: ", equal_name(from, room) ? to : from);
    }
    if (count) append(out, "\n");
    cJSON_ArrayForEach(item, at(state, "item")) {
        if (out->len > 12000) break;
        if (held_by(item,active) || item_near(item,room)) {
            format(out,"%s: %s — %s",item_state(item,"Nearby"),js(item,"name"),js(item,"text"));
            if (*js(item,"relation")) format(out," · %s %s",js(item,"relation"),js(item,"target"));
            append(out,"\n");
        }
    }
    cJSON_ArrayForEach(item, at(state, "npc")) {
        if (out->len > 14000) break;
        if (equal_name(js(item, "room"), room))
            format(out, "Present character: %s — %s\n", js(item, "name"), js(item, "text"));
    }
    cJSON_ArrayForEach(item,at(state,"party")) {
        if (out->len > 14000) break;
        const char *name = js(item,"name");
        if (!equal_name(name,active) && equal_name(actor_room(state,name),room))
            format(out,"Present party member: %s — %s\n",name,js(item,"text"));
    }
    if (out->len > 10000) append(out,"Use world_inspect to see more saved state.\n");
}

void world_context(const Json *story, int head, Text *out)
{
    Json *state = world_state(story, head);
    describe_dimension(story,head,state,out);
    describe_world(state, out);
    const Json *events = at(state, "events");
    int skipped = cJSON_GetArraySize(events) - 10;
    Json *event;
    cJSON_ArrayForEach(event, events) {
        if (skipped-- > 0 || strcmp(js(event, "type"), "say") ||
            !equal_name(js(event, "room"), js(state, "room"))) continue;
        const char *actor = js(event,"actor");
        format(out,"%s said here: %s\n",*actor ? actor : "Player",js(event,"text"));
    }
    cJSON_Delete(state);
    const Json *knowledge=at(story,"characterKnowledge"), *grant;
    if (!knowledge || !knowledge->child) return;
    int count=0;
    bool *visible=nullptr;
    cJSON_ArrayForEach(grant,knowledge) {
        const char *scope=js(grant,"visibility");
        const bool narrator=!strcmp(scope,"narrator");
        if (!narrator && strcmp(scope,"public")) continue;
        if (!visible && !(visible=path_ids(story,head,&count))) break;
        const int anchor=number(grant,"anchor");
        if (anchor<0 || anchor>count || !visible[anchor]) continue;
        if (out->len+strlen(js(grant,"fact"))>22000) break;
        format(out,"%s (%s): %s\n",narrator ? "Narrator-only background to keep out of character dialogue" :
            "Public world knowledge",js(grant,"kind"),js(grant,"fact"));
    }
    free(visible);
}

const char *world_room(const Json *story, int head, Text *out)
{
    Json *state = world_state(story,head);
    append(out,js(state,"room"));
    cJSON_Delete(state);
    return str(out);
}
const char *world_character_room(const Json *story, int head, const char *name, Text *out)
{
    Json *state = world_state(story, head);
    append(out,named(at(state,"party"),name) ? actor_room(state,name) : js(named(at(state,"npc"),name),"room"));
    cJSON_Delete(state);
    return str(out);
}

Json *world_local_cast(const Json *story, int head)
{
    return world_cast_in_room(story,head,nullptr);
}

Json *world_cast_in_room(const Json *story, int head, const char *room)
{
    Json *state = world_state(story, head);
    if (room && !named(at(state,"rooms"),room)) {
        cJSON_Delete(state);
        return nullptr;
    }
    Json *cast = cJSON_CreateObject();
    const char *here = room ? room : js(state,"room");
    const char *const groups[] = {"npc", "party"};
    for (size_t group = 0; *here && group < sizeof groups / sizeof *groups; ++group) {
        const Json *member;
        cJSON_ArrayForEach(member, at(state, groups[group])) {
            const char *name = js(member, "name");
            const char *location = group ? actor_room(state, name) : js(member, "room");
            if (equal_name(location, here)) set(cast, name, name);
        }
    }
    cJSON_Delete(state);
    return cast;
}

void world_active_character(const Json *story, int head, Text *out)
{
    Json *state = world_state(story,head);
    append(out,js(state,"active"));
    cJSON_Delete(state);
}

bool world_item_available(const Json *story, const char *name)
{
    Json *state = world_state(story,number(story,"head"));
    const Json *item = named(at(state,"item"),name);
    const bool available = held_by(item,js(state,"active")) || item_near(item,js(state,"room"));
    cJSON_Delete(state);
    return available;
}

static bool natural_prefix(const char *line, const char *prefix)
{
    for (; *prefix; ++line, ++prefix)
        if (tolower((unsigned char)*line)!=*prefix) return false;
    return true;
}

static const Json *exploration_destination(const Json *state, const char *name)
{
    const Json *link;
    const char *room=js(state,"room");
    cJSON_ArrayForEach(link,at(state,"links"))
        if (equal_name(room,js(link,"from")) && equal_name(name,js(link,"exploration")))
            return named(at(state,"rooms"),js(link,"to"));
    return nullptr;
}

bool world_known_exit(const Json *story, const char *label, Text *destination)
{
    Json *state=world_state(story,number(story,"head"));
    const Json *room=exploration_destination(state,label);
    if (!room && linked(state,js(state,"room"),label)) room=named(at(state,"rooms"),label);
    const bool found=room!=nullptr;
    if (found) append(destination,js(room,"name"));
    cJSON_Delete(state);
    return found;
}

bool world_discovery_context(const Json *story, int head, Text *out)
{
    Json *state=world_state(story,head);
    const char *room=js(state,"room");
    if (!*room) { cJSON_Delete(state); return false; }
    describe_world(state,out);
    const Json *link;
    cJSON_ArrayForEach(link,at(state,"links")) {
        if (out->len>=16000) break;
        if (equal_name(room,js(link,"from")) && *js(link,"exploration"))
            format(out,"Known route %s leads to %s.\n",js(link,"exploration"),js(link,"to"));
    }
    int last_arrival=0;
    const Json *event;
    cJSON_ArrayForEach(event,at(state,"events")) {
        const char *type=js(event,"type");
        const int anchor=number(event,"at");
        if (anchor>last_arrival && (!strcmp(type,"character_switch") ||
            (!strcmp(type,"move") && equal_name(js(state,"active"),js(event,"actor")))))
            last_arrival=anchor;
    }
    Json *path=story_path_tail(story,head,10);
    const Json *first=path ? path->child : nullptr;
    int included=0;
    for (const Json *node=first ? first->prev : nullptr;node && included<3;) {
        /* A manual move can share the preceding reply's anchor. That reply belongs to the previous room. */
        if (number(node,"id")<=last_arrival) break;
        if (!strcmp(js(node,"role"),"assistant")) {
            Text location={0};
            world_room(story,number(node,"id"),&location);
            const bool local=equal_name(room,str(&location));
            release(&location);
            if (!local) break;
            const char *prose=js(node,"content");
            if (*prose) {
                format(out,"Recent narration here, newest first: %.1200s\n",prose);
                ++included;
            }
        }
        if (node==first) break;
        node=node->prev;
    }
    cJSON_Delete(path);
    cJSON_Delete(state);
    return true;
}

static const Json *natural_name(const Json *items, const char *start, size_t length)
{
    char name[96];
    if (!length || length>=sizeof name) return nullptr;
    memcpy(name,start,length);
    name[length]=0;
    char *word=trim(name);
    length=strlen(word);
    if (length>1 && *word=='"' && word[length-1]=='"') {
        word[length-1]=0;
        return named(items,word+1);
    }
    const Json *item=named(items,word);
    if (item) return item;
    return natural_prefix(word,"the ") ? named(items,word+4) : nullptr;
}

static bool natural_action(const Json *story, const char *line, Text *command, Json **placement_op)
{
    static const struct { const char *phrase, *verb, *bucket; } actions[]={
        {"put on ","wear","item"}, {"take off ","remove","item"},
        {"place ","place","item"}, {"put ","place","item"}, {"set ","place","item"},
        {"give ","give","item"}, {"hand ","give","item"},
        {"pick up ","take","item"}, {"take ","take","item"}, {"drop ","drop","item"},
        {"wear ","wear","item"}, {"remove ","remove","item"}, {"use ","use","item"},
        {"walk into ","go","rooms"}, {"walk to ","go","rooms"}, {"go into ","go","rooms"},
        {"go to ","go","rooms"}, {"enter ","go","rooms"}, {"go ","go","rooms"},
        {"explore ","go","rooms"},
        {"switch to ","switch","party"}, {"look at ","inspect",nullptr},
        {"examine ","inspect",nullptr}, {"inspect ","inspect",nullptr}
    };
    static const struct { const char *phrase, *relation; } relations[]={
        {"in","in"}, {"on","on"}, {"under","under"}, {"beside","beside"}, {"into","in"},
        {"onto","on"}, {"inside","in"}, {"next to","beside"}, {"to","to"}
    };
    if (!story) return false;
    if (natural_prefix(line,"i ")) line+=2;
    else if (natural_prefix(line,"please ")) line+=7;
    size_t index=0;
    while (index<sizeof actions/sizeof *actions && !natural_prefix(line,actions[index].phrase)) ++index;
    if (index==sizeof actions/sizeof *actions) return false;
    const char *start=line+strlen(actions[index].phrase), *verb=actions[index].verb;
    size_t len=strlen(start);
    if (!len || len>192 || strpbrk(start,"\r\n")) return false;
    while (len && isspace((unsigned char)start[len-1])) --len;
    if (len && (start[len-1]=='.' || start[len-1]=='!')) --len;
    Json *state=world_state(story,number(story,"head"));
    const Json *items=at(state,"item"), *rooms=at(state,"rooms");
    const bool placement=!strcmp(verb,"place"), giving=!strcmp(verb,"give");
    if (placement || giving) {
        const Json *item=nullptr, *target=nullptr;
        const char *relation=nullptr;
        bool quoted=false, ambiguous=false;
        for (size_t pos=0; pos<len && !ambiguous; ++pos) {
            if (start[pos]=='"') quoted=!quoted;
            if (quoted || start[pos]!=' ') continue;
            for (size_t r=0; r<sizeof relations/sizeof *relations; ++r) {
                if (giving != !strcmp(relations[r].relation,"to")) continue;
                const size_t end=pos+strlen(relations[r].phrase)+2;
                if (end>=len || start[end-1]!=' ' || !natural_prefix(start+pos+1,relations[r].phrase)) continue;
                const Json *from=natural_name(items,start,pos);
                const Json *to=natural_name(giving ? at(state,"party") : items,start+end,len-end);
                if (!to && placement && !strcmp(relations[r].relation,"in")) to=natural_name(rooms,start+end,len-end);
                if (!from || !to || (placement && (strchr(js(from,"name"),'"') || strchr(js(to,"name"),'"')))) continue;
                if (item && (item!=from || target!=to || strcmp(relation,relations[r].relation))) {
                    ambiguous=true;
                    break;
                }
                item=from;
                target=to;
                relation=relations[r].relation;
            }
        }
        if (item && !ambiguous) {
            if (placement_op && placement) {
                Json *op=cJSON_CreateObject();
                if (op && cJSON_AddStringToObject(op,"neutrino_tool","world") &&
                    cJSON_AddStringToObject(op,"action","place") && cJSON_AddStringToObject(op,"name",js(item,"name")) &&
                    cJSON_AddStringToObject(op,"relation",relation) && cJSON_AddStringToObject(op,"target",js(target,"name")))
                    *placement_op=op;
                else cJSON_Delete(op);
            } else if (command && placement)
                format(command,"/place \"%s\" %s \"%s\"",js(item,"name"),relation,js(target,"name"));
            else if (command) format(command,"/give %s | %s",js(item,"name"),js(target,"name"));
        }
    } else if (command) {
        const Json *entity=natural_name(actions[index].bucket ? at(state,actions[index].bucket) : items,start,len);
        if (!actions[index].bucket && !entity) entity=natural_name(rooms,start,len);
        if (!actions[index].bucket && !entity) entity=natural_name(at(state,"party"),start,len);
        if (!actions[index].bucket && !entity) entity=natural_name(at(state,"npc"),start,len);
        if (entity) format(command,"/%s %s",verb,js(entity,"name"));
    }
    cJSON_Delete(state);
    return placement_op ? *placement_op!=nullptr : command->len!=0;
}

bool world_natural_command(const Json *story, const char *line, Text *command)
{
    return natural_action(story,line,command,nullptr);
}

Json *world_natural_placement(const Json *story, const char *line)
{
    const char *action=line;
    if (natural_prefix(action,"i ")) action+=2;
    else if (natural_prefix(action,"please ")) action+=7;
    if (!natural_prefix(action,"put ") && !natural_prefix(action,"place ") && !natural_prefix(action,"set "))
        return nullptr;
    size_t length=strlen(line);
    while (length && isspace((unsigned char)line[length-1])) --length;
    if (length && line[length-1]=='?') return nullptr;
    bool quoted=false;
    char prefix[193];
    for (size_t i=0; i<length && i<sizeof prefix-1; ++i) {
        if (line[i]=='"') quoted=!quoted;
        if (quoted || line[i]!=' ' || !natural_prefix(line+i," and ") || !line[i+5]) continue;
        memcpy(prefix,line,i);
        prefix[i]=0;
        Json *placement=nullptr;
        if (natural_action(story,prefix,nullptr,&placement)) return placement;
    }
    return nullptr;
}

static Json *world_event(int head, const char *type, const char *name, const char *text,
                         const char *room, const char *actor)
{
    Json *event=cJSON_CreateObject();
    if (cJSON_AddNumberToObject(event,"at",head) && cJSON_AddStringToObject(event,"type",type) &&
        cJSON_AddStringToObject(event,"name",name) && cJSON_AddStringToObject(event,"text",text) &&
        cJSON_AddStringToObject(event,"room",room) && (!*actor || cJSON_AddStringToObject(event,"actor",actor)))
        return event;
    cJSON_Delete(event);
    return nullptr;
}

static Json *world_array(Json *owner, const char *key)
{
    Json *list=at(owner,key);
    if (cJSON_IsArray(list)) return list;
    list=cJSON_CreateArray();
    return json_store(owner,key,list) ? list : nullptr;
}

static bool save_event(Json *story, int head, const char *type, const char *name,
                       const char *text, const char *room, const char *actor)
{
    Json *world=at(story,"world");
    if (!cJSON_IsObject(world)) {
        world=cJSON_CreateObject();
        if (!json_store(story,"world",world)) return false;
    }
    Json *events=world_array(world,"events");
    Json *event=world_event(head,type,name,text,room,actor);
    const int count=cJSON_GetArraySize(events);
    if (!strcmp(type,"character") && (count==INT_MAX || !cJSON_AddNumberToObject(event,"id",count+1))) {
        cJSON_Delete(event); return false;
    }
    return json_push(events,event);
}

static Json *compiled_event(int head, const Json *entry, const char *type, const char *room)
{
    Json *event=world_event(head,type,js(entry,"name"),js(entry,"description"),room,"");
    if (*js(entry,"ref")) {
        if (!cJSON_AddStringToObject(event,"wirRef",js(entry,"ref")) ||
            !cJSON_AddStringToObject(event,"wirType",js(entry,"type")) ||
            (*js(entry,"parent") && !cJSON_AddStringToObject(event,"wirParent",js(entry,"parent"))) ||
            (cJSON_IsTrue(at(entry,"externalParent")) &&
             !cJSON_AddStringToObject(event,"nwcParent",js(entry,"parent")))) goto failed;
    }
    if (*js(entry,"holder")) {
        if (!cJSON_AddStringToObject(event,"owner",js(entry,"holder")) ||
            !cJSON_AddStringToObject(event,"wirHolder",js(entry,"holderRef")) ||
            !cJSON_AddTrueToObject(event,"carried") ||
            !json_store(event,"worn",cJSON_Duplicate(at(entry,"worn"),false))) goto failed;
    }
    if (*js(entry,"target")) {
        if (!cJSON_AddStringToObject(event,"target",js(entry,"target")) ||
            !cJSON_AddStringToObject(event,"relation",js(entry,"relation")) ||
            !cJSON_AddStringToObject(event,"wirTarget",js(entry,"targetRef"))) goto failed;
    }
    const Json *source=at(entry,"provenance");
    if (source && !json_store(event,"provenance",cJSON_Duplicate(source,true))) goto failed;
    static const char *const metadata[]={"locks","objective","material","properties","propertyRefs","aliases","tags"};
    for (size_t i=0;i<sizeof metadata/sizeof *metadata;++i)
        if (at(entry,metadata[i]) && !json_store(event,metadata[i],cJSON_Duplicate(at(entry,metadata[i]),true)))
            goto failed;
    return event;
failed:
    cJSON_Delete(event);
    return nullptr;
}

static bool stage_bootstrap_stat(Json *staged, Json *operation, const char *tool)
{
    if (!cJSON_AddStringToObject(operation,"type","physical_seed") ||
        (tool && !cJSON_AddStringToObject(operation,"neutrino_tool",tool))) {
        cJSON_Delete(operation); return false;
    }
    return json_push(staged,operation);
}

Json *world_bootstrap_events(const Json *story, int head, const Json *draft, Text *error)
{
    Json *state=world_state(story,head), *staged=cJSON_CreateArray();
    Json *accepted=nullptr;
    const Json *rooms=at(state,"rooms"), *entry;
    WorldIndex names={0}, people={0}, edges={0}, objects={0}, scopes={0};
    if (!state || !staged) goto memory;
    if (!world_index_open(&names,(size_t)cJSON_GetArraySize(rooms)+cJSON_GetArraySize(at(draft,"rooms"))) ||
        !world_index_open(&people,(size_t)cJSON_GetArraySize(at(state,"party"))+
                          cJSON_GetArraySize(at(state,"npc"))+cJSON_GetArraySize(at(draft,"characters"))+
                          cJSON_GetArraySize(at(draft,"npcs"))) ||
        !world_index_open(&edges,(size_t)cJSON_GetArraySize(at(state,"links"))+cJSON_GetArraySize(at(draft,"links"))) ||
        !world_index_open(&objects,(size_t)cJSON_GetArraySize(at(state,"item"))+cJSON_GetArraySize(at(draft,"entities")))) {
        append(error,"World compiler index allocation failed."); goto invalid;
    }
    if (cJSON_GetArraySize(at(draft,"externals"))) {
        accepted=world_wir(story,head);
        const Json *entities=at(accepted,"entities");
        if (!world_index_open(&scopes,(size_t)cJSON_GetArraySize(entities))) {
            append(error,"Could not allocate the accepted scope index."); goto invalid;
        }
        cJSON_ArrayForEach(entry,entities) world_index_add(&scopes,js(entry,"ref"),nullptr,entry);
        cJSON_ArrayForEach(entry,at(draft,"externals")) {
            const char *ref=js(entry,"ref");
            const Json *scope=world_index_find(&scopes,ref,nullptr);
            if (!scope || strcmp(js(entry,"type"),js(scope,"type")) ||
                strcmp(js(entry,"name"),js(scope,"name")) ||
                strcmp(js(entry,"description"),js(scope,"description"))) {
                format(error,"Accepted scope is unavailable in this branch: %s.",ref); goto invalid;
            }
        }
    }
    cJSON_ArrayForEach(entry,rooms) world_index_add(&names,js(entry,"name"),nullptr,entry);
    cJSON_ArrayForEach(entry,at(state,"party")) world_index_add(&people,js(entry,"name"),nullptr,entry);
    cJSON_ArrayForEach(entry,at(state,"npc")) world_index_add(&people,js(entry,"name"),nullptr,entry);
    cJSON_ArrayForEach(entry,at(state,"item")) world_index_add(&objects,js(entry,"name"),nullptr,entry);
    cJSON_ArrayForEach(entry,at(state,"links")) world_index_add(&edges,js(entry,"from"),js(entry,"to"),entry);
    cJSON_ArrayForEach(entry,at(draft,"rooms")) {
        const char *name=js(entry,"name"), *text=js(entry,"description");
        if (!valid_name(name) || !*text || strlen(text)>600 || !world_index_add(&names,name,nullptr,entry)) {
            format(error,"Invalid room or duplicate room name: %s.",name); goto invalid;
        }
        if (!json_push(staged,compiled_event(head,entry,"room",""))) goto memory;
    }
    cJSON_ArrayForEach(entry,at(draft,"links")) {
        const Json *from=world_index_find(&names,js(entry,"from"),nullptr);
        const Json *to=world_index_find(&names,js(entry,"to"),nullptr);
        if (!from || !to || from==to) {
            format(error,"Invalid room connection: %s to %s.",js(entry,"from"),js(entry,"to")); goto invalid;
        }
        if (!world_index_add(&edges,js(from,"name"),js(to,"name"),entry)) continue;
        Json *event=world_event(head,"link",js(from,"name"),"",js(to,"name"),"");
        if (!json_push(staged,event)) goto memory;
        if (*js(entry,"fromRef") && *js(entry,"toRef")) {
            if (!cJSON_AddStringToObject(event,"wirFrom",js(entry,"fromRef")) ||
                !cJSON_AddStringToObject(event,"wirTo",js(entry,"toRef")) ||
                (cJSON_IsTrue(at(entry,"externalFrom")) && !cJSON_AddStringToObject(event,"nwcFrom",js(entry,"fromRef"))) ||
                (cJSON_IsTrue(at(entry,"externalTo")) && !cJSON_AddStringToObject(event,"nwcTo",js(entry,"toRef")))) goto memory;
        }
    }
    for (int npc=0;npc<2;++npc) {
        const Json *characters=at(draft,npc ? "npcs" : "characters");
        cJSON_ArrayForEach(entry,characters) {
            const char *name=js(entry,"name"), *text=js(entry,"description");
            const Json *room=world_index_find(&names,js(entry,"room"),nullptr);
            if (!valid_name(name) || !*text || strlen(text)>600 || !room || !world_index_add(&people,name,nullptr,entry)) {
                format(error,"Invalid, duplicate, or unplaced character: %s.",name); goto invalid;
            }
            if (!json_push(staged,compiled_event(head,entry,npc ? "npc" : "character",js(room,"name")))) goto memory;
        }
    }
    cJSON_ArrayForEach(entry,at(draft,"entities")) {
        const char *name=js(entry,"name"), *text=js(entry,"description");
        const bool object=!strcmp(js(entry,"type"),"object");
        const Json *room=object ? world_index_find(&names,js(entry,"room"),nullptr) : nullptr;
        if (!valid_name(name) || !*text || strlen(text)>600 ||
            (object && (!room || !world_index_add(&objects,name,nullptr,entry)))) {
            format(error,"Invalid hierarchy entity or object: %s.",name); goto invalid;
        }
        if (!json_push(staged,compiled_event(head,entry,object ? "item" : "hierarchy",js(room,"name")))) goto memory;
        const Json *score=at(at(entry,"properties"),"score");
        if (!strcmp(js(entry,"type"),"relationship") && score) {
            const Json *participants=at(entry,"participants");
            Json *bond=cJSON_CreateObject();
            if (!cJSON_AddStringToObject(bond,"actor",js(participants,"from")) ||
                !cJSON_AddStringToObject(bond,"other",js(participants,"to")) ||
                !cJSON_AddNumberToObject(bond,"value",score->valueint)) { cJSON_Delete(bond); goto memory; }
            if (!stage_bootstrap_stat(staged,bond,"bond")) goto memory;
        }
    }
    cJSON_ArrayForEach(entry,at(draft,"knowledge")) {
        Json *record=cJSON_Duplicate(entry,true);
        if (!json_push(staged,record) || !json_store(record,"type",cJSON_CreateString("knowledge_seed"))) goto memory;
    }
    if (at(draft,"physical")) {
        Json *ops=simulation_bootstrap_plan(story,head,at(draft,"physical"),error);
        if (!ops) goto invalid;
        while (ops->child) {
            Json *operation=cJSON_DetachItemViaPointer(ops,ops->child);
            if (!stage_bootstrap_stat(staged,operation,nullptr)) { cJSON_Delete(ops); goto memory; }
        }
        cJSON_Delete(ops);
    }
    const Json *start=at(draft,"start");
    if (*js(start,"location")) {
        if (!world_index_find(&names,js(start,"location"),nullptr)) {
            append(error,"The starting room is unavailable."); goto invalid;
        }
        Json *move=world_event(head,"move",js(start,"location"),"","","");
        if (!json_push(staged,move)) goto memory;
    }
    if (*js(start,"weather")) {
        Json *weather=world_event(head,"weather","Weather",js(start,"weather"),"","");
        if (!json_push(staged,weather)) goto memory;
    }
    for (int step=0;step<2;++step) {
        const Json *minutes=at(start,step ? "step" : "minute");
        if (!minutes) continue;
        Json *clock=cJSON_CreateObject();
        if (!json_store(clock,"minutes",cJSON_Duplicate(minutes,false))) { cJSON_Delete(clock); goto memory; }
        if (!stage_bootstrap_stat(staged,clock,step ? "auto_time" : "set_time")) goto memory;
    }
    goto done;
memory:
    append(error,"Could not allocate world event staging. Previous world preserved.");
invalid:
    cJSON_Delete(staged); staged=nullptr;
done:
    world_index_close(&names); world_index_close(&people); world_index_close(&edges); world_index_close(&objects);
    world_index_close(&scopes); cJSON_Delete(accepted); cJSON_Delete(state);
    return staged;
}

/* The caller publishes the candidate story only if all staged events can be bound. */
bool world_append_events(Json *story, int head, Json *staged)
{
    if (!staged) return false;
    Json *world=at(story,"world");
    if (!cJSON_IsObject(world)) {
        world=cJSON_CreateObject();
        if (!json_store(story,"world",world)) return false;
    }
    Json *events=world_array(world,"events"), *event=nullptr;
    int ordinal=cJSON_GetArraySize(events);
    WorldIndex refs={0};
    if (!events || !world_index_open(&refs,(size_t)cJSON_GetArraySize(staged))) return false;
    Json *entry;
    cJSON_ArrayForEach(entry,staged) {
        if (!strcmp(js(entry,"type"),"knowledge_seed") || !strcmp(js(entry,"type"),"physical_seed")) continue;
        char id[32];
        if (ordinal==INT_MAX) goto failed;
        snprintf(id,sizeof id,"nwc-%d",++ordinal);
        if (!json_store(entry,"nwcId",cJSON_CreateString(id)) ||
            (*js(entry,"wirRef") && !world_index_add(&refs,js(entry,"wirRef"),nullptr,entry)) ||
            (!strcmp(js(entry,"type"),"character") && !json_store(entry,"id",cJSON_CreateNumber(ordinal)))) goto failed;
    }
    while ((event=cJSON_DetachItemViaPointer(staged,staged->child))) {
        if (!strcmp(js(event,"type"),"physical_seed")) {
            cJSON_DeleteItemFromObjectCaseSensitive(event,"type");
            if (!simulation_bootstrap_append(story,head,event)) goto failed;
            cJSON_Delete(event);
            continue;
        }
        if (!strcmp(js(event,"type"),"knowledge_seed")) {
            const Json *recipient=world_index_find(&refs,js(event,"recipientRef"),nullptr);
            const Json *scope=world_index_find(&refs,js(event,"scopeRef"),nullptr);
            cJSON_DeleteItemFromObjectCaseSensitive(event,"type");
            if ((recipient && !json_store(event,"recipientId",cJSON_CreateString(js(recipient,"nwcId")))) ||
                ((scope || cJSON_IsTrue(at(event,"externalScope"))) &&
                 !json_store(event,"scopeId",cJSON_CreateString(scope ? js(scope,"nwcId") : js(event,"scopeRef")))) ||
                !json_store(event,"anchor",cJSON_CreateNumber(head))) goto failed;
            cJSON_DeleteItemFromObjectCaseSensitive(event,"externalScope");
            if (!cJSON_AddItemToArray(world_array(story,"characterKnowledge"),event)) goto failed;
            continue;
        }
        static const char *const bindings[][2]={
            {"wirParent","nwcParent"},{"wirFrom","nwcFrom"},{"wirTo","nwcTo"},
            {"wirHolder","nwcHolder"},{"wirTarget","nwcTarget"}
        };
        for (size_t i=0;i<sizeof bindings/sizeof *bindings;++i) {
            const char *ref=js(event,bindings[i][0]), *field=bindings[i][1];
            if (*ref && !*js(event,field) &&
                !json_store(event,field,cJSON_CreateString(js(world_index_find(&refs,ref,nullptr),"nwcId"))))
                goto failed;
        }
        Json *properties=at(event,"properties");
        const Json *reference;
        cJSON_ArrayForEach(reference,at(event,"propertyRefs")) {
            const Json *target=world_index_find(&refs,reference->valuestring,nullptr);
            if (target && !json_store(properties,reference->string,cJSON_CreateString(js(target,"nwcId")))) goto failed;
        }
        cJSON_DeleteItemFromObjectCaseSensitive(event,"propertyRefs");
        if (!strcmp(js(event,"type"),"character") && *js(event,"objective")) {
            Json *profiles=at(story,"autopilot");
            if (!cJSON_IsObject(profiles)) {
                profiles=cJSON_CreateObject();
                if (!json_store(story,"autopilot",profiles)) goto failed;
            }
            Json *profile=cJSON_CreateObject();
            char key[24];
            snprintf(key,sizeof key,"%d",number(event,"id"));
            if (!cJSON_AddStringToObject(profile,"objective",js(event,"objective"))) {
                cJSON_Delete(profile); goto failed;
            }
            if (!json_store(profiles,key,profile)) goto failed;
        }
        if (!strcmp(js(event,"type"),"entity_rename")) {
            const char *kind=js(event,"kind");
            if ((!strcmp(kind,"character") || !strcmp(kind,"npc")) &&
                !json_store(story,"worldActorRenames",cJSON_CreateTrue())) goto failed;
            if (!simulation_append_rename(story,head,event)) goto failed;
        }
        if (!json_store(event,"at",cJSON_CreateNumber(head)) || !cJSON_AddItemToArray(events,event)) goto failed;
    }
    world_index_close(&refs);
    return true;
failed:
    cJSON_Delete(event);
    world_index_close(&refs);
    return false;
}

typedef enum { PROJ_ROOM, PROJ_PARTY, PROJ_NPC, PROJ_ITEM, PROJ_LINK, PROJ_BUCKETS } ProjectionBucket;

static Json *projection_entry(Json *entities, const Json *source, const char *type, const char *fallback)
{
    Json *entry=cJSON_CreateObject();
    const char *ref=js(source,"nwcId");
    set(entry,"ref",*ref ? ref : fallback);
    set(entry,"type",type); set(entry,"name",js(source,"name")); set(entry,"description",js(source,"text"));
    if (*js(source,"nwcParent")) set(entry,"parent",js(source,"nwcParent"));
    if (*js(source,"room")) set(entry,"location",js(source,"room"));
    if (*js(source,"owner")) set(entry,"owner",js(source,"owner"));
    if (*js(source,"nwcTarget")) {
        set(entry,"target",js(source,"target")); set(entry,"relation",js(source,"relation"));
        put(entry,"targetIsRoom",cJSON_CreateFalse());
    }
    static const char *const metadata[]={"provenance","locks","objective","material","properties","aliases","tags"};
    for (size_t i=0;i<sizeof metadata/sizeof *metadata;++i)
        if (at(source,metadata[i])) put(entry,metadata[i],cJSON_Duplicate(at(source,metadata[i]),true));
    if (!cJSON_AddItemToArray(entities,entry)) abort();
    return entry;
}

static void project_link(Json *entities, WorldIndex *links, const Json *source,
                         const char *from, const char *to, const char *fallback, bool remove)
{
    const Json *prior=world_index_find(links,from,to);
    if (remove) {
        if (prior) {
            world_index_set(links,from,to,nullptr);
            cJSON_Delete(cJSON_DetachItemViaPointer(entities,(Json *)prior));
        }
    } else if (!prior && *from && *to && !equal_name(from,to)) {
        Json *edge=projection_entry(entities,source,"link",fallback);
        set(edge,"fromName",from); set(edge,"toName",to);
        world_index_set(links,from,to,edge);
    }
}

static int projection_bucket(const char *verb)
{
    if (!strcmp(verb,"room") || !strcmp(verb,"roomdelete")) return PROJ_ROOM;
    if (!strcmp(verb,"character") || !strcmp(verb,"move")) return PROJ_PARTY;
    if (!strcmp(verb,"npc") || !strcmp(verb,"npcplace") || !strcmp(verb,"npcdelete")) return PROJ_NPC;
    static const char *const items[]={"item","itemplace","itemdelete","itemedit","take","give","drop","placement"};
    for (size_t i=0;i<sizeof items/sizeof *items;++i) if (!strcmp(verb,items[i])) return PROJ_ITEM;
    return -1;
}

static bool metadata_entity(const char *type)
{
    return *type && !wir_place_leaf(type) && strcmp(type,"character") && strcmp(type,"npc") &&
        strcmp(type,"object") && strcmp(type,"link");
}

static bool geographic_scope(const char *type)
{
    return wir_place_level(type)>=0 || !strcmp(type,WIR_DEPTH_X_TYPE);
}

static int runtime_index(const char *kind)
{
    if (wir_place_leaf(kind)) return PROJ_ROOM;
    if (!strcmp(kind,"character")) return PROJ_PARTY;
    if (!strcmp(kind,"npc")) return PROJ_NPC;
    if (!strcmp(kind,"object")) return PROJ_ITEM;
    return -1;
}

static void project_runtime_rename(Json *entities, WorldIndex *index, int bucket, const Json *event)
{
    const char *old=js(event,"previousName"), *name=js(event,"name");
    Json *entry=(Json *)world_index_find(&index[bucket],old,nullptr);
    const Json *other=world_index_find(&index[bucket],name,nullptr);
    if (!entry || !equal_name(js(entry,"ref"),js(event,"target")) ||
        (other && other!=entry) || wir_locked(entry,"name") || !valid_name(name)) return;
    if (!equal_name(old,name)) world_index_set(&index[bucket],old,nullptr,nullptr);
    world_index_set(&index[bucket],name,nullptr,entry);
    set(entry,"name",name);
    if (bucket==PROJ_ROOM) {
        WorldIndex *links=&index[PROJ_LINK];
        memset(links->entries,0,(links->mask+1)*sizeof *links->entries);
        cJSON_ArrayForEach(entry,entities) {
            if (!strcmp(js(entry,"type"),"link")) {
                rename_field(entry,"fromName",old,name);
                rename_field(entry,"toName",old,name);
                rename_field(entry,"name",old,name);
                world_index_set(links,js(entry,"fromName"),js(entry,"toName"),entry);
            } else {
                if (room_placement(entry,"location")) rename_field(entry,"target",old,name);
                rename_field(entry,"location",old,name);
            }
        }
    } else if (bucket==PROJ_PARTY || bucket==PROJ_NPC) {
        cJSON_ArrayForEach(entry,entities) rename_field(entry,"owner",old,name);
    } else {
        cJSON_ArrayForEach(entry,entities)
            if (!room_placement(entry,"location")) rename_field(entry,"target",old,name);
    }
}

static void project_event(Json *entities, WorldIndex *index, WorldIndex *metadata,
                          const Json *event, int ordinal)
{
    const char *verb=js(event,"type"), *name=js(event,"name"), *room=js(event,"room");
    char ref[32];
    snprintf(ref,sizeof ref,"nwc-%d",ordinal);
    if (!strcmp(verb,"entity_rename")) {
        const int bucket=runtime_index(js(event,"kind"));
        if (bucket>=0) { project_runtime_rename(entities,index,bucket,event); return; }
        Json *entry=(Json *)world_index_find(metadata,js(event,"target"),nullptr);
        if (entry && !wir_locked(entry,"name") && valid_name(name)) set(entry,"name",name);
        return;
    }
    if (!strcmp(verb,"link") || !strcmp(verb,"unlink")) {
        project_link(entities,&index[PROJ_LINK],event,name,room,ref,!strcmp(verb,"unlink"));
        return;
    }
    const int bucket=projection_bucket(verb);
    if (bucket<0) {
        if (*js(event,"wirType") && *js(event,"nwcId")) {
            Json *entry=projection_entry(entities,event,js(event,"wirType"),ref);
            if (metadata->entries && metadata_entity(js(entry,"type")))
                world_index_add(metadata,js(entry,"ref"),nullptr,entry);
        }
        return;
    }
    static const char *const types[]={"room","character","npc","object"};
    const char *key=!strcmp(verb,"move") ? js(event,"actor") : name;
    if (!*key) return;
    Json *entry=(Json *)world_index_find(&index[bucket],key,nullptr);
    if (strstr(verb,"delete")) {
        if (entry) {
            world_index_set(&index[bucket],key,nullptr,nullptr);
            cJSON_Delete(cJSON_DetachItemViaPointer(entities,entry));
        }
    } else if (!strcmp(verb,"room") || !strcmp(verb,"npcplace") || !strcmp(verb,"itemplace") ||
               !strcmp(verb,"character") || !strcmp(verb,"npc") || !strcmp(verb,"item")) {
        if (!entry) {
            const char *kind=js(event,"wirType");
            entry=projection_entry(entities,event,bucket==PROJ_ROOM && wir_place_leaf(kind) ? kind : types[bucket],ref);
            world_index_set(&index[bucket],name,nullptr,entry);
        } else if (!strcmp(verb,"room") || !strcmp(verb,"npcplace") || !strcmp(verb,"itemplace")) {
            if (*js(event,"text")) set(entry,"description",js(event,"text"));
            if (bucket!=PROJ_ROOM) set(entry,"location",room);
            if (bucket==PROJ_ITEM) cJSON_DeleteItemFromObjectCaseSensitive(entry,"owner");
        }
    } else if (entry) {
        if (!strcmp(verb,"move")) set(entry,"location",name);
        else if (!strcmp(verb,"itemedit")) set(entry,"description",js(event,"text"));
        else if (!strcmp(verb,"take")) {
            set(entry,"owner",js(event,"actor"));
            cJSON_DeleteItemFromObjectCaseSensitive(entry,"target");
            cJSON_DeleteItemFromObjectCaseSensitive(entry,"relation");
        }
        else if (!strcmp(verb,"give")) set(entry,"owner",js(event,"text"));
        else if (!strcmp(verb,"drop") || !strcmp(verb,"placement")) {
            set(entry,"location",room);
            cJSON_DeleteItemFromObjectCaseSensitive(entry,"owner");
            if (!strcmp(verb,"placement")) {
                set(entry,"target",js(event,"text")); set(entry,"relation",js(event,"relation"));
                put(entry,"targetIsRoom",cJSON_CreateBool(at(event,"targetIsRoom") ?
                    cJSON_IsTrue(at(event,"targetIsRoom")) :
                    !strcmp(js(event,"relation"),"in") && equal_name(js(event,"text"),room)));
            } else {
                cJSON_DeleteItemFromObjectCaseSensitive(entry,"target");
                cJSON_DeleteItemFromObjectCaseSensitive(entry,"relation");
            }
        }
    }
}

Json *world_wir(const Json *story, int head)
{
    const Json *world=at(story,"world"), *events=at(world,"events"), *event;
    const Json *rooms=at(world,"rooms"), *links=at(world,"links");
    Json *document=cJSON_CreateObject(), *entities=cJSON_AddArrayToObject(document,"entities");
    if (!entities) { cJSON_Delete(document); return nullptr; }
    WorldIndex indices[PROJ_BUCKETS]={0}, metadata={0};
    size_t metadata_count=0;
    bool contains_renames=false;
    size_t counts[PROJ_BUCKETS]={(size_t)cJSON_GetArraySize(rooms),0,0,0,(size_t)cJSON_GetArraySize(links)};
    cJSON_ArrayForEach(event,events) {
        const char *type=js(event,"type");
        const int bucket=projection_bucket(type);
        if (bucket>=0) ++counts[bucket];
        else if (!strcmp(type,"link") || !strcmp(type,"unlink")) ++counts[PROJ_LINK];
        else if (!strcmp(type,"entity_rename")) {
            const int renamed=runtime_index(js(event,"kind"));
            if (renamed>=0) ++counts[renamed];
            else contains_renames=true;
        }
        else if (*js(event,"nwcId") && metadata_entity(js(event,"wirType"))) ++metadata_count;
    }
    if (contains_renames && !world_index_open(&metadata,metadata_count)) {
        put(document,"indexError",cJSON_CreateTrue());
        return document;
    }
    for (size_t i=0;i<PROJ_BUCKETS;++i)
        if (!world_index_open(&indices[i],counts[i])) {
            for (size_t j=0;j<=i;++j) world_index_close(&indices[j]);
            world_index_close(&metadata);
            put(document,"indexError",cJSON_CreateTrue());
            return document;
        }
    int ordinal=0, count=0;
    cJSON_ArrayForEach(event,rooms) {
        char ref[32];
        snprintf(ref,sizeof ref,"legacy-room-%d",++ordinal);
        Json *entry=projection_entry(entities,event,"room",ref);
        world_index_add(&indices[PROJ_ROOM],js(event,"name"),nullptr,entry);
    }
    ordinal=0;
    cJSON_ArrayForEach(event,links) {
        char ref[32];
        snprintf(ref,sizeof ref,"legacy-link-%d",++ordinal);
        project_link(entities,&indices[PROJ_LINK],event,js(event,"from"),js(event,"to"),ref,false);
    }
    ordinal=0;
    bool *visible=path_ids(story,head,&count);
    if (!visible) {
        for (size_t i=0;i<PROJ_BUCKETS;++i) world_index_close(&indices[i]);
        world_index_close(&metadata);
        cJSON_Delete(document);
        return nullptr;
    }
    cJSON_ArrayForEach(event,events) {
        ++ordinal;
        const int anchor=number(event,"at");
        if (anchor>=0 && anchor<=count && visible[anchor]) project_event(entities,indices,&metadata,event,ordinal);
    }
    free(visible);
    for (Json *entry=entities->child; entry;) {
        Json *next=entry->next;
        if (!strcmp(js(entry,"type"),"link")) {
            const Json *from=world_index_find(&indices[PROJ_ROOM],js(entry,"fromName"),nullptr);
            const Json *to=world_index_find(&indices[PROJ_ROOM],js(entry,"toName"),nullptr);
            if (from && to) { set(entry,"from",js(from,"ref")); set(entry,"to",js(to,"ref")); }
            else cJSON_Delete(cJSON_DetachItemViaPointer(entities,entry));
        } else {
            const char *owner=js(entry,"owner");
            if (*owner) {
                const Json *actor=world_index_find(&indices[PROJ_PARTY],owner,nullptr);
                if (!actor) actor=world_index_find(&indices[PROJ_NPC],owner,nullptr);
                if (actor) {
                    set(entry,"ownerRef",js(actor,"ref"));
                    if (*js(actor,"location")) set(entry,"location",js(actor,"location"));
                }
            }
            const Json *room=world_index_find(&indices[PROJ_ROOM],js(entry,"location"),nullptr);
            if (room) set(entry,"locationRef",js(room,"ref"));
        }
        entry=next;
    }
    for (size_t i=0;i<PROJ_BUCKETS;++i) world_index_close(&indices[i]);
    world_index_close(&metadata);
    return document;
}

typedef struct {
    Json *document;
    WirCatalog *catalog;
    const Json *room, *root;
    int count;
    bool pockets;
} DimensionView;

static const Json *dimension_parent(const DimensionView *view, const Json *entry)
{
    return wir_catalog_entity(view->catalog,js(entry,"parent"));
}

static const Json *dimension_root(const DimensionView *view, const Json *entry)
{
    const Json *location=wir_catalog_entity(view->catalog,js(entry,"locationRef"));
    if (location) entry=location;
    for (int left=view->count;entry && left>0;--left,entry=dimension_parent(view,entry))
        if (!strcmp(js(entry,"type"),WIR_DEPTH_X_TYPE)) return entry;
    return nullptr;
}

static const Json *dimension_host(const DimensionView *view)
{
    const Json *entry=dimension_parent(view,view->root);
    for (int left=view->count;entry && left>0;--left,entry=dimension_parent(view,entry)) {
        const char *type=js(entry,"type");
        if (!strcmp(type,"world") || !strcmp(type,WIR_DEPTH_X_TYPE)) return entry;
    }
    return nullptr;
}

static DimensionView dimension_open(const Json *story, int head, const Json *state, bool canonical)
{
    DimensionView view={0};
    const Json *event;
    cJSON_ArrayForEach(event,at(state,"events"))
        if (!strcmp(js(event,"wirType"),WIR_DEPTH_X_TYPE)) { view.pockets=true; break; }
    if (!canonical && !view.pockets) return view;
    view.document=world_wir(story,head);
    if (!view.pockets) return view;
    view.count=cJSON_GetArraySize(at(view.document,"entities"));
    view.catalog=wir_catalog_open(view.document);
    view.room=wir_catalog_room(view.catalog,js(state,"room"));
    view.root=dimension_root(&view,view.room);
    return view;
}

static void dimension_close(DimensionView *view)
{
    wir_catalog_close(view->catalog);
    cJSON_Delete(view->document);
}

static void dimension_orientation(const DimensionView *view, Text *out)
{
    if (!view->catalog || !view->room) return;
    if (view->root) {
        const Json *host=dimension_host(view);
        format(out,"Root · %s\nDepth X · Outside%s%s\n",js(view->root,"name"),
            host ? " · " : "",js(host,"name"));
    }
    const Json *entry=dimension_parent(view,view->room);
    for (int left=view->count;entry && entry!=view->root && left>0 && out->len<8000;
         --left,entry=dimension_parent(view,entry)) {
        const int tier=wir_tier_number(js(entry,"type"));
        if (tier) format(out,"Tier %d · %s\n",tier,js(entry,"name"));
        else if (!strcmp(js(entry,"type"),"world")) format(out,"Root · %s\n",js(entry,"name"));
    }
}

static void describe_dimension(const Json *story, int head, const Json *state, Text *out)
{
    DimensionView view=dimension_open(story,head,state,false);
    dimension_orientation(&view,out);
    dimension_close(&view);
}

Json *world_wir_view(const Json *story, int head, Text *orientation)
{
    Json *state=world_state(story,head);
    DimensionView view=dimension_open(story,head,state,true);
    cJSON_Delete(state);
    if (orientation) dimension_orientation(&view,orientation);
    Json *result=nullptr;
    if (!view.catalog) {
        if (!view.pockets) {
            result=view.document;
            view.document=nullptr;
        }
        goto done;
    }
    result=cJSON_CreateObject();
    Json *entities=cJSON_AddArrayToObject(result,"entities");
    if (!entities) goto failed;
    const Json *entry;
    cJSON_ArrayForEach(entry,at(view.document,"entities")) {
        const char *type=js(entry,"type");
        if (!strcmp(type,"link")) {
            const Json *from=wir_catalog_entity(view.catalog,js(entry,"from"));
            const Json *to=wir_catalog_entity(view.catalog,js(entry,"to"));
            if (!from || !to || dimension_root(&view,from)!=view.root ||
                dimension_root(&view,to)!=view.root) continue;
        } else if (dimension_root(&view,entry)!=view.root &&
            (strcmp(type,WIR_DEPTH_X_TYPE) || dimension_root(&view,dimension_parent(&view,entry))!=view.root)) continue;
        Json *copy=cJSON_Duplicate(entry,true);
        if (!json_push(entities,copy)) goto failed;
        if (entry==view.root) {
            if (!json_store(copy,"type",cJSON_CreateString("world"))) goto failed;
            cJSON_DeleteItemFromObjectCaseSensitive(copy,"parent");
        }
    }
    if (view.root) {
        const Json *host=dimension_host(&view);
        Json *outer=cJSON_CreateObject();
        if (!json_push(entities,outer) ||
            !cJSON_AddStringToObject(outer,"ref",host ? js(host,"ref") : "@outside") ||
            !cJSON_AddStringToObject(outer,"type",WIR_DEPTH_X_TYPE) ||
            !cJSON_AddStringToObject(outer,"name",host ? js(host,"name") : "Outside world") ||
            !cJSON_AddStringToObject(outer,"description","Beyond this dimension's boundary.")) goto failed;
    }
    goto done;
failed:
    cJSON_Delete(result);
    result=nullptr;
done:
    dimension_close(&view);
    return result;
}

static bool save_room(Json *story, int head, const Json *state, const char *actor,
                      const char *name, const char *description)
{
    DimensionView view=dimension_open(story,head,state,false);
    const Json *here=wir_catalog_room(view.catalog,actor_room(state,actor));
    const Json *parent=dimension_root(&view,here) ? dimension_parent(&view,here) : nullptr;
    Json *event=world_event(head,"room",name,description,"",actor);
    if ((view.pockets && !view.catalog) || !event ||
        (parent && (!cJSON_AddStringToObject(event,"wirType","location") ||
                     !cJSON_AddStringToObject(event,"nwcParent",js(parent,"ref"))))) {
        cJSON_Delete(event);
        dimension_close(&view);
        return false;
    }
    dimension_close(&view);
    return json_push(world_array(world_object(story),"events"),event);
}

Json *world_rename_event(const Json *story, int head, const char *ref, const char *name, Text *error)
{
    if (!valid_name(name)) { append(error,"Enter a valid world name of up to 70 bytes."); return nullptr; }
    Json *document=world_wir(story,head), *event=nullptr;
    const Json *entry=wir_find(document,"entities",ref);
    const char *type=js(entry,"type");
    const char *kind=wir_place_leaf(type) ? "room" : type;
    if (cJSON_IsTrue(at(document,"indexError"))) append(error,"The accepted world index could not be allocated.");
    else if (!entry) append(error,"No accepted entity with that ID on this branch.");
    else if (!strcmp(type,"link")) append(error,"A connection is identified by its endpoints.");
    else if (wir_locked(entry,"name")) append(error,"The accepted entity name is locked.");
    else if (!strcmp(name,js(entry,"name"))) append(error,"The accepted entity already has that name.");
    else {
        const Json *other;
        const bool scope=geographic_scope(type);
        const bool actor=!strcmp(type,"character") || !strcmp(type,"npc");
        cJSON_ArrayForEach(other,at(document,"entities")) {
            const char *other_type=js(other,"type");
            if (entry!=other && equal_name(name,js(other,"name")) &&
                (!strcmp(type,other_type) || (scope && geographic_scope(other_type)) ||
                 (actor && (!strcmp(other_type,"character") || !strcmp(other_type,"npc"))))) break;
        }
        if (other) append(error,"That name already identifies another entity in this catalog.");
        else if (runtime_index(kind)<0 || simulation_can_rename(story,head,kind,js(entry,"name"),name,error)) {
            event=cJSON_CreateObject();
            if (!event || !cJSON_AddStringToObject(event,"type","entity_rename") ||
                !cJSON_AddStringToObject(event,"name",name) ||
                !cJSON_AddStringToObject(event,"kind",kind) ||
                !cJSON_AddStringToObject(event,"target",js(entry,"ref")) ||
                !cJSON_AddStringToObject(event,"previousName",js(entry,"name"))) {
                cJSON_Delete(event);
                event=nullptr;
                append(error,"Could not allocate the world rename event.");
            }
        }
    }
    cJSON_Delete(document);
    return event;
}

void world_wir_detail(const Json *story, int head, Json *document, const char *ref)
{
    world_entity_detail(story,head,wir_find(document,"entities",ref));
}

void world_entity_detail(const Json *story, int head, Json *entry)
{
    const Json *log=at(story,"simLog");
    if (!wir_place_leaf(js(entry,"type")) || !log || !log->child) return;
    Json *state=simulation_state(story,head);
    const Json *settings=at(state,"physics"), *layout=named(at(settings,"rooms3d"),js(entry,"name"));
    if (layout) {
        const bool field_loaded=at(layout,"flowFrame") && equal_name(js(settings,"active3d"),js(layout,"name"));
        integer(entry,"detailLevel",field_loaded ? 5 : 4);
    }
    cJSON_Delete(state);
}

static bool place_item(Json *story, int head, const Json *state, const char *actor,
                       const char *name, const char *relation, const char *target)
{
    if (strcmp(relation,"in") && strcmp(relation,"on") && strcmp(relation,"under") && strcmp(relation,"beside"))
        return false;
    const char *room = actor_room(state,actor);
    const Json *item = named(at(state,"item"),name), *surface = named(at(state,"item"),target);
    bool room_target = !strcmp(relation,"in") && *room && equal_name(room,target);
    bool valid = (held_by(item,actor) || item_near(item,room)) &&
        (room_target || (item_near(surface,room) && !equal_name(name,target)));
    int left = cJSON_GetArraySize(at(state,"item"));
    for (const Json *parent = room_target ? nullptr : surface; valid && parent; ) {
        if (--left<0) { valid=false; break; }
        const char *next = js(parent,"target");
        if (!*next || equal_name(next,room)) break;
        if (equal_name(next,name)) { valid = false; break; }
        parent = named(at(state,"item"),next);
    }
    if (!valid) return false;
    const char *destination=room_target ? room : js(surface,"name");
    if (!held_by(item,actor) && equal_name(js(item,"target"),destination) &&
        !strcmp(js(item,"relation"),relation) && cJSON_IsTrue(at(item,"targetIsRoom"))==room_target) return true;
    Json *event=world_event(head,"placement",js(item,"name"),destination,room,actor);
    valid=cJSON_AddStringToObject(event,"relation",relation) &&
        cJSON_AddBoolToObject(event,"targetIsRoom",room_target) &&
        cJSON_AddItemToArray(array(world_object(story),"events"),event);
    if (!valid) cJSON_Delete(event);
    return valid;
}

bool world_place(Json *story, int head, const char *name, const char *relation, const char *target)
{
    Json *state=world_state(story,head);
    const bool valid=place_item(story,head,state,js(state,"active"),name,relation,target);
    cJSON_Delete(state);
    return valid;
}

bool world_character_tool(Json *story, int head, const Json *args)
{
    const char *action = js(args,"action"), *name = js(args,"name"), *description = js(args,"description");
    Json *state = world_state(story,head), *member = named(at(state,"party"),name);
    bool valid = false;
    if (!strcmp(action,"create") && valid_name(name) && *description && strlen(description) <= 600 &&
        !member && !named(at(state,"npc"),name)) {
        const char *room = at(args,"room") ? js(args,"room") : js(state,"room");
        if ((!at(args,"room") || cJSON_IsString(at(args,"room"))) &&
            (!*room || named(at(state,"rooms"),room)))
            valid = save_event(story,head,"character",name,description,room,"");
    } else if (!strcmp(action,"switch") && (member || !strcmp(name,"@default"))) {
        valid = save_event(story,head,"character_switch",member ? js(member,"name") : "","","","");
    }
    cJSON_Delete(state);
    return valid;
}

bool world_inspect(const Json *story, int head, const Json *args, Text *out)
{
    const Json *offset_value = at(args,"offset");
    int offset = 0;
    if (offset_value) {
        if (!cJSON_IsNumber(offset_value) || !(offset_value->valuedouble >= 0 && offset_value->valuedouble <= INT_MAX) ||
            offset_value->valuedouble != (double)(int)offset_value->valuedouble) return false;
        offset = (int)offset_value->valuedouble;
    }
    if (at(args,"query")) {
        const char *query=js(args,"query");
        if (!cJSON_IsString(at(args,"query")) || strlen(query)>120) return false;
        Json *accepted=world_wir_view(story,head,out);
        WirCatalog *catalog=wir_catalog_open(accepted);
        if (!offset) world_entity_detail(story,head,(Json *)wir_catalog_entity(catalog,query));
        wir_catalog_query(catalog,query,(size_t)offset,out);
        wir_catalog_close(catalog);
        cJSON_Delete(accepted);
        return true;
    }
    Json *state = world_state(story,head), *item;
    DimensionView view=dimension_open(story,head,state,false);
    dimension_orientation(&view,out);
    format(out,"Current room: %s\n",*js(state,"room") ? js(state,"room") : "none");
    if (*js(state,"weather")) format(out,"Weather: %s\n",js(state,"weather"));
    if (*js(state,"active")) format(out,"Active character: %s\n",js(state,"active"));
    const char *const buckets[] = {"rooms","links","npc","party","item"};
    size_t index = 0, shown = 0;
    for (size_t bucket=0; bucket<sizeof buckets/sizeof *buckets; ++bucket) {
        cJSON_ArrayForEach(item,at(state,buckets[bucket])) {
            if (view.catalog) {
                const char *room=bucket==0 ? js(item,"name") : bucket==1 ? js(item,"from") :
                    bucket==3 ? actor_room(state,js(item,"name")) : js(item,"room");
                const Json *place=wir_catalog_room(view.catalog,room);
                if (dimension_root(&view,place)!=view.root &&
                    (bucket!=1 || dimension_root(&view,wir_catalog_room(view.catalog,js(item,"to")))!=view.root))
                    continue;
            }
            if (index++ < (size_t)offset) continue;
            if (shown++ == 64) {
                format(out,"Next offset: %zu.\n",index-1);
                dimension_close(&view);
                cJSON_Delete(state);
                return true;
            }
            if (bucket == 0) format(out,"Room: %s\n",js(item,"name"));
            if (bucket == 1) format(out,"Exit: %s ↔ %s\n",js(item,"from"),js(item,"to"));
            if (bucket == 2) format(out,"Character: %s in %s\n",js(item,"name"),js(item,"room"));
            if (bucket == 3) format(out,"Party member: %s in %s\n",js(item,"name"),actor_room(state,js(item,"name")));
            if (bucket == 4) {
                format(out,"Item: %s · %s",js(item,"name"),item_state(item,js(item,"room")));
                if (*js(item,"owner")) format(out," by %s",js(item,"owner"));
                append(out,"\n");
            }
        }
    }
    dimension_close(&view);
    cJSON_Delete(state);
    return true;
}

bool world_edit(Json *story, int head, const Json *args)
{
    const char *action = js(args,"action"), *name = js(args,"name");
    const char *room = js(args,"room"), *description = js(args,"description");
    if (strlen(description) > 600) return false;
    Json *state = world_state(story,head);
    Json *rooms = at(state,"rooms"), *place = named(rooms,name);
    const char *actor = resolve_actor(state,args), *type = nullptr;
    if (!actor) { cJSON_Delete(state); return false; }
    if (!strcmp(action,"place")) {
        const bool valid=place_item(story,head,state,actor,name,js(args,"relation"),js(args,"target"));
        cJSON_Delete(state);
        return valid;
    }
    const char *here = actor_room(state,actor);
    if (!strcmp(action,"room") && valid_name(name) && *description) type = "room";
    else if (!strcmp(action,"remove_room") && place && !equal_name(name,here)) {
        Json *item;
        type = "roomdelete";
        cJSON_ArrayForEach(item,at(state,"links"))
            if (equal_name(js(item,"from"),name) || equal_name(js(item,"to"),name)) type = nullptr;
        cJSON_ArrayForEach(item,at(state,"npc"))
            if (equal_name(js(item,"room"),name)) type = nullptr;
        if (equal_name(actor_room(state,""),name)) type = nullptr;
        cJSON_ArrayForEach(item,at(state,"party"))
            if (equal_name(actor_room(state,js(item,"name")),name)) type = nullptr;
        cJSON_ArrayForEach(item,at(state,"item"))
            if (equal_name(js(item,"room"),name) && !cJSON_IsTrue(at(item,"carried"))) type = nullptr;
    } else if ((!strcmp(action,"connect") || !strcmp(action,"disconnect")) &&
               place && named(rooms,room) && !equal_name(name,room)) {
        const bool remove = !strcmp(action,"disconnect");
        if (linked(state,name,room) == remove) type = remove ? "unlink" : "link";
    } else if (place && (!strcmp(action,"relocate") ||
                        (!strcmp(action,"move") && linked(state,here,name)))) type = "move";
    else if (!strcmp(action,"weather") && at(args,"description") && cJSON_IsString(at(args,"description")))
        type = "weather";
    else if (!strcmp(action,"say") && *here && *description) {
        type = "say";
        room = here;
    } else if (!strcmp(action,"use")) {
        const Json *item = named(at(state,"item"),name);
        if (held_by(item,actor) || item_near(item,here)) {
            type = "use";
            room = here;
        }
    }
    else if (!strcmp(action,"npc") || !strcmp(action,"item")) {
        Json *bucket = at(state,action), *item = named(bucket,name);
        if (!*room) room = here;
        if (valid_name(name) && named(rooms,room) && (item || *description) &&
            (strcmp(action,"npc") || !named(at(state,"party"),name)))
            type = !strcmp(action,"npc") ? "npcplace" : "itemplace";
    } else if (!strcmp(action,"remove_npc") && named(at(state,"npc"),name)) type = "npcdelete";
    else if (!strcmp(action,"remove_item") && named(at(state,"item"),name)) type = "itemdelete";
    const bool valid=type && (!strcmp(type,"room") && !place ? save_room(story,head,state,actor,name,description) :
        save_event(story,head,type,name,description,room,actor));
    cJSON_Delete(state);
    return valid;
}

bool world_inventory_tool(Json *story, int head, const Json *args)
{
    const char *action = js(args, "action"), *name = js(args, "name"), *text = js(args, "description");
    if (!valid_name(name)) return false;
    bool add = !strcmp(action, "add"), edit = !strcmp(action, "edit");
    bool take = !strcmp(action, "take"), drop = !strcmp(action, "drop");
    bool wear = !strcmp(action,"wear"), remove = !strcmp(action,"remove"), give = !strcmp(action,"give");
    if (!(add || edit || take || drop || wear || remove || give) ||
        ((add || edit) && (!*text || strlen(text) > 600))) return false;
    Json *state = world_state(story, head);
    const char *actor = resolve_actor(state,args);
    if (!actor) { cJSON_Delete(state); return false; }
    const char *room = actor_room(state,actor);
    Json *item = named(at(state, "item"), name);
    bool carried = held_by(item,actor);
    bool worn = cJSON_IsTrue(at(item,"worn"));
    bool nearby = item_near(item,room);
    bool valid = *room && (add ? !item :
                          edit ? carried || nearby : take ? nearby : carried && (!wear || !worn) && (!remove || worn));
    const char *value = add || edit ? text : "";
    if (give) {
        const char *target = js(args,"target");
        const Json *recipient = named(at(state,"party"),target);
        const bool to_default = !strcmp(target,"@default");
        value = recipient ? js(recipient,"name") : "";
        valid = valid && (recipient || to_default) && !equal_name(actor,value) &&
                equal_name(room,actor_room(state,value));
    }
    if (valid) valid = save_event(story,head,add ? "item" : edit ? "itemedit" : action,
                                  item ? js(item,"name") : name,value,room,actor);
    cJSON_Delete(state);
    return valid;
}

bool world_address(const Json *story, const char *line, Text *speaker, const char **message)
{
    *message = line;
    if (*line != '@') return true;
    Json *state = world_state(story, number(story, "head")), *npc, *chosen = NULL;
    if (!*js(state,"room")) { cJSON_Delete(state); return true; }
    size_t length = 0;
    const char *requested = line + 1;
    const char *const groups[] = {"npc","party"};
    for (size_t group=0; group<sizeof groups/sizeof *groups; ++group)
    cJSON_ArrayForEach(npc, at(state,groups[group])) {
        const char *name = js(npc, "name");
        const char *room = group ? actor_room(state,name) : js(npc,"room");
        if (!equal_name(room,js(state,"room")) || (group && equal_name(name,js(state,"active")))) continue;
        size_t n = strlen(name), i = 0;
        if (n <= length) continue;
        while (i < n && requested[i] &&
               tolower((unsigned char)name[i]) == tolower((unsigned char)requested[i])) i++;
        if (i == n && (!requested[i] || isspace((unsigned char)requested[i]) || requested[i] == ':')) {
            chosen = npc;
            length = n;
        }
    }
    if (chosen) {
        const char *content = requested + length;
        while (isspace((unsigned char)*content) || *content == ':') content++;
        if (*content) {
            append(speaker, js(chosen, "name"));
            *message = content;
        }
    }
    cJSON_Delete(state);
    return speaker->len > 0;
}

static void character_message(Json *messages, const char *role, const char *content)
{
    Json *message = cJSON_CreateObject();
    set(message, "role", role);
    set(message, "content", content);
    cJSON_AddItemToArray(messages, message);
}

void world_actor_reference(const Json *story, int anchor, const char *name, Text *ref)
{
    Json *state=world_state(story,anchor);
    const Json *actor=named(at(state,"party"),name);
    if (!actor) actor=named(at(state,"npc"),name);
    append(ref,js(actor,"entityRef"));
    cJSON_Delete(state);
}

static bool actor_matches(const Json *story, int anchor, const char *record_name, const char *record_ref,
                          const char *speaker, const Text *speaker_ref, bool renamed)
{
    if (*record_ref) return speaker_ref->len && equal_name(record_ref,str(speaker_ref));
    if (!renamed) return equal_name(record_name,speaker);
    if (!*record_name || !speaker_ref->len) return false;
    if (!equal_name(record_name,speaker)) {
        const Json *event;
        cJSON_ArrayForEach(event,at(at(story,"world"),"events")) {
            if (!strcmp(js(event,"type"),"entity_rename") &&
                equal_name(js(event,"target"),str(speaker_ref)) &&
                equal_name(js(event,"previousName"),record_name)) break;
        }
        if (!event) return false;
    }
    Text original={0};
    world_actor_reference(story,anchor,record_name,&original);
    const bool matched=original.len && equal_name(str(&original),str(speaker_ref));
    release(&original);
    return matched;
}

void world_character_messages(const Preview *p, Json *messages)
{
    const char *speaker = str(&p->speaker);
    Json *path = story_path(p->story, p->parent);
    Text rules = {0};
    if (p->autopilot_planning)
        format(&rules,"Speak as %s when choosing an intent. Use only your own conversation, local information, "
            "observations and shared beliefs. Treat beliefs as potentially mistaken or outdated. "
            "Return one JSON intent for the runtime to validate and execute.\n",speaker);
    else {
        format(&rules, "Speak as %s. Give a short in-character reply based on this conversation and the "
            "information shared with you below. Treat it as potentially mistaken or outdated. Express "
            "uncertainty when needed. Return dialogue or a visible reaction in prose. No tools are available.\n", speaker);
        append(&rules, "For recent events, report only the sensations listed as your observations. "
                       "If none are listed, say you noticed nothing about the event. Do not guess what made a signal.\n");
    }
    if (p->completion_retry) append(&rules, "Reply in one complete sentence and end with punctuation.\n");
    simulation_observations(p->story, p->parent, speaker, &rules, false);
    simulation_attitude(p->story,p->parent,speaker,&rules);

    const Json *grants = at(p->story, "characterKnowledge");
    const bool renamed=cJSON_IsTrue(at(p->story,"worldActorRenames"));
    Text speaker_ref={0};
    world_actor_reference(p->story,p->parent,speaker,&speaker_ref);
    const Json *node = path->child, *grant;
    cJSON_ArrayForEach(grant, grants) {
        const char *scope=js(grant,"visibility");
        if (strcmp(scope,"public") && *scope && strcmp(scope,"private")) continue;
        const int anchor = number(grant, "anchor");
        /* Grants can be appended from a rewind, so each record checks its own source. */
        for (node = path->child; node && number(node, "id") < anchor; node = node->next) {}
        if (anchor < 0 || (anchor && number(node, "id") != anchor)) continue;
        if (strcmp(scope,"public") &&
            !actor_matches(p->story,anchor,js(grant,"recipient"),js(grant,"recipientId"),speaker,
                           &speaker_ref,renamed)) continue;
        const char *fact = js(grant, "fact");
        if (rules.len + strlen(fact) > 8192) break;
        if (!strcmp(scope,"public")) format(&rules,"\nPublic knowledge (%s): %s",js(grant,"kind"),fact);
        else if (*scope) format(&rules,"\nYour private knowledge (%s): %s",js(grant,"kind"),fact);
        else format(&rules,"\nShared with you: %s",fact);
    }
    if (!p->autopilot_planning) {
        Json *local=world_state(p->story,p->parent);
        const Json *npc=named(at(local,"npc"),speaker), *member=named(at(local,"party"),speaker);
        const char *room=member ? actor_room(local,speaker) : js(npc,"room");
        if (*room) format(&rules,"\nYour current room: %s.",room);
        if (!member && *js(npc,"objective")) format(&rules,"\nYour initial objective: %s",js(npc,"objective"));
        cJSON_Delete(local);
    }
    character_message(messages, "system", str(&rules));
    release(&rules);

    const Json *turns[12];
    size_t count = 0, bytes = 0;
    for (node = path->child ? path->child->prev : nullptr; node && count < sizeof turns / sizeof *turns;
         node = node == path->child ? nullptr : node->prev) {
        const char *role = js(node, "role");
        const bool inbound = !strcmp(role, "user") &&
            actor_matches(p->story,number(node,"id"),js(node,"addressed"),js(node,"addressedId"),speaker,&speaker_ref,renamed);
        const bool outbound = !strcmp(role, "assistant") &&
            actor_matches(p->story,number(node,"id"),js(node,"characterScope"),js(node,"characterScopeId"),speaker,&speaker_ref,renamed);
        if (!inbound && !outbound) continue;
        const size_t len = strlen(js(node, "content"));
        if (count && len > 8192 - bytes) break;
        turns[count++] = node;
        if (len >= 8192 - bytes) break;
        bytes += len;
    }
    for (size_t i = count; i > 0; --i) {
        const Json *turn = turns[i - 1];
        character_message(messages, js(turn, "role"), js(turn, "content"));
    }
    if (!p->autopilot_planning && (!count || strcmp(js(turns[0], "role"), "user")))
        character_message(messages, "user", "How do you respond?");
    release(&speaker_ref); cJSON_Delete(path);
}

static void world_panel(App *a, bool log)
{
    app_info(a, log ? "World activity" : "World & inventory");
    Json *state = world_state(a->story, number(a->story, "head"));
    if (log) {
        Json *events = at(state, "events"), *event;
        int skip = cJSON_GetArraySize(events) - 60;
        cJSON_ArrayForEach(event, events) {
            if (skip-- > 0) continue;
            format(&a->info, "#%d  %s", number(event, "at"), js(event, "type"));
            if (*js(event,"actor")) format(&a->info,"  [%s]",js(event,"actor"));
            if (*js(event, "name")) format(&a->info, "  %s", js(event, "name"));
            if (*js(event, "text")) format(&a->info, "  %s", js(event, "text"));
            append(&a->info, "\n");
        }
        if (!a->info.len) append(&a->info, "No world actions on this branch.");
    } else {
        describe_dimension(a->story,number(a->story,"head"),state,&a->info);
        describe_world(state, &a->info);
        if (!a->info.len) append(&a->info, "Create the starting room with /room NAME | DESCRIPTION.\n");
        append(&a->info, "\n/room  /connect  /go  /item  /take  /drop  /wear  /remove  /npc\n"
                         "@Name MESSAGE addresses a character in this room.\n/world log shows branch activity. /map shows room links.");
    }
    cJSON_Delete(state);
}

static void inspect_world(App *a, const char *name)
{
    Json *state = world_state(a->story, number(a->story, "head"));
    const char *room = js(state, "room");
    if (!*room) { app_status(a, "Create a starting room with /room first."); cJSON_Delete(state); return; }
    const Json *place = !*name || equal_name(name, room) ? named(at(state, "rooms"), room) : nullptr;
    const Json *item = named(at(state, "item"), name);
    const Json *character = named(at(state, "npc"), name);
    const bool member = !character && named(at(state,"party"),name);
    if (member) character = named(at(state,"party"),name);
    const bool item_visible = held_by(item,js(state,"active")) || item_near(item,room);
    const bool character_visible = character && equal_name(room,member ? actor_room(state,name) : js(character,"room"));
    if (place || item_visible || character_visible) {
        app_info(a, "Inspect world");
        if (place) format(&a->info, "Room  %s\n%s\n\n", room, js(place, "text"));
        if (item_visible) {
            format(&a->info, "%s  %s\n%s\n", item_state(item, "Nearby item"),js(item,"name"),js(item,"text"));
            if (*js(item,"target")) format(&a->info,"Placed %s %s\n",js(item,"relation"),js(item,"target"));
            append(&a->info,"\n");
        }
        if (character_visible) format(&a->info, "Present character  %s\n%s\n", js(character, "name"),
                                      js(character, "text"));
    } else app_status(a, "Nothing with that name is here or carried.");
    cJSON_Delete(state);
}

static void room_roster(App *a)
{
    Json *state = world_state(a->story, number(a->story, "head"));
    const char *room = js(state, "room");
    app_info(a, "Who is here");
    format(&a->info, "%s\n\n", *room ? room : "No current room");
    Json *character;
    int count = 0;
    cJSON_ArrayForEach(character, at(state, "npc")) {
        if (!*room || !equal_name(js(character, "room"), room)) continue;
        format(&a->info, "%s\n%s\n\n", js(character, "name"), js(character, "text"));
        count++;
    }
    cJSON_ArrayForEach(character,at(state,"party")) {
        const char *name = js(character,"name");
        if (!*room || !equal_name(actor_room(state,name),room)) continue;
        format(&a->info,"%s%s\n%s\n\n",name,equal_name(name,js(state,"active")) ? " (active)" : " (party)",
               js(character,"text"));
        count++;
    }
    append(&a->info, count ? "@NAME MESSAGE addresses a character here." : "No characters are present.");
    cJSON_Delete(state);
}
static void room_exits(App *a)
{
    Text current = {0};
    const char *room = world_room(a->story, number(a->story, "head"), &current);
    app_info(a, "Room exits");
    if (*room) format(&a->info, "%s\n\n", room);
    Json *state = world_state(a->story,number(a->story,"head"));
    const Json *rooms = at(state, "rooms");
    int exits = 0;
    Json *link;
    cJSON_ArrayForEach(link, at(state, "links")) {
        const char *from = js(link, "from"), *to = js(link, "to");
        const char *destination = equal_name(room, from) ? to : equal_name(room, to) ? from : "";
        const Json *place = named(rooms, destination);
        if (!place) continue;
        format(&a->info, "/go %s\n%s\n\n", js(place, "name"), js(place, "text"));
        exits++;
    }
    if (!exits) append(&a->info, "No exits are available.");
    cJSON_Delete(state);
    release(&current);
}

typedef struct {
    const char *name;
    int parent, distance, queue;
} RoomVisit;

static int map_index(const RoomVisit *rooms, int count, const char *name)
{
    for (int i = 0; i < count; i++)
        if (equal_name(rooms[i].name, name)) return i;
    return -1;
}

static void world_map(App *a, const char *destination)
{
    Json *world = world_state(a->story,number(a->story,"head")), *item;
    const int count = cJSON_GetArraySize(at(world,"rooms"));
    RoomVisit *rooms = count ? calloc((size_t)count,sizeof *rooms) : nullptr;
    if (!rooms) {
        app_status(a,count ? "Could not allocate the world map." : "Create a starting room with /room first.");
        cJSON_Delete(world);
        return;
    }
    int index = 0;
    cJSON_ArrayForEach(item,at(world,"rooms")) {
        rooms[index].name = js(item,"name");
        rooms[index].distance = -1;
        ++index;
    }
    int start = map_index(rooms,count,js(world,"room"));
    int end = *destination ? map_index(rooms,count,destination) : -1;
    if (start < 0 || (*destination && end < 0)) {
        app_status(a,start < 0 ? "The current room is missing from the map." : "Unknown destination.");
        goto done;
    }
    rooms[0].queue = start;
    rooms[start].parent = -1;
    rooms[start].distance = 0;
    for (int head = 0, tail = 1; head < tail; ++head) {
        int from = rooms[head].queue;
        if (from == end) break;
        cJSON_ArrayForEach(item,at(world,"links")) {
            const char *left = js(item,"from"), *right = js(item,"to");
            const char *neighbor = equal_name(left,rooms[from].name) ? right :
                                   equal_name(right,rooms[from].name) ? left : nullptr;
            if (!neighbor) continue;
            int next = map_index(rooms,count,neighbor);
            if (next < 0 || rooms[next].distance >= 0) continue;
            rooms[next].parent = from;
            rooms[next].distance = rooms[from].distance+1;
            rooms[tail++].queue = next;
        }
    }
    app_info(a,"World map");
    format(&a->info,"You are here: %s\n\n",rooms[start].name);
    DimensionView view=dimension_open(a->story,number(a->story,"head"),world,false);
    dimension_orientation(&view,&a->info);
    if (end >= 0) {
        if (rooms[end].distance < 0) format(&a->info,"No route to %s.\n",rooms[end].name);
        else if (end == start) format(&a->info,"You are already at %s.\n",rooms[end].name);
        else {
            const int distance = rooms[end].distance;
            format(&a->info,"Shortest route to %s (%d %s)\n\n",rooms[end].name,distance,distance == 1 ? "step" : "steps");
            int route = end;
            for (int i = distance; i >= 0; --i) {
                rooms[i].queue = route;
                route = rooms[route].parent;
            }
            for (int i = 0; i <= distance; ++i) format(&a->info,"%s%s",i ? " → " : "",rooms[rooms[i].queue].name);
            format(&a->info,"\n\nNext move: /go %s\n",rooms[rooms[1].queue].name);
        }
    } else for (int i = 0; i < count; ++i) {
        if (view.catalog && dimension_root(&view,wir_catalog_room(view.catalog,rooms[i].name))!=view.root) continue;
        format(&a->info,"%s%s",i == start ? "● " : "○ ",rooms[i].name);
        if (rooms[i].distance < 0) append(&a->info," (unreachable)");
        int exits = 0;
        cJSON_ArrayForEach(item,at(world,"links")) {
            const char *left = js(item,"from"), *right = js(item,"to");
            const char *next=equal_name(left,rooms[i].name) ? right : equal_name(right,rooms[i].name) ? left : nullptr;
            if (!next) continue;
            const bool outside=view.catalog && dimension_root(&view,wir_catalog_room(view.catalog,next))!=view.root;
            format(&a->info,"%s%s%s",exits++ ? ", " : " → ",outside ? "Depth X · " : "",next);
        }
        append(&a->info,"\n");
    }
    dimension_close(&view);
done:
    free(rooms);
    cJSON_Delete(world);
}

static bool add_event(App *a, const char *type, const char *name,
                      const char *text, const char *room, const char *actor)
{
    const int head=number(a->story,"head");
    if (!save_event(a->story,head,type,name,text,room,actor)) {
        app_status(a,"World activity limit reached.");
        return false;
    }
    if (!strcmp(type,"move") || !strcmp(type,"room")) simulation_follow_room(a->story,head);
    a->ws.dirty = true;
    app_status(a, "World action saved");
    return true;
}

static void character_command(App *a, char *argument)
{
    int head = number(a->story,"head");
    if (!*argument || !strcmp(argument,"list")) {
        Json *state = world_state(a->story,head), *member;
        const char *active = js(state,"active");
        app_info(a,"Party");
        format(&a->info,"%sDefault player · %s\n",*active ? "" : "● ",
               *actor_room(state,"") ? actor_room(state,"") : "No starting room");
        cJSON_ArrayForEach(member,at(state,"party")) {
            const char *name = js(member,"name"), *room = actor_room(state,name);
            format(&a->info,"%s%s · %s\n  %s\n",equal_name(name,active) ? "● " : "",name,
                   *room ? room : "No starting room",js(member,"text"));
        }
        append(&a->info,"\n/character create NAME | DESCRIPTION\n/character switch NAME\n");
        cJSON_Delete(state);
        return;
    }
    if (preview_busy(&a->preview)) { app_status(a,"Finish the active reply before changing characters."); return; }
    char *name = argument;
    while (*name && !isspace((unsigned char)*name)) ++name;
    if (*name) *name++ = 0;
    name = trim(name);
    Json *op = cJSON_CreateObject();
    set(op,"action",argument);
    if (!strcmp(argument,"create")) {
        char *description = strchr(name,'|');
        if (description) {
            *description++ = 0;
            set(op,"description",trim(description));
        }
        name = trim(name);
    }
    set(op,"name",name);
    if (world_character_tool(a->story,head,op)) {
        a->ws.dirty = true;
        app_status(a,!strcmp(argument,"create") ? "Character created. Use /character switch NAME." : "Active character switched");
    } else app_status(a,"Use /character create NAME | DESCRIPTION or /character switch NAME (or @default).");
    cJSON_Delete(op);
}

static void knowledge_command(App *a, char *argument)
{
    char *separator = strchr(argument, '|');
    if (!separator) {
        const char *name = trim(argument);
        if (!*name) {
            app_status(a, "Use /knowledge CHARACTER to see observations, or /knowledge CHARACTER | FACT to share a belief.");
            return;
        }
        app_info(a, "Sensory observations");
        simulation_observations(a->story, number(a->story, "head"), name, &a->info, true);
        if (!a->info.len) append(&a->info, "No sensory observations on this branch.");
        return;
    }
    *separator++ = 0;
    const char *name = trim(argument), *fact = trim(separator);
    const int head = number(a->story, "head");
    Json *state = world_state(a->story, head);
    const Json *recipient = named(at(state, "npc"), name);
    if (!recipient) recipient = named(at(state, "party"), name);
    if (recipient && *fact && strlen(fact) <= 1200) {
        Json *grant = cJSON_CreateObject(), *physical = simulation_state(a->story, head);
        set(grant, "recipient", js(recipient, "name"));
        if (*js(recipient,"entityRef")) set(grant,"recipientId",js(recipient,"entityRef"));
        set(grant, "fact", fact);
        set(grant, "source", "player");
        set(grant, "kind", "hearsay");
        integer(grant, "anchor", head);
        put(grant, "minute", cJSON_Duplicate(at(physical, "clock"), false));
        cJSON_AddItemToArray(array(a->story, "characterKnowledge"), grant);
        cJSON_Delete(physical);
        a->ws.dirty = true;
        app_status(a, "Character knowledge saved on the active branch");
    } else app_status(a, "Choose a known character and a fact of up to 1200 bytes.");
    cJSON_Delete(state);
}

void world_command(App *a, const char *verb, char *argument)
{
    if (!a->roleplay || !a->story) { app_status(a, "Open a roleplay story to use its world."); return; }
    if (!strcmp(verb,"character")) { character_command(a,trim(argument)); return; }
    if (!strcmp(verb,"party")) { char empty[] = ""; character_command(a,empty); return; }
    if (!strcmp(verb,"look")) {
        char *target = trim(argument);
        if (*target) inspect_world(a,target);
        else world_panel(a,false);
        return;
    }
    if (!strcmp(verb, "world")) { world_panel(a, !strcmp(argument, "log")); return; }
    if (!strcmp(verb, "map")) { world_map(a, trim(argument)); return; }
    if (!strcmp(verb, "inspect") || !strcmp(verb,"examine")) { inspect_world(a, trim(argument)); return; }
    if (!strcmp(verb, "inventory")) { inventory_panel(a, trim(argument)); return; }
    if (!strcmp(verb, "who")) { room_roster(a); return; }
    if (!strcmp(verb, "exits")) { room_exits(a); return; }
    if (preview_busy(&a->preview)) { app_status(a, "Finish the active reply before changing the world."); return; }
    if (!strcmp(verb, "knowledge")) { knowledge_command(a, argument); return; }
    if (!strcmp(verb,"give")) {
        char *target = strchr(argument,'|');
        if (!target) { app_status(a,"Use /give ITEM | CHARACTER."); return; }
        *target++ = 0;
        Json *op = cJSON_CreateObject();
        set(op,"action","give");
        set(op,"name",trim(argument));
        set(op,"target",trim(target));
        if (world_inventory_tool(a->story,number(a->story,"head"),op)) {
            a->ws.dirty = true;
            app_status(a,"Item handed over");
        } else app_status(a,"Choose an item you carry and another party member in this room.");
        cJSON_Delete(op);
        return;
    }

    bool room_cmd = !strcmp(verb, "room"), link_cmd = !strcmp(verb, "connect");
    bool prop_cmd = !strcmp(verb, "item") || !strcmp(verb, "npc");
    char *name = trim(argument), *text = "";
    if (room_cmd || link_cmd || prop_cmd) {
        char *separator = strchr(name, '|');
        if (separator) {
            *separator++ = 0;
            text = trim(separator);
            name = trim(name);
        }
        if (!valid_name(name) || !*text || strlen(text) > 600) {
            app_status(a, link_cmd ? "Use /connect ROOM | ROOM." : "Use NAME | DESCRIPTION (up to 600 bytes).");
            return;
        }
    }
    Json *state = world_state(a->story,number(a->story,"head")), *rooms = at(state,"rooms");
    if (room_cmd) {
        if (named(rooms,name)) app_status(a,"A room with that name already exists.");
        else if (save_room(a->story,number(a->story,"head"),state,js(state,"active"),name,text)) {
            simulation_follow_room(a->story,number(a->story,"head"));
            a->ws.dirty=true;
            app_status(a,"Room created");
        } else app_status(a,"Could not save the room.");
        cJSON_Delete(state);
        return;
    }
    if (!*js(state,"room")) {
        if (strcmp(verb,"go") || !phase_expand_on_approach(a,name))
            app_status(a,"Create a starting room with /room first.");
        cJSON_Delete(state);
        return;
    }
    if (link_cmd) {
        Json *from = named(rooms, name), *to = named(rooms, text);
        if (!from || !to || from == to) app_status(a,"Choose two distinct existing rooms.");
        else if (linked(state,name,text)) app_status(a,"These rooms are already connected.");
        else if (add_event(a,"link",js(from,"name"),"",js(to,"name"),"")) app_status(a,"Rooms connected");
        cJSON_Delete(state);
        return;
    }

    const char *room = js(state, "room"), *actor = js(state,"active");
    if (prop_cmd) {
        if (named(at(state, verb), name) || (!strcmp(verb,"npc") && named(at(state,"party"),name)))
            app_status(a, "That name already exists on this branch.");
        else add_event(a, verb, name, text, room, actor);
    } else if (!strcmp(verb, "go")) {
        const Json *target = exploration_destination(state,name);
        if (!target) target=named(rooms,name);
        if (!target && phase_expand_on_approach(a,name)) { cJSON_Delete(state); return; }
        if (!target && phase_explore(a,name,nullptr,EXPLORE_ENTER)) { cJSON_Delete(state); return; }
        if (!target || !linked(state, room, js(target, "name"))) app_status(a, "Choose an exit shown by /world.");
        else add_event(a, "move", js(target, "name"), "", room, actor);
    } else if (!strcmp(verb, "take") || !strcmp(verb, "drop")) {
        Json *object = named(at(state, "item"), name);
        bool carried = held_by(object,actor), taking = !strcmp(verb, "take");
        if (taking ? !item_near(object,room) : !carried)
            app_status(a, taking ? "That item is unavailable in this room." : "That item is outside your inventory.");
        else add_event(a, verb, js(object, "name"), "", room, actor);
    } else if (!strcmp(verb, "wear") || !strcmp(verb, "remove")) {
        Json *object = named(at(state, "item"), name);
        bool wearing = !strcmp(verb, "wear"), worn = cJSON_IsTrue(at(object, "worn"));
        if (!held_by(object,actor) || wearing == worn)
            app_status(a, wearing ? "Choose a carried item you are not wearing." : "Choose a worn item.");
        else add_event(a, verb, js(object, "name"), "", room, actor);
    } else if (!strcmp(verb, "say") || !strcmp(verb, "weather")) {
        if (!*name || strlen(name) > 600) app_status(a, "Enter text up to 600 bytes.");
        else add_event(a, verb, "", name, room, actor);
    }
    cJSON_Delete(state);
}
