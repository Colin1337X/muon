#include "parameter.h"
#include "physics_models.h"
#include <ctype.h>
#include <math.h>
#include <string.h>

const char parameter_event[] = "_sim_parameters";
enum { MAX_UNKNOWNS = 24, MAX_PROPERTIES = 256 };
#define FRICTION_LOW .18
#define FRICTION_HIGH .62
typedef enum { MASS, PARTITION, DRAIN, LOG_SCALE, BOND, TRACTION, SURFACE, PROP_STRENGTH, PROP_LOAD } Distribution;
typedef struct { const char *tool, *field, *unit; Distribution distribution; double low, high; bool reverse; } Rule;
static const Rule rules[] = {
    {"scene_body","mass_kg","kg",MASS,8,100,true},
    {"scene_place","assembly","preset",PARTITION,0,0,true},
    {"fluid","outlet_area","m²",DRAIN,.002,.025,false},
    {"scene_medium","sound_loss","dB per concentration-metre",LOG_SCALE,.001,.08,true},
    {"scene_medium","light_loss","dB per concentration-metre",LOG_SCALE,.001,.12,true},
    {"thermal3d","heat_capacity_j_k","J/K",LOG_SCALE,250,4000,true},
    {"bond","value","fictional score",BOND,-20,20,false},
    {"scene_surface","coefficient","ratio",SURFACE,FRICTION_LOW,FRICTION_HIGH,false},
    {"traction3d","coefficient","ratio",TRACTION,FRICTION_LOW,FRICTION_HIGH,false},
    {"prop_load","strength","fictional category",PROP_STRENGTH,0,0,false},
    {"prop_load","load","fictional category",PROP_LOAD,0,0,true}
};

bool parameter_map(double low, double high, unsigned roll, bool reverse, bool logarithmic, double *value)
{
    if (roll < 1 || roll > 20 || !isfinite(low) || !isfinite(high) || low > high || (logarithmic && low <= 0))
        return false;
    const unsigned rank = reverse ? 21-roll : roll;
    const double u = (rank-1)/19.0;
    if (rank == 1 || rank == 20) *value = rank == 1 ? low : high;
    else if (logarithmic) *value = fmin(high,fmax(low,exp((1-u)*log(low)+u*log(high))));
    else *value = low < 0 && high > 0 ? low*(1-u)+high*u : low+(high-low)*u;
    return isfinite(*value);
}

unsigned parameter_roll(const char *seed, int anchor)
{
    uint64_t stream = UINT64_C(14695981039346656037) ^ (uint32_t)anchor;
    for (const unsigned char *p = (const unsigned char *)seed; *p; ++p)
        stream = (stream ^ *p) * UINT64_C(1099511628211);
    const uint64_t threshold = (UINT64_C(0)-20)%20;
    for (;;) {
        uint64_t z = (stream += UINT64_C(0x9e3779b97f4a7c15));
        z = (z^(z>>30))*UINT64_C(0xbf58476d1ce4e5b9);
        z = (z^(z>>27))*UINT64_C(0x94d049bb133111eb);
        z ^= z>>31;
        if (z >= threshold) return (unsigned)(z%20)+1;
    }
}

static int direction(const Json *value)
{
    if (cJSON_IsString(value)) {
        const char *s = value->valuestring;
        return !strcmp(s,"EBTI") ? 2 : (!strcmp(s,"PBTI") || !strcmp(s,"unknown")) ? 1 : 0;
    }
    if (!cJSON_IsObject(value)) return 0;
    if (at(value,"known"))
        return cJSON_IsTrue(at(value,"known")) && cJSON_GetArraySize(value)==1 ? 3 : -1;
    if (!at(value,"unknown")) return 0;
    const Json *bias = at(value,"bias");
    if (!cJSON_IsTrue(at(value,"unknown")) || cJSON_GetArraySize(value) != (bias ? 2 : 1)) return -1;
    if (!bias) return 1;
    if (!cJSON_IsString(bias)) return -1;
    return !strcmp(bias->valuestring,"PBTI") ? 1 : !strcmp(bias->valuestring,"EBTI") ? 2 : -1;
}

