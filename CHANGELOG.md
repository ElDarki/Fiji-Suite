# Changelog

Versions follow [semantic versioning](https://semver.org); the README says what each part means here.

## Unreleased

- A new **Fiji Canvas** source shows one scene of another canvas (the main one by default) inside any scene, like a
  nested scene, so what an extra canvas shows can sit on the main canvas next to other sources. libobs draws and
  activates the scene itself; a canvas that shows itself is drawn once, never in a loop.
  Adding a scene of another canvas from a Fiji Add menu nests it as a scene item; if libobs refuses that (an extra
  canvas's scene in a main scene), a Fiji Canvas source pointing at the scene is added instead.
  `app/canvas-view-source.cpp`, `obs/obs-scene-items.cpp`; no change to the bot contract.

## 0.13.1

- Adding a source from the Add menu on the extra canvases no longer fails at random. The menu is shown on the stack
  and was destroyed before the queued add ran, so the add was dropped; it is now queued on the scene-items port.
- Add now logs a `[fiji-suite] Add source` warning when OBS cannot create or add the source, instead of failing
  silently.

## 0.13.0

- Reactive images: a new **Fiji Reactive Image** source. The avatar listens to any OBS audio source and shows a
  picture or .gif for idle, talking and loud, bounces with the level of the voice and can glow. Every setting is on
  the source's own Properties (per state: picture, offset, scale, loop; bounce; glow; the voice levels in dB), so it
  is saved with the scene collection and copied with the source. **Try** buttons pin a state for 10 seconds.
- Fiji Suite now targets OBS 33 only (it needs OBS 33 or newer): `buildspec.json` builds against OBS 33.0.1 and its
  obs-deps and Qt.
- Inside: `model::ReactionSettings` (the settings and the maths), `state::ReactionStateMachine`,
  `obs::AudioLevelPort` (the seam for a future Discord voice provider) with `obs::ObsAudioLevels`, and the source in
  `app/reactive-image-source.cpp`. No change to the bot contract.

## 0.12.1

- OBS no longer crashes after you close it. The plugin deleted its Outputs dock a second time after OBS had already
  deleted it (since 0.10.0 that second delete touched freed memory); docks OBS owns are now only forgotten.
- Decks: a hold key's "Hold" hint is in sentence case, like all UI text (it was in capitals).
- Decks: button labels are 13 px, the size Fiji-chan's style guide gives them (they were 14).
- Inside: `tools/check-guidelines.py` checks the deck pages against Fiji-chan's style guide (tokens for colours,
  corners, type and fonts; no capitals; no browser `confirm()`), in CI and ctest.

## 0.12.0

- Decks: **toggle** keys switch on and off with each press (on runs the steps, off runs the On release list) and are
  filled teal with a check mark while on. **Press and hold** keys (for risky keys like End stream) fire only after
  being held for a second on the deck pages; letting go early cancels.
- Decks: keys always use the Sun or Moon colours. A key's own colour is now a tag along its top edge (it used to
  fill the key), and a deck's colour is a dot on its tab (it used to fill the tray), so running and "on" keys read
  clearly on every key.
- Decks: opened from the bot's dashboard, the board follows the dashboard's Sun or Moon and leaves the switch to it.
- Bot link: bridge contract 1.4 tells the bot which toggle keys are on. Older bots still link and simply don't show it.

## 0.11.0

- Updates: the "new version" popup can now install it. On Windows, Install downloads the release zip, checks it
  against the release's SHA-256, puts it in place of the plugin's files and offers to restart OBS. In the Flatpak it
  downloads the bundle to your Downloads folder (checked the same way) and shows the one command that installs it,
  with a Copy button. Elsewhere, or when anything goes wrong, it opens the release page as before. Nothing is
  downloaded until you press Install.

## 0.10.0

- Transform dock: "Stretch to bounds" and "Scale to inner bounds only" (MaxOnly) were swapped; each now sets the
  bounds type it names.
- Settings: Cancel now throws away every change, including changes inside the canvas and output lists (they used to
  stay in the copy the dialog shares with the profile), and OK sees reliably what changed.
