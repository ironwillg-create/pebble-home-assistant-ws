#include "simply_dash.h"
#include "simply_msg.h"
#include "simply_stage.h"
#include "simply_window.h"
#include "simply.h"
#include "dash_art.h"
#include <pebble.h>

// The dashboard, drawn on the watch. The phone sends one packet describing a room, then one small packet per
// tile that changes; the watch does the layout, the room slide and the lamp animation, because at 90 ms a
// frame they cannot come over Bluetooth.

#define MAX_TILES 6
#define HEADER_H 30
#define GAP 4
#define FRAME_MS 90

enum { OpScreen = 1, OpTile, OpSelect, OpNote };
enum { KindControl = 0, KindLight, KindReading, KindAction };
enum { StOff = 0, StOn, StOffline, StAlert, StArmed, StPendOn, StPendOff, StFailed, StNoReply };

typedef struct { uint8_t kind, icon, state, was; int8_t anim, frame; uint8_t flood; char label[16], value[14]; } Tile;
typedef struct __attribute__((__packed__)) { Packet packet; uint16_t length; uint8_t data[]; } DashPacket;
typedef struct { ResHandle res; uint32_t *off; GBitmap *bmp; uint8_t *rle; uint16_t w, n; int16_t shown; } Reel;

static struct {
  Layer *layer; Window *window; GBitmap *icons; uint8_t icon_w;
  Tile t[MAX_TILES]; uint8_t n, cols, rows, sel, room, rooms, page, pages;
  char prev[14], cur[18], next[14], note[36]; uint8_t note_bad;
  int16_t slide; int8_t dir; AppTimer *timer, *note_timer; uint8_t tick;
  Reel tile;
} D;

static const uint8_t A_FROM[] = { F_PEND_ON, F_PEND_OFF, F_ON, F_OFF, F_FAIL_OFF, F_FAIL_ON };
static const uint8_t A_LEN[]  = { N_PEND_ON, N_PEND_OFF, N_ON, N_OFF, N_FAIL_OFF, N_FAIL_ON };
enum { APendOn = 0, APendOff, AOn, AOff, AFailOff, AFailOn };
static const uint8_t COLOURS[16] = { 0x00, 0b11000000, 0b11101010, 0b11111000, 0b11111101, 0b11111000, 0b11111110, 0b11010101,
  0b11110000, 0b11100100, 0b11111111, 0b11101010, 0, 0, 0, 0 };

static void reel_open(Reel *r, uint32_t id) {
  if (r->bmp) { return; }
  uint16_t head[3];
  r->res = resource_get_handle(id);
  resource_load_byte_range(r->res, 0, (uint8_t *)head, 6);
  r->w = head[0]; r->n = head[2]; r->shown = -1;
  r->off = malloc(4 * (r->n + 1));
  if (!r->off) { return; }
  resource_load_byte_range(r->res, 6, (uint8_t *)r->off, 4 * (r->n + 1));
  uint32_t most = 0;
  for (int i = 0; i < r->n; i++) { uint32_t s = r->off[i + 1] - r->off[i]; if (s > most) { most = s; } }
  r->rle = malloc(most);
  GColor *pal = malloc(16);
  if (r->rle && pal) {
    memcpy(pal, COLOURS, 16);
    r->bmp = gbitmap_create_blank_with_palette(GSize(r->w, r->w), GBitmapFormat4BitPalette, pal, true);
  } else { free(pal); }
}
static void reel_close(Reel *r) {
  if (r->bmp) { gbitmap_destroy(r->bmp); }
  free(r->off); free(r->rle);
  memset(r, 0, sizeof(*r));
}
static void reel_draw(Reel *r, GContext *ctx, int f, GPoint at) {
  if (!r->bmp || f >= r->n) { return; }
  if (r->shown != f) {
    uint32_t len = r->off[f + 1] - r->off[f];
    resource_load_byte_range(r->res, r->off[f], r->rle, len);
    uint8_t *px = gbitmap_get_data(r->bmp); int stride = gbitmap_get_bytes_per_row(r->bmp), x = 0, y = 0;
    for (uint32_t i = 0; i < len; i++) {
      uint8_t c = r->rle[i] & 15;
      for (int k = (r->rle[i] >> 4) + 1; k; k--) {
        uint8_t *b = &px[y * stride + (x >> 1)];
        *b = (x & 1) ? ((*b & 0xF0) | c) : ((*b & 0x0F) | (c << 4));
        if (++x == r->w) { x = 0; y++; }
      }
    }
    r->shown = f;
  }
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, r->bmp, GRect(at.x, at.y, r->w, r->w));
}

