/**
 * DashboardPage - Tile grid screens defined in Home Assistant.
 *
 * The whole point of this page is that it is NOT hardcoded. The layout lives in
 * an HA entity's attributes (sensor.pebble_dashboard by default), so screens can
 * be rearranged by editing YAML in Home Assistant without rebuilding and
 * sideloading the watchapp.
 *
 * Expected shape:
 *
 *   screens:
 *     - title: Home
 *       layout: "2x3"          # cols x rows
 *       tiles:
 *         - label: Kitchen
 *           entity: light.kitchen
 *           action: toggle
 *         - label: Goodnight
 *           action: script.goodnight
 *         - label: Garage
 *           entity: cover.garage
 *           action: toggle
 *           confirm: true
 *
 * Tiles with an `entity` render live state from it. Tiles without one are pure shortcuts. The tile keys
 * are documented at the top of examples/pebble_dashboard.yaml.
 *
 * Since 3.0 the watch draws the dashboard itself (src/simply/simply_dash.c): this page sends one packet
 * per room and then one small packet per tile that changed. That is what lets rooms slide and lamps
 * animate, and it is why nothing here creates UI elements except the "no dashboard" message.
 *
 * A press is never reported as done because Home Assistant accepted it. It shows as waiting until the
 * entity's state really changes, and as "No reply" or "Failed" when it does not.
 *
 * Every tile is reachable by touch and by buttons alone.
 */
var UI = require('ui');
var Vector2 = require('vector2');
var Vibe = require('ui/vibe');
var AppState = require('app/AppState');
var helpers = require('app/helpers');
var BasePage = require('app/pages/BasePage');
var simply = require('ui/simply');
var KIND = { control: 0, light: 1, reading: 2, action: 3 };
var ST = { off: 0, on: 1, offline: 2, alert: 3, armed: 4, pendOn: 5, pendOff: 6, failed: 7, noReply: 8 };
var ICONS = {"lamp": 0, "ceiling-light": 1, "fire": 2, "movie-open": 3, "blinds-open": 4, "blinds": 5, "music": 6, "robot-vacuum": 7, "stove": 8, "fridge": 9, "snowflake": 10, "shield-home": 11, "server-network-off": 12, "monitor": 13, "flash": 14, "weather-night": 15, "book-open-variant": 16, "weather-sunset-up": 17, "thermometer": 18, "water-percent": 19, "washing-machine": 20, "tumble-dryer": 21, "garage": 22, "garage-open": 23, "light-flood-down": 24, "wifi": 25, "microphone": 26, "cellphone-sound": 27, "cog": 28, "bullhorn": 29, "power": 30, "palette": 31, "home": 32, "sofa": 33, "silverware-fork-knife": 34, "table-chair": 35, "desk": 36, "bed": 37, "stairs-down": 38, "car": 39, "dots-horizontal": 40, "alert": 41, "refresh": 42, "play": 43, "help": 44, "led-strip-variant": 45, "wall-sconce-flat": 46, "package-variant": 47, "format-list-bulleted": 48, "home-lightning-bolt": 49};
var DOMAIN_ICON = { light: 'lamp', cover: 'blinds', media_player: 'music', vacuum: 'robot-vacuum', switch: 'power', input_boolean: 'power' };

// Labels travel as plain ASCII: the watch draws them with system fonts and C strings.
var str = function(out, s) {
  s = String(s).replace(/[\u2018\u2019]/g, "'").replace(/\u00b0/g, '');
  for (var i = 0; i < s.length; ++i) {
    var c = s.charCodeAt(i);
    if (c > 31 && c < 127) { out.push(c); }
  }
  out.push(0);
};

var DEFAULT_DASHBOARD_ENTITY = 'sensor.pebble_dashboard';

// The header the watch draws (HEADER_H in simply_dash.c). A tap on it opens the list of rooms.
var HEADER_H = 30;

// The most tiles one grid-full can hold (MAX_TILES in simply_dash.c).
var MAX_COLS = 2;
var MAX_ROWS = 3;

// How long the house gets to show that a press worked. A tile can ask for longer with `wait` (seconds).
var REPLY_MS = 8000;

// How long "Failed" or "No reply" stays on the tile.
var VERDICT_MS = 5000;

// How long an armed confirm tile stays armed before it forgets. Long enough to
// press twice deliberately, short enough that a pocket press later does nothing.
var CONFIRM_MS = 4000;

// The screen the watch reopens on: the room you last used. HA can still claim
// the opening screen for something urgent (a print, the doorbell, being away)
// by naming it in default_screen; otherwise this wins.
var LAST_SCREEN_KEY = 'dashboard_last_screen';

var rememberScreen = function(title) {
  if (!title) { return; }
  try { localStorage.setItem(LAST_SCREEN_KEY, String(title)); } catch (e) { /* best effort */ }
};

