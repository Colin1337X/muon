#ifndef NEUTRINO_PARAMETER_H
#define NEUTRINO_PARAMETER_H
#include "neutrino.h"

typedef enum { PARAM_UNCHANGED, PARAM_RESOLVED, PARAM_INVALID, PARAM_MISSING, PARAM_LIMIT } ParameterResult;
extern const char parameter_event[];
bool parameter_map(double low, double high, unsigned roll, bool reverse, bool logarithmic, double *value);
unsigned parameter_roll(const char *seed, int anchor);
unsigned parameter_traction_samples(const char *seed, unsigned samples, double normal, double demand);
unsigned parameter_traction_exact(double normal, double demand);
bool parameter_syntax(const Json *value);
bool parameter_private(const Json *state);
bool parameter_apply_event(Json *state, const Json *event);
bool parameter_allows_edit(const Json *state, const Json *op);
ParameterResult parameter_resolve(const Json *story, int anchor, const Json *state, const Json *op,
                                  unsigned *used, Json **effective, Json **event);
void parameter_describe(const Json *state, Text *out, bool inspect);
void parameter_attitude(const Json *state, const char *speaker, Text *out);
#endif