static void icon_draw(GContext *ctx, int i, GPoint at, GColor c) {
  if (!D.icons) { return; }
  GColor *pal = gbitmap_get_palette(D.icons);
  pal[0].argb = 0; pal[1].argb = (c.argb & 0x3F) | 0x40; pal[2].argb = (c.argb & 0x3F) | 0x80; pal[3] = c;
  GBitmap *b = gbitmap_create_as_sub_bitmap(D.icons, GRect(0, i * D.icon_w, D.icon_w, D.icon_w));
  if (!b) { return; }
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  graphics_draw_bitmap_in_rect(ctx, b, GRect(at.x, at.y, D.icon_w, D.icon_w));
  gbitmap_destroy(b);
}

static void text(GContext *ctx, const char *s, const char *font, GRect r, GTextAlignment a, GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, s, fonts_get_system_font(font), r, GTextOverflowModeTrailingEllipsis, a, NULL);
}

static GRect tile_rect(int i) {
  GRect b = layer_get_bounds(D.layer);
  int w = (b.size.w - GAP * (D.cols + 1)) / D.cols, h = (b.size.h - HEADER_H - GAP * (D.rows + 1)) / D.rows;
  return GRect(GAP + (i % D.cols) * (w + GAP) + D.slide, HEADER_H + GAP + (i / D.cols) * (h + GAP), w, h);
}

