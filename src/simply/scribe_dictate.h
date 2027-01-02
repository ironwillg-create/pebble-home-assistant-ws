/* Scribe dictation, watch side: the one dictation screen every one of our watch
 * apps uses (since pebble-shared 2.0; it is RTS Console's reply screen, cut out).
 *
 *   sd_open("Add item", my_done, ctx);      instead of dictation_session_start()
 *   if (sd_inbox(iter)) return;             first line of the app's inbox handler
 *
 * my_done(text, ctx) gets the whole dictation as one string (valid only during
 * the call), or NULL when the person backed out. The window closes itself.
 * sd_open_ex() takes an SdOptions for the extras an app may want: a strip of its
 * own at the top, a draft to resume, a phone-side send of the full transcript,
 * hooks to save a draft as it changes (see the struct).
 *
 * How it works: the watch mic streams to this app's pkjs (mic_stream_to_phone_*,
 * which only the mic SDK has), scribe_dictate.js relays it to Scribe's live
 * service in dictation mode, and each sentence comes back corrected about half
 * a second after a pause. The transcript lives on the phone; the watch shows a
 * window of it, one row per sentence, rough words in grey while you talk.
 *
 * Buttons: SELECT talk / stop. DOWN walks the sentences to the Send row and
 * sends (while talking: stops, waits for the last sentence, sends). Hold SELECT
 * deletes the highlighted sentence, hold DOWN edits its words (3.0; while
 * talking it deletes the newest sentence instead), and a
 * black strip offers UNDO for 4 s (UP or tap). UP walks up the sentences, or
 * opens the app's strip (opts.strip_open). Hold UP: the keyboard (3.6).
 * BACK: closes (opts.keep_on_back) or asks a second BACK before discarding.
 * Touch (3.0): the module's windows take the touch service while they are on
 * screen: tap a sentence, tap it again to edit its words, swipe one away, swipe
 * right for BACK. An app with a touch handler of its own sets sd_touch_back to a
 * function that subscribes it again.
 *
 * Typing (3.1, Will's 1A, 261230-new-field): the Type key at the right end of the bottom bar
 * stops the mic and opens the `keyboard` module; what is typed joins the draft as a sentence of
 * its own. The rest of the bar still sends. Both keys are a finger high and sit above the watch's
 * own "Listening" bar (3.6).
 *
 * Word editor (3.0, Will's 1A/2A, 261226-mild-falcon): UP/DOWN or a tap picks a
 * word, SELECT opens its fixes: up to three likely words (Jarvis watch_words.py,
 * through pkjs), Say it again, Type it (the `keyboard` module, tap or swipe
 * typing), Delete word. Hold SELECT deletes the word at once, hold UP undoes.
 *
 * Backlight (2.1): held on while listening and while the last sentence lands,
 * then SD_LIGHT_GRACE_MS more (any button or tap restarts it), then the watch's
 * own timeout again. A tap that only woke a dark screen does nothing else, so
 * lighting it up never stops a dictation. Uses backlight_service_subscribe while
 * the window is open, so an app must not subscribe to it itself.
 *
 * Falls back to stock dictation by itself: when the mic will not start, or pkjs
 * reports no key / relay down, and stays on stock until the app restarts. A
 * listen the SYSTEM cut off (a notification) picks up again within 2 minutes
 * if the app calls sd_focus() from its focus handler.
 *
 * Needs: messageKeys SD_REQ, SD_KIND, SD_TEXT, SD_META; capability "microphone";
 * permission WatchMicrophone; Internet to scribe-live.garzas.us; an inbox of at
 * least SD_INBOX_MIN. pebble-shared's sync.py adds all of these to package.json.
 *
 * GENERATED COPY: the source is pebble-shared/modules/scribe_dictate. Edit it
 * there; sync.py overwrites every copy in the apps.
 */
#pragma once
#include <pebble.h>
#include "pebble-keyboard.h"

#ifndef SD_TEXT_LEN
#define SD_TEXT_LEN 1500
#endif
#ifndef SD_HINT_BG
#define SD_HINT_BG GColorOxfordBlue
#endif
#ifndef SD_BODY_FONT
#define SD_BODY_FONT FONT_KEY_GOTHIC_24
#endif
#define SD_INBOX_MIN 2048
#define SD_FINISH_MS 6000
#define SD_RESUME_S 120
#define SD_ROWS 16
#define SD_BUF 2200
#define SD_UNDO_MS 4000
#define SD_SEND_ROW_H 30
#define SD_UNDO_H 24
#define SD_HINT_H 26
#define SD_BAR_H 44              /* the bottom bar: two big keys, a finger high */
#define SD_TYPE_W 96             /* the "Type" key, its right half */
#define SD_TYPE_GAP 8            /* a tap between Send and Type does neither */
#define SD_TYPE_MAX 400          /* bytes typed in one go; every app's outbox takes it */
#ifdef LK_HEAD_H                 /* the app includes look.h first: this screen gets its header */
#define SD_TITLE_H LK_HEAD_H
#else
#define SD_TITLE_H 24
#endif
#define SD_Q 8
#define SD_WORDS 72              /* words of one sentence the editor can show */
#define SD_ALTS 3
#define SD_ALT_LEN 42
#define SD_FULL_MS 3000          /* how long Send waits for the phone's full text */
#define SD_LIGHT_GRACE_MS 30000  /* light after talking, so the text can be read and sent */
#define SD_WAKE_TAP_MS 1000      /* a tap this soon after the light came on was what woke it */
/* Not every app uses every entry point; unused ones must not fail -Werror. */
#define SD_API static __attribute__((unused))

typedef void (*SdDoneCallback)(const char *text, void *ctx);

typedef struct {
  const char *title;      /* top bar, and the empty screen's heading */
  const char *verb;       /* the Send row: "SEND", "ADD", "SAVE" (default "DONE") */
  const char *key;        /* which draft the phone transcript belongs to ("" is fine) */
  const char *seed;       /* resume: this text is the draft, and listening waits for SELECT */
  bool no_listen;         /* do not start listening on open, even with no seed */
  bool keep_on_back;      /* BACK just closes (the app keeps the draft); else 2x BACK discards */
  SdDoneCallback done;    /* Send: text = the sentences on the watch; NULL = discarded */
  void *ctx;
  /* Optional hooks. */
  int strip_h;                                  /* the app's own strip instead of the title */
  void (*strip_draw)(Layer *layer, GContext *ctx);
  void (*strip_open)(void);                     /* UP, or a tap on the strip */
  bool (*extra)(void);                          /* something besides words to send (picks) */
  void (*up_empty)(void);                       /* UP on an empty draft (quick replies) */
  void (*changed)(void);                        /* the transcript changed: save a draft */
  bool (*banner)(char *buf, int cap, GColor *bg); /* idle hint override ("FAILED - RETRY") */
  const char *(*empty_text)(bool listening);    /* what an empty screen says */
  void (*closed)(void);                         /* the window is gone, sent or not */
  bool full_text;         /* done() gets the phone's whole text when it is more than the screen's */
} SdOptions;

typedef struct { int16_t id, y, h; char flag; const char *text; } SdRow;

static SdOptions s_sd;
static Window *s_sd_win;
static Layer *s_sd_top, *s_sd_layer, *s_sd_type;
static TextLayer *s_sd_hint;
static char s_sd_hint_text[40];
static SdRow *s_sd_rows;
static char *s_sd_buf;                 /* the window from pkjs, parsed in place */
static char *s_sd_text;                /* the finished sentences on screen, joined */
static int s_sd_n, s_sd_total, s_sd_first, s_sd_sel = -1, s_sd_scroll, s_sd_send_y;
static bool s_sd_on_send, s_sd_user, s_sd_undo_show, s_sd_cycled, s_sd_back_armed;
static AppTimer *s_sd_undo_timer, *s_sd_finish_timer, *s_sd_back_timer, *s_sd_q_timer;
static bool s_sd_listen = false;       /* the watch mic is streaming to pkjs */
static bool s_sd_mic_stopping = false; /* we asked the mic to stop, not the system */
static bool s_sd_scribe_off = false;   /* failed once this launch: stock only */
static bool s_sd_finishing = false;    /* stopped, waiting for the last sentence */
static bool s_sd_deliver = false;      /* send the moment the last sentence lands */
static bool s_sd_focused = true;
static time_t s_sd_resume_at = 0;      /* when the system took the mic; 0 = nothing to resume */
static DictationSession *s_sd_stock;
static AppTimer *s_sd_full_timer;      /* Send is waiting for the phone's full text */

/* The app's own touch handler, to subscribe again when a window here goes. */
static void (*sd_touch_back)(void);

/* The word editor and the fixes for one word. */
typedef struct { uint16_t off, len; int16_t x, y, w; } SdWord;
static Window *s_ed_win, *s_fx_win;
static Layer *s_ed_layer, *s_fx_layer;
static SdWord *s_ed_words;
static int s_ed_id, s_ed_n, s_ed_sel, s_ed_scroll, s_fx_row;
static bool s_ed_undo;                 /* the last word change can come back */
static char s_fx_alt[SD_ALTS][SD_ALT_LEN];
static bool s_fx_settled;              /* no more suggestions are coming */
static bool s_sd_spk;                  /* the mic is on for one word, not a sentence */
static GPoint s_sd_down;
static bool s_sd_is_down;

/* ---- the backlight -------------------------------------------------------- */
/* Dictating at night: the screen stays readable the whole time you talk, and
 * getting it back never costs a command. light_enable(true) holds it while
 * listening or finishing; afterwards a grace timer, restarted by every button
 * and tap, hands it back to the watch. Every way out goes through
 * sd_light_release, so a forced light cannot outlive the window. */

