#include "spill.h"

#include <float.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>

Spill *spill_add(SpillSet *set)
{
    if (!set->items) set->items = calloc(SPILL_LIMIT, sizeof *set->items);
    return set->items && set->count < SPILL_LIMIT ? &set->items[set->count++] : nullptr;
}

bool spill_load(SpillSet *set, const Json *room)
{
    const Json *item;
    cJSON_ArrayForEach(item, at(room, "spills")) {
        Spill *spill = spill_add(set);
        const char *source = js(item, "source");
        const Json *points = at(item, "parcels");
        if (!spill || !*source || strlen(source) > 64 ||
            !physics_scalar(item, "litres", 0, 1e5, &spill->litres) ||
            !physics_scalar(item, "released_s", 0, DBL_MAX, &spill->released_s) ||
            cJSON_GetArraySize(points) != SPILL_PARCELS) return false;
        strcpy(spill->source, source);
        const Json *film = at(item, "film");
        if (film) {
            spill->film_cells = cJSON_GetArraySize(film);
            if (!cJSON_IsArray(film) || spill->film_cells < 1 || spill->film_cells > 4096) return false;
            spill->film = calloc((size_t)spill->film_cells, sizeof *spill->film);
            if (!spill->film) return false;
            int cell = 0;
            const Json *volume;
            cJSON_ArrayForEach(volume, film) {
                if (!cJSON_IsNumber(volume) || !isfinite(volume->valuedouble) || volume->valuedouble < 0 ||
                    volume->valuedouble > spill->litres + 1e-9) return false;
                spill->film[cell++] = volume->valuedouble;
            }
        }
        int i = 0, deposits = 0;
        const Json *point;
        cJSON_ArrayForEach(point, points) {
            SpillParcel *parcel = &spill->parcels[i++];
            const char *surface = js(point, "surface");
            if (strlen(surface) > 64 || !physics_vector(point, "point", parcel->point) ||
                !physics_vector(point, "velocity", parcel->velocity)) return false;
            strcpy(parcel->surface, surface);
            parcel->routed = cJSON_IsTrue(at(point, "routed"));
            if (parcel->routed && !*surface) return false;
            deposits += parcel->routed;
        }
        double tracked = 0, expected = spill->litres * deposits / SPILL_PARCELS;
        for (int cell = 0; cell < spill->film_cells; ++cell) tracked += spill->film[cell];
        if (fabs(tracked-expected) > fmax(1e-9, expected*1e-9)) return false;
    }
    return true;
}

bool spill_store(const SpillSet *spills, Json *room)
{
    if (!spills->count) return true;
    Json *array = cJSON_CreateArray();
    for (int i = 0; i < spills->count; ++i) {
        const Spill *spill = &spills->items[i];
        Json *item=cJSON_CreateObject();
        if (!json_push(array,item)) goto failed;
        Json *points=cJSON_AddArrayToObject(item,"parcels");
        if (!points || !cJSON_AddStringToObject(item,"source",spill->source) ||
            !cJSON_AddNumberToObject(item,"litres",spill->litres) ||
            !cJSON_AddNumberToObject(item,"released_s",spill->released_s)) goto failed;
        for (int j = 0; j < SPILL_PARCELS; ++j) {
            const SpillParcel *parcel = &spill->parcels[j];
            Json *point = cJSON_CreateObject();
            if (!json_push(points,point) ||
                !json_store(point,"point",cJSON_CreateDoubleArray(parcel->point,3)) ||
                !json_store(point,"velocity",cJSON_CreateDoubleArray(parcel->velocity,3)) ||
                (*parcel->surface && !cJSON_AddStringToObject(point,"surface",parcel->surface)) ||
                (parcel->routed && !cJSON_AddTrueToObject(point,"routed"))) goto failed;
        }
        if (spill->film && !json_store(item,"film",cJSON_CreateDoubleArray(spill->film,spill->film_cells))) goto failed;
    }
    return json_store(room,"spills",array);
failed:
    cJSON_Delete(array);
    return false;
}

void spill_release(SpillSet *spills)
{
    for (int i = 0; i < spills->count; ++i) free(spills->items[i].film);
    free(spills->items);
    *spills = (SpillSet){0};
}

typedef struct { double fraction; int axis, normal; const char *surface; } Landing;

static void hit_box(Landing *hit, const PhysicsBox *box, const double p[3], const double d[3], const char *name)
{
    double entry = -DBL_MAX, exit = DBL_MAX;
    int axis = -1;
    for (int k = 0; k < 3; ++k) {
        if (fabs(d[k]) < 1e-12) {
            if (p[k] < box->lo[k] - 1e-10 || p[k] > box->hi[k] + 1e-10) return;
            continue;
        }
        double a = (box->lo[k] - p[k]) / d[k], b = (box->hi[k] - p[k]) / d[k];
        if (fmin(a,b) > entry) { entry = fmin(a,b); axis = k; }
        exit = fmin(exit, fmax(a,b));
    }
    if (axis >= 0 && entry >= -1e-8 && entry <= hit->fraction && exit > fmax(entry, 0) &&
        (hit->axis < 0 || entry < hit->fraction - 1e-10))
        *hit = (Landing){fmax(0, entry), axis, d[axis] < 0 ? 1 : -1, name};
}