var recallScreen = function() {
  try { return localStorage.getItem(LAST_SCREEN_KEY); } catch (e) { return null; }
};

// States that mean "this thing is on right now". Everything else is treated as
// off for colouring purposes.
var ON_STATES = ['on', 'open', 'unlocked', 'playing', 'cleaning', 'home', 'heat', 'cool', 'heat_cool', 'auto', 'dry', 'fan_only'];

var isOn = function(state) {
  return ON_STATES.indexOf(state) !== -1;
};

var isUnavailable = function(state) {
  return state === 'unavailable' || state === 'unknown';
};

// Raw HA states are snake_case machine strings that neither fit a tile nor read
// well ("armed_home" clipped to "armed_ho" on a real watch). Tiles can override
// any of this with their own `map`.
var STATE_WORDS = {
  'armed_home': 'Armed',
  'armed_away': 'Away',
  'armed_night': 'Night',
  'armed_vacation': 'Vac',
  'disarmed': 'Off',
  'triggered': 'ALARM',
  'pending': 'Pending',
  'arming': 'Arming',
  'not_home': 'Away',
  'home': 'Home',
  'on': 'On',
  'off': 'Off',
  'open': 'Open',
  'closed': 'Shut',
  'docked': 'Docked',
  'charging': 'Charging',
  'cleaning': 'Cleaning',
  'returning': 'Returning',
  'idle': 'Idle',
  'paused': 'Paused',
  'up': 'Up',
  'down': 'DOWN',
  'ready': 'Ready',
  'run': 'Running',
  'unavailable': '-',
  'unknown': '-',
};

var formatValue = function(raw, tile) {
  var value = (raw === undefined || raw === null) ? '' : String(raw);

  if (tile && tile.map && tile.map[value] !== undefined) {
    return String(tile.map[value]);
  }

  var key = value.toLowerCase();
  if (STATE_WORDS[key] !== undefined) {
    return STATE_WORDS[key];
  }

  // Numbers are usually the interesting part; drop noise decimals.
  var asNumber = parseFloat(value);
  if (!isNaN(asNumber) && String(asNumber) === value.trim() && value.indexOf('.') !== -1) {
    return String(Math.round(asNumber * 10) / 10);
  }

  return value.replace(/_/g, ' ');
};

// Home Assistant's live updates carry seconds; every other page expects the ISO text the REST-style
// state dump uses. Storing the raw number is what showed 1970 on detail pages.
var isoTime = function(seconds) {
  return new Date(seconds * 1000).toISOString();
};

var isLamp = function(tile) {
  return !!tile.entity && (tile.lamp || tile.entity.indexOf('light.') === 0);
};

class DashboardPage extends BasePage {
    constructor(options) {
        super(options);
        this.screens = [];
        this.screenIndex = 0;
        this.pageIndex = 0;
        this.tileIndex = 0;
        this.tileViews = [];
        this.armed = null;
        this.armedTimer = null;
        // Until the wearer touches something, the opening screen follows HA's
        // default_screen (or the last room used) as fresh data arrives. The
        // first render usually comes from the phone's cache of the previous
        // launch, so locking in that stale choice opened the wrong screen.
        this.userMoved = false;
        this.defaultKey = null;
        this.screensKey = null;
        this.pending = {};
        this.watching = null;
    }

    createMenu() {
        var wind = new UI.Window({
            backgroundColor: 'black',
            // Non-scrolling on purpose: Pebble.js does not report the scroll
            // offset back to JS, so on a scrolled window a tap coordinate could
            // not be mapped to the right tile.
            scrollable: false,
        });
        return wind;
    }

    setupEventHandlers() {
        var self = this;
        var wind = this.menu;

        wind.on('show', function() { self.onShow(); });
        wind.on('hide', function() { self.onHide(); });

        wind.on('click', 'up', function() { self.moveSelection(-1); });
        wind.on('click', 'down', function() { self.moveSelection(1); });
        wind.on('click', 'select', function() { self.activate(self.tileIndex); });
        wind.on('longClick', 'select', function() { self.details(); });
        wind.on('click', 'back', function() { self.showRooms(); });

        // Touch. Registering these is also what powers the digitizer on.
        wind.on('tap', function(e) { self.onTap(e); });
        wind.on('swipe', function(e) { self.onSwipe(e); });
    }

    onShow() {
        this.loadScreens();
    }

    onHide() {
        this.disarm();
        this.unsubscribe();
        this.watching = null;
    }