static bool s_sd_light_held;           /* light_enable(true) is in force */
static AppTimer *s_sd_light_timer;     /* the grace after talking */
static int64_t s_sd_lit_ms = -100000;  /* when the light last came on that we did not hold */
static int64_t s_sd_btn_ms = -100000;  /* the last button press (buttons light it too) */

static int64_t sd_now_ms(void) {
  time_t s;
  uint16_t ms;
  time_ms(&s, &ms);
  return (int64_t)s * 1000 + ms;
}

static void sd_light_release(void) {
  if (s_sd_light_timer) { app_timer_cancel(s_sd_light_timer); s_sd_light_timer = NULL; }
  if (!s_sd_light_held) return;
  s_sd_light_held = false;
  light_enable(false);                 /* back to automatic */
  if (s_sd_win) light_enable_interaction();   /* the normal timeout, not a sudden cut */
  APP_LOG(APP_LOG_LEVEL_INFO, "sd: light released");
}

static void sd_light_grace_end(void *ctx) {
  s_sd_light_timer = NULL;
  if (s_sd_listen || s_sd_finishing) return;   /* talking again: still held */
  sd_light_release();
}

/* Called from sd_refresh, which every state change already calls. */
static void sd_light_sync(void) {
  if (!s_sd_win) { sd_light_release(); return; }
  if (s_sd_listen || s_sd_finishing) {
    if (s_sd_light_timer) { app_timer_cancel(s_sd_light_timer); s_sd_light_timer = NULL; }
    if (!s_sd_light_held) {
      s_sd_light_held = true;
      light_enable(true);
      APP_LOG(APP_LOG_LEVEL_INFO, "sd: light held");
    }
    return;
  }
  if (s_sd_light_held && !s_sd_light_timer) {
    s_sd_light_timer = app_timer_register(SD_LIGHT_GRACE_MS, sd_light_grace_end, NULL);
  }
}

/* Any button or tap: still reading or editing, so the grace starts over. */
static void sd_light_touched(void) {
  if (s_sd_light_timer) app_timer_reschedule(s_sd_light_timer, SD_LIGHT_GRACE_MS);
}

static void sd_backlight_event(bool on) {
  if (on && !s_sd_light_held) s_sd_lit_ms = sd_now_ms();
}

/* The firmware lights the screen on touchdown and still hands the tap to the
 * app, so by the time sd_tap runs the light is already on. A light that came
 * on just now, and not from a button, means this tap is what woke it. */
static bool sd_tap_only_wakes(void) {
  if (s_sd_light_held) return false;
  int64_t now = sd_now_ms();
  bool just_lit = now - s_sd_lit_ms < SD_WAKE_TAP_MS;
  /* A button lights it on press and clicks on release, so either order. */
  int64_t gap = s_sd_lit_ms - s_sd_btn_ms;
  bool by_button = gap > -SD_WAKE_TAP_MS && gap < SD_WAKE_TAP_MS;
  return just_lit && !by_button;
}

static void sd_refresh(void);
static void sd_ed_sync(void);
static void sd_fx_close(void);
static void sd_talk(void);
static void sd_deliver_now(void);

/* ---- watch -> pkjs: a queue, because the app shares the outbox ------------ */

typedef struct { const char *req; char *text; char *meta; } SdReq;
static SdReq s_sd_q[SD_Q];
static int s_sd_qn;

static char *sd_dup(const char *s) {
  if (!s || !s[0]) return NULL;
  size_t n = strlen(s);
  char *d = malloc(n + 1);
  if (d) memcpy(d, s, n + 1);
  return d;
}

static void sd_pump(void *ctx) {
  s_sd_q_timer = NULL;
  if (!s_sd_qn) return;
  DictionaryIterator *out;
  if (app_message_outbox_begin(&out) == APP_MSG_OK) {
    SdReq *r = &s_sd_q[0];
    dict_write_cstring(out, MESSAGE_KEY_SD_REQ, r->req);
    if (r->text) dict_write_cstring(out, MESSAGE_KEY_SD_TEXT, r->text);
    if (r->meta) dict_write_cstring(out, MESSAGE_KEY_SD_META, r->meta);
    app_message_outbox_send();
    free(r->text);
    free(r->meta);
    memmove(&s_sd_q[0], &s_sd_q[1], sizeof(SdReq) * (SD_Q - 1));
    s_sd_qn--;
  }
  if (s_sd_qn) s_sd_q_timer = app_timer_register(120, sd_pump, NULL);
}

static void sd_req(const char *req, const char *text, const char *meta) {
  if (s_sd_qn >= SD_Q) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "sd: queue full, dropped %s", req);
    return;
  }
  SdReq *r = &s_sd_q[s_sd_qn++];
  r->req = req;
  r->text = sd_dup(text);
  r->meta = sd_dup(meta);
  if (!s_sd_q_timer) s_sd_q_timer = app_timer_register(1, sd_pump, NULL);
}

/* ---- what the app can ask ------------------------------------------------- */

SD_API bool sd_is_open(void) { return s_sd_win != NULL; }
SD_API Window *sd_window(void) { return s_sd_win; }
SD_API bool sd_listening(void) { return s_sd_listen; }
SD_API bool sd_busy(void) { return s_sd_listen || s_sd_finishing; }
SD_API bool sd_delivering(void) { return s_sd_deliver; }
SD_API int sd_sentences(void) { return s_sd_total; }

/* The finished sentences on screen, joined (the phone holds the whole thing). */
SD_API const char *sd_text(void) { return s_sd_text ? s_sd_text : ""; }

/* The words still being spoken, or "". */
SD_API const char *sd_partial(void) {
  return (s_sd_rows && s_sd_n && s_sd_rows[s_sd_n - 1].flag == 'p') ? s_sd_rows[s_sd_n - 1].text : "";
}

/* Hand the FULL transcript to the app's pkjs (opts.onSend there). Safe to call
 * from the done callback; the request is queued, the window may already be gone. */
SD_API void sd_phone_send(const char *key, const char *extra) {
  sd_req("send", extra ? extra : "", key ? key : "");
}

/* Replace the whole draft with this (a quick reply). UP may replace it again. */
SD_API void sd_replace(const char *text) {
  s_sd_cycled = true;
  sd_req("replace", text, s_sd.key ? s_sd.key : "");
}

/* ---- the sentence list ---------------------------------------------------- */

static int sd_finished_rows(void) {    /* rows that can be picked: all but the spoken line */
  return (s_sd_n && s_sd_rows[s_sd_n - 1].flag == 'p') ? s_sd_n - 1 : s_sd_n;
}

static bool sd_editing(void) { return !s_sd_listen && !s_sd_finishing && s_sd_total > 0; }

static bool sd_has_content(void) {
  return s_sd_total > 0 || (s_sd.extra && s_sd.extra());
}

static const char *sd_verb(void) { return s_sd.verb ? s_sd.verb : "DONE"; }

static int sd_view_h(void) { return layer_get_bounds(s_sd_layer).size.h; }

static void sd_layout(void) {
  if (!s_sd_layer || !s_sd_rows) return;
  GFont font = fonts_get_system_font(SD_BODY_FONT);
  int w = layer_get_bounds(s_sd_layer).size.w - 12;
  int y = 2;
  for (int i = 0; i < s_sd_n; i++) {
    GSize sz = graphics_text_layout_get_content_size(s_sd_rows[i].text, font, GRect(0, 0, w, 2000),
                                                     GTextOverflowModeWordWrap, GTextAlignmentLeft);
    s_sd_rows[i].y = y;
    s_sd_rows[i].h = sz.h + 8;
    y += s_sd_rows[i].h + 2;
  }
  s_sd_send_y = y;
  int content = sd_editing() ? y + SD_SEND_ROW_H + 2 : y;
  int view = sd_view_h() - (s_sd_undo_show ? SD_UNDO_H : 0);
  int max_scroll = content > view ? content - view : 0;
  if (sd_editing() && s_sd_on_send) {
    s_sd_scroll = max_scroll;
  } else if ((sd_editing() || s_sd_user) && s_sd_sel >= 0 && s_sd_sel < s_sd_n) {
    SdRow *r = &s_sd_rows[s_sd_sel];
    if (r->y < s_sd_scroll) s_sd_scroll = r->y - 2;
    else if (r->y + r->h > s_sd_scroll + view) s_sd_scroll = r->y + r->h - view + 2;
  } else {
    s_sd_scroll = max_scroll;          /* talking: the newest words stay in view */
  }
  if (s_sd_scroll > max_scroll) s_sd_scroll = max_scroll;
  if (s_sd_scroll < 0) s_sd_scroll = 0;
}

