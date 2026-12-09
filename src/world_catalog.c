#include "world_compile.h"

#include <ctype.h>
#include <stdlib.h>
#include <string.h>

typedef enum {
    BY_NAME, BY_TYPE, BY_PARENT, BY_ALIAS, BY_TAG, BY_ROOM, BY_MATERIAL,
    BY_HOLDER, BY_RELATION, BY_SOURCE, BY_NEIGHBOR
} Field;

typedef struct {
    const char *key;
    size_t ordinal;
    Field field;
} Posting;

enum { WORD_BYTES = 32, INSPECT_LIMIT = 20, SEARCH_TERMS = 8 };
typedef struct {
    char key[WORD_BYTES+1];
    size_t ordinal;
} Word;

struct WirCatalog {
    const Json *document;
    const Json **entries;
    size_t count;
    WorldIndex refs;
    Posting *postings;
    size_t posted, posting_capacity;
    Word *words;
    size_t word_count, word_capacity;
    bool indexed_words;
};

static unsigned char fold(unsigned char byte)
{
    return byte>='A' && byte<='Z' ? (unsigned char)(byte-'A'+'a') : byte;
}

static int compare_key(const char *a, const char *b)
{
    while (*a && fold((unsigned char)*a)==fold((unsigned char)*b)) { ++a; ++b; }
    return (int)fold((unsigned char)*a)-(int)fold((unsigned char)*b);
}

static bool contains(const char *text, const char *query)
{
    for (;*text;++text) {
        const char *a=text, *b=query;
        while (*a && *b && fold((unsigned char)*a)==fold((unsigned char)*b)) { ++a; ++b; }
        if (!*b) return true;
    }
    return !*query;
}

static void *expand(void *memory, size_t *capacity, size_t element)
{
    size_t next=*capacity ? *capacity : 64;
    if (*capacity) {
        if (next>SIZE_MAX/2) return nullptr;
        next*=2;
    }
    if (next>SIZE_MAX/element) return nullptr;
    void *replacement=realloc(memory,next*element);
    if (replacement) *capacity=next;
    return replacement;
}

static bool post(WirCatalog *catalog, Field field, const char *key, size_t ordinal)
{
    if (!*key) return true;
    if (catalog->posted==catalog->posting_capacity) {
        Posting *next=expand(catalog->postings,&catalog->posting_capacity,sizeof *next);
        if (!next) return false;
        catalog->postings=next;
    }
    catalog->postings[catalog->posted++]=(Posting){key,ordinal,field};
    return true;
}

static int compare_post(const void *first, const void *second)
{
    const Posting *a=first, *b=second;
    if (a->field!=b->field) return (int)a->field-(int)b->field;
    const int order=compare_key(a->key,b->key);
    if (order) return order;
    return (a->ordinal>b->ordinal)-(a->ordinal<b->ordinal);
}

static bool index_entry(WirCatalog *catalog, const WorldIndex *facts, const Json *entry, size_t ordinal)
{
    static const struct { const char *key; Field field; } properties[]={
        {"name",BY_NAME},{"type",BY_TYPE},{"parent",BY_PARENT},{"room",BY_ROOM},{"location",BY_ROOM},
        {"locationRef",BY_ROOM},
        {"material",BY_MATERIAL},{"carriedBy",BY_HOLDER},{"ownerRef",BY_HOLDER},{"owner",BY_HOLDER},
        {"fact",BY_SOURCE},{"from",BY_NEIGHBOR},{"to",BY_NEIGHBOR}
    };
    for (size_t i=0;i<sizeof properties/sizeof *properties;++i)
        if (!post(catalog,properties[i].field,js(entry,properties[i].key),ordinal)) return false;
    const Json *item;
    cJSON_ArrayForEach(item,at(entry,"aliases"))
        if (cJSON_IsString(item) && !post(catalog,BY_ALIAS,item->valuestring,ordinal)) return false;
    cJSON_ArrayForEach(item,at(entry,"tags"))
        if (cJSON_IsString(item) && !post(catalog,BY_TAG,item->valuestring,ordinal)) return false;
    const Json *provenance=at(entry,"provenance"), *metadata=at(entry,"properties");
    const Json *fact=world_index_find(facts,js(entry,"fact"),nullptr);
    return post(catalog,BY_SOURCE,js(fact,"source"),ordinal) &&
        post(catalog,BY_SOURCE,js(provenance,"ref"),ordinal) &&
        post(catalog,BY_SOURCE,js(provenance,"fact"),ordinal) &&
        post(catalog,BY_SOURCE,js(provenance,"title"),ordinal) &&
        (strcmp(js(entry,"type"),"relationship") ||
            (post(catalog,BY_RELATION,js(metadata,"from"),ordinal) &&
             post(catalog,BY_RELATION,js(metadata,"to"),ordinal)));
}