- Canvas docks: dropping text on a canvas made an empty text source (the text went into the canvas's own settings);
  it now becomes the text of the new source.
- Scenes, canvas clone and source list: changes OBS reports from its own threads (scenes added, renamed or removed,
  sources created) now reach the docks on the UI thread.
- Inside: every dock, dialog and widget follows the plugin's layers. The canvas, canvas clone, Scenes and Sources
  docks, the source list and its menus, the projector, the multiview and the settings dialogs are views over
  controllers and ports; their OBS work is in `src/obs` (the canvas engine, the canvas editor, the scene items and the
  clone); `src/app` puts it together. No legacy code is left. They work as before.
- Bot link: a bot too old to answer the link handshake (older than 1.4.0) no longer leaves the plugin stuck on
  "connecting". After 10 seconds it stops and says to update the bot (bridge contract 1.3).
- Themes: the "restart OBS to see the Fiji themes" notice now appears only when the theme files were really
  written. When a file cannot be written, the OBS log says which file, the folder and why. The log also always
  names the themes folder, to track down the themes not showing on Linux.
- Inside: the Capture dock follows the plugin's layers, with tests for which sources it lists, the hooked-window
  text and the window menu. It works as before.
- Inside: the Live Scenes dock follows the plugin's layers, with tests for adding, removing, reordering, following
  renames and marking the scene on program. It works as before, and the list is still saved with the scene
  collection. The obs-websocket requests for live scenes now read the list safely from any thread.
- Transitions dock: on the main canvas the remove button is now off. It used to take the transition out of this
  dock's list only, while it stayed in OBS; OBS's own Transitions dock removes them. Canvas transitions are removed
  here as before.
- Inside: the Transitions dock follows the plugin's layers, with tests for the name rules, the "copy from main" menu
  and what each canvas allows.
- Filters dock: the Properties button opens the selected filter (it did nothing); duplicating a filter no longer hangs
  when "Name 2" is already taken; reordering keeps the selected filter selected.
- Inside: the Filters dock follows the plugin's layers, with tests for which filters fit a source, names, renaming,
  duplicating, ordering and switching sources.
- Stats dock: an output, encoder or canvas that has just appeared no longer shows a huge first bitrate or frame rate
  (its whole total until then), so its graph keeps a sensible scale.
- Inside: the Stats dock follows the plugin's layers, with tests for how rows are matched, the names, the rates and
  hiding the dock.
- Inside: the Multiview's rules (which outputs each canvas shows, their status lines, the dropped-frame warning, the
  on-air border and the grid) move into the plugin's model layer, with tests. It looks and works as before.

## 0.9.0