static void sd_draw(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  GFont font = fonts_get_system_font(SD_BODY_FONT);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, b, 0, GCornerNone);

  if (!s_sd_n) {
    const char *shown = s_sd.empty_text ? s_sd.empty_text(s_sd_listen) : NULL;
    if (!shown) {
      if (s_sd_listen) shown = "Listening.\nTalk as long as you like, or tap Type.\nSELECT: stop.";
      else if (s_sd_finishing) shown = "Finishing...";
      else shown = "SELECT to talk, or tap Type.";
    }
    graphics_context_set_text_color(ctx, GColorBlack);
    graphics_draw_text(ctx, shown, font, GRect(6, 2, b.size.w - 12, b.size.h - 4),
                       GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);
    return;
  }

  for (int i = 0; i < s_sd_n; i++) {
    SdRow *r = &s_sd_rows[i];
    int y = r->y - s_sd_scroll;
    if (y + r->h < 0 || y > b.size.h) continue;
    /* Selection by shape, a bar plus an outline, never by colour. */
    if (i == s_sd_sel && !s_sd_on_send && (sd_editing() || s_sd_user)) {
      graphics_context_set_stroke_color(ctx, GColorBlack);
      graphics_draw_rect(ctx, GRect(1, y, b.size.w - 2, r->h));
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_rect(ctx, GRect(1, y, 4, r->h), 0, GCornerNone);
    }
    graphics_context_set_text_color(ctx, r->flag == 'f' ? GColorBlack
                                                        : PBL_IF_COLOR_ELSE(GColorDarkGray, GColorBlack));
    graphics_draw_text(ctx, r->text, font, GRect(8, y + 1, b.size.w - 12, r->h),
                       GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);
  }

  if (sd_editing()) {
    int y = s_sd_send_y - s_sd_scroll;
    GRect row = GRect(1, y, b.size.w - 2, SD_SEND_ROW_H);
    GColor green = PBL_IF_COLOR_ELSE(GColorDarkGreen, GColorBlack);
    graphics_context_set_fill_color(ctx, s_sd_on_send ? green : GColorWhite);
    graphics_fill_rect(ctx, row, 0, GCornerNone);
    graphics_context_set_stroke_color(ctx, green);
    graphics_draw_rect(ctx, row);
    graphics_context_set_text_color(ctx, s_sd_on_send ? GColorWhite : green);
    graphics_draw_text(ctx, sd_verb(), fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       GRect(1, y + 3, b.size.w - 2, 24), GTextOverflowModeTrailingEllipsis,
                       GTextAlignmentCenter, NULL);
  }

  if (s_sd_undo_show) {
    GRect strip = GRect(0, b.size.h - SD_UNDO_H, b.size.w, SD_UNDO_H);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_rect(ctx, strip, 0, GCornerNone);
    graphics_context_set_text_color(ctx, GColorWhite);
    graphics_draw_text(ctx, "Deleted - UP or tap: UNDO", fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD),
                       strip, GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  }
}

static void sd_title_draw(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
#ifdef LK_HEAD_H
  LkHead h = { .bg = LK_APP };
  snprintf(h.title, sizeof h.title, "%s", s_sd.title ? s_sd.title : "Dictate");
  lk_head_draw(ctx, b, &h);
#else
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, s_sd.title ? s_sd.title : "Dictate",
                     fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD), GRect(4, 0, b.size.w - 8, b.size.h),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
#endif
}

static void sd_set_hint(void) {
  if (!s_sd_hint) return;
  bool has = sd_has_content();
  GColor bg = SD_HINT_BG;
  if (s_sd_listen) {
    snprintf(s_sd_hint_text, sizeof(s_sd_hint_text), "SELECT:\nstop");
    bg = PBL_IF_COLOR_ELSE(GColorRed, GColorBlack);
  } else if (s_sd_finishing) {
    snprintf(s_sd_hint_text, sizeof(s_sd_hint_text), "Finishing...");
    bg = PBL_IF_COLOR_ELSE(GColorWindsorTan, GColorBlack);
  } else if (s_sd_back_armed) {
    snprintf(s_sd_hint_text, sizeof(s_sd_hint_text), "BACK again\nto discard");
    bg = PBL_IF_COLOR_ELSE(GColorRed, GColorBlack);
  } else if (has && s_sd.banner && s_sd.banner(s_sd_hint_text, sizeof(s_sd_hint_text), &bg)) {
    /* the app's own word (FAILED - RETRY, DRAFT KEPT) */
  } else if (has && (s_sd_on_send || s_sd_total == 0)) {
    snprintf(s_sd_hint_text, sizeof(s_sd_hint_text), "DOWN or tap:\n%s", sd_verb());
    bg = PBL_IF_COLOR_ELSE(GColorDarkGreen, GColorBlack);
  } else if (has) {
    snprintf(s_sd_hint_text, sizeof(s_sd_hint_text), "Hold DOWN:\nfix a word");
  } else {
    snprintf(s_sd_hint_text, sizeof(s_sd_hint_text), "SELECT:\ntalk");
  }
  text_layer_set_background_color(s_sd_hint, bg);
  text_layer_set_text(s_sd_hint, s_sd_hint_text);
}

/* Redraw everything. The app calls it too when its strip's content changes. */
SD_API void sd_refresh(void) {
  sd_light_sync();
  if (!s_sd_layer) return;
  sd_layout();
  sd_set_hint();
  layer_mark_dirty(s_sd_layer);
  if (s_sd_top) layer_mark_dirty(s_sd_top);
}

/* The window from pkjs: rows of id \x1f flag \x1f text separated by \x1e, and
 * meta "total,first index,undo". s_sd_text becomes a mirror of the finished
 * sentences on screen. */
static void sd_apply(const char *payload, const char *meta) {
  if (!s_sd_buf) return;
  int keep_id = (!s_sd_on_send && s_sd_sel >= 0 && s_sd_sel < s_sd_n) ? s_sd_rows[s_sd_sel].id : -1;
  int old_sel = s_sd_sel;

  strncpy(s_sd_buf, payload, SD_BUF - 1);
  s_sd_buf[SD_BUF - 1] = '\0';
  s_sd_n = 0;
  char *c = s_sd_buf;
  while (*c && s_sd_n < SD_ROWS) {
    char *f1 = strchr(c, '\x1f');
    if (!f1 || !f1[1] || f1[2] != '\x1f') break;
    char *next = strchr(f1 + 3, '\x1e');
    if (next) *next = '\0';
    s_sd_rows[s_sd_n].id = (int16_t)atoi(c);
    s_sd_rows[s_sd_n].flag = f1[1];
    s_sd_rows[s_sd_n].text = f1 + 3;
    s_sd_n++;
    if (!next) break;
    c = next + 1;
  }
  s_sd_total = meta ? atoi(meta) : sd_finished_rows();
  const char *comma = meta ? strchr(meta, ',') : NULL;
  s_sd_first = comma ? atoi(comma + 1) : 0;

  size_t len = 0;
  s_sd_text[0] = '\0';
  for (int i = 0; i < sd_finished_rows() && len + 2 < SD_TEXT_LEN; i++) {
    int n = snprintf(s_sd_text + len, SD_TEXT_LEN - len, "%s%s", len ? " " : "", s_sd_rows[i].text);
    if (n < 0) break;
    len += (size_t)n;
    if (len >= SD_TEXT_LEN) { len = SD_TEXT_LEN - 1; break; }
  }

  int last = sd_finished_rows() - 1;
  bool found = false;
  if (keep_id > 0) {
    for (int i = 0; i <= last; i++) {
      if (s_sd_rows[i].id == keep_id) { s_sd_sel = i; found = true; break; }
    }
  }
  if (!s_sd_user && !s_sd_on_send) {
    s_sd_sel = last;                   /* nobody picked one: the newest is the target */
  } else if (!found && !s_sd_on_send && old_sel >= 0) {
    s_sd_sel = old_sel > last ? last : old_sel;   /* the highlighted one went: stay put */
  }
  if (last < 0) { s_sd_on_send = false; s_sd_sel = -1; s_sd_user = false; }
  /* While listening the app hears about each finished sentence as it lands,
   * not about the rough words twice a second. */
  static int saved_total = -1, saved_len = -1;
  int clen = (int)strlen(s_sd_text);
  if (s_sd.changed && (!s_sd_listen || s_sd_total != saved_total || clen != saved_len)) {
    saved_total = s_sd_total;
    saved_len = clen;
    s_sd.changed();
  }
  sd_refresh();
  sd_ed_sync();
}

static void sd_undo_hide(void *ctx) {
  s_sd_undo_timer = NULL;
  s_sd_undo_show = false;
  sd_refresh();
}

static void sd_delete(int i) {
  if (i < 0 || i >= sd_finished_rows()) return;
  char id[8];
  snprintf(id, sizeof(id), "%d", s_sd_rows[i].id);
  sd_req("del", id, NULL);
  s_sd_cycled = false;
  vibes_short_pulse();
  s_sd_undo_show = true;
  if (s_sd_undo_timer) app_timer_cancel(s_sd_undo_timer);
  s_sd_undo_timer = app_timer_register(SD_UNDO_MS, sd_undo_hide, NULL);
  sd_refresh();
}

static void sd_undo(void) {
  sd_req("undo", NULL, NULL);
  if (s_sd_undo_timer) { app_timer_cancel(s_sd_undo_timer); s_sd_undo_timer = NULL; }
  s_sd_undo_show = false;
  sd_refresh();
}

/* A row at this y (in the sentence area), -2 for the Send row, -1 for neither. */
static int sd_hit(int y) {
  if (!s_sd_layer) return -1;
  int cy = y + s_sd_scroll;
  for (int i = 0; i < s_sd_n; i++) {
    if (cy >= s_sd_rows[i].y && cy < s_sd_rows[i].y + s_sd_rows[i].h) return i;
  }
  if (sd_editing() && cy >= s_sd_send_y && cy < s_sd_send_y + SD_SEND_ROW_H) return -2;
  return -1;
}

static void sd_win_around(int row) {
  char id[8];
  snprintf(id, sizeof(id), "%d", s_sd_rows[row].id);
  sd_req("win", id, NULL);
}

/* ---- the mic ------------------------------------------------------------- */

