# Phase III.1 world setup and party control

## Commands

| Command | Behavior |
| --- | --- |
| `/bootstrap` | Opens the world setup panel. Set a premise, reference notes, and a party size, then generate and review a draft. |
| `/party` and `/autopilot` | Open the party panel. Select a character to configure their objective, preset, and action budget. |
| `/autopilot "Alice Morgan"` | Opens one character's profile. Explicitly enable their autopilot from this panel. |
| `/autopilot step` | Gives one eligible character a planning opportunity in round-robin order. |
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

Autopilot uses manual steps and one active request per workspace. The default per-character activation budget is eight attempts, configurable from one to 24. The workspace session budget is 24 attempts. Profiles persist across restart. Running modes, pending work, and counters are session-local. Perspective changes leave pending work for other characters alone.

The planner receives the selected character's authorized conversation, local room and inventory, sensory observations, and shared beliefs. It returns one `wait`, `move`, `take`, `drop`, or `say` intent. The runtime binds the actor and validates the action against the branch before appending its result. A change to the story head, world revision, or simulation log invalidates a pending action. Reclaiming a character or editing their active profile cancels that actor's pending request. Only accepted actions are saved. Movement uses existing room links, and item contention uses existing inventory ownership. Each accepted step uses the story's configured automatic clock increment when simulation is enabled. A manual clock stays fixed until the user advances it.

## Verification and remaining scope

The Windows and Linux builds can run the existing CTest suite. The packaged integration harness uses a deterministic provider to verify bootstrap preview and acceptance, separate character prompts, item contention, cancellation, and restart. The live harness tests the same entry points against a separately configured provider. The terminal harness drives the real console through a POSIX pseudo-terminal. A browser run exercises rendered controls with a headless browser.

| Area | Current scope |
| --- | --- |
| Identity | Party IDs, legacy ordinal migration, and profile persistence. Stable room, item, material, and property IDs and rename-safe knowledge remain open. |
| Authority | Character-scoped prompt and runtime-validated intents. Separate belief simulations and speculative character physics remain open. |
| Setup | Interactive room and party generation, source notes, preview, and append-only extension. Source retrieval, physical setup, rich fidelity settings, and named setup presets remain open. |
| Autopilot | Manual-step fairness, five presets, per-character controls, and cancellation. Concurrent planning, event and time scheduling, a shared action-duration model, and detailed behavior sliders remain open. |
| Statistics | Exact enumeration and independent sampling for the existing traction model. Arbitrary plan ensembles and general registry unification remain open. |
| Physics | Existing perception and multiphysics tools continue to run. Additional coupling, signal intelligibility, and GPU scaling were outside this implementation. |

Run the bundled harnesses from the extracted package with Python on the development machine.

```text
python benchmarks/phase_iii_1.py neutrino.exe phase-iii-1-proof.json
python benchmarks/phase_iii_1_live.py neutrino.exe http://127.0.0.1:8080/v1 MODEL phase-iii-1-live.json
python3 benchmarks/phase_iii_1_terminal.py ./neutrino phase-iii-1-terminal.txt
```
