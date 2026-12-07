# Fiji Suite architecture

Model-View-Controller plus the State pattern, with a contract-first bridge to the Fiji-chan bot. The rules are in
`CLAUDE.md`; `tools/check-architecture.py` enforces them.

## Layers

```
            ┌──────────────── View (src/view, data/web) ────────────────┐
            │ docks, dialogs, widgets, deck pages                        │
            └──────┬─────────────────────────────▲───────────────────────┘
          intents  │                             │ signals
                   ▼                             │
 hotkeys ──► ┌──────────── Controller (src/controller) ─────────┐
 local deck  │ CommandDispatcher (thread-safe queue)             │
 server  ──► │   └─ handlers ── ObsApi (src/obs) ──► libobs      │
 obs-ws  ──► └──────┬────────────────────────────────────────────┘
                    │ change                    ▲ Command / CommandResult
                    ▼                           │
            ┌── Model (src/model) ──┐   ┌── Bridge ACL (src/bridge) ──┐ ◄── WebSocket ──► Fiji-chan bot
            │ decks, settings, …    │   │ envelopes ⇄ Commands/events │     (BRIDGE_CONTRACT.md)
            │ LocalStore ─► ObsData │   └─────────────▲───────────────┘
            └───────────────────────┘                 │ state, capabilities
            ┌── State (src/state) ──────────────────────────────────────┐
            │ LinkStateMachine: STANDALONE / CONNECTING / LINKED; outputs; deck keys │
            └───────────────────────────────────────────────────────────┘
```

## Threads

| Thread | Runs |
|---|---|
| OBS/UI (Qt main) | views, models, state machines, the dispatcher's consumer, every libobs call made by handlers |
| Link transport | the bot WebSocket; `BridgeAcl::onFrame` parses and posts Commands; ACKs are queued back to it |
| Local deck server | HTTP for the deck pages; posts Commands |
| obs-websocket | vendor requests; posts Commands and waits for their CommandResult |

Only the dispatcher crosses threads: everything else stays on the thread that owns it.

## The link states

```
 STANDALONE ──address set──► CONNECTING ──HELLO done──► LINKED
     ▲                          │  ▲                       │
     └──failure (reason)────────┘  └────────dropped────────┘
 any ──address cleared──► STANDALONE
```

`STANDALONE` is a full working mode: decks, outputs and docks all work. Twitch-dependent controls are disabled with an
explanation until `LINKED`, and the accepted capabilities say which bot features are there.

## How the legacy code moved

`src/docks`, `src/dialogs`, `src/utils`, `src/decks` and `src/fiji-suite.cpp` predated the layers. Each piece moved in
its own change: its data into a model, its life cycle into a state, its libobs calls into a handler or adapter in
`src/obs`, its widgets into `src/view`, with tests for the model, state and handler, and its entry left the legacy
list. All of it has moved; the list now holds only `src/version.h.in`.

Moved so far (0.6.0): the bot link. The curl transport, the ACL and `BotLink` are in `src/bridge/`; the link's life cycle
is `state::LinkStateMachine`; bot commands run through `controller::CommandDispatcher` and `ObsCommandHandler`; and
`obs::RequestObsApi` reaches OBS through the plugin's request table until those calls move into it as direct libobs
calls. `src/app/plugin.cpp` builds them when the module loads.

Moved in 0.7.0: the decks. `model::DeckModel` (saved through `obs::ObsDataStore`, still `decks.json`) and the deck
engine (`model/deck-engine`), `state::DeckKeys` (idle, held, running, held and running),
`controller::DeckController` (every deck action, from the bridge, the local deck server, obs-websocket and the
hotkeys, goes through the dispatcher), and behind `obs/deck-port.hpp` the steps that act on OBS
(`obs::ObsDeckSteps`) and the hotkeys (`obs::ObsDeckHotkeys`). The deck pages are the view.

Moved in 0.8.0: starting and stopping outputs, and their life cycle. `model::planOutputs` says what a target means
(all, a group, OBS's own outputs, a name), `state::OutputStates` follows each output (IDLE, STARTING, ACTIVE,
RECONNECTING, STOPPING, FAILED) from OBS's signals, and `controller::OutputController` serves `output.start` and
`output.stop` through `obs::OutputBackend`. The bridge reports `output.state` from the state machine. The output
dock, its widgets and the encoder setup are still legacy views; they move next.

Moved in 0.9.0: the look. `model::planThemes` decides which theme files to write or remove, `obs::installLook`
registers the fonts and copies the themes, and `view::showRestartNotice` is the first view. The update check is
`model::isNewer`, `controller::UpdateChecker`, `obs::GitHubReleases` (behind `obs/update-port.hpp`) and
`view::showUpdateOffer`.