static void sd_append(const char *t) {   /* the stock pass hands its text here */
  if (!t || !t[0]) return;
  s_sd_cycled = false;
  sd_req("add", t, NULL);
}

static void sd_resume_maybe(void) {
  if (!s_sd_resume_at || !s_sd_focused || s_sd_finishing || s_sd_listen) return;
  bool fresh = time(NULL) - s_sd_resume_at <= SD_RESUME_S;
  bool on_top = s_sd_win && window_stack_get_top_window() == s_sd_win;
  s_sd_resume_at = 0;
  APP_LOG(APP_LOG_LEVEL_INFO, "sd: resume after interruption (fresh %d, on top %d)", (int)fresh, (int)on_top);
  if (fresh && on_top && !s_sd_deliver) sd_talk();
}

static void sd_finished(void) {
  s_sd_finishing = false;
  if (s_sd_finish_timer) { app_timer_cancel(s_sd_finish_timer); s_sd_finish_timer = NULL; }
  if (s_sd_deliver) {
    s_sd_resume_at = 0;
    sd_deliver_now();
    return;
  }
  if (s_sd_spk) {                      /* the word is in its place: back to the sentence */
    s_sd_spk = false;
    sd_fx_close();
    sd_refresh();
    return;
  }
  sd_refresh();
  sd_resume_maybe();                   /* the notification may already be gone */
}

static void sd_finish_timeout(void *ctx) {
  s_sd_finish_timer = NULL;
  APP_LOG(APP_LOG_LEVEL_WARNING, "sd: no done from pkjs in %d ms", SD_FINISH_MS);
  sd_finished();
}

static void sd_wait_finish(void) {
  s_sd_finishing = true;
  if (s_sd_finish_timer) app_timer_cancel(s_sd_finish_timer);
  s_sd_finish_timer = app_timer_register(SD_FINISH_MS, sd_finish_timeout, NULL);
}

static void sd_mic_started(void *ctx) {
  s_sd_listen = true;
  if (!s_sd_spk) {
    s_sd_user = false;
    s_sd_on_send = false;
    s_sd_cycled = false;
  }
  /* Take the light afresh: a stock pass in between (hold UP) resets it to timed. */
  s_sd_light_held = false;
  vibes_short_pulse();
  sd_refresh();
  sd_ed_sync();
}

static void sd_mic_stopped(MicStreamStopReason reason, void *ctx) {
  if (s_sd_mic_stopping) { s_sd_mic_stopping = false; return; }   /* we asked for it */
  /* The system took the mic (a notification): what was already said is still
   * coming back, so finish rather than throw it away. */
  bool was = s_sd_listen;
  s_sd_listen = false;
  APP_LOG(APP_LOG_LEVEL_INFO, "sd: mic stopped by system (%d)", (int)reason);
  sd_req("stop", NULL, NULL);
  if (was) {
    vibes_double_pulse();
    sd_wait_finish();
    if (!s_sd_spk && (reason == MicStreamStopReasonFocusLost || reason == MicStreamStopReasonInterrupted)) {
      s_sd_resume_at = time(NULL);
    }
  }
  if (s_sd.changed) s_sd.changed();    /* the sentence in flight is saved before anything else */
  sd_refresh();
}

static void sd_stop(void) {
  s_sd_resume_at = 0;                  /* stopped on purpose */
  if (mic_stream_to_phone_is_active()) {
    s_sd_mic_stopping = true;
    mic_stream_to_phone_stop();
  }
  if (s_sd_listen) {
    s_sd_listen = false;
    sd_req("stop", NULL, NULL);
    sd_wait_finish();
  }
  sd_refresh();
}

/* A request about the picked word: meta is "sentence id,word[,how]". */
static void sd_word_req(const char *req, const char *text, const char *how) {
  char meta[24];
  snprintf(meta, sizeof(meta), "%d,%d%s%s", s_ed_id, s_ed_sel, how ? "," : "", how ? how : "");
  sd_req(req, text, meta);
  if (how) s_ed_undo = true;
}

static void sd_stock_cb(DictationSession *session, DictationSessionStatus status,
                        char *transcription, void *ctx) {
  /* Every non-success buzzes, including backing out on purpose: a pass that
   * captured nothing is otherwise silent, and eyes-free that looks like it worked. */
  bool word = s_sd_spk;
  s_sd_spk = false;
  if (status == DictationSessionStatusSuccess && transcription && transcription[0]) {
    if (word) { sd_word_req("word", transcription, "s"); sd_fx_close(); }
    else sd_append(transcription);
  } else {
    vibes_double_pulse();
  }
  sd_refresh();
}

/* One stock 15 s pass, after making sure the watch mic has let go of the mic. */
static void sd_stock(void) {
  if (s_sd_listen) sd_stop();
  if (!s_sd_stock) {
    s_sd_stock = dictation_session_create(512, sd_stock_cb, NULL);
    if (s_sd_stock) dictation_session_enable_confirmation(s_sd_stock, false);
  }
  if (s_sd_stock) dictation_session_start(s_sd_stock);
}

/* SELECT, a tap on empty space, and opening: Scribe first, stock as backup. A
 * second press stops listening. */
static void sd_talk(void) {
  if (s_sd_listen) { sd_stop(); return; }
  if (s_sd_finishing) return;          /* the last sentence is still landing */
  if (s_sd_scribe_off) { sd_stock(); return; }
#ifdef SD_DEMO /* emulator screenshots: pkjs plays scripted words, no mic */
  sd_req("start", NULL, NULL);
  sd_mic_started(NULL);
  return;
#endif
  MicStreamStartResult r = mic_stream_to_phone_start(
      (MicStreamHandlers){.started = sd_mic_started, .stopped = sd_mic_stopped}, NULL);
  if (r == MicStreamStartOk) {
    sd_req("start", NULL, NULL);
    return;
  }
  APP_LOG(APP_LOG_LEVEL_WARNING, "sd: mic start refused (%d), stock dictation", (int)r);
  if (r == MicStreamStartErrUnavailable) s_sd_scribe_off = true;   /* firmware lacks it */
  sd_stock();
}

/* The app's focus handler calls this, so a notification costs a pause, not the
 * place: listening picks up again when the app is back within SD_RESUME_S. */
SD_API void sd_focus(bool in) {
  s_sd_focused = in;
#ifdef SD_DEMO /* no real mic: play the firmware's part */
  if (!in && s_sd_listen) sd_mic_stopped(MicStreamStopReasonFocusLost, NULL);
#endif
  if (in) sd_resume_maybe();
}

/* ---- send ----------------------------------------------------------------- */

static void sd_close(bool delivered);

/* The watch holds a window of the draft: is there more of it on the phone? */
static bool sd_partial_view(void) {
  if (s_sd_first > 0 || s_sd_first + sd_finished_rows() < s_sd_total) return true;
  if (strlen(s_sd_text) >= SD_TEXT_LEN - 2) return true;
  for (int i = 0; i < sd_finished_rows(); i++) {
    size_t n = strlen(s_sd_rows[i].text);
    if (n >= 290 && strcmp(s_sd_rows[i].text + n - 3, "...") == 0) return true;
  }
  return false;
}

static void sd_deliver_text(const char *text);

static void sd_full_timeout(void *ctx) {
  s_sd_full_timer = NULL;
  s_sd_finishing = false;
  /* Sending half of what was said is worse than asking again. */
  APP_LOG(APP_LOG_LEVEL_WARNING, "sd: the phone did not hand over the full text");
  vibes_double_pulse();
  sd_refresh();
}

static void sd_deliver_now(void) {
  s_sd_deliver = false;
  s_sd_resume_at = 0;
  if (!sd_has_content()) { sd_refresh(); return; }
  if (s_sd.full_text && sd_partial_view()) {
    if (s_sd_full_timer) return;
    s_sd_finishing = true;
    s_sd_full_timer = app_timer_register(SD_FULL_MS, sd_full_timeout, NULL);
    sd_req("full", NULL, NULL);
    sd_refresh();
    return;
  }
  sd_deliver_text(sd_text());
}

static void sd_deliver_text(const char *text) {
  /* The callback may open another window or close this one; either is fine. */
  SdDoneCallback cb = s_sd.done;
  void *ctx = s_sd.ctx;
  s_sd.done = NULL;
  if (cb) cb(text, ctx);
  sd_close(true);
}

/* DOWN on Send, a tap on the bar, DOWN while talking: never without the last
 * sentence. Still listening, or it is still on its way: stop and send when it lands. */
static void sd_send_now(void) {
  if (s_sd_listen || s_sd_finishing) {
    s_sd_deliver = true;
    if (s_sd_listen) sd_stop();
    sd_refresh();
    return;
  }
  sd_deliver_now();
}

static void sd_fx_alts(char *p);

/* ---- pkjs -> watch ------------------------------------------------------- */