static void draw_tile(GContext *ctx, int i) {
  Tile *t = &D.t[i];
  GRect r = tile_rect(i);
  if (r.origin.x > 200 || r.origin.x + r.size.w < 0) { return; }
  bool lit = t->kind == KindLight && (t->state == StOn || t->state == StPendOff || ((t->state == StFailed || t->state == StNoReply) && t->was));
  if (t->anim == AOn && t->frame < 4) { lit = false; }   // stays dark until the lamp itself lights
  GColor bg = GColorDarkGray, fg = GColorWhite;
  if (t->kind == KindAction) { bg = GColorDarkGreen; }
  if (t->kind == KindReading) { bg = GColorBlack; }
  if (t->state == StOn && t->kind == KindControl) { bg = GColorJaegerGreen; }
  if (lit) { bg = GColorIcterine; fg = GColorBlack; }
  if (t->state == StAlert) { bg = GColorDarkCandyAppleRed; fg = GColorWhite; }
  if (t->state == StArmed) { bg = GColorChromeYellow; fg = GColorBlack; }
  if (t->state == StOffline) { bg = GColorBlack; fg = GColorLightGray; }

  graphics_context_set_fill_color(ctx, (t->flood && t->flood < 5) ? GColorDarkGray : bg);
  graphics_fill_rect(ctx, r, 6, GCornersAll);
  if (t->flood && t->flood < 5) {               // light spreads out of the lamp until it fills the tile
    int k = t->flood; GRect l = GRect(r.origin.x + 12, r.origin.y + 8, 22, 22);
    GRect g = GRect(l.origin.x + (r.origin.x - l.origin.x) * k / 5, l.origin.y + (r.origin.y - l.origin.y) * k / 5,
                    l.size.w + (r.size.w - l.size.w) * k / 5, l.size.h + (r.size.h - l.size.h) * k / 5);
    graphics_context_set_fill_color(ctx, bg); graphics_fill_rect(ctx, g, 8, GCornersAll);
    if (k < 4) { fg = GColorWhite; }
  }
  if (t->state == StOffline || t->kind == KindReading) {
    graphics_context_set_stroke_color(ctx, GColorDarkGray); graphics_context_set_stroke_width(ctx, 1);
    if (t->state != StAlert) { graphics_draw_round_rect(ctx, r, 6); }
  }
  if (t->state == StFailed || t->state == StNoReply) {
    graphics_context_set_fill_color(ctx, t->state == StFailed ? GColorRed : GColorOrange);
    graphics_fill_rect(ctx, GRect(r.origin.x, r.origin.y + r.size.h - 24, r.size.w, 24), 6, GCornersBottom);
  }
  if (t->kind == KindLight && t->state != StOffline) {
    int f = lit || t->anim == AOn ? F_ON0 : F_OFF0;
    if (t->anim >= 0) { f = A_FROM[t->anim] + t->frame; }
    reel_draw(&D.tile, ctx, f, GPoint(r.origin.x + 1, r.origin.y + 1));
  } else {
    icon_draw(ctx, t->icon, GPoint(r.origin.x + 6, r.origin.y + 6), t->state == StOffline ? GColorDarkGray : fg);
  }
  const char *v = t->value;
  if (t->state == StPendOn || t->state == StPendOff) {   // asked, no answer yet
    v = "";
    for (int k = 0; k < 3; k++) {
      graphics_context_set_fill_color(ctx, k == (D.tick / 2) % 3 ? fg : lit ? GColorLightGray : GColorBlack);
      graphics_fill_circle(ctx, GPoint(r.origin.x + r.size.w - 34 + k * 11, r.origin.y + 18), 4);
    }
  }
  bool big = t->kind == KindReading && strlen(v) < 6;
  text(ctx, v, big ? FONT_KEY_GOTHIC_24_BOLD : strlen(v) > 6 ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_18_BOLD,
       GRect(r.origin.x + 36, r.origin.y + (big ? 2 : strlen(v) > 6 ? 10 : 7), r.size.w - 41, 28), GTextAlignmentRight, fg);
  GColor lc = (t->state == StFailed || t->state == StNoReply) ? (t->state == StFailed ? GColorWhite : GColorBlack) : fg;
  text(ctx, t->state == StFailed ? "Failed" : t->state == StNoReply ? "No reply" : t->label, FONT_KEY_GOTHIC_18_BOLD,
       GRect(r.origin.x + 7, r.origin.y + r.size.h - 25, r.size.w - 10, 24), GTextAlignmentLeft, lc);
  if (i == D.sel) {
    graphics_context_set_stroke_color(ctx, GColorBlack); graphics_context_set_stroke_width(ctx, 2);
    graphics_draw_round_rect(ctx, grect_inset(r, GEdgeInsets(2)), 5);
    graphics_context_set_stroke_color(ctx, GColorWhite); graphics_context_set_stroke_width(ctx, 3);
    graphics_draw_round_rect(ctx, grect_inset(r, GEdgeInsets(-1)), 7);
  }
}

static void draw_header(GContext *ctx, GRect b) {
  graphics_context_set_fill_color(ctx, D.note[0] && D.note_bad ? GColorDarkCandyAppleRed : GColorDarkGreen);
  graphics_fill_rect(ctx, GRect(0, 0, b.size.w, HEADER_H - 4), 0, GCornerNone);
  if (D.note[0]) {
    text(ctx, D.note, strlen(D.note) > 22 ? FONT_KEY_GOTHIC_14_BOLD : FONT_KEY_GOTHIC_18_BOLD, GRect(4, strlen(D.note) > 22 ? 4 : 1, b.size.w - 8, 22), GTextAlignmentCenter, GColorWhite);
  } else {
    int s = D.slide / 3;
    text(ctx, D.prev, FONT_KEY_GOTHIC_14, GRect(5 + s, 5, 62, 18), GTextAlignmentLeft, GColorInchworm);
    text(ctx, D.next, FONT_KEY_GOTHIC_14, GRect(b.size.w - 67 + s, 5, 62, 18), GTextAlignmentRight, GColorInchworm);
    text(ctx, D.cur, FONT_KEY_GOTHIC_24_BOLD, GRect(40 + s, -4, b.size.w - 80, 28), GTextAlignmentCenter, GColorWhite);
  }
  if (D.rooms) {                                 // where this room sits in the row of rooms
    graphics_context_set_fill_color(ctx, GColorDarkGray);
    graphics_fill_rect(ctx, GRect(0, HEADER_H - 4, b.size.w, 4), 0, GCornerNone);
    int x0 = b.size.w * D.room / D.rooms, x1 = b.size.w * (D.room + 1) / D.rooms;
    graphics_context_set_fill_color(ctx, GColorInchworm);
    graphics_fill_rect(ctx, GRect(x0, HEADER_H - 4, x1 - x0, 4), 0, GCornerNone);
  }
}