- Inside: the look (Fiji-chan's fonts and the Fiji Sun / Moon themes) follows the plugin's layers: the rules for which
  theme files to write and which retired ones to remove are tested without touching the disk, and the restart notice
  is the first piece of the view layer. Nothing changes for you: the themes install and update exactly as before.
- Inside: the update check is split the same way (version rules, the decision, the GitHub request, the offer
  window), with tests for which versions are offered, skipped or ignored. It still asks GitHub once per OBS start,
  only when "Check for updates when OBS starts" is on.

## 0.8.0

- The bot hears every step of an output's life: starting and stopping too, not just live, reconnecting and stopped.
- Inside: starting and stopping outputs follows Model-View-Controller plus the State pattern, with an explicit state
  machine per output and tests for it, for what each target means (all, a group, OBS's own outputs, a name) and for
  the controller. The output dock and its buttons work as before.

## 0.7.0

- Deck keys know when they are held down: `get_deck_state` also says which keys are held, running, or both (the
  ground for press-and-hold keys on the deck pages).
- Deck sounds use OBS 33's audio monitoring switch (and the old one on older OBS), so the build has no warnings.
- Inside: the decks follow Model-View-Controller plus the State pattern. Every deck action, whether from a deck page,
  the bot, obs-websocket or a hotkey, runs through the same dispatcher. Tests cover the deck list, the key states and
  the deck controller. `decks.json` and its backup work as before.

## 0.6.0

- The link to the Fiji-chan bot speaks the new bridge contract (`BRIDGE_CONTRACT.md` 1.2): a handshake that agrees
  on what both sides can do, answers within 10 seconds, and full snapshots of OBS instead of the bot asking every
  15 seconds. **Needs Fiji-chan 1.4 or later**; older bots never finish the handshake.
- The bot address shows the link's state as it changes (off, connecting with the last error, connected), says why
  it stopped (a bad address, a bot speaking another link version), and explains what waits while OBS is not linked.
- The deck editor says whether triggers can fire right now.
- Inside: the plugin follows Model-View-Controller plus the State pattern (`CLAUDE.md`, `docs/architecture.md`).
  Every bot command runs through one thread-safe dispatcher on OBS's own thread, and the link is an explicit
  STANDALONE / CONNECTING / LINKED state machine, with tests for both.

## 0.5.0

- Fiji Sun and Fiji Moon are now themes of their own: pick them in **Settings → Appearance → Theme** instead of
  as a style of Yami. If you had picked one in 0.4.0, it stays picked.
- They follow Fiji-chan's style guide, not just her colours: pill buttons in Nunito Sans, a teal primary look with
  a cel edge for anything switched on or live, her rounded checkboxes, chip tabs and selected rows, cards for
  group boxes, dock titles in her display face (Zen Maru Gothic by day, Shippori Mincho by night) with an ink line
  by day and a gold hairline by night, and fields that turn teal when you type in them.
- The first time Fiji Suite adds the themes it reminds you to restart OBS once, since OBS only looks for new
  themes when it starts.
- The encoder tabs in Fiji Suite Settings take their look from the OBS theme.
- The deck pages follow the style guide's deck: 96 px keys with a cel edge that share the width in a narrow dock,
  a teal ring and dot on a key that is running, **Edit deck** as the board's main button, an editor with dashed
  slots to add keys, labels above every field and a save bar, her icons instead of text symbols, and her face on
  empty pages.

## 0.4.0

- **Fiji Sun and Fiji Moon**: two OBS themes in Fiji-chan's colours, with her fonts (Nunito Sans, Zen Maru Gothic).
  Fiji Suite copies them into your OBS themes folder; restart OBS once, then pick one in **Settings → Appearance**.
  They work on OBS 31, 32 and 33.
- The Fiji Suite docks follow whichever OBS theme you use: active output buttons take the theme's colour, like
  OBS's own controls, and themes can colour the multiview's live border and warnings.
- The deck pages have Fiji-chan's Sun and Moon looks. They start in Moon when OBS uses a dark theme; the ☀/☾
  button or `?mood=sun|moon` in the address changes it. Bigger touch targets on phones.
- New WebSocket request `get_look`.

## 0.3.0

- Update check: when OBS has finished starting, Fiji Suite asks GitHub once whether a newer release exists and,
  if so, offers to open the download page, skip that version, or ask again next time. It makes no other
  requests. Turn it off with **Check for Fiji Suite updates when OBS starts** in the settings.

## 0.2.0

- Decks: boards of buttons that run timed steps on OBS (scenes, sources, filters, text, mute, sounds), with
  variables, waits and conditions, a hotkey per button, and triggers from the Fiji-chan bot.
- The decks open in a browser, an OBS browser dock, or a phone on the local network, served from inside OBS on
  a secret address; the same pages are available through the bot.
- An editor for decks and an importer for SAMMI decks, which reports anything it could not convert.
- A source can be named by its scene item number (`# 21`), as SAMMI decks do.

## 0.1.1

- Fixed a crash when OBS starts: the multiview asked for OBS's own outputs before OBS had created them.
- The bot link now connects only after OBS has finished loading.
- New: the multiview can be shown in place of the main preview (Tools menu, the multiview's right-click
  menu, or a hotkey).

## 0.1.0

The first version of Fiji Suite.

- Extra canvases and clone canvases in their own docks, with stream, record, replay and virtual camera outputs
  per canvas.
- Per-canvas studio mode with Preview and Program, Transition and toggle hotkeys, and an optional swap after a
  transition.
- Multiview dock showing every canvas with the outputs it feeds, their uptime, bitrate and dropped frames.
- Output groups that start and stop together from the Outputs dock or a hotkey.
- Copy and paste of properties, transform and filters between sources on any canvas.
- Remote control through the OBS WebSocket server, and an optional link to a Fiji-chan bot.