/* Call first in the app's inbox handler. true = it was ours; stop there. */
static bool sd_inbox(DictionaryIterator *iter) {
  Tuple *k = dict_find(iter, MESSAGE_KEY_SD_KIND);
  if (!k || k->type != TUPLE_CSTRING) return false;
  Tuple *t = dict_find(iter, MESSAGE_KEY_SD_TEXT);
  Tuple *m = dict_find(iter, MESSAGE_KEY_SD_META);
  static char none[1];
  char *p = (t && t->type == TUPLE_CSTRING) ? t->value->cstring : none;
  const char *kind = k->value->cstring;
  if (strcmp(kind, "tx") == 0) {
    sd_apply(p, (m && m->type == TUPLE_CSTRING) ? m->value->cstring : NULL);
  } else if (strcmp(kind, "state") == 0) {
    if (strcmp(p, "done") == 0) {
      if (s_sd_finishing && !s_sd_full_timer) sd_finished();
    } else if (strcmp(p, "heard") == 0) {      /* the one word: the phone has stopped listening */
      if (s_sd_spk && s_sd_listen) {
        if (mic_stream_to_phone_is_active()) {
          s_sd_mic_stopping = true;
          mic_stream_to_phone_stop();
        }
        s_sd_listen = false;
        sd_wait_finish();
        sd_ed_sync();
      }
    } else if (strcmp(p, "fail") == 0) {
      bool talking = s_sd_listen;
      APP_LOG(APP_LOG_LEVEL_WARNING, "sd: pkjs reported failure, stock from now on");
      s_sd_scribe_off = true;
      if (mic_stream_to_phone_is_active()) {
        s_sd_mic_stopping = true;
        mic_stream_to_phone_stop();
      }
      s_sd_listen = false;
      if (s_sd_spk && talking) { vibes_double_pulse(); sd_stock(); return true; }
      if (s_sd_finishing) sd_finished();
      /* Mid-sentence when it failed: carry on in a stock pass so the thought is not lost. */
      if (talking && s_sd_win && window_stack_get_top_window() == s_sd_win) {
        vibes_double_pulse();
        sd_stock();
      }
      sd_refresh();
    }
  } else if (strcmp(kind, "alts") == 0) {
    sd_fx_alts(p);
  } else if (strcmp(kind, "full") == 0) {
    if (s_sd_full_timer) {
      app_timer_cancel(s_sd_full_timer);
      s_sd_full_timer = NULL;
      s_sd_finishing = false;
      sd_deliver_text(p[0] ? p : sd_text());
    }
  }
  return true;
}

/* ---- typing instead of talking --------------------------------------------- */

/* What was typed joins the draft as a sentence of its own, so it can be read, fixed,
 * deleted and sent like a spoken one, and talking and typing mix. */
static bool sd_type_submit(const char *text, void *ctx) {
  sd_append(text);
  return true;
}

static void sd_type_open(void) {
  if (!s_sd_win || s_sd_deliver || s_sd_full_timer) return;
  if (s_sd_listen) sd_stop();          /* what was already said still lands */
  s_sd_resume_at = 0;                  /* a notification must not turn the mic back on here */
  KeyboardConfig k = {.title = s_sd.title, .placeholder = "Type here", .send_label = "ok",
                      .max_length = SD_TYPE_MAX, .on_submit = sd_type_submit};
  if (!keyboard_window_push(&k)) vibes_double_pulse();
}

static void sd_type_draw(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, GRect(3, 3, b.size.w - 6, b.size.h - 6), 7, GCornersAll);
  /* a little keyboard, then the word */
  int x = 11, y = b.size.h / 2 - 9;
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(x, y, 28, 19), 4, GCornersAll);
  graphics_context_set_fill_color(ctx, GColorWhite);
  for (int r = 0; r < 2; r++) for (int i = 0; i < 4; i++) graphics_fill_rect(ctx, GRect(x + 4 + i * 5 + r, y + 4 + r * 4, 3, 2), 0, GCornerNone);
  graphics_fill_rect(ctx, GRect(x + 7, y + 13, 14, 2), 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorBlack);
  graphics_draw_text(ctx, "Type", fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     GRect(44, b.size.h / 2 - 17, b.size.w - 46, 30), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentLeft, NULL);
}

/* ---- the word editor ------------------------------------------------------ */

static void sd_btn(void);
static void sd_touch_on(Window *w);
static void sd_touch_off(Window *w);

static SdRow *sd_ed_row(void) {
  for (int i = 0; i < sd_finished_rows(); i++) if (s_sd_rows[i].id == s_ed_id) return &s_sd_rows[i];
  return NULL;
}

static GFont sd_ed_font(void) { return fonts_get_system_font(SD_BODY_FONT); }
#define SD_ED_LINE 29

/* Lay the sentence out word by word, w pixels wide. Words are counted as pkjs does. */
static int sd_ed_layout(const char *t, int w) {
  GFont font = sd_ed_font();
  int x = 0, y = 0, n = 0;
  size_t len = strlen(t);
  bool cut = len >= 290 && strcmp(t + len - 3, "...") == 0;   /* the rest is on the phone */
  for (size_t i = 0; i < len && n < SD_WORDS;) {
    while (i < len && t[i] == ' ') i++;
    size_t e = i;
    while (e < len && t[e] != ' ') e++;
    if (e == i) break;
    char b[SD_ALT_LEN];
    snprintf(b, sizeof(b), "%.*s", (int)(e - i), t + i);
    int ww = graphics_text_layout_get_content_size(b, font, GRect(0, 0, w, 40), GTextOverflowModeTrailingEllipsis,
                                                   GTextAlignmentLeft).w;
    if (x && x + ww > w) { x = 0; y += SD_ED_LINE; }
    s_ed_words[n++] = (SdWord){.off = i, .len = e - i, .x = x, .y = y, .w = ww};
    x += ww + 7;
    i = e;
  }
  return cut && n > 1 ? n - 1 : n;
}

static void sd_ed_word(char *out, size_t cap, bool bare) {
  SdRow *r = sd_ed_row();
  out[0] = '\0';
  if (!r || s_ed_sel < 0 || s_ed_sel >= s_ed_n) return;
  const char *a = r->text + s_ed_words[s_ed_sel].off, *z = a + s_ed_words[s_ed_sel].len;
  if (bare) {                          /* without the punctuation around it */
    #define SD_ALNUM(c) (((c) >= '0' && (c) <= '9') || ((c) >= 'a' && (c) <= 'z') || ((c) >= 'A' && (c) <= 'Z') || ((c) & 0x80))
    while (a < z && !SD_ALNUM(*a)) a++;
    while (z > a && !SD_ALNUM(z[-1])) z--;
  }
  snprintf(out, cap, "%.*s", (int)(z - a), a);
}

static void sd_bars(Layer *layer, GContext *ctx, const char *title, const char *hint, GColor hint_bg) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, GRect(0, 0, b.size.w, SD_TITLE_H), 0, GCornerNone);
  graphics_context_set_fill_color(ctx, hint_bg);
  graphics_fill_rect(ctx, GRect(0, b.size.h - SD_HINT_H, b.size.w, SD_HINT_H), 0, GCornerNone);
  graphics_context_set_text_color(ctx, GColorWhite);
  graphics_draw_text(ctx, title, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD), GRect(4, 0, b.size.w - 8, SD_TITLE_H),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  graphics_draw_text(ctx, hint, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                     GRect(0, b.size.h - SD_HINT_H + 2, b.size.w, SD_HINT_H), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentCenter, NULL);
}

static void sd_ed_draw(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  SdRow *r = sd_ed_row();
  for (int i = 0; r && i < s_ed_n; i++) {
    SdWord *w = &s_ed_words[i];
    int y = SD_TITLE_H + 4 + w->y - s_ed_scroll;
    if (y + SD_ED_LINE < SD_TITLE_H || y > b.size.h - SD_HINT_H) continue;
    if (i == s_ed_sel) {
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_rect(ctx, GRect(5 + w->x, y + 2, w->w + 6, SD_ED_LINE - 2), 4, GCornersAll);
    }
    char t[SD_ALT_LEN];
    snprintf(t, sizeof(t), "%.*s", (int)w->len, r->text + w->off);
    graphics_context_set_text_color(ctx, i == s_ed_sel ? GColorWhite : GColorBlack);
    graphics_draw_text(ctx, t, sd_ed_font(), GRect(8 + w->x, y, w->w + 3, SD_ED_LINE + 4),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
  }
  sd_bars(layer, ctx, "Edit words", s_ed_undo ? "SELECT: fix   Hold UP: undo" : "UP/DOWN: word   SELECT: fix",
          SD_HINT_BG);
}

static void sd_ed_show(void) {         /* keep the picked word in view */
  if (!s_ed_layer) return;
  if (s_ed_sel >= 0 && s_ed_sel < s_ed_n) {
    int view = layer_get_bounds(s_ed_layer).size.h - SD_TITLE_H - SD_HINT_H - 8;
    int y = s_ed_words[s_ed_sel].y;
    if (y < s_ed_scroll) s_ed_scroll = y;
    if (y + SD_ED_LINE > s_ed_scroll + view) s_ed_scroll = y + SD_ED_LINE - view;
  }
  layer_mark_dirty(s_ed_layer);
}

/* The sentence changed under the editor (or the mic did): lay it out again. */
static void sd_ed_sync(void) {
  if (s_fx_layer) layer_mark_dirty(s_fx_layer);
  if (!s_ed_win || !s_ed_layer) return;
  SdRow *r = sd_ed_row();
  if (!r) {                            /* its last word went, so the sentence did */
    sd_fx_close();
    window_stack_remove(s_ed_win, true);
    return;
  }
  s_ed_n = sd_ed_layout(r->text, layer_get_bounds(s_ed_layer).size.w - 16);
  if (s_ed_sel >= s_ed_n) s_ed_sel = s_ed_n - 1;
  sd_ed_show();
}

static void sd_fx_open(void);

static void sd_ed_step(int dir) {
  sd_btn();
  if (!s_ed_n) return;
  s_ed_sel = (s_ed_sel + dir + s_ed_n) % s_ed_n;
  sd_ed_show();
}
static void sd_ed_up(ClickRecognizerRef r, void *ctx) { sd_ed_step(-1); }
static void sd_ed_down(ClickRecognizerRef r, void *ctx) { sd_ed_step(1); }
static void sd_ed_select(ClickRecognizerRef r, void *ctx) { sd_btn(); sd_fx_open(); }
static void sd_ed_delete(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  sd_word_req("word", NULL, "a");
  vibes_short_pulse();
}
static void sd_ed_undo_click(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  if (!s_ed_undo) return;
  s_ed_undo = false;
  sd_req("undo", NULL, NULL);
  vibes_short_pulse();
}

static void sd_ed_clicks(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, sd_ed_up);
  window_single_click_subscribe(BUTTON_ID_DOWN, sd_ed_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, sd_ed_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 0, sd_ed_delete, NULL);
  window_long_click_subscribe(BUTTON_ID_UP, 0, sd_ed_undo_click, NULL);
}

