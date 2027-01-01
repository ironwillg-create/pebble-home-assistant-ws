/* Scribe dictation, phone side. Pairs with scribe_dictate.h.
 *
 *   var sd = require('./scribe_dictate')({
 *     keyUrl: 'https://jarvis.garzas.us/api/grocery/scribe-key',
 *     token: function () { return TOKEN; },
 *     onSend: function (text, key, extra) { ... }   // optional, see "send" below
 *   });
 *
 * Since pebble-shared 2.0 this is the whole dictation engine every one of our
 * watch apps uses (RTS Console's reply screen is where it came from):
 *
 *  - The watch mic arrives here as `audiostream` events (100 ms of 16 kHz pcm16le
 *    each, delivered only to an app's pkjs). They are relayed to Scribe's live
 *    service in dictation mode with live_words (C:/FlaskApps/tools/scribe/live/
 *    relay.py): rough words come back as `partial`, each sentence as a `final`,
 *    then its accurate text as a `correct`.
 *  - The transcript lives HERE, not on the watch: a list of sentences that the
 *    watch can delete, undo and scroll. The watch is sent a window of it
 *    (SD_KIND "tx": rows of id \x1f flag \x1f text joined by \x1e, flag r = rough,
 *    f = final, p = the words still being spoken; SD_META "total,first,undo").
 *  - It is saved in localStorage, including the words still being spoken, so a
 *    notification or a restarted JS never costs what was said.
 *  - The Scribe device key (scr_...) is never in the .pbw: it is fetched from
 *    keyUrl behind the app's own bearer token and cached in localStorage. No key
 *    or no relay = "state" "fail", and the watch falls back to stock dictation.
 *
 * "send": when the watch finishes with sd_phone_send(), the FULL transcript (the
 * watch only ever holds a window of it) goes to opts.onSend(text, key, extra),
 * and the app answers with sd.result(true|false) once it knows. A true clears
 * the transcript; a false keeps it, so a failed send loses nothing. Apps that
 * only need the text on the watch (sd_open's callback) never use this.
 *
 * Word editor (3.0): "word" swaps, or with no text deletes, one word of a sentence; "undo"
 * brings it back; "respeak" listens for just that word; "edit" and "alts" fetch likely
 * replacements from the word-fix route beside keyUrl (Jarvis watch_words.py): sound-alikes at
 * once, a model's reading of the sentence about ten seconds later. Words are counted by
 * splitting on whitespace, the same on the watch, here and there.
 *
 * Listens to messages carrying SD_REQ only, so it sits beside the app's own
 * appmessage handler without either seeing the other's traffic.
 *
 * GENERATED COPY: the source is pebble-shared/modules/scribe_dictate.
 */
var RELAY = "wss://scribe-live.garzas.us/live/ws";
var HOLD_FRAMES = 600;     // 60 s of audio kept to resend across a dropped link
var DONE_WAIT_MS = 5000;   // after stop, how long to wait for the last sentence
var TX_KEY = "sd_tx";
var WIN_ROWS = 14;         // the most sentences the watch is sent at once
var ROW_CHARS = 300;       // one row's text on the watch; the full text stays here
var MIC_GONE_MS = 1200;    // the mic closed and no "stop" came: stop by ourselves
var FULL_CHARS = 2000;     // the most the watch is handed as one text ("full")
var PARTIAL_MS = 450;      // rough words reach the watch about twice a second

