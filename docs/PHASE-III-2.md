# Neutrino World Compiler

## World hierarchies and exploration

New plans use neutral tiers by default. `world` contains `tier-1`, `tier-2`, and progressively narrower tiers. Any tier can contain a navigable `location`, so one branch can end sooner than another. Give each scope a meaningful name and description, such as a district or a weather station. Those names carry the setting without changing the hierarchy types.

In `/bootstrap tiers auto` mode, the compiler asks the model how far each branch should go based on its setting. Auto is the default for stories without a fixed depth. The native planner caps each proposed depth at `/bootstrap tiers max N`, which defaults to 10, then shows the task graph for review. Use `/bootstrap tiers N` to give all branches a fixed depth. `/bootstrap tiers` shows the current mode and maximum. Lowering the limit caps future planning depth. Saved maps and drafts retain their tiers. Top-down tier plans distribute locations across branches and keep them connected. Use `/bootstrap hierarchy tiers` or `/bootstrap hierarchy auto` to switch back to tiers. Named profiles are available through `/bootstrap hierarchy PROFILE` and branch presets remain selectable explicitly.

Automatic planning uses **Depth X** for branches outside their host's numbered hierarchy, such as a pocket universe reached through a portal. In typed drafts, their type is `tier-x`. Each can have its own numbered tiers starting at Tier 1, using the story's tier maximum, with playable locations under any local tier or directly under the dimension.

Entering a pocket makes it the active character's hierarchy root. `/look`, `/map`, and `/bootstrap inspect` use that perspective, with the outside shown as Depth X. Leaving through a connected exit restores the host's perspective. `/bootstrap inspect global` opens the full hierarchy for editing and reference.

| Named profile | Hierarchy beneath the world root |
| --- | --- |
| Countries | Continent → Country → Province → City → District → Neighborhood → Street → Building → Floor → Wing → Room |
| Wilderness | Landmass → Wildland → Ecoregion → Biome → Tract → Range → Trail → Site → Stratum → Microhabitat → Clearing |
| Colonies | System → Colony → Territory → Outpost → Sector → Habitat Block → Corridor → Module → Deck → Bay → Compartment |
| Facilities | Network → Campus → Precinct → Complex → Department → Unit → Concourse → Facility → Storey → Suite → Work Area |
| Aquatic | Waterscape → Basin → Waterbody → Reef → Shelf → Shoal → Channel → Formation → Depth Band → Pocket → Dive Site |
| Underground | Underworld → Cave System → Cavern Zone → Cavern → Grotto → Cluster → Tunnel → Vault → Tier → Alcove → Chamber |
| Vessels | Fleet → Flotilla → Squadron → Vessel → Superstructure → Division → Gangway → Assembly → Platform → Block → Cabin |
| Aerial | Skyscape → Airspace → Air Region → Skyport → Air Sector → Flight Zone → Skyway → Dock → Terrace → Berth → Perch |
| Virtual | Grid → Instance → Partition → Node → Shard → Subnet → Linkway → Process → Layer → Container → Scene |
| Generic | Domain → Area → Subarea → Hub → Zone → Subzone → Route → Structure → Level → Section → Location |
| Legacy | Region → Settlement → District → Building → Floor → Room |

Saved catalogs keep their stable IDs and types. A typed draft can skip levels where the setting calls for a simpler layout. The last type in each profile is navigable and supports connections, characters, objects, and layouts. WIR type names are lowercase and use hyphens between words. Detailed city plans add local subdivisions while keeping the requested location and character totals.

### Branching within a hierarchy

- **Alleys** makes streets lead directly to playable alleys. A street can also connect to a market square or have indoor locations through a building.
- **Rural** lets a wildland or country contain a rural area. A rural area can contain towns, villages, hamlets, or farmsteads. The generated plan splits between a town's market squares and a farmstead's fields.
- **Town** builds outdoor alleys and indoor rooms on separate branches of the same street. A wilderness trail can also end at a playable trailhead.