static void advance_parcel(SpillParcel *parcel, const PhysicsBox *room, const SpillSurface surfaces[],
                           int count, double gravity, double dt)
{
    double *p = parcel->point, *v = parcel->velocity;
    double d[3] = {v[0]*dt, v[1]*dt, (v[2] - 0.5*gravity*dt)*dt};
    Landing hit = {.fraction = 1, .axis = -1};
    for (int k = 0; k < 3; ++k) {
        if (fabs(d[k]) < 1e-12) continue;
        double fraction = ((d[k] < 0 ? room->lo[k] : room->hi[k]) - p[k]) / d[k];
        if (fraction >= -1e-8 && fraction <= hit.fraction)
            hit = (Landing){fmax(0, fraction), k, d[k] < 0 ? 1 : -1, "@room"};
    }
    for (int i = 0; i < count; ++i) hit_box(&hit, &surfaces[i].box, p, d, surfaces[i].name);
    for (int k = 0; k < 3; ++k) p[k] = fmin(room->hi[k], fmax(room->lo[k], p[k] + d[k]*hit.fraction));
    v[2] -= gravity * dt * hit.fraction;
    if (hit.axis < 0) return;
    v[hit.axis] = 0;
    if (hit.axis == 2 && hit.normal > 0) {
        strcpy(parcel->surface, hit.surface);
        v[0] = v[1] = 0;
    }
}

typedef struct {
    SpillSet *spills;
    const PhysicsBox *room;
    const SpillSurface *surfaces;
    int count;
    double gravity, start, end;
} SpillAdvance;

static void advance_spills(void *context, size_t first, size_t end)
{
    const SpillAdvance *job = context;
    for (size_t i = first; i < end; ++i) {
        Spill *spill = &job->spills->items[i];
        double dt = job->end - fmax(job->start, spill->released_s);
        if (dt <= 0) continue;
        for (int j = 0; j < SPILL_PARCELS; ++j)
            if (!*spill->parcels[j].surface) advance_parcel(&spill->parcels[j], job->room, job->surfaces, job->count, job->gravity, dt);
    }
}

void spill_advance(SpillSet *spills, const PhysicsBox *room, const SpillSurface surfaces[], int count,
                   double gravity, double start, double end, Parallel *workers)
{
    SpillAdvance job = {spills, room, surfaces, count, gravity, start, end};
    parallel_run(workers, (size_t)spills->count, advance_spills, &job);
}

bool spill_evidence(const Json *room, const char *source, const char *target, Json *evidence, double *litres)
{
    double centroid[3] = {0}, low[3] = {DBL_MAX,DBL_MAX,DBL_MAX}, high[3] = {-DBL_MAX,-DBL_MAX,-DBL_MAX};
    double landed = 0, airborne = 0, selected = 0;
    bool found = false;
    const Json *spill;
    cJSON_ArrayForEach(spill, at(room, "spills")) {
        double volume;
        if (strcmp(js(spill, "source"), source) || !physics_scalar(spill, "litres", 0, 1e5, &volume)) continue;
        found = true;
        double parcel_l = volume / SPILL_PARCELS;
        const Json *parcel;
        cJSON_ArrayForEach(parcel, at(spill, "parcels")) {
            const char *surface = js(parcel, "surface");
            if (!*surface) { airborne += parcel_l; continue; }
            landed += parcel_l;
            if (*target && strcmp(surface, target)) continue;
            double point[3];
            if (!physics_vector(parcel, "point", point)) return false;
            selected += parcel_l;
            for (int axis = 0; axis < 3; ++axis) {
                centroid[axis] += point[axis] * parcel_l;
                low[axis] = fmin(low[axis], point[axis]);
                high[axis] = fmax(high[axis], point[axis]);
            }
        }
    }
    if (!found) return false;
    *litres = selected;
    put(evidence, "deposited_l", cJSON_CreateNumber(landed));
    put(evidence, "airborne_l", cJSON_CreateNumber(airborne));
    if (selected > 0) {
        for (int axis = 0; axis < 3; ++axis) centroid[axis] /= selected;
        put(evidence, "centroid_m", cJSON_CreateDoubleArray(centroid, 3));
        put(evidence, "min_m", cJSON_CreateDoubleArray(low, 3));
        put(evidence, "max_m", cJSON_CreateDoubleArray(high, 3));
    }
    return true;
}