    /**
     * Pulls the screen definitions out of the configured HA entity's attributes.
     */
    loadScreens() {
        var appState = this.appState;
        var entityId = appState.dashboard_entity || DEFAULT_DASHBOARD_ENTITY;

        var entity = appState.ha_state_dict ? appState.ha_state_dict[entityId] : null;
        if (!entity || !entity.attributes || !entity.attributes.screens) {
            return this.showEmpty(entityId);
        }

        var screens = entity.attributes.screens;
        if (typeof screens === 'string') {
            // HA templates that build the list as a JSON string rather than a
            // native list are common enough to be worth accepting.
            try {
                screens = JSON.parse(screens);
            } catch (e) {
                helpers.log_message('Dashboard: screens attribute is not valid JSON: ' + e);
                return this.showEmpty(entityId);
            }
        }
        if (!screens || !screens.length) {
            return this.showEmpty(entityId);
        }

        this.screens = screens;
        // Remember what we rendered, so the subscription can tell a definition
        // change from an ordinary state tick. Without this the first update
        // after every load would look like a change and rebuild the screen.
        this.screensKey = JSON.stringify(entity.attributes.screens);

        // Home Assistant decides which screen matters right now. It can add or
        // drop whole screens (a Print screen only while something is printing)
        // and name the one to open on, so "what the watch shows first" is
        // template logic in HA rather than something baked into the app.
        //
        // Only honoured until the wearer presses, taps or swipes: after that the cursor belongs to
        // whoever is holding the watch, and yanking them to another screen
        // mid-scroll because a sensor changed would be hostile.
        if (!this.userMoved) {
            this.defaultKey = String(entity.attributes.default_screen || '').trim();
            // An empty default_screen means "nothing urgent", and then the
            // room you last used is where you land.
            var wanted = entity.attributes.default_screen;
            if (wanted === '' || (typeof wanted === 'string' && !wanted.trim())) { wanted = null; }
            var index = this.indexOfScreen(wanted);
            if (index === -1) { index = this.indexOfScreen(recallScreen()); }
            if (index !== -1) { this.screenIndex = index; this.pageIndex = 0; }
        }

        if (this.screenIndex >= this.screens.length) {
            this.screenIndex = 0;
        }
        this.render();
        this.subscribeToScreen();
    }

    reload() {
        var self = this;
        var StateService = require('app/StateService');
        Vibe.vibrate('short');
        StateService.refresh(function() {
            self.watching = null;
            self.loadScreens();
            self.flash('Up to date', false);
        });
    }

    showEmpty(entityId) {
        this.clearElements();
        var wind = this.menu;
        var size = wind.size();
        var text = new UI.Text({
            position: new Vector2(6, 30),
            size: new Vector2(size.x - 12, size.y - 40),
            text: 'No dashboard found.\n\nAdd ' + entityId + ' in Home Assistant with a `screens` attribute.',
            font: 'gothic-18',
            color: 'white',
            textAlign: 'left',
        });
        wind.add(text);
        this.tileViews = [];
    }

    clearElements() {
        var wind = this.menu;
        var items = wind._items.slice();
        for (var i = 0; i < items.length; ++i) {
            wind.remove(items[i]);
        }
        this.tileViews = [];
    }

    currentScreen() {
        return this.screens[this.screenIndex];
    }

    /**
     * Resolves a default_screen hint, which may be a title or a 0-based index.
     * @returns {number} the screen index, or -1 if it does not match one.
     */
    indexOfScreen(wanted) {
        if (wanted === undefined || wanted === null) { return -1; }

        if (typeof wanted === 'number') {
            return (wanted >= 0 && wanted < this.screens.length) ? wanted : -1;
        }

        var name = String(wanted).toLowerCase();
        for (var i = 0; i < this.screens.length; ++i) {
            if (String(this.screens[i].title || '').toLowerCase() === name) {
                return i;
            }
        }
        // A numeric string is a reasonable thing for a template to emit.
        var asNumber = parseInt(wanted, 10);
        if (!isNaN(asNumber) && asNumber >= 0 && asNumber < this.screens.length) {
            return asNumber;
        }
        return -1;
    }

    /**
     * Parses a "COLSxROWS" layout string, falling back to a 2x3 grid.
     */
    gridFor(screen) {
        var cols = 2;
        var rows = 3;
        if (screen && typeof screen.layout === 'string') {
            var parts = screen.layout.toLowerCase().split('x');
            var c = parseInt(parts[0], 10);
            var r = parseInt(parts[1], 10);
            if (c > 0 && r > 0) {
                cols = Math.min(c, MAX_COLS);
                rows = Math.min(r, MAX_ROWS);
            }
        }
        return { cols: cols, rows: rows };
    }