| Additional preset | Playable branches |
| --- | --- |
| `markets` | Bazaar stalls and arcade shops |
| `waterfront` | Quays and piers |
| `highlands` | Summits and overlooks |
| `wetlands` | Boardwalks and bird hides |
| `caverns` | Cave ledges and pools |
| `shipboard` | Bridges and engine rooms |
| `orbital` | Airlocks and observation ports |
| `campus` | Courtyards and workshops |
| `network` | Access points and sandboxes |
| `reefs` | Reef shelves and blue holes |
| `skyports` | Landing pads and viewing decks |

In a typed draft, use `/bootstrap task hierarchy ROOT branch rural 1 6 2` to plan one outer area, six navigable places, and two characters. Substitute any preset name, or use `standard` for the profile's main path. Named profiles can also select a compatible branch from the scope or premise. Branched plans connect their playable locations, and infinite exploration retains existing branch-specific types such as `alley` and `field`.

`/bootstrap inf` or `/bootstrap rooms infinite` enables ongoing exploration for the story. Create or accept a seed room, then use `/explore north`, `/go north`, or describe what the character does. For natural actions, a short compiler request checks the current room, its objects and exits, and recent narration in that room. A lever linked to a hatch or a bookcase on tracks in front of a hidden staircase can reveal a route. The compiler requires a reference to a supporting scene detail for reveals and concealed mechanisms. Ordinary actions go to the usual narrator. A reveal keeps the character in the current room, while travel enters the first discovered room. `/trace` shows the action, route, and cited clue for a saved discovery.

Discovery generates at least one room. By default, each additional connected room has a 25% chance, so longer sequences are progressively rarer. Use `/bootstrap explore chance PERCENT` to adjust the story's setting from 0 to 99. Zero always yields one room. The compiler requests longer sequences in batches and saves the whole route together. When entering, the active character stops in the first room. Use `/go onward` to follow any additional rooms. A failed or cancelled batch leaves the world unchanged, as does switching branches or active characters during discovery. `/bootstrap rooms auto` and numeric room counts disable infinite exploration.

`/bootstrap task workers inf` dispatches as many independent, ready tasks as the request, token, duration, and system resource budgets permit. Set the server's `NEUTRINO_WORKERS=inf` to allow the gateway to submit them concurrently to the provider. A positive number also works in either setting. Provider concurrency, pinned llama.cpp slots, and task prerequisites still determine actual overlap.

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

For staged construction, set a premise and run `/bootstrap generate top-down Orison` in an empty draft. It creates a world root and reviews a task graph before inference. The graph generates a global rule and three outer areas. Tier plans distribute locations among those areas. Named plans detail the first area and leave the others for later expansion. The plan places the party and a starting object in the first playable location and connects the generated locations. Use `/bootstrap rooms N` and `/bootstrap party N` first for exact counts. From an existing typed root, use `/bootstrap task hierarchy ROOT [AREAS LOCATIONS CHARACTERS]`. Run or resume with `/bootstrap task run`. Set room and party targets to `auto` before opening a later expansion draft.

Use `/bootstrap generate top-down-setup Orison` or add `setup` after the hierarchy counts to generate a 3D starting room and one private knowledge entry per controllable character. The room layout waits for the starting object, and knowledge waits for character creation. To enable either module on its own in a typed draft, use `/bootstrap task add ROOM_REF layout 1` or `/bootstrap task add CHARACTER_REF private-knowledge 1`. Review each result with `/bootstrap setup REF` before accepting. The layout uses metre-based room dimensions and up to eight axis-aligned boxes for existing uncarried objects. Exact material properties remain unresolved and numerical solvers run on demand. Each knowledge entry is bound to the selected character by the compiler and reaches that character's inference context.

Use `/bootstrap task add REF objective 1` to generate an initial objective for a draft character, NPC, or organization. The task keeps any existing or locked objective. For a controllable character, acceptance seeds their autopilot profile. Autopilot still needs to be enabled for that character. You can review the objective with `/bootstrap setup REF` and edit it with a typed draft patch.

