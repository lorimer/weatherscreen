// Main screen: current weather (left), pressure and pain history (middle),
// pain buttons (right). Layout follows the approved mockup at 1024 x 600.
#include <Arduino.h>
#include <math.h>

#include "board.h"
#include "events.h"
#include "history.h"
#include "net.h"
#include "settings.h"
#include "ui.h"
#include "ui_common.h"
#include "weather.h"

namespace ui {
namespace {

lv_obj_t* scr = nullptr;

// weather pane
lv_obj_t *header, *lbl_date, *lbl_time, *img_now, *lbl_temp, *lbl_cond, *lbl_hi, *lbl_lo, *lbl_feels;
struct FcCol { lv_obj_t *day, *img, *hi, *lo, *word, *press, *parrow; } fc[3];
// history pane
lv_obj_t *lbl_press, *img_trend, *lbl_trend, *lbl_stale;
lv_obj_t *y_p_top, *y_p_bot;      // pressure chart's vertical scale
lv_obj_t *y_q_top, *y_q_bot;      // pain chart's vertical scale
lv_obj_t *chart_p, *chart_pain, *dot_p, *dot_pain;
lv_chart_series_t *ser_p, *ser_pain;
// pain pane
lv_obj_t* pain_btn[5];
lv_obj_t* pain_lbl[5];
lv_timer_t* pain_timer[5];

history::Snapshot snap;
uint32_t snap_version = 0;
int last_minute = -1;
uint32_t hold_start = 0;
bool hold_fired = false;

const lv_img_dsc_t* icon_for(int code, bool day, bool big) {
#define PICK(n) (big ? assets::ic_##n##_104 : assets::ic_##n##_50)
  switch (code) {
    case 0: return day ? PICK(clear_day) : PICK(clear_night);
    case 1: case 2: return day ? PICK(partly_day) : PICK(partly_night);
    case 3: return PICK(cloudy);
    case 45: case 48: return PICK(fog);
    case 51: case 53: case 55: case 56: case 57: return PICK(drizzle);
    case 61: case 63: case 65: case 66: case 67: case 80: case 81: case 82: return PICK(rain);
    case 71: case 73: case 75: case 77: case 85: case 86: return PICK(snow);
    case 95: case 96: case 99: return PICK(thunder);
    default: return PICK(cloudy);
  }
#undef PICK
}

String deg(float f) { return isnan(f) ? String("--") : String((int)lroundf(f)) + "\xC2\xB0"; }

struct tm local_tm(int64_t t, int32_t off) {
  time_t lt = (time_t)(t + off);
  struct tm v;
  gmtime_r(&lt, &v);
  return v;
}

const char* kDays[] = {"Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday"};
const char* kMonths[] = {"January", "February", "March", "April", "May", "June", "July",
                         "August", "September", "October", "November", "December"};
// The forecast cards are 119 px wide and "Wednesday" is 123 px at atk_b23, so they get
// the short form. The header keeps the full name -- it has the whole pane to itself.
const char* kDaysAbbr[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};

// ---------------------------------------------------------------- pain buttons
void pain_restore_cb(lv_timer_t* t) {
  int i = (int)(intptr_t)t->user_data;
  lv_obj_set_style_text_font(pain_lbl[i], assets::atk_b38, 0);
  lv_label_set_text_fmt(pain_lbl[i], "%d", i + 1);
  pain_timer[i] = nullptr;
}

void pain_pressed_cb(lv_event_t* e) {
  int i = (int)(intptr_t)lv_event_get_user_data(e);
  history::add_tap(i + 1);
  // Safe from the UI core: log() only copies into the ring, so the check mark below is
  // never waiting on the card (events.h).
  events::log(events::Kind::Tap, true, "pain %d", i + 1);
  // Feedback: a check mark for one second, then the number again.
  lv_obj_set_style_text_font(pain_lbl[i], &lv_font_montserrat_48, 0);
  lv_label_set_text(pain_lbl[i], LV_SYMBOL_OK);
  if (pain_timer[i]) lv_timer_reset(pain_timer[i]);
  else {
    pain_timer[i] = lv_timer_create(pain_restore_cb, 1000, (void*)(intptr_t)i);
    lv_timer_set_repeat_count(pain_timer[i], 1);
  }
}

// ---------------------------------------------------------------- maintenance hold
// Holding the date/time for 10 s opens settings. The user never needs this.
void header_cb(lv_event_t* e) {
  lv_event_code_t c = lv_event_get_code(e);
  if (c == LV_EVENT_PRESSED) {
    hold_start = millis();
    hold_fired = false;
  } else if (c == LV_EVENT_PRESSING) {
    if (!hold_fired && millis() - hold_start >= timing::MAINT_HOLD_MS) {
      hold_fired = true;
      show_maintenance();
    }
  }
}

// ---------------------------------------------------------------- layout widths
// Everything here is derived from history::SERIES_POINTS so the graphs stay at exactly
// one pixel per 30-minute sample and the panes cannot drift out of step with the window.
//
// CHART_W leaves the plot one column wider than the sample count on purpose. lv_chart
// sets `crowded_mode = point_cnt >= w` (note >=, not >) and that branch draws vertical
// bars instead of a line *and* never sends LV_EVENT_DRAW_PART_BEGIN, which the pain
// gradient depends on. One spare column keeps us on the right side of it.
constexpr lv_coord_t CHART_PAD = 6;                                     // lv_obj_set_style_pad_all
constexpr lv_coord_t CHART_W = history::SERIES_POINTS + 1 + 2 * CHART_PAD;
static_assert(history::SERIES_POINTS < CHART_W - 2 * CHART_PAD,
              "the chart would enter lv_chart crowded_mode: no line, and no gradient");

constexpr lv_coord_t HP_PAD_L = 17, HP_PAD_R = 16;
constexpr lv_coord_t HP_W = CHART_W + HP_PAD_L + HP_PAD_R;              // history pane
constexpr lv_coord_t PP_W = 95;                                         // pain buttons; never shrinks
constexpr lv_coord_t DIV_W = 2;
constexpr lv_coord_t WP_W = lcd::W - HP_W - 2 * DIV_W - PP_W;           // weather pane
constexpr lv_coord_t WP_PAD = 16;
constexpr lv_coord_t WP_CONTENT = WP_W - 2 * WP_PAD;                    // 382

// The current-conditions row is the widest thing in the weather pane, and the pane is
// what the 5-day window left over (D-011), so the fit is checked here rather than hoped
// for. Worst case measured from the TTF, not guessed: "105" plus the degree sign at
// atk_b131 with -6 letter spacing is 259 px. That is why the condition and the high/low
// are no longer on this row -- at 382 px they do not fit beside it (OPEN.md Q-008).
constexpr lv_coord_t NOW_ICON = 104, NOW_GAP = 14, NOW_TEMP_MAX = 259;
static_assert(WP_CONTENT >= NOW_ICON + NOW_GAP + NOW_TEMP_MAX,
              "the current-conditions row would overflow the weather pane");
// Widest line below it: "Feels like 105 deg / Wind 25 mph" at atk_r22, 299 px.
static_assert(WP_CONTENT >= 299, "the feels-like line would overflow the weather pane");
// The date gets a line of its own so it can be large: "Wednesday, September 30" at
// atk_b27 is 341 px. It does not fit at atk_b31 (392), and it never fitted beside the
// time (373 at atk_b22, which is what the user was looking at).
static_assert(WP_CONTENT >= 341, "the date would overflow the weather pane at atk_b27");

// Forecast cards: three equal columns of the pane's content width. Every string in a
// card is checked against this, because the pane width is derived from the history window
// and a change there silently narrows these.
constexpr lv_coord_t FC_GAP = 12;
constexpr lv_coord_t FC_CARD = (WP_CONTENT - 2 * FC_GAP) / 3;           // 119
static_assert(FC_CARD >= 47, "abbreviated day name at atk_b23 is 47 px");
// "105 deg -25 deg" at atk_b27 + atk_r27 is 114 px. With the old " / " separator it was
// 132 and overflowed; the bold-on-muted contrast separates the two numbers without it.
static_assert(FC_CARD >= 114, "the high/low row overflows the forecast card");
static_assert(FC_CARD >= 112, "\"Freezing drizzle\" is 112 px at atk_r16");
static_assert(FC_CARD >= 62, "the barometer line is 62 px: a 22 px arrow and \"29.81\"");

constexpr lv_coord_t PCHART_H = 94, QCHART_H = 83;
constexpr int32_t PAIN_RMIN = 80, PAIN_RMAX = 520;                      // 1..5 with margin

// ---------------------------------------------------------------- pain line colour
// The pain trend line is coloured by its own value using the same five anchors as the
// buttons, so the line and the buttons say the same thing. LVGL 8 has no
// gradient-by-value for a chart series, but lv_chart sends LV_EVENT_DRAW_PART_BEGIN once
// per segment with that segment's starting value and a *mutable* line descriptor, and it
// sends it before lv_draw_line. See lv_chart.c, LV_CHART_DRAW_PART_LINE_AND_POINT.
//
// This only works while the chart is not in crowded mode. lv_chart.c sets
// `crowded_mode = chart->point_cnt >= w` (note >=, not >) and that branch draws vertical
// lines itself without ever sending the event. So SERIES_POINTS must stay strictly below
// the chart's content width, or the line silently goes back to one flat colour -- and
// turns into vertical bars as well.
lv_color_t pain_color(float v) {
  if (!(v > 1.0f)) return C(col::PAIN_BTN[0]);
  if (v >= 5.0f) return C(col::PAIN_BTN[4]);
  const int lo = (int)v;             // 1..4; anchor for value n is PAIN_BTN[n - 1]
  const float f = v - (float)lo;
  return lv_color_mix(C(col::PAIN_BTN[lo]), C(col::PAIN_BTN[lo - 1]),
                      (uint8_t)lroundf(f * 255.0f));
}

void pain_line_cb(lv_event_t* e) {
  auto* d = (lv_obj_draw_part_dsc_t*)lv_event_get_param(e);
  if (d == nullptr || d->type != LV_CHART_DRAW_PART_LINE_AND_POINT) return;
  if (d->part != LV_PART_ITEMS || d->line_dsc == nullptr) return;
  if (d->value == LV_CHART_POINT_NONE) return;   // a gap, nothing drawn
  d->line_dsc->color = pain_color((float)d->value / 100.0f);
}

// ---------------------------------------------------------------- charts
// ---------------------------------------------------------------- vertical scales
// A scale number printed *inside* the plot's left edge. It is a floating child of the
// chart, so it costs the layout nothing: a real axis gutter would have taken about 36 px
// of the 242 px plot, dropping it below SERIES_POINTS and tripping lv_chart's crowded
// mode -- which loses both the line and the pain gradient. The translucent background is
// there so a number stays readable if the trace does run behind it.
lv_obj_t* y_label(lv_obj_t* ch) {
  lv_obj_t* l = label(ch, assets::atk_r16, col::MUTED, "");
  lv_obj_add_flag(l, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING);
  lv_obj_set_style_bg_color(l, C(col::BG), 0);
  lv_obj_set_style_bg_opa(l, LV_OPA_70, 0);
  lv_obj_set_style_pad_hor(l, 3, 0);
  return l;
}

// Centres the number on the level it marks, then keeps it inside the plot. Only the two
// ends of the range get one: the plots are 83-94 px tall, so a middle tick would sit
// exactly where the trace lives. The clamp is what makes the end labels read correctly --
// an end label centred on its own value is half outside the plot, and the bottom one then
// lands across the axis bar. Clamped, they sit flush with the top and bottom of the plot,
// which is where an axis label belongs anyway.
void place_y_label(lv_obj_t* l, lv_coord_t plot_h, int32_t rmin, int32_t rmax, int32_t v) {
  const lv_coord_t h = lv_font_get_line_height(assets::atk_r16);
  lv_coord_t y = (lv_coord_t)lroundf((float)plot_h * (float)(rmax - v) / (float)(rmax - rmin)) - h / 2;
  if (y < 0) y = 0;
  if (y > plot_h - h) y = plot_h - h;
  lv_obj_align(l, LV_ALIGN_TOP_LEFT, 0, y);
}

lv_obj_t* make_chart(lv_obj_t* parent, lv_coord_t w, lv_coord_t h, uint32_t color, lv_chart_series_t** ser,
                     lv_obj_t** dot) {
  lv_obj_t* ch = lv_chart_create(parent);
  lv_obj_remove_style_all(ch);
  lv_obj_set_size(ch, w, h);
  lv_obj_clear_flag(ch, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_clear_flag(ch, LV_OBJ_FLAG_SCROLLABLE);
  lv_chart_set_type(ch, LV_CHART_TYPE_LINE);
  lv_chart_set_point_count(ch, history::SERIES_POINTS);
  lv_chart_set_div_line_count(ch, 0, 0);
  lv_chart_set_update_mode(ch, LV_CHART_UPDATE_MODE_SHIFT);
  lv_obj_set_style_pad_all(ch, CHART_PAD, 0);
  lv_obj_set_style_line_width(ch, 4, LV_PART_ITEMS);
  lv_obj_set_style_line_rounded(ch, true, LV_PART_ITEMS);
  lv_obj_set_style_width(ch, 0, LV_PART_INDICATOR);
  lv_obj_set_style_height(ch, 0, LV_PART_INDICATOR);
  // Baseline and a midline marking "1 day ago".
  lv_obj_t* base = box(ch);
  lv_obj_add_flag(base, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING);
  lv_obj_set_size(base, w - 2 * CHART_PAD, 2);  // content width
  lv_obj_set_style_bg_color(base, C(col::AXIS), 0);
  lv_obj_set_style_bg_opa(base, LV_OPA_COVER, 0);
  lv_obj_align(base, LV_ALIGN_BOTTOM_LEFT, 0, 0);
  // Day boundaries: one line per day inside the window (4 of them for a 5-day window).
  for (int d = 1; d < history::HISTORY_DAYS; ++d) {
    lv_obj_t* grid = box(ch);
    lv_obj_add_flag(grid, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING);
    lv_obj_set_size(grid, 2, h - 2 * CHART_PAD);
    lv_obj_set_style_bg_color(grid, C(col::MIDLINE), 0);
    lv_obj_set_style_bg_opa(grid, LV_OPA_COVER, 0);
    lv_obj_align(grid, LV_ALIGN_TOP_LEFT, (w - 2 * CHART_PAD) * d / history::HISTORY_DAYS, 0);
  }
  *ser = lv_chart_add_series(ch, C(color), LV_CHART_AXIS_PRIMARY_Y);
  lv_chart_set_all_value(ch, *ser, LV_CHART_POINT_NONE);
  // "Now" dot on the last point.
  *dot = box(ch);
  lv_obj_add_flag(*dot, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING | LV_OBJ_FLAG_HIDDEN);
  lv_obj_set_size(*dot, 12, 12);
  lv_obj_set_style_radius(*dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(*dot, C(color), 0);
  lv_obj_set_style_bg_opa(*dot, LV_OPA_COVER, 0);
  return ch;
}

void place_dot(lv_obj_t* ch, lv_chart_series_t* ser, lv_obj_t* dot) {
  uint16_t last = history::SERIES_POINTS - 1;
  if (ser->y_points[last] == LV_CHART_POINT_NONE) {
    lv_obj_add_flag(dot, LV_OBJ_FLAG_HIDDEN);
    return;
  }
  lv_obj_update_layout(ch);
  lv_point_t p;
  lv_chart_get_point_pos_by_id(ch, ser, last, &p);
  // Point coordinates include the chart's 6 px padding; child positions add it again.
  lv_obj_set_pos(dot, p.x - 6 - 6, p.y - 6 - 6);
  lv_obj_clear_flag(dot, LV_OBJ_FLAG_HIDDEN);
}

void fill_charts() {
  // Pressure: auto-scaled with a minimum span of 0.10 inHg so small wiggles stay small.
  float lo = 1e9, hi = -1e9;
  for (float v : snap.pressure_series)
    if (!isnan(v)) { lo = min(lo, v); hi = max(hi, v); }
  if (lo > hi) { lo = 29.8f; hi = 30.1f; }
  float span = max(0.10f, hi - lo), mid = (lo + hi) / 2;
  lo = mid - span * 0.65f;
  hi = mid + span * 0.65f;
  // LVGL 8 reserves coordinates above 8191, so plot thousandths of an inch above 28 inHg.
  auto enc = [](float inhg) { return (lv_coord_t)lroundf((inhg - 28.0f) * 1000); };
  const int32_t rlo = enc(lo), rhi = enc(hi);
  lv_chart_set_range(chart_p, LV_CHART_AXIS_PRIMARY_Y, rlo, rhi);
  // The pressure scale follows the auto-range, so it has to be re-lettered every refresh.
  char sc[12];
  snprintf(sc, sizeof sc, "%.2f", hi);
  lv_label_set_text(y_p_top, sc);
  snprintf(sc, sizeof sc, "%.2f", lo);
  lv_label_set_text(y_p_bot, sc);
  place_y_label(y_p_top, PCHART_H - 2 * CHART_PAD, rlo, rhi, rhi);
  place_y_label(y_p_bot, PCHART_H - 2 * CHART_PAD, rlo, rhi, rlo);
  for (int i = 0; i < history::SERIES_POINTS; ++i) {
    float v = snap.pressure_series[i];
    ser_p->y_points[i] = isnan(v) ? LV_CHART_POINT_NONE : enc(v);
    float q = snap.pain_series[i];
    ser_pain->y_points[i] = isnan(q) ? LV_CHART_POINT_NONE : (lv_coord_t)lroundf(q * 100);
  }
  lv_chart_refresh(chart_p);
  lv_chart_refresh(chart_pain);
  place_dot(chart_p, ser_p, dot_p);
  place_dot(chart_pain, ser_pain, dot_pain);
  // The "now" dot carries the same colour as the line that reaches it.
  float last = snap.pain_series[history::SERIES_POINTS - 1];
  if (!isnan(last)) lv_obj_set_style_bg_color(dot_pain, pain_color(last), 0);
}

// One place decides what a trend looks like, so a forecast day and the live readout can
// never disagree about which way the arrow points.
void trend_look(history::Trend t, const char** word, const lv_img_dsc_t** img, uint32_t* color) {
  *word = "";
  *img = nullptr;
  *color = col::MUTED;
  switch (t) {
    case history::Trend::FallingFast: *word = "Falling fast"; *img = assets::ic_arrow_down; *color = col::FALL_C; break;
    case history::Trend::Falling: *word = "Falling"; *img = assets::ic_arrow_down; *color = col::FALL_C; break;
    case history::Trend::Steady: *word = "Steady"; *img = assets::ic_arrow_right; break;
    case history::Trend::Rising: *word = "Rising"; *img = assets::ic_arrow_up; *color = col::RISE_C; break;
    case history::Trend::RisingFast: *word = "Rising fast"; *img = assets::ic_arrow_up; *color = col::RISE_C; break;
    default: break;
  }
}

void fill_weather() {
  const auto& w = snap.wx;
  if (!snap.wx_valid) {
    lv_img_set_src(img_now, assets::ic_cloudy_104);
    lv_label_set_text(lbl_temp, "--");
    lv_label_set_text(lbl_cond, net::connected() ? "Loading..." : "Offline");
    lv_label_set_text(lbl_hi, "");
    lv_label_set_text(lbl_lo, "");
    lv_label_set_text(lbl_feels, "");
    for (auto& c : fc) {
      lv_label_set_text(c.day, "");
      lv_label_set_text(c.hi, "");
      lv_label_set_text(c.lo, "");
      lv_label_set_text(c.word, "");
      lv_label_set_text(c.press, "");
      lv_obj_add_flag(c.img, LV_OBJ_FLAG_HIDDEN);
      lv_obj_add_flag(c.parrow, LV_OBJ_FLAG_HIDDEN);
    }
    return;
  }
  lv_img_set_src(img_now, icon_for(w.code, w.is_day, true));
  lv_label_set_text(lbl_temp, deg(w.temp_f).c_str());
  lv_label_set_text(lbl_cond, weather::describe(w.code, w.is_day));
  lv_label_set_text(lbl_hi, ("High " + deg(w.today.hi)).c_str());
  lv_label_set_text(lbl_lo, ("Low " + deg(w.today.lo)).c_str());
  String feels = "Feels " + deg(w.feels_f) + "  \xC2\xB7  Wind " +
                 (isnan(w.wind_mph) ? String("--") : String((int)lroundf(w.wind_mph))) + " mph";
  lv_label_set_text(lbl_feels, feels.c_str());
  for (int k = 0; k < 3; ++k) {
    const auto& d = w.next[k];
    struct tm t = local_tm(d.date + 12 * 3600, 0);  // date is local midnight already
    lv_label_set_text(fc[k].day, kDaysAbbr[t.tm_wday]);
    lv_img_set_src(fc[k].img, icon_for(d.code, true, false));
    lv_obj_clear_flag(fc[k].img, LV_OBJ_FLAG_HIDDEN);
    lv_label_set_text(fc[k].hi, deg(d.hi).c_str());
    lv_label_set_text(fc[k].lo, (" " + deg(d.lo)).c_str());
    lv_label_set_text(fc[k].word, weather::describe_forecast(d.code, d.precip_pct));
    // Barometric outlook: the day's midday pressure with its tendency arrow, from the
    // same hourly series the history graph is drawn from.
    const char* pw;
    const lv_img_dsc_t* pi;
    uint32_t pc;
    trend_look(snap.fc_trend[k], &pw, &pi, &pc);
    const float fp = snap.fc_pressure_inhg[k];
    lv_label_set_text(fc[k].press, isnan(fp) ? "--" : String(fp, 2).c_str());
    lv_obj_set_style_text_color(fc[k].press, C(isnan(fp) ? col::MUTED : pc), 0);
    if (pi != nullptr && !isnan(fp)) {
      lv_img_set_src(fc[k].parrow, pi);
      lv_obj_clear_flag(fc[k].parrow, LV_OBJ_FLAG_HIDDEN);
    } else {
      lv_obj_add_flag(fc[k].parrow, LV_OBJ_FLAG_HIDDEN);
    }
  }
}

void fill_pressure() {
  if (isnan(snap.pressure_inhg)) lv_label_set_text(lbl_press, "--");
  else lv_label_set_text(lbl_press, String(snap.pressure_inhg, 2).c_str());
  const char* word;
  const lv_img_dsc_t* img;
  uint32_t color;
  trend_look(snap.trend, &word, &img, &color);
  lv_label_set_text(lbl_trend, word);
  lv_obj_set_style_text_color(lbl_trend, C(color), 0);
  if (img) {
    lv_img_set_src(img_trend, img);
    lv_obj_clear_flag(img_trend, LV_OBJ_FLAG_HIDDEN);
  } else {
    lv_obj_add_flag(img_trend, LV_OBJ_FLAG_HIDDEN);
  }
}

void fill_stale() {
  int64_t now = time(nullptr);
  String s;
  // Both clocks have to be real before an age means anything. Without this, a forecast
  // fetched before NTP (fetched == 0) reads as "Offline 20793 days" and runs across the
  // pressure value next to it.
  const bool datable = now >= timing::CLOCK_SANE_S && snap.wx.fetched >= timing::CLOCK_SANE_S;
  if (snap.wx_valid && datable && now - snap.wx.fetched > (int64_t)timing::STALE_AFTER_S) {
    int h = (int)((now - snap.wx.fetched) / 3600);
    s = h >= 48 ? "Offline " + String(h / 24) + " days" : "Offline " + String(h) + " h";
  } else if (!snap.wx_valid && !net::connected() && settings::get().has_wifi()) {
    s = "Offline";
  }
  lv_label_set_text(lbl_stale, s.c_str());
}

}  // namespace

namespace detail {

bool main_active() { return scr && lv_scr_act() == scr; }

void build_main() {
  scr = screen();
  lv_obj_t* root = row(scr);
  lv_obj_set_size(root, lcd::W, lcd::H);
  lv_obj_set_flex_align(root, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);

  // ---------------- Weather pane
  lv_obj_t* wp = column(root);
  lv_obj_set_size(wp, WP_W, lcd::H);
  lv_obj_set_style_pad_left(wp, WP_PAD, 0);
  lv_obj_set_style_pad_right(wp, WP_PAD, 0);
  // Tight top and bottom: the pane now carries two more lines of text than it did, and
  // the user asked for the slack between the current conditions and the forecast to be
  // spent on a bigger date rather than left as air.
  lv_obj_set_style_pad_top(wp, 8, 0);
  lv_obj_set_style_pad_bottom(wp, 8, 0);
  lv_obj_set_flex_align(wp, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  // The date takes the whole width on its own line so it can be large, with the time
  // smaller under it. Holding this block for 10 s still opens the maintenance menu.
  header = column(wp, 2);
  lv_obj_set_width(header, LV_PCT(100));
  lv_obj_add_flag(header, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(header, header_cb, LV_EVENT_ALL, nullptr);
  lbl_date = label(header, assets::atk_b27, col::TEXT, "");
  // The clock and the feels-like/wind line share the second row: both are secondary, and
  // giving them one row instead of two is what pays for the barometer in the forecast
  // cards without taking anything out of the pane.
  lv_obj_t* sub = row(header, 12);
  lv_obj_set_width(sub, LV_PCT(100));
  lv_obj_set_flex_align(sub, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lbl_time = label(sub, assets::atk_r22, col::TEXT2, "");
  lbl_feels = label(sub, assets::atk_r22, col::TEXT2, "");

  // Icon with today's high and low stacked under it, then the big temperature. The
  // column is as wide as the icon and no taller than the temperature, so the high and
  // low ride along in space the big numerals were leaving empty.
  lv_obj_t* now = row(wp, NOW_GAP);
  lv_obj_set_flex_align(now, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_t* il = column(now);
  img_now = lv_img_create(il);
  lv_img_set_src(img_now, assets::ic_cloudy_104);
  lbl_hi = label(il, assets::atk_r23, col::TEXT, "");
  lbl_lo = label(il, assets::atk_r23, col::TEXT, "");
  lbl_temp = label(now, assets::atk_b131, col::TEXT, "--");
  lv_obj_set_style_text_letter_space(lbl_temp, -6, 0);

  lbl_cond = label(wp, assets::atk_b31, col::TEXT, "");
  hrule(wp, WP_CONTENT);  // the pane's content width

  lv_obj_t* fcrow = row(wp, FC_GAP);
  lv_obj_set_width(fcrow, LV_PCT(100));
  for (int k = 0; k < 3; ++k) {
    lv_obj_t* c = column(fcrow, 3);
    lv_obj_set_flex_grow(c, 1);
    lv_obj_set_width(c, 1);  // equal columns via flex-grow
    lv_obj_set_flex_align(c, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    fc[k].day = label(c, assets::atk_b23, col::TEXT, "");
    fc[k].img = lv_img_create(c);
    lv_obj_add_flag(fc[k].img, LV_OBJ_FLAG_HIDDEN);
    lv_obj_t* t = row(c);
    lv_obj_set_flex_align(t, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
    fc[k].hi = label(t, assets::atk_b27, col::TEXT, "");
    fc[k].lo = label(t, assets::atk_r27, col::MUTED, "");
    fc[k].word = label(c, assets::atk_r16, col::TEXT2, "");
    lv_obj_t* pr = row(c, 2);
    lv_obj_set_flex_align(pr, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
    fc[k].parrow = lv_img_create(pr);
    lv_obj_add_flag(fc[k].parrow, LV_OBJ_FLAG_HIDDEN);
    fc[k].press = label(pr, assets::atk_r16, col::TEXT2, "");
  }

  // Divider
  lv_obj_t* d1 = box(root);
  lv_obj_set_size(d1, DIV_W, lcd::H - 32);
  lv_obj_set_style_bg_color(d1, C(col::RULE), 0);
  lv_obj_set_style_bg_opa(d1, LV_OPA_COVER, 0);

  // ---------------- History pane
  lv_obj_t* hp = column(root);
  lv_obj_set_size(hp, HP_W, lcd::H);
  lv_obj_set_style_pad_left(hp, HP_PAD_L, 0);
  lv_obj_set_style_pad_right(hp, HP_PAD_R, 0);
  lv_obj_set_style_pad_top(hp, 18, 0);
  lv_obj_set_style_pad_bottom(hp, 19, 0);
  lv_obj_set_flex_align(hp, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START);

  lv_obj_t* g1 = column(hp);
  lv_obj_t* cap1 = label(g1, assets::atk_b17, col::MUTED, "PRESSURE");
  lv_obj_set_style_text_letter_space(cap1, 1, 0);
  lv_obj_t* pv = row(g1, 8);
  lv_obj_set_flex_align(pv, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_END, LV_FLEX_ALIGN_END);
  lv_obj_set_style_pad_top(pv, 4, 0);
  lbl_press = label(pv, assets::atk_b50, col::TEXT, "--");
  lv_obj_t* unit = label(pv, assets::atk_r19, col::MUTED, "inHg");
  lv_obj_set_style_pad_bottom(unit, 8, 0);
  lv_obj_t* tr = row(g1, 8);
  lv_obj_set_flex_align(tr, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_top(tr, 4, 0);
  img_trend = lv_img_create(tr);
  lv_obj_add_flag(img_trend, LV_OBJ_FLAG_HIDDEN);
  lbl_trend = label(tr, assets::atk_b22, col::MUTED, "");

  lbl_stale = label(hp, assets::atk_b16, col::FALL_C, "");
  lv_obj_add_flag(lbl_stale, LV_OBJ_FLAG_IGNORE_LAYOUT | LV_OBJ_FLAG_FLOATING);
  lv_obj_align(lbl_stale, LV_ALIGN_TOP_RIGHT, 0, 2);

  chart_p = make_chart(hp, CHART_W, PCHART_H, col::PRESSURE, &ser_p, &dot_p);
  y_p_top = y_label(chart_p);
  y_p_bot = y_label(chart_p);

  lv_obj_t* g3 = column(hp, 6);
  lv_obj_t* cap2 = label(g3, assets::atk_b17, col::MUTED, "PAIN TREND");
  lv_obj_set_style_text_letter_space(cap2, 1, 0);
  chart_pain = make_chart(g3, CHART_W, QCHART_H, col::PAIN, &ser_pain, &dot_pain);
  lv_obj_add_event_cb(chart_pain, pain_line_cb, LV_EVENT_DRAW_PART_BEGIN, nullptr);
  lv_chart_set_range(chart_pain, LV_CHART_AXIS_PRIMARY_Y, PAIN_RMIN, PAIN_RMAX);
  // Fixed 1..5 range, so the pain scale is lettered and placed once.
  y_q_top = y_label(chart_pain);
  lv_label_set_text(y_q_top, "5");
  place_y_label(y_q_top, QCHART_H - 2 * CHART_PAD, PAIN_RMIN, PAIN_RMAX, 500);
  y_q_bot = y_label(chart_pain);
  lv_label_set_text(y_q_bot, "1");
  place_y_label(y_q_bot, QCHART_H - 2 * CHART_PAD, PAIN_RMIN, PAIN_RMAX, 100);
  lv_obj_t* ax = row(g3);
  lv_obj_set_width(ax, CHART_W);
  lv_obj_set_style_pad_top(ax, 0, 0);
  lv_obj_set_flex_align(ax, LV_FLEX_ALIGN_SPACE_BETWEEN, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(ax, assets::atk_r16, col::MUTED, String(String(history::HISTORY_DAYS) + " days ago").c_str());
  label(ax, assets::atk_r16, col::MUTED, "Now");

  lv_obj_t* d2 = box(root);
  lv_obj_set_size(d2, DIV_W, lcd::H - 32);
  lv_obj_set_style_bg_color(d2, C(col::RULE), 0);
  lv_obj_set_style_bg_opa(d2, LV_OPA_COVER, 0);

  // ---------------- Pain buttons
  lv_obj_t* pp = column(root, 6);
  lv_obj_set_size(pp, PP_W, lcd::H);
  lv_obj_set_style_pad_hor(pp, 8, 0);
  lv_obj_set_style_pad_ver(pp, 10, 0);
  lv_obj_set_flex_align(pp, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  label(pp, assets::atk_b16, col::MUTED, "Worst");
  for (int s = 5; s >= 1; --s) {
    int i = s - 1;
    lv_obj_t* b = lv_btn_create(pp);
    lv_obj_remove_style_all(b);
    lv_obj_clear_flag(b, LV_OBJ_FLAG_SCROLLABLE);
    lv_obj_set_width(b, LV_PCT(100));
    lv_obj_set_flex_grow(b, 1);
    lv_obj_set_style_radius(b, 12, 0);
    lv_obj_set_style_bg_color(b, C(col::PAIN_BTN[i]), 0);
    lv_obj_set_style_bg_opa(b, LV_OPA_COVER, 0);
    lv_obj_set_style_bg_color(b, lv_color_darken(C(col::PAIN_BTN[i]), LV_OPA_30), LV_STATE_PRESSED);
    // Fire on touch-down: a finger that slides off the button still counts.
    lv_obj_add_event_cb(b, pain_pressed_cb, LV_EVENT_PRESSED, (void*)(intptr_t)i);
    pain_lbl[i] = label(b, assets::atk_b38, col::PAIN_BTN_TXT[i], "");
    lv_label_set_text_fmt(pain_lbl[i], "%d", s);
    lv_obj_center(pain_lbl[i]);
    pain_btn[i] = b;
    pain_timer[i] = nullptr;
  }
  label(pp, assets::atk_b16, col::MUTED, "Least");

  lv_scr_load(scr);
}

void tick_clock() {
  int64_t now = time(nullptr);
  if (now < 1700000000) {
    lv_label_set_text(lbl_date, "");
    lv_label_set_text(lbl_time, "");
    return;
  }
  int32_t off = snap.wx_valid ? snap.utc_offset_s : settings::get().utc_offset_s;
  struct tm t = local_tm(now, off);
  if (t.tm_min == last_minute) return;
  last_minute = t.tm_min;
  lv_label_set_text_fmt(lbl_date, "%s, %s %d", kDays[t.tm_wday], kMonths[t.tm_mon], t.tm_mday);
  int h12 = t.tm_hour % 12 == 0 ? 12 : t.tm_hour % 12;
  lv_label_set_text_fmt(lbl_time, "%d:%02d %s", h12, t.tm_min, t.tm_hour < 12 ? "AM" : "PM");
  fill_stale();
}

void refresh_main(bool force) {
  if (!scr) return;
  if (!history::snapshot_if_newer(force ? 0 : snap_version, &snap) && !force) return;
  snap_version = snap.version;
  fill_weather();
  fill_pressure();
  fill_charts();
  fill_stale();
  last_minute = -1;
  tick_clock();
}

}  // namespace detail

void show_main() {
  if (!scr) detail::build_main();
  lv_scr_load(scr);
  detail::refresh_main(true);
}

}  // namespace ui