    render(dir) {
        var screen = this.currentScreen();
        if (!screen) { return; }
        var grid = this.gridFor(screen), perPage = grid.cols * grid.rows, all = screen.tiles || [];
        var pages = Math.max(1, Math.ceil(all.length / perPage));
        this.pageIndex = Math.max(0, Math.min(this.pageIndex, pages - 1));
        var tiles = all.slice(this.pageIndex * perPage, (this.pageIndex + 1) * perPage);
        if (this.tileIndex >= tiles.length) { this.tileIndex = 0; }
        this.tileViews = tiles.map(function(t) { return { tile: t, sent: null }; });
        var n = this.screens.length, self = this;
        var name = function(d) { return n > 1 ? (self.screens[(self.screenIndex + d + n) % n].title || '') : ''; };
        var out = [1, (dir || 0) & 255, this.screenIndex, n, this.pageIndex, pages, grid.cols, grid.rows, this.tileIndex, tiles.length];
        str(out, name(-1)); str(out, screen.title || 'Home'); str(out, name(1));
        for (var i = 0; i < tiles.length; ++i) {
            var e = this.encodeTile(i);
            this.tileViews[i].sent = e.join();
            out = out.concat(e);
        }
        this.sentSelection = this.tileIndex;
        simply.impl.dash(out);
    }

    /** What a tile looks like right now: [kind, icon, state, label, value]. */
    encodeTile(i) {
        var tile = this.tileViews[i].tile;
        var dict = this.appState.ha_state_dict || {};
        var entity = tile.entity ? dict[tile.entity] : null;
        var domain = tile.entity ? tile.entity.split('.')[0] : '';
        var kind = tile.type === 'value' || tile.type === 'status' ? KIND.reading
            : !tile.entity ? KIND.action : isLamp(tile) ? KIND.light : KIND.control;
        var state = ST.off, value = '', raw = entity ? entity.state : 'unavailable';
        var pending = this.pending[tile.entity];

        if (tile.count) {
            var n = this.countOf(tile.count);
            value = n ? n + (tile.unit || '') : 'None';
            if (n && tile.alert) { state = ST.alert; }
        } else if (tile.entity && isUnavailable(raw)) {
            state = ST.offline;
            value = 'Offline';
        } else if (tile.entity) {
            var attributes = entity.attributes || {};
            value = formatValue(tile.attribute ? attributes[tile.attribute] : raw, tile);
            if (tile.unit && !isNaN(parseFloat(value))) { value = Math.round(parseFloat(value)) + tile.unit; }
            if (tile.type === 'status') { state = ST.alert; }
            else if (tile.alert !== undefined && String(raw) === String(tile.alert)) { state = ST.alert; }
            else if (kind !== KIND.reading && domain !== 'cover' && isOn(raw)) { state = ST.on; }
            if (kind === KIND.light && raw === 'on' && attributes.brightness) {
                value = Math.max(1, Math.round(attributes.brightness / 2.55)) + '%';
            }
            // A last-known reading whose source has gone quiet is marked as a guess.
            var doubt = tile.doubt && dict[tile.doubt.entity];
            if (doubt && String(doubt.state) === String(tile.doubt.state)) { value += '?'; }
        }
        if (pending && state !== ST.offline) {
            state = pending.phase === 'sent' ? (pending.want === 'off' ? ST.pendOff : ST.pendOn)
                : pending.phase === 'failed' ? ST.failed : ST.noReply;
        }
        if (this.armed === i) { state = ST.armed; value = 'Again?'; }

        var icon = ICONS[tile.icon] !== undefined ? ICONS[tile.icon] : ICONS[DOMAIN_ICON[domain] || 'play'];
        var out = [kind, icon, state];
        str(out, tile.label || tile.entity || '?');
        str(out, value);
        return out;
    }

    /**
     * The numbers a tile can show with `count`: "lights" = lamps on in every room, "alerts" = how many
     * tiles the Alerts screen has right now.
     */
    countOf(what) {
        if (what === 'lights') { return this.lampsOn(this.screens); }
        if (what === 'alerts') {
            var at = this.indexOfScreen('Alerts');
            return at === -1 ? 0 : (this.screens[at].tiles || []).length;
        }
        return 0;
    }

    /** Lamps on in these rooms, each once. A group counts only when its members have no tiles. */
    lampsOn(screens) {
        var dict = this.appState.ha_state_dict || {}, lamps = {};
        screens.forEach(function(s) {
            (s.tiles || []).forEach(function(t) { if (isLamp(t)) { lamps[t.entity] = true; } });
        });
        return Object.keys(lamps).filter(function(id) {
            var e = dict[id], members = e && e.attributes && e.attributes.entity_id;
            if (!e || e.state !== 'on') { return false; }
            return !(Array.isArray(members) && members.some(function(m) { return lamps[m]; }));
        }).length;
    }

    /**
     * @returns {number} how many grid-fulls the current screen's tiles span.
     */
    pageCount() {
        var screen = this.currentScreen();
        if (!screen) { return 1; }
        var grid = this.gridFor(screen);
        return Math.max(1, Math.ceil((screen.tiles || []).length / (grid.cols * grid.rows)));
    }

    /**
     * Scrolls within the current room. Returns false at either end, so the
     * caller decides whether running off the end means "next room" (buttons)
     * or "stay put" (a swipe).
     */
    changePage(delta, selectLast) {
        var next = this.pageIndex + delta;
        if (next < 0 || next >= this.pageCount()) { return false; }
        this.userMoved = true;
        this.disarm();
        this.pageIndex = next;
        this.tileIndex = 0;
        this.render();
        if (selectLast && this.tileViews.length) {
            this.tileIndex = this.tileViews.length - 1;
            this.refreshTiles();
        }
        return true;
    }