Choose which optional stages run in a top-down plan with `/bootstrap generate top-down-modules districts,layout,materials,knowledge,objectives | Orison`. From an existing root, append `modules LIST` to `/bootstrap task hierarchy ROOT` after any counts. Available modules are `districts`, `layout`, `materials`, `knowledge`, `public-knowledge`, `narrator-knowledge`, `objectives`, `economy`, `environment`, `organizations`, `history`, and `relationships`. The plan links a market to its currency and stock by ID, and binds a relationship to the first two controllable characters. A one-character party needs to omit `relationships`. If you select both `organizations` and `history`, the history task uses the generated organization as its parent.

The materials stage creates a named material and its qualitative category, then binds the starting furnishing to that material's stable ID. Other WIR objects can share it through `properties.material`. Numerical properties remain available for explicit simulation configuration and supported on-demand resolution.

The `inventory` module creates one initial possession per controllable character and binds ownership by character ID. The `placement` module adds a related object beside the starting furnishing and binds that placement by object ID. Both use the normal inventory and world state after acceptance.

Set the defaults for future top-down plans with `/bootstrap modules LIST` or clear them with `/bootstrap modules off`. The bootstrap menu shows the current selection. A module list supplied directly to a new plan overrides those defaults for that plan.

For multiple developed districts, open a typed draft with a settlement root and run `/bootstrap task city ROOT DISTRICTS BUILDINGS FLOORS ROOMS PARTY NPCS [modules LIST]`. Buildings are counted per district, floors per building, rooms per floor, and NPCs per district. `/bootstrap task city basin 3 2 2 24 4 1 modules materials,organizations,knowledge,public-knowledge` plans 288 rooms across twelve floors and six buildings, plus four playable characters and three NPCs. Floor tasks can run independently. The compiler joins neighboring floor chains as their room batches complete. Selecting the layout module builds 3D geometry for the starting room.

## Inspect the world

Pass an ID or a filter to `/bootstrap inspect`, such as `children nwc-5`, `neighbors nwc-7`, `alias Landing`, `location Tower`, `source survey`, or `find coastal archive`. The terminal and web panel show up to 20 records per page. Use `/bootstrap inspect page 2 QUERY` to continue. Values in `aliases` and `tags` are optional arrays of names in a WIR entity. Exact-name and alias searches can show multiple records, each with its stable ID. Word search matches every supplied term. The older `search TEXT` form performs substring search.

The compiler builds its native indices on demand. It reuses the accepted index for the active branch and rebuilds it from canonical events after changes or restart. Moves, item transfers, deletion, recreation, and link removal are reflected on their own branch. Older rooms and events receive deterministic references on inspection. The narrator's `world_inspect` can query the same accepted records. Private knowledge stays in its own prompt pipeline.

Use `/bootstrap rename-accepted nwc-ID NEW NAME` to rename an accepted entity by stable ID. The rename adds a branch revision and keeps the original ID, children, explicit aliases, and provenance. Room links, character locations, inventory ownership, and supported physical state migrate with the rename. Private grants and conversations follow the character's original identity even when another character takes the previous name. Rewinding restores the earlier names and state. Ambiguous physical names, locked names, and conflicting destinations are rejected.

## Edit a draft and manage sources

