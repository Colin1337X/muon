#include "neutrino.h"

#include <stdio.h>
#include <string.h>

static Json *load(Workspace *ws, const char *data)
{
    Text error = {0};
    Json *story = workspace_import_data(ws, "fixture.json", data, strlen(data), &error);
    release(&error);
    return story;
}

int main(void)
{
    Workspace ws = {.root = cJSON_CreateObject()};
    put(ws.root, "stories", cJSON_CreateArray());
    const char *card = "{\"spec\":\"chara_card_v3\",\"data\":{\"name\":\"Rowan\",\"description\":\"Keeper\","
        "\"first_mes\":\"Welcome {{user}}.\",\"alternate_greetings\":[\"Hello.\"],"
        "\"character_book\":{\"entries\":[{\"keys\":[\"lamp\"],\"content\":\"Try the shelf.\","
        "\"enabled\":true,\"position\":\"after_char\"}]}}}";
    Json *character = load(&ws, card);
    const char *chat = "{\"chat_metadata\":{\"chat_name\":\"Night Shift\",\"integrity\":\"old\"},"
        "\"user_name\":\"unused\",\"character_name\":\"unused\"}\r\n"
        "{\"name\":\"Rowan\",\"is_user\":false,\"mes\":\"Chosen\",\"swipe_id\":1,\"swipes\":[\"Other\",\"Chosen\"],"
        "\"extra\":{\"reasoning\":\"Measured\"},\"send_date\":\"2026-01-01\"}\r\n"
        "{\"name\":\"Kite\",\"is_user\":true,\"mes\":\"Check it\"}\r\n"
        "{\"name\":\"Notice\",\"is_system\":true,\"mes\":\"Private note\"}\r\n";
    Json *story = load(&ws, chat);
    bool ok = character && story && !strcmp(js(story, "title"), "Night Shift") &&
        !strcmp(js(at(story, "card"), "description"), "Keeper") &&
        !strcmp(js(at(story, "persona"), "name"), "Kite") &&
        !strcmp(js(story_pick(story, 2), "reasoning"), "Measured") &&
        cJSON_IsTrue(at(story_pick(story, 4), "hidden"));
    Text exported = {0};
    ok &= story_export_tavern(story, number(story, "head"), "chat", &exported);
    Json *restored = load(&ws, str(&exported));
    ok &= restored && number(restored, "head") == 4 &&
        !strcmp(js(story_pick(restored, 1), "content"), "Other") &&
        !strcmp(js(story_pick(restored, 2), "content"), "Chosen") &&
        !strcmp(js(story_pick(restored, 3), "speaker"), "Kite") &&
        !at(at(restored, "chat_metadata"), "integrity");
    clear(&exported);
    ok &= story_export_tavern(story, number(story, "head"), "card", &exported);
    Json *new_card = cJSON_Parse(str(&exported));
    ok &= !strcmp(js(new_card, "spec"), "chara_card_v3") &&
        cJSON_GetArraySize(at(at(new_card, "data"), "alternate_greetings")) == 1;
    cJSON_Delete(new_card);
    clear(&exported);
    ok &= story_export_tavern(story, number(story, "head"), "lore", &exported);
    Json *world = cJSON_Parse(str(&exported));
    ok &= story_lorebook(world) && number(at(at(world, "entries"), "0"), "position") == 1 &&
        cJSON_GetArraySize(at(at(at(world, "entries"), "0"), "key")) == 1;
    cJSON_Delete(world);
    put(story, "lore", cJSON_Parse("{\"entries\":{\"9\":{\"key\":[\"sea\"],\"content\":\"Rocky coast\","
        "\"uid\":9,\"position\":1,\"order\":100,\"disable\":true}}}"));
    clear(&exported);
    ok &= story_export_tavern(story, number(story, "head"), "card", &exported);
    new_card = cJSON_Parse(str(&exported));
    const Json *entries = at(at(at(new_card, "data"), "character_book"), "entries");
    const Json *attached = cJSON_GetArrayItem(entries, 1);
    ok &= cJSON_GetArraySize(entries) == 2 && !strcmp(js(attached, "position"), "after_char") &&
        cJSON_IsFalse(at(attached, "enabled"));
    cJSON_Delete(new_card);
    Json *one = load(&ws, "{\"name\":\"Rowan\",\"is_user\":false,\"mes\":\"A single line\"}");
    ok &= one && !strcmp(js(story_pick(one, 1), "content"), "A single line");
    const int before = cJSON_GetArraySize(at(ws.root, "stories"));
    ok &= !load(&ws, "{\"name\":\"Rowan\",\"is_user\":false,\"mes\":\"Valid\"}\n{bad}") &&
        before == cJSON_GetArraySize(at(ws.root, "stories"));
    release(&exported);
    cJSON_Delete(ws.root);
    if (!ok) fputs("SillyTavern round trip failed.\n", stderr);
    return ok ? 0 : 1;
}