static void sd_ed_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_ed_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_ed_layer, sd_ed_draw);
  layer_add_child(root, s_ed_layer);
  sd_ed_sync();
}

static void sd_ed_unload(Window *w) {
  layer_destroy(s_ed_layer);
  s_ed_layer = NULL;
  free(s_ed_words);
  s_ed_words = NULL;
  window_destroy(s_ed_win);
  s_ed_win = NULL;
}

static void sd_ed_open(int row, int word) {
  if (s_ed_win || row < 0 || row >= sd_finished_rows()) return;
  s_ed_words = malloc(sizeof(SdWord) * SD_WORDS);
  if (!s_ed_words) return;
  s_ed_id = s_sd_rows[row].id;
  s_sd_sel = row;
  s_sd_user = true;
  s_sd_on_send = false;
  s_ed_sel = word;
  s_ed_scroll = 0;
  s_ed_undo = false;
  char id[8];
  snprintf(id, sizeof(id), "%d", s_ed_id);
  sd_req("edit", id, NULL);            /* the slow suggestions start now */
  s_ed_win = window_create();
  window_set_background_color(s_ed_win, GColorWhite);
  window_set_click_config_provider(s_ed_win, sd_ed_clicks);
  window_set_window_handlers(s_ed_win, (WindowHandlers){.load = sd_ed_load, .unload = sd_ed_unload,
                                                        .appear = sd_touch_on, .disappear = sd_touch_off});
  window_stack_push(s_ed_win, true);
}

/* ---- the fixes for one word ----------------------------------------------- */

enum { SD_FX_SAY = SD_ALTS, SD_FX_TYPE, SD_FX_DEL, SD_FX_ROWS };

static int sd_fx_h(int row) { return row < SD_ALTS ? 32 : 27; }
static int sd_fx_y(int row) {
  int y = SD_TITLE_H + 2;
  for (int i = 0; i < row; i++) y += sd_fx_h(i) + (i == SD_ALTS - 1 ? 3 : 0);
  return y;
}

/* "id,word,settled" then the words, split by \x1f. The highlighted word never changes
 * under the finger: late ones fill the other places. */
static void sd_fx_alts(char *p) {
  if (!s_fx_win) return;
  char head[24];
  snprintf(head, sizeof(head), "%d,%d,", s_ed_id, s_ed_sel);
  size_t n = strlen(head);
  if (strncmp(p, head, n) != 0) return;
  s_fx_settled = p[n] == '1';
  char keep[SD_ALT_LEN] = "";
  if (s_fx_row < SD_ALTS) snprintf(keep, sizeof(keep), "%s", s_fx_alt[s_fx_row]);
  memset(s_fx_alt, 0, sizeof(s_fx_alt));
  if (keep[0]) snprintf(s_fx_alt[s_fx_row], SD_ALT_LEN, "%s", keep);
  int at = 0;
  for (char *c = strchr(p, '\x1f'); c;) {
    char *word = c + 1;
    c = strchr(word, '\x1f');
    if (c) *c = '\0';
    if (keep[0] && strcmp(word, keep) == 0) continue;
    while (at < SD_ALTS && s_fx_alt[at][0]) at++;
    if (at >= SD_ALTS) break;
    snprintf(s_fx_alt[at], SD_ALT_LEN, "%s", word);
  }
  if (s_fx_layer) layer_mark_dirty(s_fx_layer);
}

static void sd_fx_draw(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  static const char *const NAMES[] = {"Say it again", "Type it", "Delete word"};
  for (int i = 0; i < SD_FX_ROWS; i++) {
    GRect r = GRect(4, sd_fx_y(i), b.size.w - 8, sd_fx_h(i));
    bool on = i == s_fx_row, empty = i < SD_ALTS && !s_fx_alt[i][0];
    if (on) {
      graphics_context_set_fill_color(ctx, GColorBlack);
      graphics_fill_rect(ctx, r, 4, GCornersAll);
    }
    const char *t = i >= SD_ALTS ? NAMES[i - SD_ALTS] : !empty ? s_fx_alt[i] : s_fx_settled ? "-" : "...";
    graphics_context_set_text_color(ctx, on ? GColorWhite : i == SD_FX_DEL ? GColorDarkCandyAppleRed
                                                         : empty ? GColorDarkGray : GColorBlack);
    graphics_draw_text(ctx, t, fonts_get_system_font(i < SD_ALTS ? FONT_KEY_GOTHIC_24_BOLD : FONT_KEY_GOTHIC_18_BOLD),
                       GRect(12, r.origin.y + (i < SD_ALTS ? -1 : 2), b.size.w - 24, r.size.h),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentLeft, NULL);
  }
  graphics_context_set_stroke_color(ctx, GColorLightGray);
  int ly = sd_fx_y(SD_ALTS) - 2;
  graphics_draw_line(ctx, GPoint(8, ly), GPoint(b.size.w - 8, ly));
  char word[SD_ALT_LEN], title[SD_ALT_LEN + 8];
  sd_ed_word(word, sizeof(word), true);
  snprintf(title, sizeof(title), "Fix \"%s\"", word);
  if (s_sd_spk && s_sd_listen) sd_bars(layer, ctx, title, "     Say the word", GColorRed);
  else if (s_sd_spk) sd_bars(layer, ctx, title, "One moment...", GColorWindsorTan);
  else sd_bars(layer, ctx, title, "SELECT: use   BACK: leave it", SD_HINT_BG);
}

static void sd_fx_close(void) {
  if (s_fx_win) window_stack_remove(s_fx_win, true);
}

static void sd_respeak(void) {
  if (s_sd_listen || s_sd_finishing) return;
  s_sd_spk = true;
#ifdef SD_DEMO
  sd_word_req("respeak", NULL, NULL);
  sd_mic_started(NULL);
  s_ed_undo = true;
  return;
#endif
  if (!s_sd_scribe_off) {
    MicStreamStartResult r = mic_stream_to_phone_start(
        (MicStreamHandlers){.started = sd_mic_started, .stopped = sd_mic_stopped}, NULL);
    if (r == MicStreamStartOk) {
      sd_word_req("respeak", NULL, NULL);
      s_ed_undo = true;
      return;
    }
  }
  sd_stock();
}

static bool sd_kb_submit(const char *text, void *ctx) {
  sd_word_req("word", text, "t");
  sd_fx_close();
  return true;
}

static void sd_type(void) {
  static char word[SD_ALT_LEN], title[SD_ALT_LEN + 8];
  sd_ed_word(word, sizeof(word), true);
  snprintf(title, sizeof(title), "Fix \"%s\"", word);
  KeyboardConfig k = {.initial_text = word, .title = title, .placeholder = "Type it", .send_label = "ok",
                      .max_length = 120, .no_auto_shift = true, .on_submit = sd_kb_submit};
  if (!keyboard_window_push(&k)) vibes_double_pulse();
}

static void sd_fx_use(int row) {
  if (s_sd_spk) {                      /* SELECT while saying it: that was the word */
    if (s_sd_listen) sd_stop();
    if (s_fx_layer) layer_mark_dirty(s_fx_layer);
    return;
  }
  if (row < SD_ALTS) {
    if (!s_fx_alt[row][0]) return;     /* still on its way */
    sd_word_req("word", s_fx_alt[row], "a");
  } else if (row == SD_FX_SAY) {
    sd_respeak();
    return;
  } else if (row == SD_FX_TYPE) {
    sd_type();
    return;
  } else {
    sd_word_req("word", NULL, "a");
  }
  vibes_short_pulse();
  sd_fx_close();
}

static void sd_fx_step(int dir) {
  sd_btn();
  if (s_sd_spk) return;
  s_fx_row = (s_fx_row + dir + SD_FX_ROWS) % SD_FX_ROWS;
  layer_mark_dirty(s_fx_layer);
}
static void sd_fx_up(ClickRecognizerRef r, void *ctx) { sd_fx_step(-1); }
static void sd_fx_down(ClickRecognizerRef r, void *ctx) { sd_fx_step(1); }
static void sd_fx_select(ClickRecognizerRef r, void *ctx) { sd_btn(); sd_fx_use(s_fx_row); }

/* Out of saying it: the mic goes off and nothing changes. */
static void sd_spk_cancel(void) {
  if (!s_sd_spk) return;
  s_sd_spk = false;
  if (mic_stream_to_phone_is_active()) {
    s_sd_mic_stopping = true;
    mic_stream_to_phone_stop();
  }
  s_sd_listen = s_sd_finishing = false;
  if (s_sd_finish_timer) { app_timer_cancel(s_sd_finish_timer); s_sd_finish_timer = NULL; }
  sd_req("cancel", NULL, NULL);
  sd_refresh();
}