- Use `/bootstrap edit hall A public reading room with clockwork shutters.` to change the description.
- Use `/bootstrap lock hall name` to protect the name, or omit the field to lock the entire entity. `/bootstrap unlock hall name` removes that lock. To lock a fact, use `/bootstrap patch {"op":"lock","group":"facts","ref":"layout"}`.
- Use `/bootstrap regenerate hall Describe the shutters.` to request a new description. Use `/bootstrap regenerate entity REF DIRECTION` when the reference is also a subcommand. The runtime preserves the reference, parent, relationships, and all other records. A locked description or cited fact blocks the request.
- Use `/bootstrap regenerate region "North Marsh" Rework the waterfront.` to revise part of a region, or `/bootstrap regenerate module object Update the furnishings.` to revise entities of one WIR type. Add `page N` before the direction to work through groups of eight editable entities. Region revisions can reparent an entity under a compatible entry on that page. Reference IDs, connections, source records, and private knowledge are preserved. Source-backed records and locked fields are excluded from edits. The review shows the before and after values. The entire validated batch is journaled as one edit and can be undone before acceptance.
- Use `/bootstrap patch {"op":"set","ref":"lee","field":"parent","value":"dock"}` to move a character. Patch groups are `entities`, `connections`, `sources`, and `facts`. A connection uses `from` and `to`. Adding an entity, source, or fact uses a `value` object. Use `/bootstrap undo` to reverse the latest edit since the last compacted snapshot.
- Use `/bootstrap source-file survey "/path/to/survey.md"` in the local terminal, or choose **Add world draft source** in the browser library. The file must be text, Markdown, or JSON. Use `/bootstrap sources` or `/bootstrap sources survey` to inspect imported sources and their facts. Supply the quote and optional UTF-8 byte offset when adding a source fact.
- Use `/bootstrap source-directory "/path/to/sources" 2` in the local terminal to import supported files down two directory levels. One validated edit applies the import. The browser upload reads a file selected on the browser device.
- Use `/bootstrap source-policy ranked` to check citations against competing claims with the same subject and predicate. Locked claims take priority, followed by source precedence. Conflicting claims at the same authority remain unresolved. The validator rejects an unsupported citation and preserves every source record. `/bootstrap source-policy manual` restores manual conflict review.

After reviewing extracted facts, use `/bootstrap source-plan JSON` to build a hierarchy and its connections from the selected facts without another model request. Each entry specifies `ref`, `type`, `fact`, and its `parent` when required. The fact's subject becomes the name unless you supply `name`. The entity uses the exact quote as its description and locks the description and citation. A `private-knowledge` entry uses its parent as the recipient and files the quote as hearsay. A source plan uses the current conflict policy and applies as a single validated draft edit.

Use `/bootstrap task source-model ROOT ["FACT_REF","OTHER_REF"]` to have the compiler propose a hierarchy from up to sixteen reviewed public facts, then run the task. The model receives the selected quotes and can propose only new entries inside that scope. The compiler binds exact quotes and validates references and source priority. Review the proposed hierarchy and connections before accepting. Use an explicit source plan when assigning private knowledge.

Use `/bootstrap task source-review ["FACT_REF","OTHER_REF"]` to compare selected quotes for potential contradictions, including differently worded accounts. Run the task and inspect `/bootstrap sources @conflicts`. The review is advisory. Resolve it by editing the structured claims or selecting source authority. Changing either quote marks the review stale.

For a draft with the building `archive` and reviewed facts `hall-fact` and `stacks-fact`, create two rooms and link them with this command.

```text
/bootstrap source-plan {"entries":[{"ref":"hall","type":"room","parent":"archive","fact":"hall-fact"},{"ref":"stacks","type":"room","parent":"archive","fact":"stacks-fact"}],"connections":[{"from":"hall","to":"stacks"}]}
```

## Schedule generation and source extraction

1. Open a typed draft with named parent entities. Run `/bootstrap task add lower room 2` and `/bootstrap task add upper room 2` to build out separate buildings.
2. Use `/bootstrap task add task-1-1 object 1 1` to place an object in the first room from task 1. The last argument identifies the prerequisite task.
3. Set a worker count with `/bootstrap task workers 8` or select `inf`. Set the request ceiling with `/bootstrap task budget 100`. The gateway and model provider determine how many requests can execute concurrently. The default request ceiling is 72 per draft.
4. Use `/bootstrap task run` to start or resume, `/bootstrap tasks` to inspect status, and `/bootstrap task pause` to stop scheduling after active requests finish. Use `/bootstrap tasks PAGE` to navigate graphs with more than twenty tasks. Restart restores progress and waits for an explicit run command. `/bootstrap task cancel ID` cancels an incomplete task and preserves its accepted batches.
5. Use `/bootstrap task extract SOURCE` to queue extraction from an imported source. Chunks of up to 4,800 bytes prefer paragraph boundaries. The compiler checks that each model-proposed quote occurs in the chunk and stores its byte offset. The subject, predicate, and value are the model's interpretation of that quote. Review them before using the fact as authority.