unsigned parameter_traction_samples(const char *seed, unsigned samples, double normal, double demand)
{
    unsigned supported = 0;
    for (unsigned i = 0; i < samples; ++i) {
        double coefficient;
        const unsigned roll = parameter_roll(seed,-(int)i-1);
        if (parameter_map(FRICTION_LOW,FRICTION_HIGH,roll,false,false,&coefficient) &&
            normal*coefficient >= demand) ++supported;
    }
    return supported;
}

unsigned parameter_traction_exact(double normal, double demand)
{
    unsigned supports = 0;
    for (unsigned roll = 1; roll <= 20; ++roll) {
        double coefficient;
        if (parameter_map(FRICTION_LOW,FRICTION_HIGH,roll,false,false,&coefficient) &&
            normal*coefficient >= demand) ++supports;
    }
    return supports;
}
static bool literal_label(const char *field)
{
    return field && (!strcmp(field,"name") || !strcmp(field,"actor") || !strcmp(field,"other") ||
           !strcmp(field,"source_entity") || !strcmp(field,"receiver_entity"));
}
bool parameter_syntax(const Json *value)
{
    if (direction(value) && !(cJSON_IsString(value) && literal_label(value->string))) return true;
    const Json *field;
    cJSON_ArrayForEach(field,value) if (parameter_syntax(field)) return true;
    return false;
}
bool parameter_private(const Json *state)
{
    const Json *list = at(state,"resolvedParameters");
    return cJSON_IsArray(list) && list->child;
}
bool parameter_apply_event(Json *state, const Json *event)
{
    const Json *entries = at(event,"entries"), *entry;
    Json *list = at(state,"resolvedParameters");
    if (!cJSON_IsArray(entries) || (list && !cJSON_IsArray(list)) ||
        cJSON_GetArraySize(entries)>MAX_UNKNOWNS ||
        cJSON_GetArraySize(list)+cJSON_GetArraySize(entries)>MAX_PROPERTIES) return false;
    if (!list) put(state,"resolvedParameters",list = cJSON_CreateArray());
    cJSON_ArrayForEach(entry,entries) cJSON_AddItemToArray(list,cJSON_Duplicate(entry,true));
    return true;
}
static const Json *named(const Json *array, const char *name)
{
    const Json *entry;
    cJSON_ArrayForEach(entry,array) if (!strcmp(js(entry,"name"),name)) return entry;
    return nullptr;
}
static bool same_entity(const char *a, const char *b)
{
    while (*a && *b && tolower((unsigned char)*a) == tolower((unsigned char)*b)) { ++a; ++b; }
    return !*a && !*b;
}
bool parameter_allows_edit(const Json *state, const Json *op)
{
    const char *tool = js(op,"neutrino_tool"), *room = js(at(state,"physics"),"active3d");
    const Json *entry;
    cJSON_ArrayForEach(entry,at(state,"resolvedParameters")) {
        if (strcmp(js(entry,"room"),room) || strcmp(js(entry,"tool"),tool)) continue;
        const char *field = js(entry,"field");
        if (!strcmp(tool,"scene_medium") && (cJSON_IsTrue(at(op,"off")) || !direction(at(op,field)))) return false;
        if ((!strcmp(tool,"scene_place") || !strcmp(tool,"scene_surface") || !strcmp(tool,"scene_body")) &&
            same_entity(js(entry,"entity"),js(op,"name")) && !direction(at(op,field))) return false;
    }
    return true;
}
static const Json *physical_entity(const Json *array, const char *name, bool *ambiguous)
{
    const Json *match = nullptr, *item;
    cJSON_ArrayForEach(item,array) {
        if (!strcmp(js(item,"name"),name)) { *ambiguous = false; return item; }
        if (!same_entity(js(item,"name"),name)) continue;
        if (match) *ambiguous = true;
        match = item;
    }
    return *ambiguous ? nullptr : match;
}
static const Json *prior_property(const Json *state, const char *room, const char *entity, const Rule *rule)
{
    const Json *entry;
    cJSON_ArrayForEach(entry,at(state,"resolvedParameters"))
        if (!strcmp(js(entry,"room"),room) && same_entity(js(entry,"entity"),entity) &&
            !strcmp(js(entry,"tool"),rule->tool) && !strcmp(js(entry,"field"),rule->field))
            return at(entry,"value");
    return nullptr;
}
static const Json *bond_for(const Json *state, const char *actor, const char *other)
{
    const Json *entry;
    cJSON_ArrayForEach(entry,at(state,"bonds"))
        if (!strcmp(js(entry,"actor"),actor) && !strcmp(js(entry,"part"),other)) return at(entry,"value");
    return nullptr;
}
static bool dimensions(const Json *object, double *volume, double *thickness)
{
    double min[3], max[3];
    if (!physics_vector(object,"min",min) || !physics_vector(object,"max",max)) return false;
    *volume = 1; *thickness = INFINITY;
    for (int i = 0; i < 3; ++i) {
        const double length = max[i]-min[i];
        if (!isfinite(length) || length <= 0 || length > 100) return false;
        *volume *= length;
        *thickness = fmin(*thickness,length);
    }
    return true;
}
static Json *partition(unsigned roll, Json *op)
{
    static const struct { const char *name; double loss, sound_reflect, light_reflect; } presets[] = {
        {"dense partition",48,.65,.35}, {"lined partition",24,.40,.27}, {"light partition",8,.22,.18}
    };
    const size_t i = roll <= 5 ? 0 : roll <= 15 ? 1 : 2;
    Json *sound = cJSON_CreateObject(), *light = cJSON_CreateObject(), *value = cJSON_CreateObject();
    set(value,"preset",presets[i].name);
    put(sound,"loss_db_per_m",cJSON_CreateNumber(presets[i].loss));
    put(sound,"reflectivity",cJSON_CreateNumber(presets[i].sound_reflect));
    put(light,"transmission",cJSON_CreateNumber(0));
    put(light,"reflectivity",cJSON_CreateNumber(presets[i].light_reflect));
    put(op,"material",sound); put(op,"optical",light);
    put(value,"material",cJSON_Duplicate(sound,true)); put(value,"optical",cJSON_Duplicate(light,true));
    return value;
}
static void record(Json *entries, const Rule *rule, const char *room, const char *entity, const char *other,
                   unsigned roll, int anchor, Json *value)
{
    Json *entry = cJSON_CreateObject();
    set(entry,"tool",rule->tool); set(entry,"field",rule->field); set(entry,"unit",rule->unit);
    set(entry,"room",room); set(entry,"entity",entity); set(entry,"other",other);
    set(entry,"bias",rule->reverse ? "EBTI" : "PBTI"); integer(entry,"event",anchor);
    if (roll) integer(entry,"d20",(int)roll); else set(entry,"policy","nominal");
    put(entry,"value",value);
    cJSON_AddItemToArray(entries,entry);
}
ParameterResult parameter_resolve(const Json *story, int anchor, const Json *state, const Json *op,
                                  unsigned *used, Json **effective, Json **event)
{
    *effective = *event = nullptr;
    if (!parameter_syntax(op)) return PARAM_UNCHANGED;
    const char *tool = js(op,"neutrino_tool"), *other = js(op,"other");
    const Json *physics = at(state,"physics");
    const char *scope = js(physics,"active3d");
    const Json *room = *scope ? named(at(physics,"rooms3d"),scope) : at(physics,"room3d");
    Json *copy = cJSON_Duplicate(op,true), *entries = cJSON_CreateArray();
    ParameterResult failure = PARAM_INVALID;
    const Json *field;
    cJSON_ArrayForEach(field,op) {
        if (!parameter_syntax(field)) continue;
        failure = PARAM_INVALID;
        const Rule *rule = nullptr;
        for (size_t i = 0; i < sizeof rules/sizeof *rules; ++i)
            if (!strcmp(rules[i].tool,tool) && field->string && !strcmp(rules[i].field,field->string)) { rule = &rules[i]; break; }
        const int marker = direction(field);
        if (!rule || (marker != 3 && marker != (rule->reverse ? 2 : 1))) goto failed;
        const Distribution type = rule->distribution;
        const char *entity = type == BOND ? js(op,"actor") : type == TRACTION ? js(op,"surface") : js(op,"name");
        bool ambiguous = false;
        const Json *object = type == BOND ? nullptr : physical_entity(at(room,"objects"),entity,&ambiguous);
        if (ambiguous) goto failed;
        if (object && strcmp(entity,js(object,"name"))) {
            entity = js(object,"name");
            set(copy,type == TRACTION ? "surface" : "name",entity);
        }
        const Json *known = nullptr;
        const bool medium = !strcmp(tool,"scene_medium");
        const bool persistent = type == MASS || type == PARTITION || type == BOND || type == SURFACE || medium;
        if (type == MASS) {
            known = at(at(object,"rigid"),rule->field);
            if (!known && object && !strcmp(js(object,"kind"),"object")) known = prior_property(state,scope,entity,rule);
        }
        if (type == BOND) known = bond_for(state,entity,other);
        if (type == SURFACE || type == TRACTION) {
            known = at(object,"friction");
            if (!known && object && type == SURFACE) known = prior_property(state,scope,entity,rule);
        }
        if (medium) known = at(at(room,"medium"),rule->field);
        if (cJSON_IsNumber(known)) { put(copy,rule->field,cJSON_Duplicate(known,false)); continue; }
        if (type == PARTITION) {
            if (at(op,"material") || at(op,"optical") || at(op,"material_id")) goto failed;
            const Json *existing = object && (at(object,"material") || at(object,"optical") || at(object,"material_id")) ?
                object : prior_property(state,scope,entity,rule);
            if (existing) {
                const char *keys[] = {"material","optical","material_id"};
                for (size_t k = 0; k < 3; ++k)
                    if (at(existing,keys[k])) put(copy,keys[k],cJSON_Duplicate(at(existing,keys[k]),true));
                cJSON_DeleteItemFromObjectCaseSensitive(copy,rule->field);
                continue;
            }
        }
        failure = PARAM_MISSING;
        if (marker == 3 || (type == TRACTION && at(op,"surface"))) goto failed;
        double lo = rule->low, hi = rule->high;
        if (type == MASS || type == PARTITION) {
            double volume, thickness;
            if (!dimensions(type == MASS ? object : op,&volume,&thickness)) goto failed;
            if (type == PARTITION && (!room || strcmp(js(op,"kind"),"wall") ||
                thickness < .015 || thickness > .6 || !*entity)) goto failed;
            if (type == MASS) {
                if (strcmp(js(object,"kind"),"object") || volume > 10) goto failed;
                lo = fmax(.001,lo*volume); hi = fmax(lo,hi*volume);
            }
        } else if (type == DRAIN) {
            double area;
            if (!physics_scalar(op,"tank_area",1e-6,1e6,&area)) goto failed;
            lo *= area; hi = fmin(1000,hi*area); lo = fmin(lo,hi);
        } else if (type == BOND) {
            if (!*entity || !*other || !strcmp(entity,other) || strlen(entity)>70 || strlen(other)>70) goto failed;
        } else if (type == TRACTION) {
            double normal, demand;
            if (!physics_scalar(op,"normal_n",0,1e6,&normal) || !physics_scalar(op,"demand_n",0,1e6,&demand))
                goto failed;
        } else if (type == SURFACE && !object) goto failed;
        else if (medium && !room) goto failed;
        else if (!strcmp(tool,"thermal3d")) {
            double initial, ambient, power;
            if (!physics_scalar(op,"kelvin",1,5000,&initial) || !physics_scalar(op,"ambient_kelvin",1,5000,&ambient) ||
                !physics_optional(op,"power_w",-1e8,1e8,0,&power) || ambient < initial || power < 0) goto failed;
        }
        const char *policy = js(story,"simUncertainty"), *seed = js(story,"simPrivateSeed");
        if (!*seed) seed = js(story,"id");
        const bool nominal = !strcmp(policy,"nominal");
        if (!strcmp(policy,"strict") || (!nominal && !*seed)) goto failed;
        failure = PARAM_LIMIT;
        if (*used >= MAX_UNKNOWNS || (persistent &&
            cJSON_GetArraySize(at(state,"resolvedParameters"))+cJSON_GetArraySize(entries)>=MAX_PROPERTIES)) goto failed;
        ++*used;
        const unsigned roll = nominal ? 0 : parameter_roll(seed,anchor);
        Json *value;
        if (type == PARTITION) {
            value = partition(roll ? roll : 10,copy);
            cJSON_DeleteItemFromObjectCaseSensitive(copy,rule->field);
        } else if (type == PROP_STRENGTH || type == PROP_LOAD) {
            const unsigned rank = !roll ? 10 : type == PROP_LOAD ? 21-roll : roll;
            const char *const strengths[] = {"fragile","ordinary","reinforced"};
            const char *const loads[] = {"light","steady","heavy"};
            const size_t index = rank<=5 ? 0 : rank<=15 ? 1 : 2;
            const char *label = type == PROP_LOAD ? loads[index] : strengths[index];
            value = cJSON_CreateString(label);
            set(copy,rule->field,label);
        } else {
            double resolved;
            if (!roll) resolved = type == LOG_SCALE ? exp(log(lo)*.5+log(hi)*.5) : lo*.5+hi*.5;
            else if (!parameter_map(lo,hi,roll,rule->reverse,type == LOG_SCALE,&resolved)) goto failed;
            if (!isfinite(resolved)) goto failed;
            if (type == BOND) resolved = round(resolved);
            value = cJSON_CreateNumber(resolved);
            put(copy,rule->field,cJSON_Duplicate(value,false));
        }
        if (persistent) record(entries,rule,scope,entity,other,roll,anchor,value);
        else cJSON_Delete(value);
    }
    *effective = copy;
    if (entries->child) {
        *event = cJSON_CreateObject();
        set(*event,"neutrino_tool",parameter_event); put(*event,"entries",entries);
    } else cJSON_Delete(entries);
    return PARAM_RESOLVED;
failed:
    cJSON_Delete(copy); cJSON_Delete(entries);
    return failure;
}
void parameter_attitude(const Json *state, const char *speaker, Text *out)
{
    const Json *entry;
    cJSON_ArrayForEach(entry,at(state,"resolvedParameters")) {
        if (strcmp(js(entry,"tool"),"bond") || strcmp(js(entry,"entity"),speaker)) continue;
        const char *other = js(entry,"other");
        const Json *current = bond_for(state,speaker,other);
        if (!cJSON_IsNumber(current)) continue;
        format(out,"\nYour attitude toward %s is %s. Decide how to respond using your own priorities.",
               other,current->valuedouble>=12 ? "receptive" : current->valuedouble<=-12 ? "guarded" : "undecided");
        if (out->len>4096) break;
    }
}
void parameter_describe(const Json *state, Text *out, bool inspect)
{
    if (inspect) {
        const Json *entry;
        cJSON_ArrayForEach(entry,at(state,"resolvedParameters")) {
            char *row = cJSON_PrintUnformatted(entry);
            if (row) format(out,"%s\n",row);
            cJSON_free(row);
        }
        if (!out->len) append(out,"No private parameters on this branch.");
        return;
    }
    for (size_t i = 0; i < sizeof rules/sizeof *rules; ++i)
        format(out,"%s.%s · %s · %s\n",rules[i].tool,rules[i].field,rules[i].unit,rules[i].reverse ? "EBTI" : "PBTI");
}
