# Phase III.1 world setup and party control

## Commands

| Command | Behavior |
| --- | --- |
| `/bootstrap` | Opens the world setup panel. Set a premise, reference notes, and a party size, then generate and review a draft. |
| `/party` and `/autopilot` | Open the party panel. Select a character to configure their objective, preset, and action budget. |
| `/autopilot "Alice Morgan"` | Opens one character's profile. Explicitly enable their autopilot from this panel. |
| `/autopilot step` | Gives one eligible character a planning opportunity in round-robin order. |
| `/autopilot mode event` | Runs armed characters in response to story, world, simulation, and knowledge changes. Also available from the party panel. |
| `/autopilot mode step` | Stops scheduling new rounds on events. Actions already in progress can finish. |
| `/switch` or `/switch "Bob Williams"` | Opens perspective selection or switches directly. It leaves character control modes and the story clock as they were. |
| `/control`, `/control NAME`, and `/control all` | Open manual control management, reclaim one character, or reclaim the current story's whole party. Quote a character literally named `all`. |
| `/place "Copper Key" on "Writing Desk"` | Records a relationship between an accessible item and a nearby item or room. Supported relationships are `in`, `on`, `under`, and `beside`. |
| `/sim uncertainty exact 100 40` | Enumerates all 20 equally weighted friction inputs for a 100 N normal force and 40 N demand. The expected result is 10 of 20. |

Terminal panels use ↑ and ↓ to select, Enter to activate, and Escape to close. Browser panels present the same options as buttons and text fields. Manuscript scenes retain `/control name | value` for creative controls.

## Bootstrap and placement

Bootstrap sends the user's premise and optional reference notes to the configured inference provider. A draft can contain up to eight new rooms and one to four controllable characters, with optional links between rooms. Preview creation validates all entries in a temporary world. Accepting validates again against the same story head and world revision and records the accepted draft as one branch event. Colliding room names are rejected. A partial or invalid draft remains outside the story. Accepted bootstrap runs keep provenance for the premise and supplied notes.

Placement reuses existing inventory reachability rules and stores its relationship on the world event log. Taking the item clears its placement. An item cannot be its own target or complete a containment cycle. These relationships describe semantic position within a room. Geometric support, load capacity, moving containers with contents, and collision constraints remain open.

## Autopilot

Each character gets a numeric identity from their creation event. Existing character events derive that identity from their position in the append-only event list. Profiles persist by identity, and accepted autonomous actions record the acting identity and profile revision. Character renaming and migration of named memory and physical properties to stable identities remain open.

Autopilot starts in manual-step mode. Arm each intended character with `/autopilot start NAME` or the character panel, then choose event mode to give them an initial planning opportunity. After that, new story turns, manual world actions, simulation changes, and private knowledge grants wake the scheduler. Multiple changes can coalesce into one round. Perspective changes and the scheduler's own commits leave it asleep. The default per-character activation budget is eight attempts, configurable from one to 24. Each active story session has a budget of 24 attempts. Profiles persist across restart. Running modes, pending work, and counters are session-local.

Each round queues the armed characters in round-robin order. Up to two planners run against the same snapshot at a time. Additional characters plan against the resulting state. Each receives only their authorized conversation, local room and inventory, sensory observations, and shared beliefs. The gateway and provider determine whether requests execute concurrently upstream. A provider with one generation slot can still serialize requests.

The runtime takes one `wait`, `move`, `take`, `drop`, or `say` intent per actor and commits in dispatch order. Each intent is validated against the latest state, so two characters reaching for the same item cannot both take it. An external state change invalidates outstanding plans and schedules a fresh round in event mode. Reclaiming a character or editing their profile cancels that character's pending request. `/control all` clears the queue and cancels every uncommitted action. Each accepted action advances the story's configured automatic clock when simulation is enabled. A manual clock stays fixed until the user advances it.

## Verification and remaining scope

The Windows and Linux builds can run the existing CTest suite. The packaged integration harness uses a deterministic provider to verify bootstrap preview and acceptance, separate character prompts, item contention, cancellation, and restart. The live harness tests the same entry points against a separately configured provider. The terminal harness drives the real console through a POSIX pseudo-terminal. A browser run exercises rendered controls with a headless browser.

| Area | Current scope |
| --- | --- |
| Identity | Party IDs, legacy ordinal migration, and profile persistence. Stable room, item, material, and property IDs and rename-safe knowledge remain open. |
| Authority | Character-scoped prompt and runtime-validated intents. Separate belief simulations and speculative character physics remain open. |
| Setup | Interactive room and party generation, source notes, preview, and append-only extension. Source retrieval, physical setup, rich fidelity settings, and named setup presets remain open. |
| Autopilot | Manual steps, event-triggered concurrent planning, ordered commits, five presets, and per-character cancellation. Independent timers, shared action durations, and detailed behavior sliders remain open. |
| Statistics | Exact enumeration and independent sampling for the existing traction model. Arbitrary plan ensembles and general registry unification remain open. |
| Physics | Existing perception and multiphysics tools continue to run. Additional coupling, signal intelligibility, and GPU scaling were outside this implementation. |

Run the bundled harnesses from the extracted package with Python on the development machine.

```text
python benchmarks/phase_iii_1.py neutrino.exe phase-iii-1-proof.json
python benchmarks/phase_iii_1_live.py neutrino.exe http://127.0.0.1:8080/v1 MODEL phase-iii-1-live.json
python benchmarks/phase_iii_1_concurrent.py neutrino.exe autopilot-live.json --endpoint http://127.0.0.1:8080/v1 --model MODEL --reps 5
python3 benchmarks/phase_iii_1_terminal.py ./neutrino phase-iii-1-terminal.txt
```