WirCatalog *wir_catalog_open(const Json *document)
{
    if (cJSON_IsTrue(at(document,"indexError"))) return nullptr;
    WirCatalog *catalog=calloc(1,sizeof *catalog);
    if (!catalog) return nullptr;
    WorldIndex facts={0};
    catalog->document=document;
    const Json *entities=at(document,"entities"), *edges=at(document,"connections"), *entry;
    const size_t entities_count=(size_t)cJSON_GetArraySize(entities);
    catalog->count=entities_count+(size_t)cJSON_GetArraySize(edges);
    if (catalog->count>SIZE_MAX/sizeof *catalog->entries) goto failed;
    catalog->entries=catalog->count ? malloc(catalog->count*sizeof *catalog->entries) : nullptr;
    if ((catalog->count && !catalog->entries) || !world_index_open(&catalog->refs,entities_count)) goto failed;
    const Json *evidence=at(document,"facts");
    if (evidence && !world_index_open(&facts,(size_t)cJSON_GetArraySize(evidence))) goto failed;
    cJSON_ArrayForEach(entry,evidence) world_index_add(&facts,js(entry,"ref"),nullptr,entry);
    size_t ordinal=0;
    cJSON_ArrayForEach(entry,entities) {
        catalog->entries[ordinal]=entry;
        if (*js(entry,"ref")) world_index_add(&catalog->refs,js(entry,"ref"),nullptr,entry);
        if (!index_entry(catalog,&facts,entry,ordinal++)) goto failed;
    }
    cJSON_ArrayForEach(entry,edges) {
        catalog->entries[ordinal]=entry;
        if (!post(catalog,BY_NEIGHBOR,js(entry,"from"),ordinal) ||
            !post(catalog,BY_NEIGHBOR,js(entry,"to"),ordinal)) goto failed;
        ++ordinal;
    }
    if (catalog->posted>1) qsort(catalog->postings,catalog->posted,sizeof *catalog->postings,compare_post);
    size_t used=0;
    for (size_t i=0;i<catalog->posted;++i)
        if (!used || compare_post(&catalog->postings[used-1],&catalog->postings[i]))
            catalog->postings[used++]=catalog->postings[i];
    catalog->posted=used;
    world_index_close(&facts);
    return catalog;
failed:
    world_index_close(&facts);
    wir_catalog_close(catalog);
    return nullptr;
}

void wir_catalog_close(WirCatalog *catalog)
{
    if (!catalog) return;
    world_index_close(&catalog->refs);
    free(catalog->entries);
    free(catalog->postings);
    free(catalog->words);
    free(catalog);
}

const Json *wir_catalog_entity(const WirCatalog *catalog, const char *ref)
{
    return catalog && *ref ? world_index_find(&catalog->refs,ref,nullptr) : nullptr;
}

static size_t posting_start(const WirCatalog *catalog, Field field, const char *key)
{
    size_t lo=0, hi=catalog->posted;
    const Posting match={key,0,field};
    while (lo<hi) {
        const size_t mid=lo+(hi-lo)/2;
        if (compare_post(&catalog->postings[mid],&match)<0) lo=mid+1;
        else hi=mid;
    }
    return lo;
}

static bool posting_matches(const WirCatalog *catalog, size_t at, Field field, const char *key)
{
    return at<catalog->posted && catalog->postings[at].field==field &&
        !compare_key(catalog->postings[at].key,key);
}

bool wir_catalog_has_name(const WirCatalog *catalog, const char *name, const char *type)
{
    if (!catalog) return false;
    for (size_t i=posting_start(catalog,BY_NAME,name);posting_matches(catalog,i,BY_NAME,name);++i) {
        const char *kind=js(catalog->entries[catalog->postings[i].ordinal],"type");
        if (!strcmp(type,kind) || (wir_place_leaf(type) && wir_place_leaf(kind))) return true;
    }
    return false;
}

static const Json *nth_posting(const WirCatalog *catalog, Field field, const char *key, size_t index)
{
    if (!catalog || !*key) return nullptr;
    const size_t first=posting_start(catalog,field,key);
    if (index>=catalog->posted-first || !posting_matches(catalog,first+index,field,key)) return nullptr;
    return catalog->entries[catalog->postings[first+index].ordinal];
}

const Json *wir_catalog_child(const WirCatalog *catalog, const char *parent, size_t index)
{
    return nth_posting(catalog,BY_PARENT,parent,index);
}

const Json *wir_catalog_room(const WirCatalog *catalog, const char *name)
{
    for (size_t i=0;;++i) {
        const Json *entry=nth_posting(catalog,BY_NAME,name,i);
        if (!entry || wir_place_leaf(js(entry,"type"))) return entry;
    }
}