Use `/bootstrap task plan-model PARENT DIRECTION` to ask the compiler for a scoped, ordered plan. Native validation checks parent types, scope, and dependencies before saving it. The plan waits for `/bootstrap task run`. Use `/bootstrap task plan {"tasks":[...]}` to enter a plan manually. Each task has `parent`, `type`, `count`, and an optional array of earlier task IDs in `after`.

Use `/bootstrap task economy ROOM_REF` in an open typed draft to plan a local currency, stock object, market, and price. Native prerequisites make the price wait for its market and stock. Typed tasks also generate rules, organizations, history, environment records, and relationships. Generated properties use their WIR types and units. Reference properties resolve against records in the current draft, and a task with missing prerequisite records stops before requesting inference.

`/bootstrap presets` lists built-in and saved construction presets. `/bootstrap preset load "Large city"` loads default modules and scheduling settings. Use `save`, `duplicate`, `rename`, and `delete` for custom presets. Version 3 exports include context and repair settings alongside modules, worker settings, batch size, and token, request, and duration budgets. The importer also accepts versions 1 and 2. Presets contain no connection credentials. `/bootstrap task batch auto|N` sets batch sizing.

Task inference uses the `world-compiler` gateway route. The gateway administrator can supply `NEUTRINO_COMPILER_ENDPOINT`, `NEUTRINO_COMPILER_MODEL`, and `NEUTRINO_COMPILER_KEY` in the server environment. A shared llama.cpp endpoint keeps the configured slot behavior.

Use `/bootstrap task tokens N` to stop scheduling once the provider has reported at least N tokens, or `off` to disable this threshold. Requests already running may finish. The task panel reports the last elapsed time and TTFT when available. For KoboldCpp model IDs the compiler asks the chat template to disable thinking. `NEUTRINO_COMPILER_NO_THINK=0` overrides that choice.

Use `/bootstrap task output N` to cap aggregate output tokens for new typed task requests. Run budgeted tasks on the workspace host with a matching gateway. Before dispatch the compiler reserves tokens from the remaining balance and saves that reservation. The gateway sends the reserved amount as the provider's completion limit. The compiler reconciles positive usage reports and keeps the full charge after interruption or when usage is missing. A provider that reports exceeding the cap has its batch rejected. `output off` disables reservations.

Use `/bootstrap task input N` to set an aggregate input budget for new typed task requests on the workspace host. The compiler estimates the full prompt, including chat framing, reserves the estimate before dispatch, and substitutes provider-reported input usage when available. If a proposed batch will not fit, the compiler tries a smaller batch and preserves the required context. It reports when the smallest batch will not fit. The provider's tokenizer can report more than the estimate after dispatch. That usage is charged and further requests pause at the ceiling. Use `input off` to disable the ceiling.

Use `/bootstrap task duration SECONDS` to limit active generation time for a typed draft, or `duration off` to disable the limit. Concurrent workers share one clock. At the deadline Neutrino cancels active requests and preserves compiled batches. Checkpoints store elapsed generation time, and time while paused or offline does not count. Raise the budget to resume from the last completed batch.

Use `/bootstrap task context N` to set a per-request context estimate. Neutrino estimates the prompt, reserves room for the expected completion, and tries a smaller batch if necessary. It sends a completion cap for the remaining context. If even the smallest batch will not fit, the task pauses with its earlier work intact. `context off` uses the provider route's regular cap. Use `/bootstrap task repairs N` to set how many repairs follow an invalid batch, including zero. The default is one repair, with feedback limited to the failed batch.

