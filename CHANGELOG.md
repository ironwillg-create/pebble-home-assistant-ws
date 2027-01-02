# Changelog

All notable changes to this fork of
[skylord123/pebble-home-assistant-ws](https://github.com/skylord123/pebble-home-assistant-ws)
are documented here. Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

Upstream releases are not repeated here; this file starts where the fork diverges
(upstream 2.0).

## [3.0.1] - 2027-01-01

### Changed
- Shared module update (scribe_dictate) from pebble-shared@0995a0b.

## [3.0] - 2026-12-31

Session 261230-still-sand. Will: "go way deeper on the home assistant app ... animations to indicate that lights
are turning on and off similar to the animations in the intake app ... easy to know where you are and navigate
easily". Their picks from the emulator previews: the lamp animates inside its tile (1A), BACK opens the list of
rooms and BACK again exits (2A), build it as shown (4A).

### Added
- **Lamps.** A light's tile holds a lamp. Its cord is pulled when you press; it lights or goes dark only when Home
  Assistant reports the change, and shakes with a red X when the light did not answer.
- **Where you are.** The room's name sits between its neighbours' names with a position bar, and rooms slide.
- **The list of rooms**, on BACK or a tap on the header, with what is going on in each ("5 lights on, 1 offline").
- **Hold SELECT** opens what is behind a tile: dim and color for lights, and for the two ceilings the Downlight,
  Ring and Both modes that used to be three tiles each. It used to reload without saying so.
- Home counts the lamps that are on and the problems in the house; both open what they count.
- Voice AND typing for the Assistant, to-do items and problem reports, through pebble-shared's input screen
  (scribe_dictate 3.2). Report is now a tile of its own.
- Tile keys `icon`, `lamp`, `count`, `via`, `wait`, `doubt`, `more`, and `sub` on a screen; actions `app.rooms`,
  `app.screen`, `app.report`. Documented at the top of `examples/pebble_dashboard.yaml`.

### Changed
- The watch draws the dashboard itself (`src/simply/simply_dash.c`, packet `CommandDash`). The phone sends a room
  once and then only the tiles that changed.
- Lamps are yellow, other things that are on are green, buttons are dark green, readings are outlined. Red means
  trouble only; offline is dim and says "Offline".
- Left and right loop in both directions. A swipe never leaves the app. Swipe right is back in the Assistant too.
- The garage door is one tile. It shows "Shut?" while its sensor is out of touch.
- The server monitors are off the watch (34 read "down"); their cleanup is 261230-tidy-holly.
- Builds for the Time 2 only, with the mic SDK. The manifest declares Internet, LocalNetwork and WatchMicrophone.
- Settings: "Confirm Dictation" is gone, the input screen always shows the words first.

### Fixed
- A press was reported as done when Home Assistant accepted it. An offline garage controller flashed a green
  "Close" with nothing moving. Offline things now refuse and say so; silence becomes "No reply" after 8 s.
- A change to one attribute wiped the entity's other attributes until the next refresh.
- Detail pages opened from a tile dated everything 1970.
- Pressing a tile for something Home Assistant no longer has crashed the phone script.

## [2.11] - 2026-12-07

### Changed
- **Screens are rooms now.** Swipe left and right between Home, Living, Kitchen, Dining, Office,
  Bedroom, Basement, Garage and More; each room carries its own lights, blinds, scenes and music,
  most-used first. The Lights, Scenes and House screens are gone (everything on them moved into a
  room; Find Phone and Guest WiFi moved to More). Defined in `examples/pebble_dashboard.yaml`,
  live on HA as `/config/packages/pebble_dashboard.yaml`.
- A screen can now hold more tiles than its grid: up and down scroll within the room a grid-full
  at a time, with a scroll bar on the right edge. The buttons walk every tile in order and roll
  into the next room at the end. Vertical swipes never change rooms.
- The app reopens on the room you last used (remembered on the phone). HA's `default_screen` now
  only names a screen when something urgent should take over (Print, Door, Garage open, Away) and
  is empty otherwise.
- The opening screen follows fresh HA data until the wearer presses, taps or swipes. It used to
  lock in on the first render, which comes from the phone's cache of the previous launch.
- Home's Vacuum tile reads the P10 (the Roborock S7 is unavailable).
- `Constants.appVersion` read 2.9 through 2.10; it now matches the release.

### Added
- `script.pebble_living_off` (in the package): Living Room "All off" stops the fire and vibey
  loops first and waits for them to exit, because they restore warm white as they stop.

## [2.10] - 2026-11-19

### Changed
- One-tone launcher icon (Digital Homestead) that reads in PebbleOS dark mode, where the launcher shows every icon as its negative.

## [2.9] - 2026-11-17

### Added
- **Report a problem** (the Better Button), always the last row of the main menu, outside
  `main_menu_order` so no custom order can hide it. With a dashboard the main menu is reached from
  the dashboard's `app.menu` tile ("Browse"). SELECT opens dictation; the report goes to Jarvis
  `/api/watch/report` as app `ha-watch` (an issue on ironwillg-create/homeos), with the screen, the
  last 16 app events (`helpers.log_message` now keeps them even with debug logging off), the watch
  model and firmware, and the last 50 console lines. Lines that look like a token are blanked
  first. It authenticates with the `speech_token` setting (the Jarvis Pebble token); with none set
  the row reads "Set the Jarvis token in Settings" and posts nothing. A localStorage outbox keeps
  a report made with no signal and resends it on every launch; a resend carries the same
  client_id, so it never files twice. Code: `src/js/app/ReportService.js`, `src/js/app/better.js`
  (shared with the Grocery, Intake and Craft Agents watchapps).

### Changed
- `Constants.appVersion` was still '2.7' through the 2.8 release; both now read 2.9.

## [2.8] - 2026-11-03

### Added
- Launcher icon: the Digital Homestead HomeOS house, cropped, scaled 1.75x, centred and outlined for the Pebble's grey launcher (`resources/images/menu_icon.png`). Replaces `appicon.png` as the menu icon (Will's 8C, Garza homestead build).