module.exports = function install(opts) {
  opts = opts || {};
  var log = opts.log || function (m) { console.log("[dict] " + m); };
  var demo = !!opts.demo;   // scripted words for emulator screenshots; never ship
  var winBytes = opts.winBytes || 1500;   // fits SD_INBOX_MIN on the watch

  var dict = null;          // the listen in progress, or null
  var tx = null;            // { sid, items: [{id, text, state "r"|"f"}], next, partial }
  var txUndo = null;        // { item, at } the one deleted sentence that can come back
  var txAnchor = null;      // sentence id the window is centred on; null = newest
  var txSending = false;    // a send is out; result(true) clears the transcript

  // ---- the transcript ----

  function txSave() {
    try { localStorage.setItem(TX_KEY, tx ? JSON.stringify(tx) : ""); } catch (e) { /* memory only */ }
  }

  // The words still being spoken, kept WITH the transcript. A notification ends a
  // listen mid-sentence; when the relay's last final does not come back in time
  // (a dropped link, this JS restarted) they become a sentence of their own.
  function txPartial(text) {
    if (!tx) return;
    tx.partial = text || "";
    txSave();
  }

  function txCommitPartial() {
    if (!tx || !tx.partial) return false;
    var t = String(tx.partial).trim();
    tx.partial = "";
    if (!t) return false;
    tx.items.push({ id: tx.next++, text: t, state: "f" });
    return true;
  }

  function txLoad() {
    if (tx) return tx;
    try {
      var s = localStorage.getItem(TX_KEY);
      if (s) tx = JSON.parse(s);
    } catch (e) { tx = null; }
    if (tx && txCommitPartial()) txSave();   // restarted in the middle of a listen
    return tx;
  }

  function txFresh(sid) {
    tx = { sid: sid, items: [], next: 1 };
    txUndo = null;
    txAnchor = null;
    txSave();
  }

  function txVisible() {
    return tx ? tx.items.filter(function (it) { return it.text && !spoken(it.id); }) : [];
  }

  // Heard while saying one word again: that word's replacement, never a sentence of its own.
  function spoken(id) {
    if (!dict || !dict.spk) return false;
    for (var k in dict.segs) if (dict.segs[k] === id) return true;
    return false;
  }

  function txText() {
    return txVisible().map(function (it) { return it.text; }).join(" ");
  }

  function txClean(s) { return String(s).replace(/[\x1e\x1f]/g, " "); }

  // ---- to the watch, one message at a time ----
  // The window is coalesced (newest wins) and always goes before a state, so
  // "done" never overtakes the last words.
  var out = [], sending = false, txDirty = false, txLast = 0, txTimer = null;

  function queue(kind, payload) {
    out.push({ "SD_KIND": kind, "SD_TEXT": String(payload) });
    pump();
  }

  function txMessage() {
    var vis = txVisible();
    var first = 0, last = vis.length;          // [first, last)
    var cut = function (t) { return t.length > ROW_CHARS ? t.substring(0, ROW_CHARS - 3) + "..." : t; };
    var size = function (a, b) {
      var n = 0;
      for (var i = a; i < b; i++) n += cut(vis[i].text).length + 12;
      return n;
    };
    if (txAnchor !== null) {
      var at = -1;
      for (var i = 0; i < vis.length; i++) if (vis[i].id === txAnchor) at = i;
      if (at >= 0) {
        first = Math.max(0, at - Math.floor(WIN_ROWS / 2));
        last = Math.min(vis.length, first + WIN_ROWS);
        while (last - first > 1 && size(first, last) > winBytes) {
          if (at - first > last - 1 - at) first++; else last--;
        }
      } else {
        txAnchor = null;
      }
    }
    if (txAnchor === null) {
      first = Math.max(0, vis.length - WIN_ROWS);
      while (last - first > 1 && size(first, last) > winBytes) first++;
    }
    var rows = [];
    for (var j = first; j < last; j++) {
      rows.push(vis[j].id + "\x1f" + vis[j].state + "\x1f" + txClean(cut(vis[j].text)));
    }
    var partial = dict && !dict.spk && dict.partial;
    if (partial && txAnchor === null) rows.push("0\x1fp\x1f" + txClean(cut(partial)));
    return {
      "SD_KIND": "tx",
      "SD_TEXT": rows.join("\x1e"),
      "SD_META": vis.length + "," + first + "," + (txUndo ? 1 : 0)
    };
  }

  function pump() {
    if (sending) return;
    var m;
    if (txDirty) { txDirty = false; txLast = Date.now(); m = txMessage(); }
    else if (out.length) m = out.shift();
    else return;
    sending = true;
    var tries = 0;
    var go = function () {
      Pebble.sendAppMessage(m, function () {
        sending = false; pump();
      }, function () {
        if (++tries > 5 || m.SD_KIND === "tx") {     // a newer window replaces a lost one
          if (m.SD_KIND === "tx" && tries <= 5) txDirty = true;
          sending = false;
          setTimeout(pump, 300);
          return;
        }
        setTimeout(go, 300);
      });
    };
    go();
  }

  // force = the list itself changed; otherwise only the rough words did.
  function txPush(force) {
    var wait = force ? 0 : PARTIAL_MS - (Date.now() - txLast);
    if (wait <= 0) {
      if (txTimer) { clearTimeout(txTimer); txTimer = null; }
      txDirty = true;
      pump();
    } else if (!txTimer) {
      txTimer = setTimeout(function () { txTimer = null; txDirty = true; pump(); }, wait);
    }
  }

  // ---- what the watch asks of the transcript ----

  function txItemIndex(id) {
    for (var i = 0; tx && i < tx.items.length; i++) if (tx.items[i].id === id) return i;
    return -1;
  }

  function txAdd(text) {
    if (!tx) txFresh("");
    if (text) tx.items.push({ id: tx.next++, text: String(text), state: "f" });
    txAnchor = null;
    txSave();
    txPush(true);
  }

  function txDelete(id) {
    var i = txItemIndex(id);
    if (i < 0) return;
    // Late corrections still find this item through txUndo, so an undo brings
    // back the accurate text even if it arrived while the sentence was gone.
    txUndo = { item: tx.items[i], at: i };
    tx.items.splice(i, 1);
    txSave();
    txPush(true);
  }

  function txRestore() {
    if (!txUndo || !tx) return;
    if (txUndo.was !== undefined) {      // a word edit: the sentence as it was
      var i = txItemIndex(txUndo.id);
      if (i >= 0) tx.items[i].text = txUndo.was;
      txUndo = null;
      txSave();
      txPush(true);
      return;
    }
    tx.items.splice(Math.min(txUndo.at, tx.items.length), 0, txUndo.item);
    txUndo = null;
    txSave();
    txPush(true);
  }

  // ---- one word of a sentence ----

  function split(text) { return String(text).trim().split(/\s+/); }

  function parts(token) {                // the word, and the punctuation around it
    var m = /^([^A-Za-z0-9\u00c0-\uffff]*)(.*?)([^A-Za-z0-9\u00c0-\uffff]*)$/.exec(token);
    return { pre: m[1], core: m[2], post: m[3] };
  }

  function upper(t) { return t.charAt(0).toUpperCase() + t.substring(1); }
  function isUpper(t) { return /^[A-Z]/.test(t); }

  // how: "a" picked from the list, "s" said again, "t" typed (used exactly as typed).
  function txWord(id, at, text, how) {
    var i = txItemIndex(id);
    if (i < 0) return;
    var was = tx.items[i].text, words = split(was);
    if (!(at >= 0 && at < words.length)) return;
    text = String(text || "").replace(/\s+/g, " ").trim();
    if (how === "s") text = text.replace(/[.,;:!?]+$/, "");
    var old = parts(words[at]);
    if (!text) {
      words.splice(at, 1);
      if (!words.length) { txDelete(id); return; }
      // The end of the sentence and its capital outlive the word that carried them.
      if (at === words.length && /[.!?]/.test(old.post)) words[at - 1] = words[at - 1].replace(/[,;:]$/, "") + old.post;
      if (at === 0 && isUpper(old.core)) words[0] = upper(words[0]);
    } else {
      if (how !== "t") {
        if (at === 0 && isUpper(old.core)) text = upper(text);
        // Said alone it comes back like a sentence, with a capital it should not have here.
        else if (how === "s" && at > 0 && !isUpper(old.core) && /^[A-Z][a-z]/.test(text)) {
          text = text.charAt(0).toLowerCase() + text.substring(1);
        }
      }
      words[at] = old.pre + text + (/[.,;:!?]$/.test(text) ? "" : old.post);
    }
    tx.items[i].text = words.join(" ");
    txUndo = { id: id, was: was };
    txSave();
    txPush(true);
  }

  // ---- likely replacements ----

  var wordsUrl = opts.wordsUrl || (opts.keyUrl ? opts.keyUrl.replace(/scribe-key$/, "word-fix") : "");
  var deep = null;           // { text, fixes, done }: the model's reading of one sentence
  var asked = null;          // { id, at, text, fast }: the word whose list is on the watch

  function wordsPost(body, cb) {
    if (demo) { setTimeout(function () { cb((opts.demoWords || demoWords)(body)); }, body.deep ? 2500 : 250); return; }
    if (!wordsUrl) { cb(null); return; }
    var xhr = new XMLHttpRequest();
    xhr.open("POST", wordsUrl, true);
    xhr.setRequestHeader("Content-Type", "application/json");
    var tok = opts.token ? opts.token() : "";
    if (tok) xhr.setRequestHeader("Authorization", "Bearer " + tok);
    xhr.timeout = body.deep ? 32000 : 8000;
    xhr.onload = function () {
      var o = null;
      if (xhr.status === 200) { try { o = JSON.parse(xhr.responseText); } catch (e) { o = null; } }
      cb(o);
    };
    xhr.onerror = xhr.ontimeout = function () { cb(null); };
    xhr.send(JSON.stringify(body));
  }

  function demoWords(body) {
    return body.deep ? { fixes: { "6": ["grout"] } } : { alts: ["growth", "ground", "grail"] };
  }

  function altsSend() {
    if (!asked) return;
    var mine = deep && deep.text === asked.text;
    var all = ((mine && deep.fixes[asked.at]) || []).concat(asked.fast || []);
    var seen = {}, list = [];
    all.forEach(function (w) {
      w = txClean(w).substring(0, 40);
      if (w && !seen[w.toLowerCase()] && list.length < 3) { seen[w.toLowerCase()] = 1; list.push(w); }
    });
    var settled = asked.fast && (!mine || deep.done);
    queue("alts", [asked.id + "," + asked.at + "," + (settled ? 1 : 0)].concat(list).join("\x1f"));
  }

  // The editor opened on a sentence: start the slow reading now, so it is there when needed.
  function wordsEdit(id) {
    var i = txItemIndex(id);
    if (i < 0) return;
    var text = tx.items[i].text;
    if (deep && deep.text === text) return;
    var mine = deep = { text: text, fixes: {}, done: false };
    wordsPost({ sentence: text, deep: true }, function (o) {
      mine.fixes = (o && o.fixes) || {};
      mine.done = true;
      if (asked && deep === mine && asked.text === text) altsSend();
    });
  }

  function wordsAlts(id, at) {
    var i = txItemIndex(id);
    if (i < 0) return;
    var mine = asked = { id: id, at: at, text: tx.items[i].text, fast: null };
    wordsPost({ sentence: mine.text, i: at }, function (o) {
      mine.fast = (o && o.alts) || [];
      if (asked === mine) altsSend();
    });
  }

  function txOpen(sid, seed) {
    txLoad();
    // Same draft: keep it. A different draft, or nothing here, starts from what
    // the watch kept on flash, so a restored draft is never silently empty.
    if (!tx || tx.sid !== sid || (!txVisible().length && seed)) {
      txFresh(sid);
      if (seed) tx.items.push({ id: tx.next++, text: String(seed), state: "f" });
      txSave();
    }
    txUndo = null;
    txAnchor = null;
    txPush(true);
  }

  function txSend(key, extra) {
    txLoad();
    var text = txText();
    if (!opts.onSend) { log("send with no onSend"); return; }
    txSending = true;
    opts.onSend(text, key, extra || "");
  }

  // The app's answer to onSend: what says the text arrived is what clears it.
  function result(ok) {
    if (!txSending) return;
    txSending = false;
    if (ok) txFresh("");
  }

  // ---- the relay ----

  function scribeKey(cb) {
    var k = "";
    try { k = localStorage.getItem("scribe_key") || ""; } catch (e) { k = ""; }
    if (k) return cb(k);
    if (!opts.keyUrl) return cb("");
    var xhr = new XMLHttpRequest();
    xhr.open("GET", opts.keyUrl, true);
    var tok = opts.token ? opts.token() : "";
    if (tok) xhr.setRequestHeader("Authorization", "Bearer " + tok);
    xhr.timeout = 8000;
    xhr.onload = function () {
      var key = "";
      if (xhr.status === 200) {
        try { key = JSON.parse(xhr.responseText).key || ""; } catch (e) { key = ""; }
      }
      log("key fetch " + xhr.status + (key ? " ok" : ""));
      if (key) { try { localStorage.setItem("scribe_key", key); } catch (e) { /* memory only */ } }
      cb(key);
    };
    xhr.onerror = xhr.ontimeout = function () { log("key fetch failed"); cb(""); };
    xhr.send();
  }

  function frame(seq, buf) {
    var o = new Uint8Array(4 + buf.byteLength);
    o[0] = (seq >>> 24) & 255; o[1] = (seq >>> 16) & 255;
    o[2] = (seq >>> 8) & 255; o[3] = seq & 255;
    o.set(new Uint8Array(buf), 4);
    return o.buffer;
  }

  function dictFinal(d, seg, text) {
    if (d.segs[seg] !== undefined) return;
    if (!tx) txFresh("");
    var id = tx.next++;
    d.segs[seg] = id;
    tx.items.push({ id: id, text: text || "", state: "r" });   // empty until corrected
    txSave();
  }

  function dictCorrect(d, seg, text) {
    var id = d.segs[seg];
    if (id === undefined) return;
    text = (text || "").trim();
    var i = txItemIndex(id);
    var it = i >= 0 ? tx.items[i] : (txUndo && txUndo.item && txUndo.item.id === id ? txUndo.item : null);
    if (!it) return;                     // deleted, and no longer undoable
    if (text) it.text = text;
    it.state = "f";
    if (!it.text && i >= 0) tx.items.splice(i, 1);   // neither model heard anything
    txSave();
    // One word was asked for and it is here: no need to press stop.
    if (d.spk && it.text && !d.stopping) { queue("state", "heard"); dictStop(); }
  }

  function dictEvent(d, e) {
    if (d !== dict) return;
    if (e.type === "hello") {
      d.retry = 0; d.live = true; d.everLive = true;
      d.acked = e.seq;
      d.held = d.held.filter(function (h) { return h[0] > d.acked; });
      d.held.forEach(function (h) { d.ws.send(frame(h[0], h[1])); });
      (e.finals || []).forEach(function (f) { dictFinal(d, f.seg, f.text); });
      var c = e.corrections || {};
      for (var k in c) dictCorrect(d, parseInt(k, 10), c[k]);
      d.partial = (e.partial && e.partial.text) || "";
      txPartial(d.partial);
      log("hello seq=" + e.seq);
      if (d.stopping) d.ws.send('{"type":"stop"}');
      txPush(true);
    } else if (e.type === "ack") {
      d.acked = e.seq;
      d.held = d.held.filter(function (h) { return h[0] > d.acked; });
    } else if (e.type === "partial") {
      d.partial = e.text || "";
      txPartial(d.partial);
      txPush(false);
    } else if (e.type === "final") {
      if (tx) tx.partial = "";
      dictFinal(d, e.seg, e.text);
      d.partial = "";
      txPush(true);
    } else if (e.type === "correct") {
      dictCorrect(d, e.utt, e.text);
      txPush(true);
    } else if (e.type === "done") {
      dictEnd(d);
    }
  }

  function dictBegin(rate) {
    if (dict) return dict;
    if (!tx) txLoad();
    if (!tx) txFresh("");
    dict = {
      id: "sd" + Date.now(), rate: rate || 16000, ws: null, live: false, key: "",
      seq: 0, held: [], acked: -1, retry: 0, everLive: false, segs: {}, partial: "",
      stopping: false, doneTimer: null, ping: null, demo: null
    };
    var d = dict;
    txAnchor = null;
    log("begin " + d.id);
    if (demo) { demoRun(d); return d; }
    scribeKey(function (key) {
      if (d !== dict) return;
      if (!key) { dictFail("no scribe key"); return; }
      d.key = key;
      dictConnect(d);
    });
    d.ping = setInterval(function () {
      if (d.ws && d.ws.readyState === 1) d.ws.send('{"type":"ping"}');
    }, 20000);
    return d;
  }

  function dictConnect(d) {
    var sock;
    try {
      sock = new WebSocket(RELAY, ["scribe.v1", "bearer." + d.key]);
    } catch (e) {
      log("connect refused " + e);
      return dictRetry(d);
    }
    d.ws = sock;
    sock.binaryType = "arraybuffer";
    sock.onopen = function () {
      sock.send(JSON.stringify({ type: "start", id: d.id, codec: "pcm16", rate: d.rate,
                                 mode: "dictate", live_words: true }));
    };
    sock.onmessage = function (m) {
      var e;
      try { e = JSON.parse(m.data); } catch (x) { return; }
      dictEvent(d, e);
    };
    sock.onclose = function (c) {
      if (d.ws !== sock) return;
      d.ws = null; d.live = false;
      if (d !== dict) return;
      log("relay closed " + (c && c.code));
      dictRetry(d);
    };
    sock.onerror = function () { log("relay error"); };
  }

  function dictRetry(d) {
    if (d !== dict) return;
    d.retry++;
    // Never reached the relay at all: a setup or outage problem, so let the
    // watch fall back now rather than leaving the speaker talking into nothing.
    if (!d.everLive && d.retry > 2) {
      try { localStorage.removeItem("scribe_key"); } catch (e) { /* none cached */ }
      dictFail("relay unreachable");
      return;
    }
    if (d.stopping && d.retry > 4) { dictEnd(d); return; }
    setTimeout(function () { if (d === dict && !d.ws) dictConnect(d); }, Math.min(1000 * d.retry, 6000));
  }

  function dictAudio(buf) {
    var d = dict;
    if (!d || d.stopping) return;
    var seq = d.seq++;
    d.held.push([seq, buf]);
    if (d.held.length > HOLD_FRAMES) d.held.shift();
    if (d.ws && d.live && d.ws.readyState === 1) d.ws.send(frame(seq, buf));
  }

  function dictStop() {
    var d = dict;
    if (!d || d.stopping) return;
    d.stopping = true;
    log("stop after " + d.seq + " frames");
    d.doneTimer = setTimeout(function () { dictEnd(d); }, DONE_WAIT_MS);
    if (demo) { setTimeout(function () { dictEnd(d); }, 300); return; }
    if (d.ws && d.ws.readyState === 1) d.ws.send('{"type":"stop"}');
    else if (!d.key) dictEnd(d);          // never got as far as connecting
  }

  function dictClose(d) {
    if (d.doneTimer) clearTimeout(d.doneTimer);
    if (d.ping) clearInterval(d.ping);
    if (d.demo) clearInterval(d.demo);
    if (d.ws) { try { d.ws.close(); } catch (x) { /* gone */ } }
  }

  // The word that was said again: out of the sentence list, into its place.
  function spkTake(d) {
    if (!d || !d.spk || !tx) return;
    var said = [];
    for (var k in d.segs) {
      var i = txItemIndex(d.segs[k]);
      if (i >= 0) { said.push(tx.items[i].text); tx.items.splice(i, 1); }
    }
    if (!said.join("") && d.partial) said.push(d.partial);
    tx.partial = "";
    d.partial = "";
    txSave();
    return said.join(" ").trim();
  }

  function dictEnd(d) {
    if (d !== dict) return;
    dict = null;
    dictClose(d);
    if (d.spk) {
      var word = spkTake(d);
      if (word) txWord(d.spk.id, d.spk.at, word, "s"); else txPush(true);
      queue("state", "done");
      log("said again: " + (word ? word.length : 0) + " chars");
      return;
    }
    // No final came for the words still being spoken: they are the sentence.
    if (tx && d.partial && !tx.partial) tx.partial = d.partial;
    txCommitPartial();
    // A sentence still waiting for its correction is final as it stands.
    if (tx) tx.items.forEach(function (it) { it.state = "f"; });
    if (tx) tx.items = tx.items.filter(function (it) { return it.text; });
    txSave();
    txPush(true);
    queue("state", "done");
    log("done");
  }

  function dictFail(why) {
    var d = dict;
    log("fail: " + why);
    dict = null;
    if (d) dictClose(d);
    spkTake(d);
    if (tx && d && d.partial && !tx.partial) tx.partial = d.partial;
    if (txCommitPartial()) txSave();
    txPush(true);
    queue("state", "fail");
  }

  // The watch backed out: stop listening, keep what is there (the watch decides
  // whether to throw it away with "new").
  function dictCancel() {
    var d = dict;
    if (!d) return;
    dict = null;
    dictClose(d);
    if (d.spk) { spkTake(d); txPush(true); }
    log("cancelled");
  }

  // DEMO: the real transcript code driven by a script, so every screen can be
  // shown in the emulator (its mic only hears silence). Never true in a release.
  function demoRun(d) {
    var script = opts.demoScript || [
      ["partial", "Tell the crew"], ["partial", "Tell the crew to bring"],
      ["partial", "Tell the crew to bring the extra"],
      ["final", "Tell the crew to bring the extra grout"],
      ["correct", "Tell the crew to bring the extra grout."],
      ["partial", "The vanity"], ["final", "The vanity top comes Tuesday"],
      ["correct", "The vanity top comes on Tuesday."],
      ["partial", "And let me know"], ["partial", "And let me know what time they"]
    ];
    if (d.demo) clearInterval(d.demo);
    if (d.spk) script = [["partial", "grout"], ["final", "Grout"], ["correct", "Grout."]];
    var i = 0, seg = 0;
    d.demo = setInterval(function () {
      if (i >= script.length) { clearInterval(d.demo); d.demo = null; return; }
      var s = script[i++];
      if (s[0] === "partial") dictEvent(d, { type: "partial", text: s[1] });
      else if (s[0] === "final") dictEvent(d, { type: "final", seg: seg, text: s[1] });
      else dictEvent(d, { type: "correct", utt: seg++, text: s[1] });
    }, 500);
  }

  // The watch's "start" and the first audio can arrive in either order.
  // The mic has its own channel, so its closing gets here even when the watch's one message slot
  // is jammed and "stop" never will (2026-12-26, Live Reply 3.2.0; PebbleOS outbox bug).
  var micGone = null;
  function micBack() { if (micGone) { clearTimeout(micGone); micGone = null; } }

  Pebble.addEventListener("audiostreamstart", function (e) { micBack(); dictBegin(e && e.sampleRate); });
  Pebble.addEventListener("audiostream", function (e) {
    micBack();
    if (!dict) dictBegin(16000);
    dictAudio(e.data);
  });
  Pebble.addEventListener("audiostreamstop", function () {
    log("mic closed");
    micBack();
    var d = dict;
    if (d && !d.stopping) micGone = setTimeout(function () {
      micGone = null;
      if (d === dict && !d.stopping) { log("no stop from the watch, stopping"); dictStop(); }
    }, MIC_GONE_MS);
  });

  Pebble.addEventListener("appmessage", function (e) {
    var p = e.payload || {};
    var r = p.SD_REQ;
    if (!r) return;
    var t = p.SD_TEXT || "", m = p.SD_META || "";
    if (r === "start") dictBegin(16000);
    else if (r === "stop") dictStop();
    else if (r === "cancel") dictCancel();
    else if (r === "new") { txFresh(t); txPush(true); }
    else if (r === "open") txOpen(t, m);
    else if (r === "add") txAdd(t);
    else if (r === "replace") { txFresh(m); txAdd(t); }
    else if (r === "del") txDelete(parseInt(t, 10));
    else if (r === "undo") txRestore();
    else if (r === "win") { txAnchor = t ? parseInt(t, 10) : null; txPush(true); }
    else if (r === "send") txSend(m, t);
    else if (r === "edit") wordsEdit(parseInt(t, 10));
    else if (r === "full") { txLoad(); queue("full", txText().substring(0, FULL_CHARS)); }
    else if (r === "alts" || r === "word" || r === "respeak") {
      var f = m.split(","), id = parseInt(f[0], 10), at = parseInt(f[1], 10);   // "id,word[,how]"
      if (r === "alts") wordsAlts(id, at);
      else if (r === "word") txWord(id, at, t, f[2] || "a");
      else {
        var d = dictBegin(16000);        // or the listen the first audio already began
        d.spk = { id: id, at: at };
        if (demo) demoRun(d);
      }
    }
  });

  return {
    result: result,
    text: function () { txLoad(); return txText(); },
    fresh: function () { txFresh(""); },
    // for tests
    _event: function (e) { if (dict) dictEvent(dict, e); },
    _state: function () { return { tx: tx, dict: dict, undo: txUndo }; }
  };
};