const Json *wir_catalog_type(const WirCatalog *catalog, const char *type, size_t index)
{
    return nth_posting(catalog,BY_TYPE,type,index);
}

const Json *wir_catalog_neighbor(const WirCatalog *catalog, const char *room, size_t index)
{
    if (!catalog || !*room) return nullptr;
    const size_t first=posting_start(catalog,BY_NEIGHBOR,room);
    if (index>=catalog->posted-first || !posting_matches(catalog,first+index,BY_NEIGHBOR,room)) return nullptr;
    const Json *edge=catalog->entries[catalog->postings[first+index].ordinal];
    const char *other=!compare_key(room,js(edge,"from")) ? js(edge,"to") : js(edge,"from");
    return wir_catalog_entity(catalog,other);
}

static bool word_byte(unsigned char byte)
{
    return byte>=128 || isalnum(byte);
}

static const char *next_word(const char *text, char word[WORD_BYTES+1])
{
    while (*text && !word_byte((unsigned char)*text)) ++text;
    if (!*text) return nullptr;
    size_t size=0;
    bool too_long=false;
    while (*text && word_byte((unsigned char)*text)) {
        if (size<WORD_BYTES) word[size++]=(char)fold((unsigned char)*text);
        else too_long=true;
        ++text;
    }
    word[too_long ? 0 : size]=0;
    return text;
}

static bool index_text(WirCatalog *catalog, const char *text, size_t ordinal)
{
    char word[WORD_BYTES+1]={0};
    while ((text=next_word(text,word))) {
        if (!*word) continue;
        if (catalog->word_count==catalog->word_capacity) {
            Word *next=expand(catalog->words,&catalog->word_capacity,sizeof *next);
            if (!next) return false;
            catalog->words=next;
        }
        Word *row=&catalog->words[catalog->word_count++];
        memcpy(row->key,word,strlen(word)+1);
        row->ordinal=ordinal;
    }
    return true;
}

static int compare_word(const void *first, const void *second)
{
    const Word *a=first,*b=second;
    const int order=strcmp(a->key,b->key);
    if (order) return order;
    return (a->ordinal>b->ordinal)-(a->ordinal<b->ordinal);
}

static bool index_words(WirCatalog *catalog)
{
    if (catalog->indexed_words) return true;
    for (size_t i=0;i<catalog->count;++i) {
        const Json *entry=catalog->entries[i], *alias;
        if (!index_text(catalog,js(entry,"name"),i) || !index_text(catalog,js(entry,"description"),i)) goto failed;
        cJSON_ArrayForEach(alias,at(entry,"aliases"))
            if (cJSON_IsString(alias) && !index_text(catalog,alias->valuestring,i)) goto failed;
    }
    if (catalog->word_count>1) qsort(catalog->words,catalog->word_count,sizeof *catalog->words,compare_word);
    size_t used=0;
    for (size_t i=0;i<catalog->word_count;++i)
        if (!used || compare_word(&catalog->words[used-1],&catalog->words[i]))
            catalog->words[used++]=catalog->words[i];
    catalog->word_count=used;
    catalog->indexed_words=true;
    return true;
failed:
    free(catalog->words); catalog->words=nullptr;
    catalog->word_count=catalog->word_capacity=0;
    return false;
}

static size_t word_start(const WirCatalog *catalog, const char *key, size_t ordinal)
{
    size_t lo=0, hi=catalog->word_count;
    while (lo<hi) {
        const size_t mid=lo+(hi-lo)/2;
        const Word *word=&catalog->words[mid];
        const int order=strcmp(word->key,key);
        if (order<0 || (!order && word->ordinal<ordinal)) lo=mid+1;
        else hi=mid;
    }
    return lo;
}

static void row(const WirCatalog *catalog, const Json *entry, bool detail, Text *out)
{
    wir_render_entry(catalog->document,entry,wir_catalog_entity(catalog,js(entry,"parent")),detail,out);
}

static void page_footer(size_t total, size_t offset, Text *out)
{
    if (!total) append(out,"No matching entities.\n");
    else if (offset>=total) format(out,"No results at this offset. %zu matching entities.\n",total);
    else if (total-offset>INSPECT_LIMIT) format(out,"Showing %d of %zu. Next offset %zu.\n",INSPECT_LIMIT,total,offset+INSPECT_LIMIT);
}