## [2.7.1] - 2026-08-10

### Changed

- **The two service screens became one Alerts screen that only exists when
  something is wrong.** Listing all 30 monitored services was an inventory, and
  an inventory of green tiles is something you learn to stop reading - it buries
  the one red tile that mattered. Home Assistant now builds the screen from
  whatever is actually failing (any monitor `down`, plus fridge/freezer door,
  oven left on, car battery, check engine, vacuum water, fridge filter), it
  becomes the opening screen when it exists, and it disappears entirely when
  nothing is wrong. Naming a thing only when it needs you is the point of a
  wrist.
- The `Car` screen went the same way; its entities are alert conditions now
  rather than a standing screen.
- The HA package and the config-page generator are vendored under `examples/`,
  since neither is reconstructable from the app source alone.

## [2.7.0] - 2026-08-10

### Added

- **Status tiles** (`"type": "status"`) - the colour IS the reading. No value
  text, just a name on green or red, which is what lets fifteen services fit on
  one screen where a name-plus-value tile fits six. `ok` names the healthy
  state; it defaults to up/on/ok/home/online. An unavailable monitor goes grey
  rather than red, because "no data" is not the same as "down".
- **Selecting a status tile opens its detail page**, reusing the stock entity
  page rather than reinventing it. Safe as a default because opening a
  read-only page cannot change anything. `app.entity` does the same explicitly
  for any tile.

## [2.6.0] - 2026-08-10

### Fixed

- **Every selected tile rendered a hollow box.** The selection marker used a
  caret character with no glyph in the watch font. Removed; selection is the
  frame alone. Nothing in this app may use a character outside plain ASCII.
- **Long values were clipped mid-word** ("armed_home" showed as "armed_ho").
  States are now mapped to short words (`armed_home` to "Armed", `not_home` to
  "Away"), tiles can override any of it with their own `map`, and a value too
  wide for the big font steps down a size instead of cutting a word in half.

### Changed

- **Palette moved from teal/blue to green.** The Pebble palette is a fixed
  64-colour cube, so the values chosen are members of it; asking for an
  arbitrary hex silently snaps to the nearest one anyway.
- **Labels stay muted only on plain tiles.** Muted grey on a saturated green or
  red lost too much contrast to read at a glance, so coloured tiles get a
  full-strength label.
- **`alert` tile option** paints a value tile red when it holds a named state,
  so an exception (oven on, fridge door open, a service down) is visible without
  reading the words.