    /** Sends only the tiles that changed. */
    refreshTiles() {
        for (var i = 0; i < this.tileViews.length; ++i) {
            var e = this.encodeTile(i), key = e.join();
            if (key !== this.tileViews[i].sent) { this.tileViews[i].sent = key; simply.impl.dash([2, i].concat(e)); }
        }
        if (this.sentSelection !== this.tileIndex) { this.sentSelection = this.tileIndex; simply.impl.dash([3, this.tileIndex]); }
    }

    /** A press has been sent. Only a state change from Home Assistant ends it well. */
    expect(entityId, want, waitMs) {
        var self = this;
        this.settle(entityId);
        this.pending[entityId] = { want: want, phase: 'sent', timer: setTimeout(function() {
            self.giveUp(entityId, 'silent');
        }, waitMs || REPLY_MS) };
        this.refreshTiles();
    }

    /** The house moved: whatever was waiting on this entity is over. */
    settle(entityId) {
        var p = this.pending[entityId];
        if (p) { clearTimeout(p.timer); delete this.pending[entityId]; }
        return !!p;
    }

    /** No change came. phase is 'failed' (Home Assistant said so) or 'silent'. */
    giveUp(entityId, phase) {
        var self = this, p = this.pending[entityId];
        if (!p) { return; }
        clearTimeout(p.timer); p.phase = phase;
        Vibe.vibrate('double');
        p.timer = setTimeout(function() { delete self.pending[entityId]; self.refreshTiles(); }, VERDICT_MS);
        this.refreshTiles();
    }

    /**
     * Live updates for every entity on every screen, so the list of rooms, the counts and the room you
     * swipe to next are all current. Only changed tiles on the visible page go to the watch.
     */
    subscribeToScreen() {
        var self = this;
        // The dashboard entity itself is watched too, so screens Home Assistant adds or drops (Print
        // while something is printing) show up without a refresh.
        var ids = [this.appState.dashboard_entity || DEFAULT_DASHBOARD_ENTITY];
        var add = function(id) { if (id && ids.indexOf(id) === -1) { ids.push(id); } };
        this.screens.forEach(function(s) {
            (s.tiles || []).forEach(function(t) { add(t.entity); add(t.via); add(t.doubt && t.doubt.entity); });
        });
        var key = ids.join();
        if (key === this.watching) { return; }
        this.unsubscribe();
        this.watching = key;

        // subscribe_entities speaks HA's compressed diff format, not whole
        // entities: `a` is the initial snapshot, `c` is a per-entity patch under
        // a "+" key, `r` is removals.
        this.subscribe(ids, function(data) {
            var ev = (data && data.event) || {};
            var changed = false;

            if (ev.a) {
                for (var addedId in ev.a) {
                    var added = ev.a[addedId];
                    self.appState.setEntity(addedId, {
                        entity_id: addedId,
                        state: added.s,
                        attributes: added.a || {},
                        last_changed: added.lc ? isoTime(added.lc) : new Date().toISOString(),
                    });
                    changed = true;
                }
            }

            if (ev.c) {
                for (var changedId in ev.c) {
                    var plus = ev.c[changedId]['+'] || {}, minus = ev.c[changedId]['-'] || {};
                    var stateDict = self.appState.ha_state_dict || {};
                    var cur = stateDict[changedId] || { entity_id: changedId, state: '', attributes: {} };
                    // `a` holds only the attributes that changed; `-` names the ones that went away.
                    var attributes = {}, name;
                    for (name in cur.attributes) { attributes[name] = cur.attributes[name]; }
                    for (name in (plus.a || {})) { attributes[name] = plus.a[name]; }
                    (minus.a || []).forEach(function(gone) { delete attributes[gone]; });
                    if (plus.s !== undefined && self.settle(changedId)) { Vibe.vibrate('short'); }
                    self.appState.setEntity(changedId, {
                        entity_id: changedId,
                        state: plus.s !== undefined ? plus.s : cur.state,
                        attributes: attributes,
                        last_changed: plus.lc !== undefined ? isoTime(plus.lc) : cur.last_changed,
                    });
                    changed = true;
                }
            }

            if (!changed) { return; }

            // If the screen DEFINITIONS changed, rebuild rather than just
            // recolouring. Guarded by a content comparison because the
            // dashboard entity also updates for unrelated reasons, and
            // rebuilding on every tick would fight whoever is scrolling.
            if (self.screensChanged()) {
                self.loadScreens();
                return;
            }

            if (!self.userMoved && self.defaultChanged()) {
                self.loadScreens();
                return;
            }

            self.refreshTiles();
        });
    }