For typed entity batches on KoboldCpp, the gateway also sends a schema with the exact requested array length. Native validation still checks the result before staging it. Set `NEUTRINO_COMPILER_SCHEMA=0` on the gateway if the provider does not support the schema option.

## Expand an accepted location

Open an empty draft and use `/bootstrap expand nwc-ID room 2` to plan two rooms under an accepted building or floor. Run the task, review the new rooms, then accept them. The original location keeps its stable ID. The compiler verifies that any accepted parent or connection endpoint is visible in the current branch before staging changes. To connect a new room to an accepted room, include the accepted room in the WIR as a read-only external scope and use its stable ID in the connection.

`/bootstrap expansion on-approach` opts a story into planning one child when `/go LOCATION` or an autopilot `approach` intent names an unambiguous, undeveloped accepted location. Autopilot offers this action only while the compiler is idle. Approach-enabled planning uses the narrator provider's bounded JSON route. It checks the branch and policy after the planning wave drains. At most one intent per wave schedules a draft. An autopilot-triggered expansion pauses further planning until review. The character remains in place, and the generated records become canonical only after acceptance. `/bootstrap expansion manual` disables both triggers.

## Representation and authority

WIR version 1 requires an `entities` array. Each entity has a symbolic `ref`, `type`, `name` and `description`, with an optional `parent` and source `fact`. References are case-insensitive for ASCII characters. Hierarchy types can skip levels in the order world, region, settlement, district, building, floor and room. Controllable characters, NPCs, and objects require a room parent. Strictly increasing ranks preclude containment cycles. Undirected traversal connections link rooms and are independent of hierarchy. Objects can reference a same-room `carriedBy` character, optionally with `worn: true`, or a same-room `placement` with a target object and an `in`, `on`, `under`, or `beside` relation.

Optional `sources` carry a `ref`, `title` and inline `text` of up to 256 KiB per source. Optional `facts` carry a `ref`, `source` and verbatim `quote`. A quote must occur in its source. A referenced fact adds its citation to the accepted entity. Names and descriptions describe fictional state. The compiler verifies the quote's presence. Semantic entailment and conflicts between sources still require review.

Use `knowledge` to grant a belief, memory, observation, assumption, or sourced quote. Each record has a `ref` and either a `text` or `fact` reference. Private records require a `recipient` character reference and reach only that character's prompt. `visibility: "public"` reaches all characters and the narrator, while `visibility: "narrator"` stays in the narrator prompt. All three scopes respect branch ancestry. A character's optional `objective` initializes their autopilot profile.

Generate shared or narrator-only knowledge with `/bootstrap task add LOCATION_REF public-knowledge N` or `/bootstrap task add LOCATION_REF narrator-knowledge N`. The location provides generation context and a stable provenance reference. Visibility is fixed by the task and previewed with `/bootstrap setup LOCATION_REF`.

Use `physical` to seed local 3D layouts. Each record has a `ref`, a `room` reference, metre-based `min` and `max` vectors, and optional ordered `setup` operations such as `scene_place`, `scene_material`, or `scene_body`. The compiler validates operations on a copy of the branch's simulation state and only commits them on acceptance. Setting `resolve` to true allows the story's existing uncertainty policy to resolve supported placeholders. Numerical solvers start on demand through the simulation interface.

Use `/sim layout follow` to activate the saved layout named for the current room when the active perspective or its location changes. Rooms without a layout leave 3D solvers idle. Inactive rooms retain objects and saved fields, including CFD checkpoints, and no solver runs just because a room becomes active. Use `/sim layout manual` to choose layouts explicitly again. The policy follows one active perspective.