Moved (unreleased): the Capture dock. `model::Captures` lists the game and window captures and the window each has
hooked, `obs::ObsCaptures` follows OBS's sources into it and is the `obs/capture-port.hpp` for choosing a window,
`controller::CaptureController` serves the settings menu, and `view::CaptureDock` is the dock.
Moved (unreleased): the reactive image. It has no dock: every setting is on the source's own Properties, so OBS saves
them with the scene collection. `model::ReactionSettings` is the settings of one source (pictures and offsets per voice
state, bounce, glow, voice levels in dB) and holds the maths (`levelFromDb`, `bounceHeight`, `glowAmount`,
`easeToward`), `state::ReactionStateMachine` has one class per voice state (idle, talking, loud) with hysteresis and a
hold timer, `obs::AudioLevelPort` is where the voice level comes from (`obs::ObsAudioLevels` is the obs_volmeter one,
and a Discord provider can implement it later) and `app/reactive-image-source.cpp` is the source: it reads its OBS
settings into the model, runs the state machine on the graphics thread and draws. The volmeter calls back on OBS's audio
thread and only stores an atomic; the source destroys its subscription before it frees anything else.
Moved (unreleased): the Live Scenes dock. `model::LiveScenes` is the list and which entry is on program,
`controller::LiveScenesController` adds, removes, reorders and switches through `obs/scene-port.hpp`, `obs::ObsScenes`
and `obs::ObsLiveScenesSync` talk to OBS (the scenes, saving with the scene collection, renames), and
`view::LiveScenesDock` is the dock. obs-websocket's live-scene requests use the controller.
Moved (unreleased): the Transitions dock. `model::transitionNameProblem` and `model::copyChoices` are its rules,
`controller::TransitionsController` works on the transitions of the canvas the Scenes dock shows through
`obs/transition-port.hpp`: `obs::FrontendTransitions` for OBS's own (and the types and the duration), and the canvas
canvas engine's transition set (`obs::CanvasScenes::transitionSet()`) for a Fiji Suite canvas.
`view::TransitionsDock` is the dock.
Moved (unreleased): the Filters dock. `model::FilterList` holds the shown source's filters, with the rules for which
types fit a source and for free names; `obs::ObsFilters` follows OBS into it and is the `obs/filter-port.hpp` that
changes filters (removing one stays undoable); `controller::FiltersController` is what the dock does, and
`view::FiltersDock` is the dock. The Properties dock tells it which source to show through
`fiji_filters_show`/`fiji_filters_deselect`, and a chosen filter opens there.
Moved (unreleased): the Stats dock. `model::OutputStats` matches OBS's encoders, outputs and canvases into rows and
works out the rates, from a `model::StatsSnapshot` that `obs::ObsStatsSource` reads (`obs/stats-port.hpp`).
`controller::StatsController` is the one-second clock's step, and `view::StatsDock` holds the table, the graphs and
the grouped header; `src/app/plugin.cpp` keeps its columns per dock mode.
Moved (unreleased): the Multiview's rules. `model::TileOutputs` says which outputs a canvas tile shows, their status
lines, bitrate and dropped-frame warning, and whether the canvas is on air; `model::multiviewColumns` lays out the
grid. `view::MultiviewDock` draws the tiles with pictures the app makes (`view::canvasPicture()`).
Moved (unreleased), the rest of it:
- **The app layer** (`src/app/`) is the composition root: `plugin.cpp` (the module's entry points, formerly
  `fiji-suite.cpp`), the obs-websocket requests, and the widgets that draw an OBS picture: `app::ObsDisplayWidget`,
  `app::ObsPicture` behind `view::canvasPicture()`/`sourcePicture()`, `app::openProjector` behind
  `view::Projector::Open`, and `app::CanvasPreview` (the canvas editor's display). Views ask for these through
  factories the app sets, so they never touch OBS rendering.
- **The settings dialogs** (`src/view/config-dialog` and the output dialogs) edit the profile as `model::Data` through
  `controller::SettingsController` and `obs/settings-catalog`; the hotkey editor uses `model::HotkeyPort`.
- **The canvas editor**, `obs::CanvasEditor`: drawing the preview and editing scene items with the mouse and keys.
- **The source list and its menus**: `view::SourceTree`, `view::SourcesPanel` and `view::ItemMenus` over
  `model::SceneItemsPort` (`obs::ObsSceneItems`), used by the Sources dock and every canvas dock; scene undo is
  `obs/scene-undo`.
- **The canvas dock**: `obs::CanvasScenes` is the canvas (scenes, studio mode, transitions, links, saved layout,
  drops), with a registry for code without a dock; `controller::CanvasController` and `view::CanvasDock` on top,
  built by `app::makeCanvasDock`.
- **The Scenes dock**: `view::ScenesDock` over `model::ScenesPort` (`obs::FollowedScenes`: the main canvas, a Fiji
  canvas or another canvas).
- **The canvas clone dock**: `obs::CanvasClone`, `controller::CloneController`, `view::CanvasCloneDock`.
- **The projector** (`view::Projector`) and **the multiview** (`view::MultiviewDock` over
  `controller::MultiviewController`).