static void search_words(WirCatalog *catalog, const char *query, size_t offset, Text *out)
{
    char keys[SEARCH_TERMS][WORD_BYTES+1];
    size_t terms=0;
    while (terms<SEARCH_TERMS && (query=next_word(query,keys[terms])) && *keys[terms]) ++terms;
    char extra[WORD_BYTES+1];
    if (!terms || (query && (terms<SEARCH_TERMS || next_word(query,extra)))) {
        append(out,"Use one to eight search words, up to 32 bytes each.\n"); return;
    }
    if (!index_words(catalog)) { append(out,"Text index allocation failed.\n"); return; }
    size_t root=0, start=0, candidates=SIZE_MAX;
    for (size_t i=0;i<terms;++i) {
        const size_t first=word_start(catalog,keys[i],0);
        const size_t count=word_start(catalog,keys[i],SIZE_MAX)-first;
        if (count<candidates) { candidates=count; start=first; root=i; }
    }
    size_t total=0;
    for (size_t i=start;i<start+candidates;++i) {
        const size_t ordinal=catalog->words[i].ordinal;
        bool matched=true;
        for (size_t j=0;j<terms;++j) {
            if (j==root) continue;
            const size_t found=word_start(catalog,keys[j],ordinal);
            if (found==catalog->word_count || catalog->words[found].ordinal!=ordinal ||
                strcmp(catalog->words[found].key,keys[j])) { matched=false; break; }
        }
        if (matched && total++>=offset && total-offset<=INSPECT_LIMIT) row(catalog,catalog->entries[ordinal],false,out);
    }
    page_footer(total,offset,out);
}

static size_t list_postings(const WirCatalog *catalog, Field field, const char *key,
                            size_t offset, size_t limit, Text *out)
{
    size_t total=0;
    for (size_t i=posting_start(catalog,field,key);posting_matches(catalog,i,field,key);++i) {
        const Json *entry=catalog->entries[catalog->postings[i].ordinal];
        const Json *neighbor=nullptr;
        if (field==BY_NEIGHBOR) {
            const char *other=!compare_key(key,js(entry,"from")) ? js(entry,"to") : js(entry,"from");
            neighbor=wir_catalog_entity(catalog,other);
            if (!neighbor) continue;
        }
        if (total++<offset || total-offset>limit) continue;
        if (neighbor) format(out,"  Connection: %s (%s)\n",js(neighbor,"name"),js(neighbor,"ref"));
        else row(catalog,entry,false,out);
    }
    return total;
}

void wir_catalog_query(WirCatalog *catalog, const char *query, size_t offset, Text *out)
{
    if (!catalog) { append(out,"Index allocation failed.\n"); return; }
    if (!strncmp(query,"find ",5)) { search_words(catalog,query+5,offset,out); return; }
    const Json *direct=wir_catalog_entity(catalog,query);
    if (direct) {
        if (!offset) {
            row(catalog,direct,true,out);
            list_postings(catalog,BY_NEIGHBOR,js(direct,"ref"),0,8,out);
        }
        const size_t total=list_postings(catalog,BY_PARENT,query,offset ? offset-1 : 0,
                                         offset ? INSPECT_LIMIT : INSPECT_LIMIT-1,out);
        page_footer(total+1,offset,out);
        return;
    }
    static const struct { const char *prefix; Field field; } filters[]={
        {"children ",BY_PARENT},{"neighbors ",BY_NEIGHBOR},{"type ",BY_TYPE},{"name ",BY_NAME},
        {"alias ",BY_ALIAS},{"tag ",BY_TAG},{"location ",BY_ROOM},{"material ",BY_MATERIAL},
        {"owner ",BY_HOLDER},{"relationships ",BY_RELATION},{"source ",BY_SOURCE}
    };
    for (size_t i=0;i<sizeof filters/sizeof *filters;++i) {
        const size_t n=strlen(filters[i].prefix);
        if (!strncmp(query,filters[i].prefix,n)) {
            page_footer(list_postings(catalog,filters[i].field,query+n,offset,INSPECT_LIMIT,out),offset,out);
            return;
        }
    }
    if (*query && strncmp(query,"search ",7)) {
        Field field=BY_NAME;
        if (!posting_matches(catalog,posting_start(catalog,field,query),field,query)) field=BY_ALIAS;
        if (!posting_matches(catalog,posting_start(catalog,field,query),field,query)) field=BY_TYPE;
        page_footer(list_postings(catalog,field,query,offset,INSPECT_LIMIT,out),offset,out);
        return;
    }
    const char *text=*query ? query+7 : "";
    size_t total=0;
    for (size_t i=0;i<catalog->count;++i) {
        const Json *entry=catalog->entries[i];
        if (!*js(entry,"ref") || (*text && !contains(js(entry,"name"),text) && !contains(js(entry,"description"),text))) continue;
        if (total++>=offset && total-offset<=INSPECT_LIMIT) row(catalog,entry,false,out);
    }
    page_footer(total,offset,out);
}