    /**
     * @returns {boolean} whether HA now names a different opening screen than
     *   the one this launch last honoured.
     */
    defaultChanged() {
        var dashboardId = this.appState.dashboard_entity || DEFAULT_DASHBOARD_ENTITY;
        var entity = (this.appState.ha_state_dict || {})[dashboardId];
        if (!entity || !entity.attributes) { return false; }
        return String(entity.attributes.default_screen || '').trim() !== this.defaultKey;
    }

    /**
     * @returns {boolean} whether HA is now publishing different screens than
     *   the ones currently on display.
     */
    screensChanged() {
        var dashboardId = this.appState.dashboard_entity || DEFAULT_DASHBOARD_ENTITY;
        var stateDict = this.appState.ha_state_dict || {};
        var entity = stateDict[dashboardId];
        if (!entity || !entity.attributes) { return false; }

        var key = JSON.stringify(entity.attributes.screens);
        if (key === this.screensKey) { return false; }
        this.screensKey = key;
        return true;
    }

    /**
     * Moves the selection, rolling over into the neighbouring screen at either
     * end rather than wrapping within the current one.
     *
     * That rollover is what makes every tile on every screen reachable with the
     * buttons alone. Swiping is faster, but it must never be the ONLY way to
     * reach a screen: touch is unavailable with gloves on, and the emulator
     * cannot inject touch events at all, so a swipe-only pager would be
     * untestable as well as unusable.
     */
    moveSelection(delta) {
        if (!this.tileViews.length) { return; }
        this.userMoved = true;
        this.disarm();

        var next = this.tileIndex + delta;

        if (next >= this.tileViews.length) {
            // Further down the same room first, then on to the next room.
            if (this.changePage(1)) { return; }
            if (this.screens.length > 1) {
                return this.changeScreen(1);
            }
            next = 0;
        } else if (next < 0) {
            if (this.changePage(-1, true)) { return; }
            if (this.screens.length > 1) {
                return this.changeScreen(-1, true);
            }
            next = this.tileViews.length - 1;
        }

        this.tileIndex = next;
        this.refreshTiles();
    }

    /**
     * @param {number} delta - Screens to move by, usually 1 or -1.
     * @param {boolean} [selectLast] - Land on the last tile instead of the
     *   first, so that scrolling backwards off the top of a screen feels
     *   continuous rather than jumping to the far corner.
     */
    changeScreen(delta, selectLast) {
        if (this.screens.length < 2) { return; }
        this.userMoved = true;
        this.disarm();
        this.screenIndex = (this.screenIndex + delta + this.screens.length) % this.screens.length;
        this.tileIndex = 0;
        // Backing up off the top of a room lands at the bottom of the previous
        // one, so the buttons walk every tile in order in both directions.
        this.pageIndex = selectLast ? this.pageCount() - 1 : 0;
        this.render(delta);
        var here = this.currentScreen();
        rememberScreen(here && here.title);
        if (selectLast && this.tileViews.length) {
            this.tileIndex = this.tileViews.length - 1;
            this.refreshTiles();
        }
    }

    onTap(e) {
        var size = this.menu.size();
        if (e.position.y < HEADER_H) { return this.showRooms(); }

        var grid = this.gridFor(this.currentScreen());
        var col = Math.min(grid.cols - 1, Math.floor(e.position.x * grid.cols / size.x));
        var row = Math.min(grid.rows - 1, Math.floor((e.position.y - HEADER_H) * grid.rows / (size.y - HEADER_H)));
        var index = col + grid.cols * row;
        if (index < 0 || index >= this.tileViews.length) { return; }
        this.userMoved = true;

        // A tap both moves the selection and fires, so the highlight always
        // agrees with what just happened.
        this.tileIndex = index;
        this.refreshTiles();
        this.activate(index);
    }

    onSwipe(e) {
        switch (e.direction) {
            case 'left':
                return this.changeScreen(1);
            case 'right':
                return this.changeScreen(-1);
            // Up and down scroll WITHIN the room; only left and right change
            // rooms, so a vertical flick never drops you somewhere else.
            // At either end of a room a vertical swipe does nothing.
            case 'up':
                return this.changePage(1);
            case 'down':
                return this.changePage(-1, false);
        }
    }

    disarm() {
        if (this.armedTimer) {
            clearTimeout(this.armedTimer);
            this.armedTimer = null;
        }
        var wasArmed = this.armed !== null;
        this.armed = null;
        if (wasArmed) {
            this.refreshTiles();
        }
    }

