# Neutrino World Compiler

This implementation adds a typed world compiler to the existing bootstrap workflow. It keeps flat generation and Phase III.1 checkpoints usable. The compiler runs on demand in the terminal and web UI without adding a runtime dependency.

## Build and review a hierarchy

1. Open a roleplay story and run `/bootstrap new Coastal Atlas`.
2. Set a premise with `/bootstrap premise A coastal archive with a quay and a public reading room.`
3. Run `/bootstrap generate hierarchy` with automatic room and character targets, or paste a WIR document using `/bootstrap wir JSON`.
4. Run `/bootstrap inspect hall`, `/bootstrap rename hall Reading Hall`, and `/bootstrap validate`.
5. Run `/bootstrap accept` to apply the draft at a single branch anchor. Use `/bootstrap inspect nwc-ID` with an ID from `/bootstrap inspect` to review the accepted graph.

Steps 2 and 3 can be replaced by this standalone command:

```text
/bootstrap wir {"version":1,"entities":[{"ref":"library","type":"building","name":"Library","description":"A coastal archive."},{"ref":"hall","type":"room","name":"Hall","description":"A public reading room.","parent":"library","fact":"layout"},{"ref":"dock","type":"room","name":"Dock","description":"A covered quay.","parent":"library"},{"ref":"lee","type":"character","name":"Lee","description":"An archivist.","parent":"hall"},{"ref":"desk","type":"object","name":"Desk","description":"An oak desk.","parent":"hall"}],"connections":[{"from":"hall","to":"dock"}],"sources":[{"ref":"survey","title":"Coastal Survey","text":"Hall belongs to Library."}],"facts":[{"ref":"layout","source":"survey","quote":"Hall belongs to Library."}]}
```

Use `/bootstrap list` and `/bootstrap open NAME` to switch saved drafts within a story. `/bootstrap open @default` opens the original checkpoint slot. After restart, reopen a named draft by name. The app checks the base fingerprint before accepting. `/bootstrap rebase` reruns native validation against the current branch and updates the fingerprint only if the draft can still be applied.

## Representation and authority

WIR version 1 requires an `entities` array. Each entity has a symbolic `ref`, `type`, `name` and `description`, with an optional `parent` and source `fact`. References are case-insensitive for ASCII characters. Hierarchy types can skip levels in the order world, region, settlement, district, building, floor and room. Characters and objects require a room parent. Strictly increasing ranks preclude containment cycles. Undirected traversal connections link rooms and are independent of hierarchy.

Optional `sources` carry a `ref`, `title` and inline `text` of up to 256 KiB per source. Optional `facts` carry a `ref`, `source` and verbatim `quote`. A quote must occur in its source. A referenced fact adds its citation to the accepted entity. Names and descriptions describe fictional state. The compiler verifies the quote's presence. Semantic entailment and conflicts between sources still require review.

`src/world_compile.c` builds native hash indices and resolves symbolic references into normalized records. `src/world.c` validates world names, placement and connections against the active branch, then emits native events. Draft-local references survive draft renames. Accepted events receive serialized `nwc-*` IDs with stable initial parent and connection references. Character relocation continues to use the existing world state. Hierarchy and citation records are available through the compiler panel. They add no narrator-facing retrieval tools.

Flat batches keep exact-count, pause and resume behavior. Batch size grows on short successful replies and falls after long replies or a retry. A retry receives the validator's diagnostic when available. Context contains recent names and up to four explicit matches per type from `[[exact name]]` references in extension or resume guidance. For example, use `/bootstrap extend Connect the new annex to [[Reading Hall]]`.

Checkpoint writes use the workspace's atomic save path. The checkpoint holds the validated snapshot, settings and an operation journal. Accepting a draft moves the journal into the corresponding bootstrap run. Restart loads the last complete snapshot. Journals record operation summaries and do not replay independently of the snapshot.

## Capability status

| Area | Current state |
| --- | --- |
| Representation and identity | WIR 1, draft-local references, stable event IDs for new compiler output, branch-aware retrieval. General identity migration and canonical rename remain open. |
| Generation | Flat multi-batch generation and one hierarchical WIR proposal, with a single retry that includes validation feedback. Dependency-aware planning, parallel construction, task persistence, budgets and named presets remain open. |
| Index and validation | Native exact reference, name and undirected-edge indices during validation. Inspect supports exact reference, name, type and immediate children with a 20-row limit. Persistent adjacency, alias and text search indices and model retrieval tools remain open. |
| Persistence and editing | Named checkpoints, replay-free recovery, operation summaries, validated rebase, and draft rename. Incremental on-disk journal replay, compaction, fact locking and selective regeneration remain open. |
| Sources | Inline structured text sources, exact quote validation and entity citations. File and document extraction, chunking, contradiction resolution and model-driven source ingestion remain open. |
| World features | Hierarchy, rooms, traversal, controllable parties and room objects. Organizations, economies, timelines, inventory generation, lazy expansion and detail levels remain open. |
| Simulation and knowledge | Existing physics, uncertainty and character knowledge behavior remains available. Compiler-generated physical setup, BSPR integration, and generated private knowledge are open. |
| Resource handling | Index allocation failures return validation errors. End-to-end allocator recovery and resumable resource ceilings remain open. |

## Verification and reproduction

Run the CMake suite with `ctest --test-dir BUILD --output-on-failure`. Run `scene_physics_test --world-compiler-scaling` for native 100-to-100,000-entity scaling and a last-entry lookup comparison with a linear scan. The scale fixture starts from an empty accepted world and measures compilation and validation in memory. It excludes disk writes and inference. Legacy accepted-world replay and full checkpoint serialization remain costs for long-running worlds.

The verification bundle contains the browser API harness, deterministic import and provider fixtures, live-provider results, and raw measurements. The harness uses Python only for testing.