## [2.5.0] - 2026-08-10

### Added

- **`app.*` tile actions** - a tile can drive the watchapp rather than Home
  Assistant: `app.assist`, `app.menu`, `app.favorites`, `app.settings`,
  `app.refresh`. This is what lets the app's own navigation be defined in HA
  like everything else, so a nav screen is just another screen.
- **On-screen feedback for every action.** The header briefly shows the tile
  name on success and Home Assistant's own error message on failure. A failed
  service call used to be a double buzz and a log line nobody can read on a
  wrist, which is indistinguishable from "the button does nothing".

### Changed

- **The dashboard is the app.** When a dashboard exists the upstream main menu
  is no longer pushed at all, so BACK exits rather than dropping into an entity
  browser. Everything it offered is still reachable through an `app.*` tile.
- **Visual pass**: rounded tiles; a dark header instead of the saturated blue
  bar, which was pulling the eye off the content and clashing with the green
  "on" state; screen position shown as dots rather than "2/5", which reads
  faster and advertises that other screens exist; softer green/red/amber states;
  more breathing room inside tiles.

## [2.4.0] - 2026-08-10

### Added

- **Value tiles** (`"type": "value"`) - a tile that shows a reading instead of
  toggling something. The hierarchy inverts: the reading is the big text and the
  label becomes a caption, because a value tile exists to be read rather than
  aimed at. Tapping one does nothing unless it was also given an `action`;
  firing something because a finger landed on a number is the worst kind of
  surprise. Can show an `attribute` instead of the state, with an optional
  `unit`.
- **Home Assistant decides which screens exist and which one opens first.**
  A `default_screen` attribute (title or index) selects the opening screen, and
  because the screens come from a template, HA can add and drop whole screens
  with the state of the house: a Print screen only while something is printing,
  a Door screen when someone is at the door, an Away screen when nobody is home.
  No rebuild for any of it.
  - `default_screen` is honoured only on the first render. After that the cursor
    belongs to whoever is holding the watch; yanking them to another screen
    mid-scroll because a sensor changed would be hostile.
  - The dashboard entity is now part of the live subscription, so screens
    appearing or disappearing show up without pressing refresh. Guarded by a
    content comparison so ordinary state ticks do not rebuild the screen.

### Changed

- **The app opens on the dashboard, not the main menu.** Pushed on top of the
  menu rather than instead of it, so BACK still reaches the menu instead of
  quitting.
- **The main menu is pruned to Dashboard, Assistant, Favorites, Settings.**
  Areas, Labels, People, To-Do Lists and All Entities are a browser over 1,100+
  entities, which is a phone job; on a wrist they only crowd out the two things
  worth raising it for. Not deleted - the `main_menu_order` setting puts any of
  them back.

## [2.3.0] - 2026-08-10

### Added

- **Touch works throughout the app, not just on the dashboard.** v2.1 hit-tested
  taps on the JS side, which only works for stage windows because those own
  their elements in JS. Menus and cards are drawn entirely in C by a MenuLayer
  that does not expose cell frames, so they were untouchable.
  - `simply_menu_handle_tap()` recomputes the menu's layout the same way its own
    callbacks declare it (optional section header plus fixed-height cells) and
    reads the scroll position from the MenuLayer's own ScrollLayer, so a tap
    resolves to the right row no matter how far the list has scrolled.
  - Tapping a row selects it and fires the same event the select button does.
  - Swipe up/down scrolls a menu by three rows; swipe right is "back" on any
    C-drawn window.
  - Gesture recognition now also exists in C, with thresholds identical to the
    JS side so a gesture means the same thing whichever resolves it. Stage
    windows still resolve their own gestures in JS.
  - The digitizer is now subscribed for the app's whole life rather than on
    demand. On-demand subscribing keyed off JS handlers, and C-drawn windows
    have none, which is exactly why touch worked on the dashboard and nowhere
    else.
- **The fork has its own settings page.** `config/v2.2-icc.html`, generated by
  `build_config_page.py` and published on the `github-pages` branch. Upstream's
  page has no fields for `dashboard_entity` or the speech settings, and the app
  can point at only one config URL, so spoken replies previously could not be
  switched on from hardware at all.