    activate(index) {
        var self = this;
        var view = this.tileViews[index];
        if (!view) { return; }
        var tile = view.tile;

        // A value tile is a readout. Firing something because a finger landed
        // on a number would be the worst kind of surprise, so without an action
        // it only opens its own details.
        if (tile.type === 'value' && !tile.action) {
            return this.details();
        }

        // A status tile is a summary, so selecting it drills in rather than
        // doing anything: the colour tells you something is wrong, and the
        // detail page tells you what. Safe as a default because opening a
        // read-only page cannot change anything.
        if (tile.type === 'status' && !tile.action && tile.entity) {
            return this.details();
        }

        if (this.refuseOffline(tile)) { return; }

        if (tile.confirm && this.armed !== index) {
            this.disarm();
            this.armed = index;
            this.armedTimer = setTimeout(function() {
                self.armedTimer = null;
                self.armed = null;
                self.refreshTiles();
            }, CONFIRM_MS);
            Vibe.vibrate('short');
            this.refreshTiles();
            return;
        }

        this.disarm();
        this.fire(tile);
    }

    /**
     * Turns a tile definition into an HA service call.
     *
     * `action` is either an explicit "domain.service" or the word "toggle"
     * (also the default when the tile has an entity). Anything a tile puts in
     * `data` becomes service data, and `target` is passed through so a tile can
     * act on a whole area rather than one entity.
     */
    resolveCall(tile) {
        var action = tile.action || (tile.entity ? 'toggle' : null);
        if (!action) { return null; }

        var target = tile.target || (tile.entity ? { entity_id: tile.entity } : {});
        var data = tile.data || {};

        if (action.indexOf('.') !== -1) {
            var parts = action.split('.');
            return { domain: parts[0], service: parts[1], data: data, target: target };
        }

        if (action !== 'toggle' || !tile.entity) {
            helpers.log_message('Dashboard: tile action "' + action + '" needs an entity or a domain.service');
            return null;
        }

        var domain = tile.entity.split('.')[0];
        var stateDict = this.appState.ha_state_dict || {};
        var entity = stateDict[tile.entity];
        var state = entity ? entity.state : null;

        // A few domains have no toggle service, so pick the right one from the
        // current state instead.
        if (domain === 'lock') {
            return { domain: domain, service: state === 'locked' ? 'unlock' : 'lock', data: data, target: target };
        }
        if (domain === 'vacuum') {
            return { domain: domain, service: state === 'cleaning' ? 'return_to_base' : 'start', data: data, target: target };
        }
        if (domain === 'scene') {
            return { domain: domain, service: 'turn_on', data: data, target: target };
        }
        if (domain === 'script' || domain === 'button' || domain === 'input_button') {
            return { domain: domain, service: domain === 'script' ? 'turn_on' : 'press', data: data, target: target };
        }
        return { domain: domain, service: 'toggle', data: data, target: target };
    }

    /** Replaces the header text for a few seconds. The watch takes 34 characters. */
    flash(message, isError) {
        var out = [4, isError ? 1 : 0];
        str(out, String(message).substring(0, 34));
        simply.impl.dash(out);
    }

    /**
     * Hold SELECT, or a press on a reading: what is behind this tile. A tile with a `more` list (the
     * ceiling's Downlight, Ring and Both) offers those first.
     */
    details() {
        var self = this, view = this.tileViews[this.tileIndex], tile = view && view.tile;
        if (!tile) { return; }
        var open = function() { require('app/EntityService').show(tile.entity); };
        if (!tile.entity) { return this.flash(tile.label + ': press to run', false); }
        if (!(this.appState.ha_state_dict || {})[tile.entity]) { return this.flash(tile.label + ' is not in the house', true); }
        Vibe.vibrate('short');
        if (!tile.more || !tile.more.length) { return open(); }

        var menu = this.listMenu(tile.label, [{ title: isLamp(tile) ? 'Dim and color' : 'Details' }].concat(
            tile.more.map(function(m) { return { title: m.label }; })));
        menu.on('select', function(e) {
            if (e.itemIndex === 0) { return open(); }
            menu.hide();
            self.fire(tile.more[e.itemIndex - 1]);
        });
        menu.show();
    }

    listMenu(title, items) {
        return new UI.Menu({
            status: false, backgroundColor: 'black', textColor: 'white',
            highlightBackgroundColor: 'white', highlightTextColor: 'black',
            // color-ok: the watch's fixed 64-colour palette, GColorDarkGreen as in simply_dash.c; there are no theme tokens here
            sections: [{ title: title, backgroundColor: '#005500', textColor: 'white', items: items }]
        });
    }