static void sd_fx_back(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  if (s_sd_spk) { sd_spk_cancel(); layer_mark_dirty(s_fx_layer); return; }
  sd_fx_close();
}

static void sd_fx_clicks(void *ctx) {
  window_single_repeating_click_subscribe(BUTTON_ID_UP, 200, sd_fx_up);
  window_single_repeating_click_subscribe(BUTTON_ID_DOWN, 200, sd_fx_down);
  window_single_click_subscribe(BUTTON_ID_SELECT, sd_fx_select);
  window_single_click_subscribe(BUTTON_ID_BACK, sd_fx_back);
}

static void sd_fx_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_fx_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_fx_layer, sd_fx_draw);
  layer_add_child(root, s_fx_layer);
}

static void sd_fx_unload(Window *w) {
  sd_spk_cancel();
  layer_destroy(s_fx_layer);
  s_fx_layer = NULL;
  window_destroy(s_fx_win);
  s_fx_win = NULL;
}

static void sd_fx_open(void) {
  if (s_fx_win || s_ed_sel < 0 || s_ed_sel >= s_ed_n) return;
  memset(s_fx_alt, 0, sizeof(s_fx_alt));
  s_fx_settled = false;
  s_fx_row = 0;
  sd_word_req("alts", NULL, NULL);
  s_fx_win = window_create();
  window_set_background_color(s_fx_win, GColorWhite);
  window_set_click_config_provider(s_fx_win, sd_fx_clicks);
  window_set_window_handlers(s_fx_win, (WindowHandlers){.load = sd_fx_load, .unload = sd_fx_unload,
                                                        .appear = sd_touch_on, .disappear = sd_touch_off});
  window_stack_push(s_fx_win, true);
}

/* ---- buttons and touch ---------------------------------------------------- */

static void sd_btn(void) {             /* first line of every button handler */
  s_sd_btn_ms = sd_now_ms();
  sd_light_touched();
}

static void sd_click_select(ClickRecognizerRef r, void *ctx) { sd_btn(); sd_talk(); }

static void sd_hold_select(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  if (sd_editing() && !s_sd_on_send) sd_delete(s_sd_sel);
}

static void sd_hold_down(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  if (s_sd_listen) { sd_delete(sd_finished_rows() - 1); return; }
  if (sd_editing()) sd_ed_open(s_sd_on_send ? sd_finished_rows() - 1 : s_sd_sel, 0);
}

static void sd_hold_up(ClickRecognizerRef r, void *ctx) { sd_btn(); vibes_short_pulse(); sd_type_open(); }   /* the keyboard, without the glass */

static void sd_click_up(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  if (s_sd_undo_show) { sd_undo(); return; }
  if (s_sd.strip_open) { s_sd.strip_open(); return; }    /* the app's strip, always */
  if (s_sd_listen || s_sd_finishing) return;
  if ((s_sd_total == 0 || s_sd_cycled) && s_sd.up_empty) { s_sd.up_empty(); return; }
  if (s_sd_total == 0) return;
  s_sd_user = true;
  if (s_sd_on_send) {
    s_sd_on_send = false;
    s_sd_sel = sd_finished_rows() - 1;
  } else if (s_sd_sel > 0) {
    s_sd_sel--;
    if (s_sd_sel == 0 && s_sd_first > 0) sd_win_around(0);   /* older ones are on the phone */
  } else if (s_sd_first > 0) {
    sd_win_around(0);
  }
  sd_refresh();
}

static void sd_click_down(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  if (s_sd_listen || s_sd_finishing) { sd_send_now(); return; }
  if (s_sd_total == 0) { if (sd_has_content()) sd_send_now(); return; }
  if (s_sd_on_send) { sd_send_now(); return; }
  int last = sd_finished_rows() - 1;
  s_sd_user = true;
  if (s_sd_sel < last) {
    s_sd_sel++;
  } else if (s_sd_first + s_sd_n < s_sd_total) {
    sd_win_around(last);               /* newer ones are on the phone */
  } else {
    s_sd_on_send = true;
  }
  sd_refresh();
}

static void sd_back_disarm(void *ctx) {
  s_sd_back_timer = NULL;
  s_sd_back_armed = false;
  sd_refresh();
}

static void sd_click_back(ClickRecognizerRef r, void *ctx) {
  sd_btn();
  if (!s_sd.keep_on_back && (s_sd_total > 0 || sd_partial()[0]) && !s_sd_back_armed) {
    s_sd_back_armed = true;
    if (s_sd_back_timer) app_timer_cancel(s_sd_back_timer);
    s_sd_back_timer = app_timer_register(2500, sd_back_disarm, NULL);
    vibes_short_pulse();
    sd_refresh();
    return;
  }
  sd_close(false);
}

static void sd_click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_SELECT, sd_click_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 0, sd_hold_select, NULL);
  window_single_click_subscribe(BUTTON_ID_DOWN, sd_click_down);
  window_long_click_subscribe(BUTTON_ID_DOWN, 0, sd_hold_down, NULL);
  window_single_click_subscribe(BUTTON_ID_UP, sd_click_up);
  window_long_click_subscribe(BUTTON_ID_UP, 0, sd_hold_up, NULL);
  window_single_click_subscribe(BUTTON_ID_BACK, sd_click_back);
}

static int sd_top_h(void) { return s_sd.strip_h > 0 ? s_sd.strip_h : SD_TITLE_H; }

/* A finger tap at window y: the strip, a sentence, the Send row or bar, or talk. */
static void sd_tap_at(int x, int y) {
  if (!s_sd_win) return;
  if (sd_tap_only_wakes()) {           /* it was dark: this tap only turned the light on */
    APP_LOG(APP_LOG_LEVEL_INFO, "sd: tap woke the light, ignored");
    return;
  }
  sd_light_touched();
  if (y < sd_top_h()) { if (s_sd.strip_open) s_sd.strip_open(); return; }
  y -= sd_top_h();
  int view = sd_view_h();
  if (y >= view) {                     /* the bottom bar: Type at the right, Send for the rest */
    int type_x = layer_get_frame(s_sd_type).origin.x;
    if (x >= type_x) sd_type_open();
    else if (x < type_x - SD_TYPE_GAP && sd_has_content()) sd_send_now();
    return;
  }
  if (s_sd_undo_show && y >= view - SD_UNDO_H) { sd_undo(); return; }
  int hit = sd_hit(y);
  if (hit == -2) { sd_send_now(); return; }
  if (hit >= 0 && hit < sd_finished_rows()) {
    if (sd_editing() && s_sd_user && !s_sd_on_send && hit == s_sd_sel) {   /* tapped again: its words */
      int word = 0;
      s_ed_words = malloc(sizeof(SdWord) * SD_WORDS);
      if (s_ed_words) {                /* the word nearest the finger, as the editor lays it out */
        int n = sd_ed_layout(s_sd_rows[hit].text, layer_get_bounds(s_sd_layer).size.w - 12);
        int ty = y + s_sd_scroll - s_sd_rows[hit].y;
        for (int i = 0; i < n; i++) {
          if (s_ed_words[i].y <= ty && s_ed_words[i].x + 5 <= x) word = i;
        }
        free(s_ed_words);
        s_ed_words = NULL;
      }
      sd_ed_open(hit, word);
      return;
    }
    s_sd_sel = hit;
    s_sd_user = true;
    s_sd_on_send = false;
    sd_refresh();
    return;
  }
  sd_talk();                           /* empty space = talk or stop */
}

SD_API void sd_tap(int y) { sd_tap_at(0, y); }

SD_API void sd_swipe_left(int y) {     /* swipe a sentence away */
  if (!s_sd_win || sd_tap_only_wakes()) return;
  sd_light_touched();
  int hit = sd_hit(y - sd_top_h());
  if (hit >= 0) sd_delete(hit);
}

/* The module's own windows: which one is on top decides what a gesture means. */
static void sd_touch(const TouchEvent *e, void *ctx) {
  if (e->type == TouchEvent_Touchdown) {
    s_sd_down = GPoint(e->x, e->y);
    s_sd_is_down = true;
    return;
  }
  if (e->type != TouchEvent_Liftoff || !s_sd_is_down) return;
  s_sd_is_down = false;
  int dx = e->x - s_sd_down.x, dy = e->y - s_sd_down.y;
  int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
  bool tap = adx < 15 && ady < 15;
  Window *top = window_stack_get_top_window();
  if (top == s_sd_win) {
    if (tap) sd_tap_at(s_sd_down.x, s_sd_down.y);
    else if (dx > 50 && adx > ady) sd_click_back(NULL, NULL);
    else if (dx < -50 && adx > ady) sd_swipe_left(s_sd_down.y);
    return;
  }
  if (sd_tap_only_wakes()) return;
  sd_light_touched();
  if (dx > 50 && adx > ady) {
    if (top == s_fx_win) sd_fx_back(NULL, NULL);
    else if (top == s_ed_win) window_stack_remove(s_ed_win, true);
    return;
  }
  if (!tap) {
    if (top == s_ed_win && ady > 30 && s_ed_n) {   /* drag a long sentence */
      int max = s_ed_words[s_ed_n - 1].y;
      s_ed_scroll -= dy;
      if (s_ed_scroll > max) s_ed_scroll = max;
      if (s_ed_scroll < 0) s_ed_scroll = 0;
      layer_mark_dirty(s_ed_layer);
    }
    return;
  }
  int x = s_sd_down.x, y = s_sd_down.y;
  if (top == s_ed_win) {
    if (y < SD_TITLE_H || y >= layer_get_bounds(s_ed_layer).size.h - SD_HINT_H) return;
    int hit = -1;
    for (int i = 0; i < s_ed_n; i++) {
      int wy = SD_TITLE_H + 4 + s_ed_words[i].y - s_ed_scroll;
      if (y >= wy && y < wy + SD_ED_LINE && x >= 8 + s_ed_words[i].x - 4 && x < 8 + s_ed_words[i].x + s_ed_words[i].w + 4) hit = i;
    }
    if (hit < 0) return;
    if (hit == s_ed_sel) { sd_fx_open(); return; }   /* tapped again: fix it */
    s_ed_sel = hit;
    layer_mark_dirty(s_ed_layer);
  } else if (top == s_fx_win) {
    for (int i = 0; i < SD_FX_ROWS; i++) {
      if (y >= sd_fx_y(i) && y < sd_fx_y(i) + sd_fx_h(i)) {
        s_fx_row = s_sd_spk ? s_fx_row : i;
        layer_mark_dirty(s_fx_layer);
        sd_fx_use(i);
        return;
      }
    }
  }
}