To resolve a sound or flash in another occupied room, supply its exact name as `room` in `scene_sensor` and `scene_emit`. Each room uses its own saved layout and only characters present there can detect the signal. Emissions are evaluated on demand and preserve the current perspective and active layout. A character can recall their own observations from an earlier room on the current branch.

Catalog types include `rule`, `organization`, `history`, `currency`, `market`, `price`, `environment`, and `relationship`. Optional typed `properties` carry data such as chronology, supported environmental units, currency links, affiliations, and relationship endpoints. A relationship score initializes the corresponding bond. Economy records are inspectable world data. Use `start` for the starting minute, automatic clock step, weather, and default location. It can also be edited with `/bootstrap patch {"op":"start","value":{...}}`.

`src/world_compile.c` resolves symbolic references and checks generated local batches against draft and accepted indices. Final acceptance validates the complete world. On a local workspace or host, the app saves the canonical events and clears the checkpoint together. If that save fails, the current branch and its pending world stay available. A linked client reports that host sync is pending until the host receives the change.

Flat batches keep exact-count, pause and resume behavior. Batch size grows on short successful replies and falls after long replies or a retry. A retry receives the validator's diagnostic when available. Context contains recent names and up to four explicit matches per type from `[[exact name]]` references in extension or resume guidance. For example, use `/bootstrap extend Connect the new annex to [[Reading Hall]]`.

## Draft storage and recovery

Use `/bootstrap relocate LOCATION_REF NEW_PARENT_REF` to move a location across the draft hierarchy. Review the old and new parents and the counts of attached records before accepting. The location retains its draft reference, links, occupants, and saved geometry. Use `/bootstrap regenerate replace OLD_REF NEW_REF [DIRECTION]` for a genuinely different draft entity. The compiler keeps its type and parent and stages a new identity for review. The replacement requires explicit resolution of dependent links, children, knowledge, and layouts. Locked and source-backed entries are protected. Use `/bootstrap undo` to revert either staged operation.

Standalone workspaces append validated WIR edits, accepted typed task batches, and new flat batch entries to a checksummed `.nwc-journal` file beside the workspace. The app flushes each append before reporting success. Task configuration, request starts and failures, remapped links, undo, story changes, and final acceptance use the workspace's atomic snapshot save. Typed drafts also write a compact snapshot on the edit after 64 queued patches. If an append fails or the log reaches its storage limit, the app attempts an atomic snapshot and reports a save failure if that fails too.

On restart, Neutrino checks the journal against the workspace identity and sequence, then replays the intact prefix. The next snapshot advances the saved sequence. A leftover journal from an older snapshot cannot replay its edits a second time. The first new append replaces that leftover file. These checks cover interrupted app processes and incomplete records. Power-loss guarantees depend on the storage platform.

Use workspace export for a self-contained copy of the current draft and story. For a file-level backup, copy the workspace and its matching journal while the app is closed. Hosted synchronization keeps its existing snapshot protocol. An accepted run retains operation summaries, source files, and facts.

## Regional solvers

Use `/sim regions auto` for one second of simulation per positive story-clock advance, or `/sim regions auto SECONDS` to choose a horizon from 0.001 to 10 seconds. Use `/sim regions off` to disable it. The policy is stored with the story and starts off for existing workspaces. Both accepted replies with an automatic clock step and explicit `/time advance` use it.

The scheduler steps occupied named layouts with configured CFD, movable rigid bodies, or saved spill state. Several controllable characters in one room share a single solve. NPCs alone leave their room paused. Each room keeps its own saved solver state and resumes from that state when a controllable character returns. The selected layout does not change. Solvers run in bounded sequence, with rigid geometry updated before CFD, and the first eligible room rotates between clock advances so tight budgets can serve different rooms.

This horizon separates numerical time from story time. A five-minute clock advance with the default one-second horizon simulates one second per eligible room. Read the actual per-room interval and solver decisions in `/trace`. Acoustic and optical measurements remain event-driven. A failed solve or checkpoint leaves the previous room intact. Solver working buffers are released between rooms. Branch replay restores the recorded snapshots without running the solvers again.