static void draw(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  graphics_context_set_fill_color(ctx, GColorBlack);
  graphics_fill_rect(ctx, b, 0, GCornerNone);
  for (int i = 0; i < D.n; i++) { draw_tile(ctx, i); }
  if (D.pages > 1) {
    int h = 12, y = (b.size.h + HEADER_H - D.pages * (h + 3)) / 2;
    for (int p = 0; p < D.pages; p++) {
      graphics_context_set_fill_color(ctx, p == D.page ? GColorWhite : GColorDarkGray);
      graphics_fill_rect(ctx, GRect(b.size.w - 3, y + p * (h + 3), 3, h), 0, GCornerNone);
    }
  }
  draw_header(ctx, b);
}

static void step(void *ctx);
#ifdef DASH_DEMO
static bool s_frozen;
#else
#define s_frozen false
#endif
#ifdef DASH_DEMO
#define NOTE_MS 90000
#else
#define NOTE_MS 4000
#endif
static void kick(void) { if (!D.timer && !s_frozen) { D.timer = app_timer_register(D.slide ? 30 : FRAME_MS, step, NULL); } }
static void step(void *ctx) {
  D.timer = NULL;
  if (!D.layer) { return; }
  bool more = false;
  if (D.slide) { D.slide = D.slide * 5 / 10; more = true; if (abs(D.slide) < 4) { D.slide = 0; } }
  else {
    D.tick++;
    for (int i = 0; i < D.n; i++) {
      Tile *t = &D.t[i];
      if (t->flood) { t->flood++; if (t->flood > 5) { t->flood = 0; } more = true; }
      if (t->anim < 0) { if (t->state == StPendOn || t->state == StPendOff) { more = true; } continue; }
      more = true;
      if (++t->frame == 4 && t->anim == AOn) { t->flood = 1; }
      if (t->frame >= A_LEN[t->anim]) {
        if (t->anim <= APendOff) { t->frame = 1; }
        else if (t->anim >= AFailOff) { t->frame = A_LEN[t->anim] - 1; }
        else { t->anim = -1; }
      }
    }
  }
  layer_mark_dirty(D.layer);
  if (more) { kick(); }
}

static void show_layer(Simply *simply) {
  Window *w = simply->stage->window.window;
  if (D.layer && D.window != w) { simply_dash_unload(); }
  if (!D.layer) {
    D.window = w;
    D.layer = layer_create(layer_get_bounds(window_get_root_layer(w)));
    layer_set_update_proc(D.layer, draw);
    layer_add_child(window_get_root_layer(w), D.layer);
    reel_open(&D.tile, RESOURCE_ID_DASH_LAMP_TILE);
    if (D.tile.bmp) { GColor *q = gbitmap_get_palette(D.tile.bmp); q[4] = GColorWhite; q[6] = GColorPastelYellow; }  // a yellow shade would vanish on a yellow tile
    uint16_t head[3]; ResHandle h = resource_get_handle(RESOURCE_ID_DASH_ICONS);
    resource_load_byte_range(h, 0, (uint8_t *)head, 6);
    GColor *pal = malloc(4); D.icon_w = head[0];
    D.icons = gbitmap_create_blank_with_palette(GSize(head[0], head[1] * head[2]), GBitmapFormat2BitPalette, pal, true);
    if (D.icons) { resource_load_byte_range(h, 6, gbitmap_get_data(D.icons), gbitmap_get_bytes_per_row(D.icons) * head[1] * head[2]); }
  }
  layer_set_hidden(D.layer, false);
}
void simply_dash_hide(void) { if (D.layer) { layer_set_hidden(D.layer, true); } }
void simply_dash_unload(void) {
  if (!D.layer) { return; }
  if (D.timer) { app_timer_cancel(D.timer); }
  if (D.note_timer) { app_timer_cancel(D.note_timer); }
  layer_destroy(D.layer); reel_close(&D.tile);
  if (D.icons) { gbitmap_destroy(D.icons); }
  memset(&D, 0, sizeof(D));
}