static void sd_touch_on(Window *w) {
  s_sd_is_down = false;
  window_set_touch_bridge_disabled(w, true);   /* a tap here is ours, not a button press too */
  touch_service_subscribe(sd_touch, NULL);
}

static void sd_touch_off(Window *w) {
  touch_service_unsubscribe();
  if (sd_touch_back) sd_touch_back();
}

/* ---- the window ---------------------------------------------------------- */

/* The watch lays its own "Listening" bar (26 px) over the bottom of the screen while the mic runs. It used to hide our
 * keys exactly. They sit on top of it now, and come back down when it leaves. */
static void sd_place(AnimationProgress p, void *ctx) {
  if (!s_sd_win || !s_sd_type) return;
  Layer *root = window_get_root_layer(s_sd_win);
  GRect b = layer_get_bounds(root); int h = layer_get_unobstructed_bounds(root).size.h, top = sd_top_h();
  layer_set_frame(s_sd_layer, GRect(0, top, b.size.w, h - SD_BAR_H - top));
  layer_set_frame(text_layer_get_layer(s_sd_hint), GRect(0, h - SD_BAR_H, b.size.w - SD_TYPE_W, SD_BAR_H));
  layer_set_frame(s_sd_type, GRect(b.size.w - SD_TYPE_W, h - SD_BAR_H, SD_TYPE_W, SD_BAR_H));
}
static void sd_placed(void *ctx) { sd_place(0, ctx); sd_refresh(); }

static void sd_window_load(Window *w) {
  Layer *root = window_get_root_layer(w);
  GRect b = layer_get_bounds(root);
  window_set_background_color(w, GColorWhite);
  int top = sd_top_h();
  s_sd_top = layer_create(GRect(0, 0, b.size.w, top));
  layer_set_update_proc(s_sd_top, s_sd.strip_draw ? s_sd.strip_draw : sd_title_draw);
  layer_add_child(root, s_sd_top);
  s_sd_layer = layer_create(GRect(0, top, b.size.w, b.size.h - SD_BAR_H - top));
  layer_set_update_proc(s_sd_layer, sd_draw);
  layer_add_child(root, s_sd_layer);
  s_sd_hint = text_layer_create(GRect(0, b.size.h - SD_BAR_H, b.size.w - SD_TYPE_W, SD_BAR_H));
  text_layer_set_font(s_sd_hint, fonts_get_system_font(FONT_KEY_GOTHIC_18_BOLD));
  text_layer_set_text_color(s_sd_hint, GColorWhite);
  text_layer_set_text_alignment(s_sd_hint, GTextAlignmentCenter);
  layer_add_child(root, text_layer_get_layer(s_sd_hint));
  s_sd_type = layer_create(GRect(b.size.w - SD_TYPE_W, b.size.h - SD_BAR_H, SD_TYPE_W, SD_BAR_H));
  layer_set_update_proc(s_sd_type, sd_type_draw);
  layer_add_child(root, s_sd_type);
  unobstructed_area_service_subscribe((UnobstructedAreaHandlers){ .change = sd_place, .did_change = sd_placed }, NULL);
  sd_refresh();
}

static void sd_window_unload(Window *w) {
  unobstructed_area_service_unsubscribe();
  /* Leaving ends a listen; what was already said still lands in the transcript. */
  if (mic_stream_to_phone_is_active()) {
    s_sd_mic_stopping = true;
    mic_stream_to_phone_stop();
  }
  if (s_sd_listen) {
    s_sd_listen = false;
    sd_req("stop", NULL, NULL);
  }
  s_sd_finishing = s_sd_deliver = s_sd_back_armed = false;
  s_sd_resume_at = 0;
  backlight_service_unsubscribe();
  sd_light_release();                  /* never leave the light forced on */
  if (s_sd_finish_timer) { app_timer_cancel(s_sd_finish_timer); s_sd_finish_timer = NULL; }
  if (s_sd_full_timer) { app_timer_cancel(s_sd_full_timer); s_sd_full_timer = NULL; }
  if (s_sd_undo_timer) { app_timer_cancel(s_sd_undo_timer); s_sd_undo_timer = NULL; }
  if (s_sd_back_timer) { app_timer_cancel(s_sd_back_timer); s_sd_back_timer = NULL; }
  text_layer_destroy(s_sd_hint);
  layer_destroy(s_sd_type);
  s_sd_type = NULL;
  layer_destroy(s_sd_layer);
  layer_destroy(s_sd_top);
  s_sd_hint = NULL;
  s_sd_layer = s_sd_top = NULL;
  free(s_sd_rows);
  free(s_sd_buf);
  free(s_sd_text);
  s_sd_rows = NULL;
  s_sd_buf = s_sd_text = NULL;
  s_sd_n = s_sd_total = 0;
  window_destroy(s_sd_win);
  s_sd_win = NULL;
  /* Popped some other way (swipe, the system) by an app that discards on BACK:
   * that is a cancel. */
  if (s_sd.done && !s_sd.keep_on_back) {
    SdDoneCallback cb = s_sd.done;
    s_sd.done = NULL;
    sd_req("cancel", NULL, NULL);
    cb(NULL, s_sd.ctx);
  }
  if (s_sd.closed) s_sd.closed();
}

static void sd_close(bool delivered) {
  if (!delivered && !s_sd.keep_on_back && s_sd.done) {
    SdDoneCallback cb = s_sd.done;
    s_sd.done = NULL;
    sd_req("cancel", NULL, NULL);
    sd_req("new", NULL, s_sd.key);    /* discarded: the phone forgets it too */
    if (s_sd_win) window_stack_remove(s_sd_win, true);
    cb(NULL, s_sd.ctx);
    return;
  }
  if (s_sd_win) window_stack_remove(s_sd_win, true);
}

/* Open the dictation screen. Returns false if it was already open or out of memory. */
SD_API bool sd_open_ex(const SdOptions *o) {
  if (s_sd_win) return false;
  s_sd_rows = malloc(sizeof(SdRow) * SD_ROWS);
  s_sd_buf = malloc(SD_BUF);
  s_sd_text = malloc(SD_TEXT_LEN);
  if (!s_sd_rows || !s_sd_buf || !s_sd_text) {
    free(s_sd_rows); free(s_sd_buf); free(s_sd_text);
    s_sd_rows = NULL; s_sd_buf = s_sd_text = NULL;
    if (o->done && !o->keep_on_back) o->done(NULL, o->ctx);
    return false;
  }
  s_sd = *o;
  s_sd_text[0] = '\0';
  s_sd_n = s_sd_total = s_sd_first = 0;
  s_sd_sel = -1;
  s_sd_scroll = 0;
  s_sd_on_send = s_sd_user = s_sd_undo_show = s_sd_cycled = s_sd_back_armed = false;
  s_sd_deliver = s_sd_finishing = false;
  s_sd_resume_at = 0;
  s_sd_lit_ms = s_sd_btn_ms = -100000;
  s_sd_win = window_create();
  backlight_service_subscribe(sd_backlight_event);
  window_set_click_config_provider(s_sd_win, sd_click_config);
  window_set_window_handlers(s_sd_win, (WindowHandlers){
                                           .load = sd_window_load,
                                           .unload = sd_window_unload,
                                           .appear = sd_touch_on,
                                           .disappear = sd_touch_off,
                                       });
  window_stack_push(s_sd_win, true);
  /* A kept draft waits for SELECT, so nothing is appended before it is read. */
  if (o->seed && o->seed[0]) {
    sd_req("open", o->key ? o->key : "", o->seed);
  } else if (o->seed) {
    sd_req("open", o->key ? o->key : "", NULL);
  } else {
    sd_req("new", o->key ? o->key : "", NULL);
    if (!o->no_listen) sd_talk();
  }
  return true;
}

/* Forget the draft with this key, on the phone too (it was sent some other way). */
SD_API void sd_forget(const char *key) { sd_req("new", key ? key : "", NULL); }

/* The simple form: start listening at once, DONE delivers, BACK x2 discards. */
SD_API void sd_open(const char *title, SdDoneCallback cb, void *ctx) {
  SdOptions o = {.title = title, .verb = "DONE", .done = cb, .ctx = ctx};
  sd_open_ex(&o);
}

/* Free the stock session at app exit (optional). */
SD_API void sd_deinit(void) {
  if (s_sd_stock) dictation_session_destroy(s_sd_stock);
  s_sd_stock = NULL;
}
