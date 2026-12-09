# Phase III action resolution

`sim_plan` runs an ordered set of actions against the anchored story branch. Its `stage` mode stages edits for the next accepted reply. `hypothetical` runs without committing scene changes, checkpoints, or parameter records. Use `/stats on` if simulation tools are disabled in the current story. The same executor accepts operator plans from the terminal and web composer.

## Use

Use a concrete value when the story or an instrument already established it. Use `{"known":true}` to require a supported property already in state. A missing property returns `INSUFFICIENT_DATA`. Use `"PBTI"`, `"unknown"`, or `{"unknown":true}` when a higher value is beneficial to the player. Use `"EBTI"` or `{"unknown":true,"bias":"EBTI"}` for the registered adverse direction. Markers are case-sensitive. A request with an unregistered field or the wrong direction fails before the edit is applied.

This operator command evaluates a hypothetical static load using a registry-supplied friction coefficient.

```text
/sim {"neutrino_tool":"sim_plan","mode":"hypothetical","name":"crate traction","actions":[{"neutrino_tool":"traction3d","normal_n":400,"demand_n":180,"coefficient":"PBTI"}],"queries":[{"id":"grip","predicate":"traction.supports_load","action":1}]}
```

The deterministic check for that same load with a measured coefficient of 0.5 has a 20 N margin. The feasibility check uses static Coulomb friction. It assumes both forces are known and ignores sliding dynamics, contact deformation, and directional friction.

| Registered field | Direction | Domain | Lifetime |
| --- | --- | --- | --- |
| `scene_body.mass_kg` | EBTI | Linear 8–100 kg per cubic metre of measured dry prop volume, with a 1 g mass floor | Body |
| `scene_place.assembly` | EBTI | Three coherent opaque interior partition presets with 5/10/5 D20 weights | Partition |
| `fluid.outlet_area` | PBTI | Linear 0.2–2.5% of tank area within the supported aperture range | Experiment |
| `scene_medium.sound_loss` | EBTI | Logarithmic 0.001–0.08 dB per concentration-metre in the simplified ambient model | Room |
| `scene_medium.light_loss` | EBTI | Logarithmic 0.001–0.12 dB per concentration-metre in the simplified ambient model | Room |
| `thermal3d.heat_capacity_j_k` | EBTI | Logarithmic 250–4,000 J/K when the supported experiment warms the object | Experiment |
| `bond.value` | PBTI | Rounded linear score from −20 to 20 between two established actors | Directional relationship |
| `scene_surface.coefficient` | PBTI | Linear 0.18–0.62 on existing geometry | Surface |
| `traction3d.coefficient` | PBTI | Linear 0.18–0.62, or the coefficient of a named existing surface | Experiment |
| `prop_load.strength` | PBTI | Fragile, ordinary, or reinforced scenery with 5/10/5 D20 weights | Experiment |
| `prop_load.load` | EBTI | Light, steady, or heavy fictional load with 5/10/5 D20 weights | Experiment |

These distributions are defaults for fictional unknowns. A higher canonical roll moves either directional mapping toward a better outcome for the player. One private event roll determines all new uncertain values at that event. A dry prop derives its bounds from geometry. A partition jointly selects acoustic loss, reflectivity, and optical opacity. Established state takes precedence. The native event record stores the concrete value, event anchor, scope, field, units, policy, and provenance. Its replay runs with the regular simulation events and checkpoints. An invalid action discards the plan's staged edits. The current implementation budgets 24 resolutions per reply and 256 persistent private entries per branch.

## Operator controls

- `/sim uncertainty` displays the active policy. `on` enables the hidden D20, `nominal` uses scalar midpoints and the central partition preset, and `strict` or `off` requires established values.
- `/sim uncertainty distributions` lists the registry. `inspect` and `trace` under the same command show private records on the active branch.
- `/sim uncertainty seed [TEXT]` displays or sets the seed for future resolutions. Established properties keep their effective values. Older stories without an explicit seed derive deterministic rolls from their story identity.
- `/sim uncertainty sample COUNT NORMAL_N DEMAND_N` runs up to 10,000 independent traction samples and reports the supported fraction. A separate sequence leaves canonical state untouched. With 100 N normal force and 40 N demand the analytical frequency in this discrete distribution is 10 of 20. This is a model frequency under the stated assumptions.

The narrator gets allowlisted qualitative consequences when a plan touches private state. Operator diagnostics can show the full records. An addressed character sees its own qualitative directional stance and existing sensory observations. Character-facing model requests omit the private ledger, numeric disposition, roll, and seed. Private-state hypothetical and conditional probes are rejected at the model tool boundary. The feature scopes model inputs and observations. It does not prevent a user with workspace access from reading private records or a model from making inferences from visible consequences.

## Tool schema selection

Narrator requests advertise tool families matched to the current action and player direction. Spatial families also receive the geometry and ordered-plan prerequisites. Turns without a match receive a short discovery instruction and keep their normal lore, Compendium, and story history. A narrator can request a missing family with `{"neutrino_tool":"tool_help","family":"sound"}`. Discovery consumes one tool operation, keeps the selected schemas for the rest of the reply, and leaves the saved world untouched. The full catalog remains available through `/sim`.

## Validation scope

| Area | Evidence and limits |
| --- | --- |
| Action order and state | Native tests and a scripted HTTP provider exercise staging, a failing transaction, branch restoration, persistence, material reuse, and explicit known-value handling. |
| Physics and predicates | The suite exercises an opaque partition, cabinet motion, surface friction, a lumped thermal calculation, and categorical failure of fictional scenery. `signal.intelligible` is a fixed relative-level proxy. It approximates audibility and carries no linguistic or speech reconstruction model. |
| Character authority | Captured inference requests show a character's own qualitative stance and the absence of private records. Addressed characters have no simulation-tool authority. Separate epistemic worlds and character-authored hypothetical state are outside this implementation. |
| Solver coverage | Existing recursive propagation, CFD, fracture, runoff, and material transport remain available. The Phase III registry covers the fields above. More general constraint/deformation coupling, additional persistent CFD field types, hardware ray tracing changes, and a universal uncertainty registry remain open. |
| Statistics | Discrete traction sampling has deterministic and analytical checks. General multi-solver ensemble experiments, sensitivity sweeps, and confidence intervals remain open. |
| Identity | Resolution is keyed by existing room and entity names on the branch. Exact names take priority and ambiguous case-insensitive lookups fail. General entity identity across renames and merges remains open. |

## Reproduce

```text
cmake --build build-comparison/fixed-cpu --parallel
ctest --test-dir build-comparison/fixed-cpu --output-on-failure
build-comparison/fixed-cpu/scene_physics_test.exe --uncertainty-timing
python benchmarks/phase_iii.py build-comparison/fixed-cpu/neutrino.exe phase-iii-proof.json
python benchmarks/gateway_history.py build-comparison/fixed-cpu/neutrino.exe --turns 1000 --branches gateway-branches.json
```

The Python harnesses and raw observations ship with the benchmark bundle. The inference fixture uses a scripted provider to make protocol tests reproducible. It measures prompt construction and isolation and cannot measure a model's ability to select the tools autonomously. The standalone resolver timing includes JSON input duplication, rule lookup, sampling, and materialization. It excludes solver execution, persistence, and inference.