### Changed

- **The dashboard's selected tile is much easier to find.** The 2 px border was
  reported as too subtle. Now a 4 px white frame plus a caret on the state line.
  Deliberately not done by recolouring the tile: the background carries on/off,
  and overwriting it would make a selected lamp that is on look identical to one
  that is off. Selection is chrome; state is information.

## [2.2.0] - 2026-08-10

### Added

- **Spoken replies.** Assistant answers are now read aloud through the watch
  speaker (`src/simply/simply_audio.c`, `src/js/ui/audio.js`,
  `src/js/app/SpeechService.js`). Off unless a speech token is configured.
  - The C runtime gained a speaker subsystem: 4-bit IMA ADPCM decoded on the
    watch and streamed into `speaker_stream_write()` through a ring buffer,
    with credit-based flow control so the phone can never wrap the ring onto
    audio that has not been played yet. Ported from the Craft Agents watchapp,
    where the chain is hardware-proven.
  - Two watchdogs, because the two failure modes look different: a speaker that
    accepts nothing while reporting Idle has wedged, while one that claims to
    be playing but never drains can only be caught by bounding playback against
    the clip's known duration.
  - The ring is `min(clip, 64 KB)` and steps down to 32 or 16 KB if the heap
    cannot spare it, rather than refusing to speak.
  - Speech comes from the voice-dispatch `/api/v2/watch/speak` endpoint, NOT
    from Home Assistant's own TTS. HA's assist pipeline returns an mp3 URL and
    neither pkjs nor the watch can decode mp3 or resample it; the voice-dispatch
    endpoint already returns ADPCM at the exact rate the speaker wants,
    loudness-processed for this speaker and cached by content. The pipeline
    therefore stays at `end_stage: "intent"` and the reply TEXT is what gets
    spoken.
  - The bearer token is a setting (`speech_token`), never a compiled-in
    constant, so it stays out of the source tree and out of git.

### Notes

- The emery emulator has no audio device. It exercises the whole chain but
  cannot tell you whether the result is audible; that needs hardware.

## [2.1.0] - 2026-08-10

### Added

- **Touch support in the Pebble.js runtime** (`src/simply/simply_touch.c`,
  `src/js/ui/touch.js`). The runtime now subscribes to the SDK's TouchService
  and forwards touchdown/liftoff to the JS side, which derives `tap` and `swipe`
  events on the visible window. This is generic Pebble.js infrastructure, not
  dashboard-specific: any window can now register `tap`, `swipe` or raw `touch`
  handlers.
  - The digitizer is powered only while a visible window has a touch handler
    registered, auto-managed the same way `accelData` already auto-subscribes
    the accelerometer.
  - Continuous position updates are opt-in (`wantsMoves`) and off by default;
    they fire fast enough to saturate AppMessage and neither taps nor swipes
    need them.
  - Compiled out entirely on platforms with no digitizer (aplite, basalt, chalk,
    diorite), the same way `simply_voice` handles aplite's missing microphone.
- **`Window.prototype.elementAt(pos, filter)`** - hit-tests a point against the
  window's elements in reverse draw order, which is how a tap coordinate becomes
  the element under the finger.
- **Dashboard page** (`src/js/app/pages/DashboardPage.js`) - tile grid screens
  whose layout is defined in Home Assistant rather than compiled into the app,
  so screens can be rearranged without a rebuild and sideload. Reads a `screens`
  attribute off `sensor.pebble_dashboard` (overridable via the
  `dashboard_entity` setting).
  - Tiles with an `entity` render live state and colour from it; tiles without
    one are pure shortcuts (scripts, scenes, any `domain.service`).
  - `confirm: true` arms a tile on first press and only fires on the second,
    within 4 seconds.
  - Reachable by tap, or by button: up/down move the selection and roll over
    into the neighbouring screen at either end, so every tile on every screen is
    reachable without touch. Long-press select refreshes state.
  - Hidden from the main menu entirely when no dashboard entity exists.

### Notes

- Touch and speaker APIs exist only on emery, flint and gabbro in SDK 4.17.
- The Pebble emulator has **no `emu-touch`**; touch gestures cannot be injected
  and can only be verified on hardware. This is why button access to every
  screen is a requirement rather than a nicety.