    /**
     * The list of rooms, one row each with what is going on in it. It takes the dashboard's place on
     * the stack rather than sitting on top of it, so BACK from the list leaves the app.
     */
    showRooms() {
        var self = this, dict = this.appState.ha_state_dict || {};
        if (!this.screens.length) { return this.hide(); }
        var rows = this.screens.map(function(s) {
            var on = self.lampsOn([s]), offline = 0, lamps = 0, bits = [];
            (s.tiles || []).forEach(function(t) {
                if (isLamp(t)) { lamps++; }
                if (t.entity && dict[t.entity] && isUnavailable(dict[t.entity].state)) { offline++; }
            });
            if (s.sub) { bits.push(s.sub); }
            if (on) { bits.push(on + (on > 1 ? ' lights on' : ' light on')); }
            if (offline) { bits.push(offline + ' offline'); }
            if (!bits.length && lamps) { bits.push('Lights off'); }
            return { title: s.title, subtitle: bits.join(', ') };
        });
        var menu = this.listMenu('Rooms', rows);
        menu.on('select', function(e) {
            self.disarm();
            self.screenIndex = e.itemIndex;
            self.pageIndex = 0;
            self.tileIndex = 0;
            self.userMoved = true;
            rememberScreen(rows[e.itemIndex].title);
            self.show();
            menu.hide();
        });
        menu.on('show', function() { menu.selection(0, self.screenIndex); });
        menu.show();
        this.menu.hide();
    }

    /** Says so, and sends nothing, when the thing a tile acts on is offline. */
    refuseOffline(tile) {
        var dict = this.appState.ha_state_dict || {}, id = tile.via || tile.entity;
        if (!id || (tile.action && tile.action.indexOf('app.') === 0)) { return false; }
        if (dict[id] && !isUnavailable(dict[id].state)) { return false; }
        Vibe.vibrate('double');
        this.flash(tile.label + (tile.via ? ' control offline' : ' is offline'), true);
        return true;
    }

    fire(tile) {
        var self = this;
        var here = this.currentScreen();
        rememberScreen(here && here.title);

        // Tiles can drive the APP as well as the house. That is what lets the
        // navigation itself be defined in Home Assistant rather than hardcoded
        // here, so a nav screen is just another screen.
        if (tile.action && tile.action.indexOf('app.') === 0) {
            return this.appAction(tile.action.slice(4), tile);
        }

        var call = this.resolveCall(tile);
        if (!call) {
            this.flash('No action for this tile', true);
            Vibe.vibrate('double');
            return;
        }

        helpers.log_message('Dashboard: ' + call.domain + '.' + call.service + ' ' + JSON.stringify(call.target));

        // Something with a state of its own is watched until that state changes. Blinds report too
        // unevenly for that, and scripts have nothing to watch, so those only say "sent".
        var entityId = tile.entity, entity = (this.appState.ha_state_dict || {})[entityId];
        var watched = !!entity && entityId.split('.')[0] !== 'cover';
        if (watched) { this.expect(entityId, isOn(entity.state) ? 'off' : 'on', tile.wait ? tile.wait * 1000 : 0); }

        this.appState.haws.callService(
            call.domain,
            call.service,
            call.data,
            call.target,
            function() {
                if (!watched) { Vibe.vibrate('short'); self.flash(tile.label + ': sent', false); }
            },
            function(error) {
                helpers.log_message('Dashboard: service call failed: ' + JSON.stringify(error));
                if (watched) { self.giveUp(entityId, 'failed'); } else { Vibe.vibrate('double'); }
                self.flash(tile.label + ' did not work', true);
            }
        );
    }

    /**
     * App-level tile actions, addressed as "app.<name>" from the HA config.
     */
    appAction(name, tile) {
        var self = this;
        var here = function() { return 'Dashboard: ' + ((self.currentScreen() || {}).title || '?'); };
        switch (name) {
            case 'assist':
                Vibe.vibrate('short');
                return require('app/pages/AssistPage').showAssistMenu();
            case 'menu':
                Vibe.vibrate('short');
                return require('app/pages/MainMenuPage').showMainMenu();
            case 'favorites':
                Vibe.vibrate('short');
                return require('app/pages/FavoritesPage').showFavorites();
            case 'settings':
                Vibe.vibrate('short');
                return require('app/pages/SettingsMenuPage').showSettingsMenu();
            case 'refresh':
                return this.reload();
            case 'rooms':
                return this.showRooms();
            case 'screen':
                // Jump to another screen by title, for a tile that summarises one.
                var at = this.indexOfScreen((tile.data || {}).title);
                if (at === -1) { return this.flash('Nothing to show', false); }
                Vibe.vibrate('short');
                return this.changeScreen(at - this.screenIndex);
            case 'report':
                return require('app/ReportService').start(here(), function(msg) { self.flash(msg, false); });
            case 'entity':
                // "app.entity" opens the stock detail page for the tile's
                // entity, which is the one part of the original app worth
                // keeping: it already renders history and attributes.
                if (tile && tile.entity) {
                    Vibe.vibrate('short');
                    return require('app/EntityService').show(tile.entity);
                }
                this.flash('No entity on this tile', true);
                return;
            default:
                this.flash('Unknown app action: ' + name, true);
                Vibe.vibrate('double');
        }
    }
}

/**
 * Show the dashboard (convenience function, matching the other pages).
 */
function showDashboard() {
    var page = new DashboardPage();
    page.show();
}

module.exports = DashboardPage;
module.exports.showDashboard = showDashboard;