## Allocation recovery

World event staging, branch reconstruction, final acceptance, draft checkpoints, and regional solver updates handle allocation failure at their transaction boundaries. A failed acceptance leaves the saved branch and its draft available. If a checkpoint cannot be allocated, draft generation pauses and keeps the previous checkpoint. Use `/bootstrap checkpoint` to retry with the current in-memory draft. A subsequent successful save includes all pending edits.

The allocation tests inject failures in native code and verify recovery and preservation of previously valid data. The checks cover the world compiler and regional simulation paths. Other application components retain their own allocation behavior.

## Capability status

| Area | Current state |
| --- | --- |
| Representation and identity | WIR 1, draft-local references, stable event IDs, deterministic references for legacy state, branch-aware retrieval, and canonical renaming of hierarchy, runtime, and catalog entities. Ambiguous physical bindings require disambiguation. |
| Generation | Flat batches, hierarchical WIR proposals, dependency-aware city, top-down, economy, and source-backed plans, adjustable modules, and typed tasks with prerequisites, independent workers, adaptive or fixed batch sizing, persisted progress, request and duration limits, estimated input and reserved output token budgets, and named presets. Exact provider tokenization before dispatch remains open. |
| Index and validation | Branch-local ID, field, adjacency, alias, and word indices with paginated retrieval. Description edits and simple generated rooms, characters, NPCs and objects validate incrementally; richer patches and final acceptance use full validation. Indices rebuild from durable authoritative records after restart. |
| Persistence and editing | Named checkpoints, append records for standalone edits and accepted batches, torn-record recovery, typed compaction, undo since compaction, validated rebase, locks, and scoped regeneration with preview. Draft locations can move across regions with stable references. Model-driven replacement supports independent draft entities. Task scheduling metadata and hosted synchronization still use snapshots. |
| Sources | Bounded text, Markdown and JSON imports, local directory selection, resumable chunk extraction, exact quote and byte-offset validation, reviewed-fact hierarchy and knowledge plans, ranked authority for matching structured claims, advisory review of potential contradictions, and fact locks. |
| World features | Hierarchy, traversal, controllable parties and NPCs, starting inventories, typed market and price records, world catalog and chronology, initialized bonds, and branch-aware expansion with an opt-in player or autopilot approach trigger. Inspect shows semantic and physical detail levels. Saved layouts can follow the active room. Occupied named layouts can automatically advance CFD, rigid dynamics, and runoff on clock advances. Sensory events can target multiple occupied rooms independently. Autopilot can transfer carried items between party members in the same room. |
| Simulation and knowledge | Generated room bounds and box approximations for existing objects, validated room initialization, generated private, public, and narrator-only knowledge, per-character objectives, and explicit resolution of supported uncertainty markers. Automatic generation of richer geometry and solver settings and full solver lifecycle policies remain open. |
| Resource handling | Native fault tests cover WIR compilation, atomic description edits, incremental batch staging, world event validation and binding, task plans, source import, workspace snapshots, and regional solver checkpoints. Export and sync snapshot failures return an error. |

## Verification and reproduction

Run the CMake suite with `ctest --test-dir BUILD --output-on-failure`. It includes native draft-journal replay and interrupted-tail recovery. Run `scene_physics_test --world-compiler-scaling` for native 100-to-100,000-entity scaling and a last-entry lookup comparison with a linear scan. That fixture measures compilation and validation in memory. The disk-journal benchmark compares edit request latency on the same workspace with an 8 MiB scratchpad and verifies real process restart, write failure fallback, and portable export. Legacy accepted-world replay and whole-workspace snapshots still incur serialization costs.

Release packages contain each runner's native `benchmarks/world-compiler-scaling.csv` with cold catalog construction and warm word-query times. The verification bundle contains the browser API harness, deterministic import and provider fixtures, live-provider results, and raw measurements. The harness uses Python only for testing.