static const uint8_t *str(const uint8_t *p, char *out, size_t n) {
  size_t l = strlen((const char *)p); strncpy(out, (const char *)p, n - 1); out[n - 1] = 0; return p + l + 1;
}
static const uint8_t *read_tile(const uint8_t *p, Tile *t) {
  t->kind = *p++; t->icon = *p++; t->state = *p++; p = str(p, t->label, sizeof(t->label)); return str(p, t->value, sizeof(t->value));
}
static void note_off(void *c) { D.note_timer = NULL; D.note[0] = 0; if (D.layer) { layer_mark_dirty(D.layer); } }

static int anim_for(uint8_t was, uint8_t now, uint8_t lit_before) {
  if (now == StPendOn) { return APendOn; }
  if (now == StPendOff) { return APendOff; }
  if (now == StFailed || now == StNoReply) { return lit_before ? AFailOn : AFailOff; }
  if (now == StOn && was != StOn) { return (was == StFailed || was == StNoReply) && lit_before ? -1 : AOn; }
  if (now == StOff && was != StOff) { return (was == StFailed || was == StNoReply) && !lit_before ? -1 : AOff; }
  return -1;
}
bool simply_dash_handle_packet(Simply *simply, Packet *data) {
  if (data->type == CommandStageClear) { simply_dash_hide(); return false; }
  if (data->type != CommandDash) { return false; }
  const uint8_t *p = ((DashPacket *)data)->data; uint8_t op = *p++;
#ifdef DASH_DEMO
  if (op == 9) { s_frozen = *p; if (s_frozen && D.timer) { app_timer_cancel(D.timer); D.timer = NULL; } else { kick(); } return true; }
  if (op == 10) { step(NULL); return true; }
#endif
  if (op == OpScreen) {
    show_layer(simply);
    D.dir = (int8_t)*p++; D.room = *p++; D.rooms = *p++; D.page = *p++; D.pages = *p++; D.cols = *p++; D.rows = *p++; D.sel = *p++; D.n = *p++;
    p = str(p, D.prev, sizeof(D.prev)); p = str(p, D.cur, sizeof(D.cur)); p = str(p, D.next, sizeof(D.next));
    if (D.n > MAX_TILES) { D.n = MAX_TILES; }
    for (int i = 0; i < D.n; i++) { memset(&D.t[i], 0, sizeof(Tile)); D.t[i].anim = -1; p = read_tile(p, &D.t[i]);
      Tile *t = &D.t[i];
      if (t->kind == KindLight && (t->state == StFailed || t->state == StNoReply)) { t->was = strcmp(t->value, "Off") != 0; t->anim = t->was ? AFailOn : AFailOff; t->frame = N_FAIL_ON - 1; }
      if (t->kind == KindLight && (t->state == StPendOn || t->state == StPendOff)) { t->anim = t->state == StPendOn ? APendOn : APendOff; }
    }
    if (D.timer) { app_timer_cancel(D.timer); D.timer = NULL; }
    D.slide = D.dir * 200; D.note[0] = 0;
    kick();
  }
  if (!D.layer) { return true; }
  if (op == OpTile) {
    uint8_t i = *p++;
    if (i < D.n) {
      Tile *t = &D.t[i]; uint8_t was = t->state, lit = (was == StOn || was == StPendOff || ((was == StFailed || was == StNoReply) && t->was));
      read_tile(p, t);
      if (t->kind == KindLight && t->state != was) {
        int a = anim_for(was, t->state, lit); t->was = lit;
        t->anim = a; t->frame = 0; kick();
      }
    }
  }
  if (op == OpSelect) { D.sel = *p; }
  if (op == OpNote) {
    D.note_bad = *p++; str(p, D.note, sizeof(D.note));
    if (D.note_timer) { app_timer_cancel(D.note_timer); }
    D.note_timer = app_timer_register(NOTE_MS, note_off, NULL);
  }
  layer_mark_dirty(D.layer);
  return true;
}
