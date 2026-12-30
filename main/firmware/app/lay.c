/* open705 product firmware (from diag m_ui_lay.c 0.8I, M1.5) - the screens from layout files (docs/UI_LAYOUT_FORMAT.md, ui.h).
 * Screens MAIN SCOPE ANALOG DUAL BAND MENU XVTR FREQ: each the built-in copy of main/diag/ui/<NAME>.LAY (compiled in by tools/lay2c.py),
 * replaced by \OPEN705\UI\<NAME>.LAY when the layout set is "SD" and that file parses without an error. A file with an error is
 * never used: the built-in stays, ui_err says which file / line / why (shown on the screen, `ui list`, `ui check`).
 * Themes DAY NIGHT PHOSPHOR AMBER the same way (THEME_<NAME>.PAL). Binds = what a widget shows, actions = what a tap / hold does;
 * the physical keys use the same actions with fixed bindings (m_radio_ui.c). RECEIVE ONLY: action tx only says "TX disabled". */
#include "ui.h"
#include "owner_digi.h"
#include "owner_cw.h"
#include "ui_builtin.h"
#include "map.h"                                   /* 20261218: the APRS screens (aprsview.c) */
#include "dg.h"                                    /* (20261218v33: B_RDS, dg_rds_line) */

struct uiscr ui_scr[SC_N];
const char *const ui_scr_name[SC_N] = { "MAIN", "SCOPE", "ANALOG", "DUAL", "BAND", "MENU", "XVTR", "FREQ", "GROUP", "EDIT", "CHOICE", "POPUP", "FUNC", "MPOP", "DIGI", "KBD", "MODE", "FILTER", "DGMODE", "DGSUB", "DGIMG", "FDV", "APRS", "MAP", "PMR", "DATV", "MOTION", "GPS", "METER" };
int ui_cur = SC_MAIN, ui_home = SC_MAIN, rad_theme = TH_MINT, rad_uiset = 1;
const int ui_scr_n = SC_N;                  /* (20261222v96: the console's `ui screen`) */
int ui_is_home(int s) { return s == SC_MAIN || s == SC_ANALOG || s == SC_DUAL; }
uint16_t ui_pal[K_N];
char ui_err[160];
static uint16_t theme_pal[TH_GRAPHITE+1][K_N];
static const char *const theme_name[TH_N] = { "DAY", "NIGHT", "PHOSPHOR", "AMBER", "MINT", "BLUE", "GOLD", "GRAPHITE", "GRAPHITE_BLUE", "GRAPHITE_GOLD",
    "TEAL","SKY","LIME","YELLOW","ORANGE","CORAL","RED","INDIGO","PURPLE","MAGENTA","PINK","SILVER" };
int rad_fn_page,owner_rx_tab;

/* Save list position along with each return target. A child may use
 * rad_sel and set_grp for a completely different screen. */
struct nav_state { int page,group,selection,fn,home,rx; };
static struct nav_state positions[6];
int bi_aprs_input; /* 1 editing the APRS target, 2 invalid input */
static int stack[6], sp;                    /* the screens to go back to */
static uint8_t loaded;
static const uint8_t sheet_mode[MIF_NMODES] = { MIF_LSB, MIF_USB, MIF_CW, MIF_CWR, MIF_RTTY, MIF_RTTYR, MIF_AM, MIF_FM, MIF_WFM, MIF_DV, MIF_USBD };   /* MODE.LAY tiles 0..10 (20261218: 10 = USB-D) */
#if BI_OWNER_BENCH
/* Only the built-in selector uses row-major tile IDs. Keep the SD layout ABI. */
static const uint8_t compact_mode[] = {
    MIF_LSB, MIF_USB, MIF_USBD, MIF_CW, MIF_CWR,
    MIF_AM, MIF_FM, MIF_WFM, MIF_RTTY, MIF_RTTYR
};
enum { MODE_VOICE = sizeof compact_mode, MODE_FT8 = MODE_VOICE + VNX, MODE_FT4, MODE_FDV, MODE_ATV, MODE_DIGI };
static const char *const compact_extra[] = {
    "DMR", "YSF", "D-STAR", "P25", "NXDN",
    "FT8", "FT4", "FreeDV", "ATV", "Decode"
};
_Static_assert(MODE_DIGI+1 == OWNER_MODE_N, "mode selector count");
static int mode_current(void)
{
    int v=owner_dv_selected();
    if (v) return MODE_VOICE+v-1;
    for (int i=0;i<MODE_VOICE;i++) if (compact_mode[i]==rad_mode) return i;
    return -1;
}
static void mode_grid(struct uiscr *scr)
{
    int first=0;
    while (first<scr->n && scr->w[first].bind!=B_MODETILE) first++;
    if (first==scr->n || first+OWNER_MODE_N>UI_MAXW) return;
    scr->n=first+OWNER_MODE_N;
    for (int i=0;i<OWNER_MODE_N;i++) {
        struct uiw *w=&scr->w[first+i];
        if (i) *w=scr->w[first];
        w->x=8+94*(i%5); w->y=83+47*(i/5); w->h=42;
        w->barg=w->targ=i;
    }
}
#endif
int ui_sheet(int s) { return s == SC_BAND || s == SC_MODE || s == SC_FIL || s == SC_DGMODE || s == SC_DGSUB; }   /* (v27: + DGSUB, the Q65 period / submode picker) */   /* (20261218: + DGMODE, the decoder picker of DIGI) */

static const char *const type_name[W_NTYPE] = { "box", "sep", "label", "freq", "vfotag", "meter", "needle", "scope", "key", "tile", "list", "bar", "deco", "wfall", "aprsl", "map", "level", "axes", "trace", "sky", "snr", "ameter" };
static const char *const font_name[F_N] = { "small", "label", "big", "dig_l", "dig_m", "dig_s", "huge", "seg_l", "seg_m", "seg_s" };
static const char *const slot_name[K_N] = { "bg", "text", "dim", "line", "accent", "cyan", "key", "keyb", "scope", "wf", "hz", "barbg", "fill",
                                            "shade", "sel", "wfhi", "keyon", "cur", "txwarn", "txoff" };
static const char *const act_name[A_N] = { "none", "menu", "screen", "back", "mode.next", "mode.prev", "fil.next", "fil.prev", "agc.next",
    "agc.off", "pre", "att", "nb", "nr", "mute", "knob.next", "vfo.swap", "vfo.copy", "step.next", "step.prev", "scope", "scope.3d",
    "span.next", "ref.next", "meter.next", "meter.style", "meter.sel", "tx", "radio", "band.stack", "band.go", "band.next", "band.prev",
    "entry.digit", "entry.dot", "entry.del", "entry.clr", "entry.unit", "entry.enter", "menu.prev", "menu.next", "xvtr.prev", "xvtr.next",
    "theme.next", "home.next", "na", "freq.entry", "group.open", "edit.dec", "edit.inc", "edit.ok", "edit.cancel", "edit.left", "edit.right",
    "cfg.save", "xvtr.edit", "scope.speed", "tune", "function", "quick", "fn.go", "multi", "dg.mode", "dg.band", "dg.clr", "dg.time",
    "kbd.key", "kbd.shift", "kbd.del", "kbd.page", "kbd.space", "kbd.show", "sheet", "mode.set", "fil.set", "dg.set", "dg.sub", "dg.page", "fdv", "aprs", "pmr", "datv.sr", "datv.fec", "datv.info", "accel", "gnss", "meter.peak", "language", "fn.page", "band.tab" };
static const char *const bind_name[B_N] = { "none", "text", "mode", "mode.sub", "filter", "filter.sub", "agc", "pamp", "flags", "vin", "utc",
    "rx", "vfo", "vfo.sub", "step", "rit", "band", "info", "meter.value", "meter.name", "freq.main", "freq.sub", "scope.lo", "scope.hdr",
    "scope.hi", "page", "entry", "entry.tune", "xvtr.name", "xvtr.rf", "xvtr.if", "xvtr.lo", "xvtr.err", "xvtr.tx", "xvtr.pwr", "xvtr.n",
    "band.tile", "theme", "home", "msg", "smeter", "mute", "nb", "nr", "pre", "att", "scope.on", "3d", "night", "on", "band.sel",
    "menu.tile", "menu.path", "edit.name", "edit.value", "edit.help", "saved", "dsp.own", "vd", "iin", "knob", "pop.name", "pop.value", "pop.level", "tx",
    "fn.tile", "mpop.title", "mpop.name", "mpop.value", "dg.mode", "dg.freq", "dg.info", "dg.utc",
    "kbd.key", "kbd.text", "kbd.count", "kbd.shift", "kbd.page", "kbd.show",
    "filter.w", "batt", "txpwr", "scope.tick", "mode.tile", "fil.tile", "band.sheet", "vfo.ind", "dg.tile", "dg.subtile", "xvtr.txd", "dg.page", "fdv", "aprs", "pmr", "datv.freq", "datv.svc", "datv.lock", "datv.sr", "datv.fec", "datv.info", "datv.stat", "rds", "accel", "gnss", "agc.v", "pamp.v", "span.v", "view.v", "meter.line" };
const char *ui_action_name(int a) { return a >= 0 && a < A_N ? act_name[a] : "?"; }

uint16_t ui_col(int32_t c) { return c & UI_RGB ? (uint16_t)c : c >= 0 && c < K_N ? ui_pal[c] : ui_pal[K_BG]; }

/* ---------------------------------------------------------------- parser */
static int find(const char *const *t, int n, const char *s) { for (int i = 0; i < n; i++) if (streq(t[i], s)) return i; return -1; }
static int hexv(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int colour(const char *s, int32_t *o)
{
    int k;
    if (streq(s, "none")) { *o = UI_NONE; return 0; }
    if (s[0] == '#') {
        int v[6];
        for (k = 0; k < 6; k++) if ((v[k] = hexv(s[1 + k])) < 0) return -1;
        if (s[7]) return -1;
        *o = UI_RGB | RGB(v[0] * 16 + v[1], v[2] * 16 + v[3], v[4] * 16 + v[5]);
        return 0;
    }
    if ((k = find(slot_name, K_N, s)) < 0) return -1;
    *o = k; return 0;
}
static int num(const char *s, int *v)
{
    int x = 0, neg = *s == '-';
    if (neg) s++;
    if (!*s) return -1;
    for (; *s; s++) { if (*s < '0' || *s > '9' || x > 100000000) return -1; x = x * 10 + *s - '0'; }
    *v = neg ? -x : x; return 0;
}
static int action(const char *s, uint8_t *a, int32_t *arg)     /* name[:arg]: arg a number or a screen name */
{
    char nm[24]; const char *c = s; int i = 0, k, v = 0;
    while (*c && *c != ':' && i < 23) nm[i++] = *c++;
    nm[i] = 0;
    if ((k = find(act_name, A_N, nm)) < 0) return -1;
    if (*c == ':') {
        int sc = find(ui_scr_name, SC_N, c + 1);
        if (sc >= 0) v = sc;
        else if (num(c + 1, &v)) return -1;
    } else if (k == A_SCREEN) return -1;
    *a = (uint8_t)k; *arg = v; return 0;
}
/* one layout text -> a screen; 0 ok, else -1 and err = "line N: why" */
static int parse_layout(const char *t, struct uiscr *s, char *err, int cap)
{
    char line[200], *tok[24];
    int no = 0;
    s->n = 0;
    while (*t) {
        int n = 0, ln = 0, v[4], ty;
        struct uiw *w;
        while (*t && *t != '\n' && ln < (int)sizeof line - 1) line[ln++] = *t++;
        line[ln] = 0;
        while (*t && *t != '\n') t++;
        if (*t) t++;
        no++;
        for (char *p = line; *p && n < 24; ) {                      /* tokens; "quoted strings" keep their spaces */
            while (*p == ' ' || *p == '\t' || *p == '\r') p++;
            if (!*p || *p == '#') break;
            tok[n++] = p;
            for (int q = 0; *p && (q || (*p != ' ' && *p != '\t' && *p != '\r')); p++) if (*p == '"') q = !q;
            if (*p) *p++ = 0;
        }
        if (!n || streq(tok[0], "screen")) continue;
        if ((ty = find(type_name, W_NTYPE, tok[0])) < 0) { snprintf_(err, cap, "line %d: unknown widget type '%s'", no, tok[0]); return -1; }
        if (n < 6) { snprintf_(err, cap, "line %d: want <type> <id> <x> <y> <w> <h>", no); return -1; }
        for (int k = 0; k < 4; k++) if (num(tok[2 + k], &v[k])) { snprintf_(err, cap, "line %d: '%s' is not a number", no, tok[2 + k]); return -1; }
        if (v[0] < 0 || v[1] < 0 || v[2] < 1 || v[3] < 1 || v[0] + v[2] > LCD_W || v[1] + v[3] > LCD_H) { snprintf_(err, cap, "line %d: rectangle off the 480 x 272 screen", no); return -1; }
        if (s->n >= UI_MAXW) { snprintf_(err, cap, "line %d: more than %d widgets", no, UI_MAXW); return -1; }
        w = &s->w[s->n];
        memset(w, 0, sizeof *w);
        w->type = (uint8_t)ty; w->x = (int16_t)v[0]; w->y = (int16_t)v[1]; w->w = (int16_t)v[2]; w->h = (int16_t)v[3];
        w->fg = K_TEXT; w->bg = UI_NONE; w->bd = UI_NONE; w->font = F_LABEL; w->rows = 5;
        switch (ty) {                                               /* defaults of the types */
        case W_SEP: w->fg = K_LINE; break;
        case W_KEY: w->font = F_BIG; w->align = 1; w->bg = K_SEL; break;            /* (20261218: every key / tile / list row the chip: sel, no frame) */
        case W_TILE: w->bg = K_SEL; break;
        case W_FREQ: w->font = F_DIGL; w->align = 2; w->bind = B_FREQ_MAIN; break;
        case W_VFOTAG: w->bind = B_VFO; break;
        case W_METER: case W_NEEDLE: w->tap = A_METER_NEXT; w->hold = A_METER_STYLE; break;
        case W_AMETER: w->tap = A_METER_NEXT; w->hold = A_METER_PEAK; break;   /* (20261222v95: the METER screen: hold = the peak needle on / off) */
        case W_LIST: w->font = F_BIG; w->bg = K_SEL; break;
        case W_SCOPE: w->rows = w->h / 3; break;                    /* rows = the spectrum's height (spec=) */
        default: break;
        }
        for (int k = 6; k < n; k++) {
            char *eq = tok[k], *val;
            int x;
            while (*eq && *eq != '=') eq++;
            if (!*eq) { snprintf_(err, cap, "line %d: '%s' is not key=value", no, tok[k]); return -1; }
            *eq = 0; val = eq + 1;
            if (streq(tok[k], "text")) {
                int L = 0;
                if (*val == '"') val++;
                while (val[L] && val[L] != '"' && L < (int)sizeof w->text - 1) { w->text[L] = val[L]; L++; }
                w->text[L] = 0;
            } else if (streq(tok[k], "bind") || streq(tok[k], "on")) {
                char nm[24]; int i = 0, a = 0; const char *c = val;
                while (*c && *c != ':' && i < 23) nm[i++] = *c++;
                nm[i] = 0;
                if ((x = find(bind_name, B_N, nm)) < 0) { snprintf_(err, cap, "line %d: unknown bind '%s'", no, nm); return -1; }
                if (*c == ':' && num(c + 1, &a)) { snprintf_(err, cap, "line %d: bad bind argument '%s'", no, c + 1); return -1; }
                if (streq(tok[k], "bind")) { w->bind = (uint8_t)x; w->barg = a; } else w->on = (uint8_t)x;
            } else if (streq(tok[k], "tap") || streq(tok[k], "hold")) {
                if (action(val, streq(tok[k], "tap") ? &w->tap : &w->hold, streq(tok[k], "tap") ? &w->targ : &w->harg)) { snprintf_(err, cap, "line %d: unknown action '%s'", no, val); return -1; }
            } else if (streq(tok[k], "font")) {
                if ((x = find(font_name, F_N, val)) < 0)                /* (aliases: digits_xl = dig_l, digits_m, digits_s) */
                    x = streq(val, "digits_xl") ? F_DIGL : streq(val, "digits_m") ? F_DIGM : streq(val, "digits_s") ? F_DIGS : -1;
                if (x < 0) { snprintf_(err, cap, "line %d: unknown font '%s'", no, val); return -1; }
                w->font = (uint8_t)x;
            } else if (streq(tok[k], "fg") || streq(tok[k], "bg") || streq(tok[k], "bd")) {
                int32_t c;
                if (colour(val, &c)) { snprintf_(err, cap, "line %d: unknown colour '%s'", no, val); return -1; }
                if (tok[k][1] == 'g') { if (tok[k][0] == 'f') w->fg = c; else w->bg = c; } else w->bd = c;
            } else if (streq(tok[k], "align")) {
                if ((x = find((const char *const[]){ "l", "c", "r" }, 3, val)) < 0) { snprintf_(err, cap, "line %d: align l|c|r", no); return -1; }
                w->align = (uint8_t)x;
            } else if (streq(tok[k], "rows") || streq(tok[k], "spec")) {
                if (num(val, &x) || x < 1 || x > 301) { snprintf_(err, cap, "line %d: bad %s", no, tok[k]); return -1; }   /* (deco rows=300: the SSTV / WEFAX picture; 20261219 rows=301: the DATV picture) */
                w->rows = (int16_t)x;
            } else if (streq(tok[k], "style")) {
                if (streq(val, "ctx")) w->flags |= UIF_CTX; else if (streq(val, "chip")) w->flags |= UIF_CHIP; else if (streq(val, "groups")) w->flags |= UIF_GROUPS;
                else if (streq(val, "stack")) w->flags |= UIF_STACK; else if (streq(val, "3d")) w->flags |= UIF_3D; else if (streq(val, "fil")) w->flags |= UIF_FIL; else { snprintf_(err, cap, "line %d: unknown style '%s'", no, val); return -1; }
            } else { snprintf_(err, cap, "line %d: unknown key '%s'", no, tok[k]); return -1; }
        }
        s->n++;
    }
    if (!s->n) { snprintf_(err, cap, "no widgets"); return -1; }
    return 0;
}
static int parse_pal(const char *t, uint16_t *pal, char *err, int cap)
{
    char line[80]; int no = 0;
    while (*t) {
        int ln = 0, k; char *nm, *val; int32_t c;
        while (*t && *t != '\n' && ln < (int)sizeof line - 1) line[ln++] = *t++;
        line[ln] = 0;
        while (*t && *t != '\n') t++;
        if (*t) t++;
        no++;
        for (nm = line; *nm == ' ' || *nm == '\t'; nm++) { }
        if (!*nm || *nm == '#' || *nm == '\r') continue;
        for (val = nm; *val && *val != '=' && *val != ' ' && *val != '\t'; val++) { }
        if (*val) *val++ = 0;
        while (*val == ' ' || *val == '=' || *val == '\t') val++;
        for (k = 0; val[k] && val[k] != ' ' && val[k] != '\r' && val[k] != '\t'; k++) { }
        val[k] = 0;
        if ((k = find(slot_name, K_N, nm)) < 0) { snprintf_(err, cap, "line %d: unknown colour name '%s'", no, nm); return -1; }
        if (val[0] != '#' || colour(val, &c)) { snprintf_(err, cap, "line %d: want #RRGGBB, not '%s'", no, val); return -1; }
        pal[k] = (uint16_t)c;
    }
    return 0;
}

/* ---------------------------------------------------------------- loading */
static const char *builtin(const char *name) { for (int i = 0; i < UI_NBUILTIN; i++) if (streq(ui_builtin[i].name, name)) return ui_builtin[i].text; return 0; }
static char fbuf[8];                        /* (no SD-card layouts in M1.5) */
static int sd_text(const char *name) { (void)name; return 0; }       /* M1.5: built-in layouts only (no file API yet: \OPEN705\UI\ needs one) */
static void set_err(const char *file, const char *why)
{
    int n = (int)strlen(ui_err);                                    /* every error of this load, "; " between them */
    log_printf("ui: %s %s: built-in used", file, why);
    if (n < (int)sizeof ui_err - 8) snprintf_(ui_err + n, (int)sizeof ui_err - n, "%s%s %s: built-in used", n ? "; " : "", file, why);
}
void ui_load(void)
{
    static struct uiscr tmp;
    char name[24], err[64];
    ui_err[0] = 0;
    for (int s = 0; s < SC_N; s++) {
        const char *b;
        snprintf_(name, sizeof name, "%s.LAY", ui_scr_name[s]);
        b = builtin(name);
        if (!b || parse_layout(b, &ui_scr[s], err, sizeof err)) { log_printf("ui: BUG built-in %s: %s", name, b ? err : "missing"); ui_scr[s].n = 0; }
        ui_scr[s].sd = 0;
#if BI_OWNER_BENCH
        if (s==SC_MODE) mode_grid(&ui_scr[s]);
#endif
        if (rad_uiset) {
            int r = sd_text(name);
            if (r < 0) set_err(name, "unreadable");
            else if (r > 0) {
                if (parse_layout(fbuf, &tmp, err, sizeof err)) set_err(name, err);
                else { tmp.sd = 1; ui_scr[s] = tmp; }
            }
        }
    }
    for (int t = TH_MINT; t <= TH_GRAPHITE; t++) {
        const char *b;
        snprintf_(name, sizeof name, "THEME_%s.PAL", theme_name[t]);
        b = builtin(name);
        memset(theme_pal[t], 0, sizeof theme_pal[t]);
        if (!b || parse_pal(b, theme_pal[t], err, sizeof err)) log_printf("ui: BUG built-in %s: %s", name, b ? err : "missing");
        if (rad_uiset) {
            uint16_t p[K_N];
            int r = sd_text(name);
            memcpy(p, theme_pal[t], sizeof p);
            if (r < 0) set_err(name, "unreadable");
            else if (r > 0) { if (parse_pal(fbuf, p, err, sizeof err)) set_err(name, err); else memcpy(theme_pal[t], p, sizeof p); }
        }
    }
    loaded = 1;
    ui_theme_set(rad_theme);
    for (int s = 0; s < SC_N; s++) for (int i = 0; i < ui_scr[s].n; i++) ui_scr[s].w[i].sig = 0;
    rad_ui_fresh();
}
/* The panel has one graphite surface. Extended colors share a waterfall
 * family while the spectrum line, fill and cursor use their own RGB565 hue. */
uint16_t ui_accent(int id)
{
    static const uint16_t extra[TH_N-TH_TEAL]={
        RGB(36,218,208), RGB(142,229,255), RGB(188,236,82),
        RGB(255,225,64), RGB(255,148,51), RGB(255,143,112), RGB(255,102,108),
        RGB(147,156,255), RGB(191,148,255), RGB(247,119,232),
        RGB(255,152,202), RGB(201,218,236)
    };
    if ((unsigned)(id-TH_TEAL)<TH_N-TH_TEAL) return extra[id-TH_TEAL];
    return theme_pal[id>=TH_MINT && id<=TH_GOLD?id:TH_MINT][K_ACCENT];
}
int ui_signal_theme(void)
{
    if (rad_theme<=TH_GOLD) return rad_theme;
    if (rad_theme>=TH_YELLOW && rad_theme<=TH_RED) return TH_GOLD;
    return rad_theme==TH_LIME || rad_theme==TH_TEAL ? TH_MINT : TH_BLUE;
}
void ui_theme_set(int t)
{
    if (!loaded) ui_load();
    static const uint8_t aliases[TH_TEAL]={TH_MINT,TH_RED,TH_MINT,TH_GOLD,
        TH_MINT,TH_BLUE,TH_GOLD,TH_MINT,TH_BLUE,TH_GOLD};
    if ((unsigned)t>=TH_N) t=TH_MINT;
    rad_theme=t<TH_TEAL?aliases[t]:t;
    rad_night=0;
    memcpy(ui_pal,theme_pal[TH_GRAPHITE],sizeof ui_pal);
    const uint16_t *p=theme_pal[ui_signal_theme()];
    uint16_t c=ui_accent(rad_theme);
    ui_pal[K_ACCENT]=ui_pal[K_CUR]=c;
    ui_pal[K_CYAN]=rad_theme>=TH_TEAL ? aa_mix(c,0xffff,12) : p[K_CYAN];
    ui_pal[K_FILL]=rad_theme>=TH_TEAL ? aa_mix(c,0,3) : p[K_FILL];
    ui_pal[K_SHADE]=rad_theme>=TH_GOLD ? aa_mix(c,ui_pal[K_SCOPE],5) : p[K_SHADE];
    ui_pal[K_WF]=p[K_WF]; ui_pal[K_WFHI]=p[K_WFHI];
    rad_ui_fresh();
}
void ui_stack_clear(void) { sp = 0; }      /* v97: M.SCOPE's view-screen cycle - EXIT from any of them = home */
/* Preserve the external layout contract. Built-in editors use a shared
 * track for bounded levels, two aligned keys for precision parameters,
 * and a distinct pair of cursor controls only for digit-by-digit editing. */
static void editor_geometry(void)
{
    struct uiscr *screen=&ui_scr[SC_EDIT];
    if (screen->sd) return;
    int lo,hi,cursor;
    int digits=bi_edit_range(&lo,&hi,&cursor);
    int rail=bi_rail_edit();
    for (int i=0;i<screen->n;++i) {
        struct uiw *w=&screen->w[i];
        if (w->bind==B_EDIT_VALUE) w->h=rail?140:62;
        if (w->bind==B_EDIT_HELP) w->y=rail?180:96;
        if (w->type!=W_KEY) continue;
        int col=w->tap==A_EDIT_DEC?0:w->tap==A_EDIT_LEFT?1:
                w->tap==A_EDIT_RIGHT?2:w->tap==A_EDIT_INC?3:-1;
        if (col<0) continue;
        if (rail || (!digits && (col==1 || col==2))) {
            w->x=w->y=w->w=w->h=0;
        } else {
            w->x=digits?8+118*col:col?243:8;
            w->y=132;
            w->w=digits?110:229;
            w->h=80;
        }
    }
}
/* Derive the hit targets and the drawing list together, only for the
 * built-in forms. Restore the standard template before the next text field
 * or multi-page choice. The keyboard still owns the full ASCII layout. */
static void form_geometry(int s)
{
    static uint8_t changed[2];
    int num=s==SC_KBD;
    struct uiscr *screen=&ui_scr[s];
    if (screen->sd) return;
    if (changed[num]) {
        char err[64];
        const char *layout=builtin(num?"KBD.LAY":"CHOICE.LAY");
        if (!layout || parse_layout(layout,screen,err,sizeof err)) return;
        changed[num]=0;
    }
    if (!(num?bi_id_keyboard():bi_short_choice())) return;
    int kept=0;
    for (int i=0;i<screen->n;i++) {
        struct uiw *w=&screen->w[i];
        int a=w->tap;
        if (num) {
            if (a==A_KBD_KEY) {
                int n=w->targ;
                if ((unsigned)n>=10) continue;
                w->x=2+96*(n%5); w->w=92;
                w->y=66+76*(n/5); w->h=71;
            } else if (a==A_KBD_PAGE || a==A_KBD_SHIFT || a==A_KBD_SPACE) {
                continue;
            } else if (a==A_KBD_DEL || a==A_EDIT_CANCEL || a==A_EDIT_OK) {
                w->x=a==A_KBD_DEL?2:a==A_EDIT_CANCEL?162:322;
                w->y=238; w->w=156; w->h=32;
            }
        } else {
            if (w->bind==B_PAGE || a==A_MENU_PREV || a==A_MENU_NEXT) continue;
            if (w->bind==B_EDIT_NAME) w->w=464;
            if (a==A_EDIT_CANCEL || a==A_EDIT_OK) {
                w->x=a==A_EDIT_CANCEL?8:243; w->w=229;
            }
        }
        if (kept!=i) screen->w[kept]=*w;
        kept++;
    }
    screen->n=kept;
    changed[num]=1;
}
void ui_go(int s)
{
    /* Keep legacy numeric screen IDs stable, including for SD layouts. */
    if (s == SC_METER) s = SC_MAIN;
#if BI_OWNER_BENCH
    if (s==SC_FIL && owner_dv_selected()) { ui_action(A_GROUP_OPEN,PORT_VOICE,0); return; }
#endif
    if (!XVTR_ENABLED && s == SC_XVTR) return;
    if (s < 0 || s >= SC_N) return;
    if (!loaded) ui_load();
    if (ui_cur==SC_FREQ && s!=SC_FREQ && bi_aprs_input) {
        bi_aprs_input=0;
        /* Do not leave an APRS keypad on the return stack as a VFO keypad. */
        if (s!=SC_CHOICE && sp && stack[sp-1]==SC_CHOICE) ui_action(A_BACK,0,0);
    }
    if ((ui_cur==SC_CHOICE || ui_cur==SC_EDIT || ui_cur==SC_KBD) &&
        s!=ui_cur && s!=SC_KBD && !bi_aprs_input) {
        /* Cancel pops the editor. A direct shortcut still needs its destination. */
        if (bi_cancel_preview() && s == ui_cur) return;
    }
    if (rad_mpop && s != ui_cur) rad_mpop_close();                 /* v24: the MULTI pop-up belongs to the screen it opened on */
    if(av_active() && s!=ui_cur)av_close();
    int from_dg = ui_cur;                                           /* (M3) */
    if (s != ui_cur) {
        if (s == ui_home || s == SC_SCOPE) sp = 0;                  /* (home and SCOPE: nothing to go back to) */
        else if (sp < 6 && ui_cur != s &&
                 !((ui_cur==SC_DIGI || ui_cur==SC_DGIMG) && (s==SC_DIGI || s==SC_DGIMG))) {
            /* Text and image decoders share one navigation level. */
            positions[sp]=(struct nav_state){rad_menu_page,set_grp,rad_sel,rad_fn_page,ui_home,owner_rx_tab};
            stack[sp++]=ui_cur;
        }
    }
    {
        int from = ui_cur, menu_from = from == SC_MENU || from == SC_GROUP || from == SC_EDIT || from == SC_XVTR || from == SC_CHOICE || from == SC_KBD;
        int menu_to = s == SC_MENU || s == SC_GROUP || s == SC_EDIT || s == SC_XVTR || s == SC_CHOICE || s == SC_KBD;
        ui_cur = s;
        if (s==SC_EDIT) editor_geometry();
        if (s==SC_CHOICE || s==SC_KBD) form_geometry(s);
        if (s == SC_GROUP && from == SC_MENU) { rad_sel = 0; rad_menu_page = 0; }
        if (s == SC_MENU) { rad_sel = from == SC_GROUP && bi_menu_index(set_grp) >= 0 ? set_grp : 0; rad_menu_page = bi_menu_index(rad_sel)/BI_MENU_ROWS; }
        if (menu_from && !menu_to && set_dirty) {                   /* leaving the menu: flush pending edits to the owner store */
            char why[64];
            if (set_save(why, sizeof why)) rad_say("settings NOT kept: %s", why); else rad_say("settings saved");
        }
    }
    if (from_dg != s) dgv_screen(from_dg, s);                       /* M3: the decoder starts / stops with the DIGI screen (dgview.c) */
    if (from_dg != s) datv_screen(from_dg, s);                      /* 20261219: the DATV receiver starts / stops with its screen (datvview.c) */
    if (from_dg != s) fdvw_screen(from_dg, s);                      /* 20261218: FreeDV starts / stops with the FDV screen (fdview.c) */
    if (from_dg != s) pmr_screen(from_dg, s);                       /* 20261218: the PMR446 screen (pmr.c) */
    if (from_dg != s) { motion_screen(from_dg, s); gnssv_screen(from_dg, s); }   /* 20261220: the MOTION / GPS screens hold the accelerometer / the receiver (motion.c, gnssview.c) */
    rad_view = s == SC_SCOPE;
    rad_overlay = s == SC_BAND ? 1 : s == SC_MENU ? 2 : s == SC_FREQ ? 3 : s == SC_XVTR ? 4 : s == SC_GROUP ? 5 : s == SC_EDIT ? 6 : s == SC_CHOICE ? 7 : s == SC_FUNC ? 8 : s == SC_KBD ? 9 : s == SC_MODE ? 10 : s == SC_FIL ? 11 : s == SC_DGMODE || s == SC_DGSUB ? 12 : s == SC_PMR ? 13 : 0;   /* (v24: FUNCTION 8: the dial does not tune there; v04: the keyboard 9) */
    if (s == SC_FUNC) { rad_fn_page=0; rad_sel=0; }
    if (s == SC_BAND) {
        int c=xvtr_band_cur(), r=owner_rx_index(rad_hz);
        owner_rx_tab=!ui_scr[s].sd && c<0 && r>=0;
        rad_sel=owner_rx_tab?r:c>=0?c:0;
    }
    if (s == SC_MODE) { rad_sel = 0; for (int i = 0; i < MIF_NMODES; i++) if (sheet_mode[i] == rad_mode) rad_sel = i; }
#if BI_OWNER_BENCH
    if (s==SC_MODE && !ui_scr[s].sd) {
        int i=mode_current();
        rad_sel=i<0?0:i;
    } else if (s==SC_MODE && owner_dv_selected())
        for (int i=0;i<MIF_NMODES;i++) if (sheet_mode[i]==MIF_DV) rad_sel=i;
#endif
    if (s == SC_FIL) rad_sel = rad_fil >= 1 && rad_fil <= 3 ? rad_fil - 1 : 1;
    if (s == SC_DGMODE) rad_sel = dgv_mode_index();
    if (s == SC_DGSUB) rad_sel = dgv_sub_index();                       /* (v27: the Q65 period / submode in use) */                     /* (20261218: the decoder in use) */
    if (ui_err[0] && (ui_is_home(s) || s == SC_SCOPE)) rad_say("%s", ui_err);
    rad_ui_fresh();
}

/* ---------------------------------------------------------------- frequency entry, transverter profiles (shown; edited in 0.8J's menu) */
static char ent[12]; static int ent_n;
static uint32_t ent_hz(uint32_t unit)       /* the typed number x unit, 0 = nothing valid */
{
    uint64_t v = 0, frac = 0, div = 1; int dot = 0;
    for (int i = 0; i < ent_n; i++) {
        if (ent[i] == '.') { dot = 1; continue; }
        if (dot) { if (div < 1000000000u) { frac = frac * 10 + (uint64_t)(ent[i] - '0'); div *= 10; } }
        else v = v * 10 + (uint64_t)(ent[i] - '0');
    }
    v = v * unit + frac * unit / div;
    return v > MIF_F_MAX ? 0 : (uint32_t)v;
}
#define xv ui_xv                            /* (the profiles live in m_settings.c) */
#define xv_cur ui_xv_cur
static void khz_text(uint32_t k, char *o, int cap) { if (!k) snprintf_(o, cap, "-"); else snprintf_(o, cap, "%u.%03u MHz", k / 1000u, k % 1000u); }
static uint64_t ent_hz64(uint64_t unit)     /* 20261218v30: ent_hz without the radio's limit (the RF of an active TRV band), 0 = nothing valid */
{
    uint64_t v = 0, frac = 0, div = 1; int dot = 0;
    for (int i = 0; i < ent_n; i++) {
        if (ent[i] == '.') { dot = 1; continue; }
        if (dot) { if (div < 1000000000u) { frac = frac * 10 + (uint64_t)(ent[i] - '0'); div *= 10; } }
        else v = v * 10 + (uint64_t)(ent[i] - '0');
    }
    v = v * unit + frac * unit / div;
    return v > 999999999999ull ? 0 : v;
}

/* ---------------------------------------------------------------- binds */
/* 20261218: the pass band of filter fil (1..3) in mode as audio edges, Hz (the RT-core's table, rtcore/rx.c MD[], as data): SSB
 * lo .. hi above the carrier; CW / RTTY FIL2 / FIL3 centred on the pitch / 2210 Hz; AM / FM / DV centred on 0. Returns 2 = centred
 * on the carrier (AM / FM / DV), 1 = audio edges, 0 = no filter choice (WFM) */
int rad_fil_edges(int mode, int fil, int *lo, int *hi)
{
    static const int16_t ssb[3][2] = { { 0, 3000 }, { 300, 2700 }, { 600, 2400 } }, rtty[3][2] = { { 1000, 3400 }, { 1960, 2460 }, { 2085, 2335 } };
    static const int16_t cw[3] = { 1200, 500, 250 }, am[3] = { 4500, 3000, 1500 }, fm[3] = { 7500, 5000, 3500 };
    int f = (fil >= 1 && fil <= 3 ? fil : 2) - 1, p = 600; /* rtcore RX pitch, distinct from the adjustable keyer side tone */
    switch (mode) {
    case MIF_LSB: case MIF_USB: case MIF_USBD: *lo = ssb[f][0]; *hi = ssb[f][1]; return 1;
    case MIF_CW: case MIF_CWR: if (!f) { *lo = 300; *hi = 1500; } else { *lo = p - cw[f] / 2; *hi = p + cw[f] / 2; } return 1;
    case MIF_RTTY: case MIF_RTTYR: *lo = rtty[f][0]; *hi = rtty[f][1]; return 1;
    case MIF_AM: *lo = -am[f]; *hi = am[f]; return 2;
    case MIF_FM: case MIF_DV: *lo = -fm[f]; *hi = fm[f]; return 2;
    default: *lo = *hi = 0; return 0;
    }
}
int rad_pass_edges(int *lo,int *hi)
{
    if(!rad_fil_edges(rad_mode,rad_fil,lo,hi)) return 0;
    if ((rad_width || rad_shift) && rad_mode!=MIF_FM && rad_mode!=MIF_DV) {
        int w=rad_width?rad_width:*hi-*lo, s=rad_shift;
        pbt45_edges((*lo+*hi)/2,rad_mode==MIF_AM,&w,&s,lo,hi);
    }
    return 1;
}
/* CH is nominal spacing, never the analogue FIL or a measured -3 dB
 * width. Decode uses the independent IQ2 stream and protocol filters.
 * Keep the analogue VFO/filter intact, including across a saved session. */
static int dv_channel(void)
{
#if BI_OWNER_BENCH
    int m=owner_dv_selected();
    if (m) return (m==VDS || m==VNX)?6250:12500;
#endif
    return 0;
}
int rad_fil_hz(void)                        /* display span of the pass band or selected digital channel */
{
    int lo, hi;
    int channel=dv_channel();
    if (channel) return channel;
    if (rad_width) return rad_width;
    rad_fil_edges(rad_mode, rad_fil, &lo, &hi);
    return hi - lo;
}
static void width_text(int w, char *o, int cap)     /* "2.4k", "500", "15k" (a chip, a tile) */
{
    if (w <= 0) snprintf_(o, cap, "--");
    else if (w < 1000) snprintf_(o, cap, "%d", w);
    else if (w >= 10000 && w % 1000 == 0) snprintf_(o, cap, "%dk", w / 1000);
    else if (w % 100) snprintf_(o, cap, "%d.%02dk", w / 1000, w % 1000 / 10);
    else snprintf_(o, cap, "%d.%dk", w / 1000, w % 1000 / 100);
}
static void tick_text(int i, char *o, int cap)      /* the 3D scale's labels 0..4 (left edge .. right edge): MHz below 1 GHz, offsets from it */
{
    int64_t spn = rad_span_hz(rad_span), off = (i - 2) * spn / 4;
    uint64_t f = rad_disp_hz();
    if (!rad_on || !rad_scope) { o[0] = 0; return; }
    if (f >= 1000000000ull) {
        int64_t a = off < 0 ? -off : off; const char *u = i == 0 || i == 4 ? " kHz" : "";
        if (!off) snprintf_(o, cap, "0");
        else if (a % 1000) snprintf_(o, cap, "%c%d.%d%s", off < 0 ? '-' : '+', (int)(a / 1000), (int)(a % 1000 / 100), u);
        else snprintf_(o, cap, "%c%d%s", off < 0 ? '-' : '+', (int)(a / 1000), u);
        return;
    }
    f = (uint64_t)((int64_t)f + off);
    if (spn%4000 || f % 1000u >= 100u) snprintf_(o, cap, "%u.%03u%u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u), (unsigned)(f % 1000u / 100u));
    else snprintf_(o, cap, "%u.%03u", (unsigned)(f / 1000000u), (unsigned)(f / 1000u % 1000u));
}
#define span_hz_of rad_span_hz
static void mhz_edge(uint64_t hz, char *o, int cap) { uint32_t k = (uint32_t)(hz / 1000u), h = (uint32_t)(hz % 1000u); snprintf_(o, cap, "%u %03u.%02u", k / 1000u, k % 1000u, h / 10u); }   /* (v08: 10 Hz; 20261218v30: 64 bit) */
static int fn_tile(int i, char *o, int cap);   /* v24 (below) */
int ui_bind_text(int b, int arg, char *o, int cap)
{
    static const char agcc[4] = { 'O', 'F', 'M', 'S' };
    uint32_t e;
    o[0] = 0;
    if ((b==B_FILW || b==B_FILTER) && dv_channel()) {
        snprintf_(o,cap,"%s",dv_channel()==6250?"CH 6.25k":"CH 12.5k");
        return 0;
    }
    switch (b) {
#if BI_OWNER_BENCH
    case B_MODE:
        if (owner_dv_selected() && !fdvw_running()) { snprintf_(o,cap,"%s",owner_dv_name());return 0; }
        snprintf_(o,cap,"%s",fdvw_running()?"FDV":rad_mname[rad_mode]);return 0;
#else
    case B_MODE: snprintf_(o, cap, "%s", fdvw_running() ? "FDV" : rad_mname[rad_mode]); return 0;   /* (20261218: FreeDV on USB = "FDV") */      /* (20261218: also while the receiver is not running - the chip always shows its value) */
#endif
    case B_MODE_SUB: snprintf_(o, cap, "%s . FIL%d", rad_mname[rad_other.mode], rad_other.fil); return 0;
    case B_FILTER: if (rad_on) { char wt[16]; width_text(rad_fil_hz(),wt,sizeof wt); snprintf_(o, cap, "FIL%d %s", rad_fil, wt); } return 0;
    case B_FIL_SUB: snprintf_(o, cap, "FIL%d", rad_other.fil); return 0;
    case B_AGC: if (rad_on) snprintf_(o, cap, "AGC-%c", agcc[rad_agc & 3]); return rad_agc == 0;
    case B_PAMP: if (rad_on) snprintf_(o, cap, "%s%s", rfp_preamp() == 2 ? "P.AMP2" : rfp_preamp() ? "P.AMP1" : rfp_att() ? "" : "P.AMP-", rfp_att() ? (rfp_preamp() ? " ATT" : "ATT") : "");   /* (20261220 v70: P.AMP2) */
                 return rfp_preamp() || rfp_att();
    case B_FLAGS: snprintf_(o, cap, "%s%s%s", rad_nb ? "NB " : "", rad_nr ? "NR " : "", rad_muted ? "MUTE" : ""); return rad_muted;
    case B_VD: { int v_ = rad_supply_mv(0); if (v_) snprintf_(o, cap, "%u.%uV", (unsigned)v_ / 1000u, (unsigned)v_ % 1000u / 100u); } return 0;     /* "vin": the DC jack, on the pack alone the pack (20261222v94) */
    case B_POP_NAME: case B_POP_VALUE: case B_POP_LEVEL: {          /* the knob popup (POPUP.LAY): name, value, level per mille */
        static const char *const nm[6] = { "", "VOLUME", "RF GAIN", "SQUELCH", "PBT SHIFT", "PBT WIDTH" };
        int k = rad_pop_kind, lvl = 0;
        if (b == B_POP_NAME) { snprintf_(o, cap, "%s", nm[k < 0 || k > 5 ? 0 : k]); return 0; }
        switch (k) {
        case 1: case 2: case 3: {
            int pct=rad_percent(k==1?rad_af:k==2?rad_rf:rad_sql);
            snprintf_(o,cap,"%d%%",pct);
            lvl=pct*10;  /* share the numeric scale even with an AF ceiling */
            break;
        }
        case 4: snprintf_(o, cap, "%s%d Hz", rad_shift > 0 ? "+" : "", rad_shift); lvl = (rad_shift + 1200) * 1000 / 2400; break;
        case 5: { int wd = rad_fil_hz(); if (rad_width) snprintf_(o, cap, "%d Hz", wd); else snprintf_(o, cap, "FIL %d Hz", wd); lvl = wd * 1000 / (rad_mode == MIF_AM ? 9000 : rad_mode == MIF_FM ? 15000 : 3600); } break;
        default: break;
        }
        if (b == B_POP_VALUE) return 0;
        o[0] = 0;
        return lvl < 0 ? 0 : lvl > 1000 ? 1000 : lvl; }
    case B_KNOB:                                                    /* the AF/RF/SQL knob: what it sets now and its value; lit 3 s after use */
        if (!rad_on) return 0;
        if (rad_kfn == RAD_KF_RF) snprintf_(o,cap,"RF %d%%",rad_percent(rad_rf));
        else if (rad_kfn == RAD_KF_SQL) snprintf_(o,cap,"SQL %d%%",rad_percent(rad_sql));
        else snprintf_(o,cap,"AF %d%%",rad_percent(rad_af));
        return rad_knob_t && ms_now() - rad_knob_t < 3000u;
    case B_VDPA: { int v = power_vd_mv(); if (v >= 0) snprintf_(o, cap, "Vd %d.%dV", v / 1000, v % 1000 / 100); else snprintf_(o, cap, "Vd --"); } return 0;
    case B_IIN: {                                                   /* the charger's input current, 50 mA steps; the battery's, coarse */
        int i = power_iin_ma(), ib = power_ibat_ma();
        if (i >= 0) { i = (i + 25) / 50 * 50; snprintf_(o, cap, "Iin %d.%02dA", i / 1000, i % 1000 / 10); return 1; }
        if (ib >= 0) { snprintf_(o, cap, "Ibat~%d.%dA", ib / 1000, (ib % 1000 + 50) / 100 > 9 ? 9 : (ib % 1000 + 50) / 100); return 1; }
        snprintf_(o, cap, "Iin --");
        return 0; }
    case B_UTC: if (!m_gps_rtc_read(&e)) snprintf_(o, cap, "%02u:%02u UTC", e / 3600u % 24u, e / 60u % 60u); return 0;
    case B_RX: snprintf_(o, cap, "RX"); return 1;
    case B_TX: snprintf_(o, cap, "%s%s", rad_tx_st == 2 && rad_tx_tune ? "TUNE" : "TX", rad_tx_warn_text()[0] ? "!" : ""); return rad_tx_st == 2 ? 2 : rad_tx_en ? 1 : 0;   /* v12: 2 ON, 1 enabled, 0 disabled; v19: "TX!" = outside the standard bands */
    case B_VFO: snprintf_(o, cap, "VFO %c", rad_vfo ? 'B' : 'A'); return 1;
    case B_VFO_SUB: snprintf_(o, cap, "VFO %c", rad_vfo ? 'A' : 'B'); return 0;
    case B_STEP:
        snprintf_(o, cap, "STEP %s", rad_step >= 1000000 ? "1M" : rad_step >= 100000 ? "100k" : rad_step >= 10000 ? "10k" : rad_step >= 1000 ? "1k" : rad_step >= 100 ? "100" : "10");
        return 0;
    case B_RIT: snprintf_(o, cap, "RIT OFF"); return 0;
    case B_BAND: if (xvtr_act >= 0) { snprintf_(o, cap, "%s", ui_xv[xvtr_act].name); return 1; } snprintf_(o, cap, "%s", rad_band >= 0 ? rad_bands[rad_band].name : "--"); return 0;   /* (20261218v30: the TRV band's name) */
    case B_INFO:
        if (rad_tx_warn_text()[0]) { snprintf_(o, cap, "%s", rad_tx_warn_text()); return 1; }   /* v19: while ON outside the standard bands, all the time */
        if (rad_msg[0] && (!rad_on || ms_now() - rad_msg_t < 5000u)) { snprintf_(o, cap, "%s", rad_msg); return 1; }
        if (rad_on) {
            char f[16], pb[24];
            rad_freq_text(rad_other.hz, f, sizeof f);
            if (rad_width || rad_shift) snprintf_(pb, sizeof pb, " %cW%d %cS%d", rad_pbt_fn ? '>' : ' ', rad_width, rad_pbt_fn ? ' ' : '>', rad_shift);
            else pb[0] = 0;
            snprintf_(o, cap, "%c %s %s  step %s%s", rad_vfo ? 'A' : 'B', f, rad_mname[rad_other.mode], rad_step_text(rad_step), pb);
        }
        return 0;
    case B_MSG: if (rad_msg[0] && ms_now() - rad_msg_t < 5000u) snprintf_(o, cap, "%s", rad_msg); return 1;
    case B_METER_VALUE:
        if (rad_on) { char s[24]; rad_meter_value_text(s, sizeof s); snprintf_(o, cap, "%s %s", s, rad_kfn == RAD_KF_AF ? ">AF" : rad_kfn == RAD_KF_RF ? ">RF" : ">SQL"); }
        return 0;
    case B_SMETER: if (rad_on) rad_meter_value_text(o, cap); return 0;
    case B_METER_NAME: snprintf_(o, cap, "%s", meter_defs[rad_meter_shown()].name); return 0;
    case B_FREQ_MAIN: rad_freq_text64(rad_disp_hz(), o, cap); return mif_held();     /* (v07: shown also while the receiver is not running: dimmed; 20261218v30: the RF of a TRV band) */
    case B_FREQ_SUB: if (rad_on) rad_freq_text(rad_other.hz, o, cap); return 0;
    case B_SCOPE_LO: case B_SCOPE_HI:
        if (rad_on && rad_scope) mhz_edge((uint64_t)((int64_t)rad_disp_hz() + (b == B_SCOPE_HI ? 1 : -1) * span_hz_of(rad_span) / 2), o, cap);   /* (20261218v30: the RF of a TRV band) */
        return 0;
    case B_SCOPE_HDR:
        if (!arg && rad_msg[0] && ms_now() - rad_msg_t < 5000u && ui_cur == SC_SCOPE) {     /* (arg 1: never the message) */ snprintf_(o, cap, "%s", rad_msg); if (cap > 39) o[38] = 0; return 1; }
        if (rad_scope) snprintf_(o, cap, "SPAN %s . %s . REF %s%d dB", rad_span_text(rad_span), rad_scope3d ? "3D" : "2D", rad_scope_ref > 0 ? "+" : "", rad_scope_ref);
        else if (!rad_on) o[0] = 0;
        else if (rad_own_dsp()) snprintf_(o, cap, "SCOPE off - tap to start");
        else snprintf_(o, cap, "SCOPE: needs our IF-DSP program");
        return 0;
    case B_PAGE: { int n = rad_menu_count(); snprintf_(o, cap, "page %d / %d", rad_menu_page + 1, (n + 4) / 5); } return 0;
    case B_ENTRY: snprintf_(o, cap, "%s_", ent); return ent_n;
    case B_ENTRY_TUNE: { uint64_t f = xvtr_act >= 0 && !bi_aprs_input ? ent_hz64(1000000u) : ent_hz(1000000u); if (f) {
        uint32_t khz=(uint32_t)(f/1000u);
        snprintf_(o,cap,"%u.%03u.%03u",khz/1000u,khz%1000u,(uint32_t)(f%1000u));
    } else snprintf_(o, cap, "-"); } return 0;   /* (20261218v30: the RF on a TRV band) */
    case B_XVTR_N: snprintf_(o, cap, "PROFILE %d", xv_cur + 1); return 0;
    case B_XVTR_NAME: snprintf_(o, cap, "%s", xv[xv_cur].name); return 0;
    case B_XVTR_RF: khz_text(xv[xv_cur].rf_khz, o, cap); return 0;  /* (20261218v30: the RF the IF stands for; no RF range) */
    case B_XVTR_IF: khz_text(xv[xv_cur].if_khz, o, cap); return 0;
    case B_XVTR_LO: {                                               /* derived: RF - IF (IF - RF: a low-side LO) */
        const struct xvtr *x = &xv[xv_cur];
        if (!x->if_khz || !x->rf_khz || x->if_khz == x->rf_khz) { snprintf_(o, cap, "- (set IF and RF)"); return 0; }
        khz_text(x->rf_khz > x->if_khz ? x->rf_khz - x->if_khz : x->if_khz - x->rf_khz, o, cap);
        if (x->rf_khz < x->if_khz) { int n = ustrlen(o); snprintf_(o + n, cap - n, " (IF - RF)"); }
        return 0; }
    case B_XVTR_ERR: snprintf_(o, cap, "%d Hz", xv[xv_cur].lo_err_hz); return 0;
    case B_XVTR_TXD: if (xv[xv_cur].txdelay_ms) snprintf_(o, cap, "%u ms", xv[xv_cur].txdelay_ms); else snprintf_(o, cap, "off"); return 0;
    case B_XVTR_TX:                                                 /* state 1 = accent: transmit inhibited */
        if (!xvtr_ok(xv_cur)) { snprintf_(o, cap, "- (not a band: set IF and RF)"); return 0; }
        if (xv[xv_cur].pwr_mw < XVTR_MIN_MW) { snprintf_(o, cap, "TX INHIBITED (power limit %u mW)", xv[xv_cur].pwr_mw); return 1; }
        snprintf_(o, cap, "%s, at most %u mW", xvtr_act == xv_cur ? "ACTIVE" : "band", xv[xv_cur].pwr_mw / 100u * 100u); return 0;
    case B_XVTR_PWR: if (xv[xv_cur].pwr_mw) snprintf_(o, cap, "%u mW", xv[xv_cur].pwr_mw); else snprintf_(o, cap, "0 (TX inhibited)"); return 0;
    case B_BANDTILE:                                               /* "name|MHz|mode n/3"; state 1 in use, 2 selected */
        if (arg >= 0 && arg < RAD_NBAND) {
            const struct rad_vfo *v = &rad_stack[arg][rad_stack_pos[arg]];
            uint32_t f = v->hz ? v->hz : rad_bands[arg].def;
            snprintf_(o, cap, "%s|%u.%03u|%s %d/3", rad_bands[arg].name, f / 1000000u, f / 1000u % 1000u, rad_mname[v->hz ? v->mode : rad_bands[arg].mode], rad_stack_pos[arg] + 1);
            return arg == rad_band ? 1 : arg == rad_sel ? 2 : 0;
        }
        return 0;
    case B_THEME: snprintf_(o, cap, "%s", theme_name[rad_theme]); return 0;
    case B_MENU_TILE: set_group_text(arg, o, cap); return arg == rad_sel ? 2 : 0;
    case B_MENU_PATH: { char g[40]; set_group_text(set_grp, g, sizeof g); for (char *p = g; *p; p++) if (*p == '|') *p = 0;
                        snprintf_(o, cap, "MENU > %s", g); } return 0;
    case B_EDIT_NAME: case B_EDIT_VALUE: case B_EDIT_HELP: {
        char n[48], v[48], h[64];
        set_edit_texts(n, v, h, 48);
        snprintf_(o, cap, "%s", b == B_EDIT_NAME ? n : b == B_EDIT_VALUE ? v : h); }
        return 0;
    case B_DSP_OWN:                                                 /* "DSP own 21D" / "DSP ICOM": the last word of the allow-list name */
        if (!rad_own_dsp()) { snprintf_(o, cap, "DSP ICOM"); return 0; }
        {
            const char *w = app_dsp_name(), *last = w;
            for (const char *q = w ? w : ""; *q; q++) if (*q == ' ') last = q + 1;
            snprintf_(o, cap, "DSP own %s", w ? last : "(dspcrc)");
        }
        return 1;
    case B_SAVED: snprintf_(o, cap, "%s", set_dirty ? "changed - SAVE or leave the menu" : "saved"); return set_dirty;
    case B_HOME: snprintf_(o, cap, "%s", ui_scr_name[ui_home]); return 0;
    case B_DG_MODE: case B_DG_FREQ: case B_DG_INFO: case B_DG_UTC: case B_DGTILE: case B_DGSUB: case B_DGPAGE: return dgv_bind(b, arg, o, cap);  /* M3 (dgview.c) */
    case B_DATV_FREQ: case B_DATV_SVC: case B_DATV_LOCK: case B_DATV_SR: case B_DATV_FEC: case B_DATV_INFO: case B_DATV_STAT: return datv_bind(b, arg, o, cap);   /* 20261219 (datvview.c) */
    case B_FDV: return fdvw_bind(b, arg, o, cap);                   /* 20261218: FreeDV (fdview.c) */
    case B_APRS: return aprsv_bind(b, arg, o, cap);                 /* 20261218 (aprsview.c) */
    case B_KBD_KEY: case B_KBD_TEXT: case B_KBD_COUNT: case B_KBD_SHIFT: case B_KBD_PAGE: case B_KBD_SHOW: return kbd_bind(b, arg, o, cap);   /* v04 (menu.c) */
    case B_PMR: return pmr_bind(arg, o, cap);                       /* 20261218: the PMR446 screen (pmr.c) */
    case B_ACCEL: return motion_bind(arg, o, cap);                  /* 20261220 (motion.c) */
    case B_GNSS: return gnssv_bind(arg, o, cap);                    /* 20261220 (gnssview.c) */
    case B_FILW: width_text(rad_fil_hz(), o, cap); return 0;                   /* 20261218: the filter chip "2.4k" (always, as the mode chip) */                      /* 20261218: the filter chip "2.4k" */
    case B_TXPWR: snprintf_(o, cap, "RF %d%%", rad_tx_pct); return 0;                       /* the RF power setting (MENU > RF power, %) */
    case B_BATT: {                                                                            /* text "87%" / "DC" / "USB"; state: the level 0..100, -1 none */
        int pct = -1, chg = 0, src = 0, pk = rad_batt(&pct, &chg, &src);
        if (pk < 0) { snprintf_(o, cap, "--"); return -1; }
        if (pk == 0) { snprintf_(o, cap, "%s", src == 5 ? "DC" : src ? "USB" : "--"); return -1; }
        if (pct < 0) snprintf_(o, cap, "--%%%s", chg == 1 ? "+" : ""); else snprintf_(o, cap, "%d%%%s", pct, chg == 1 ? "+" : "");   /* ("+": charging, drawn in the glyph) */
        return pk == 1 ? 0 : pct < 0 ? -2 : pct; }   /* (-2: a pack, level not known: no glyph) */
    case B_SCOPE_TICK: tick_text(arg, o, cap); return 0;
    case B_MODETILE:
#if BI_OWNER_BENCH
        if (ui_cur==SC_MODE && !ui_scr[SC_MODE].sd) {
            if ((unsigned)arg>=OWNER_MODE_N) return 0;
            snprintf_(o,cap,"%s",arg<MODE_VOICE ? rad_mname[compact_mode[arg]] : compact_extra[arg-MODE_VOICE]);
            return arg==mode_current()?1:arg==rad_sel?2:0;
        }
#endif
        if (arg==MIF_NMODES+1 || arg==MIF_NMODES+2) {
            snprintf_(o,cap,"%s",arg==MIF_NMODES+1 ? "FT8/4" : "DIGI");
            return arg==rad_sel?2:0;
        }
        if (arg == MIF_NMODES) { snprintf_(o, cap, "PMR"); return arg == rad_sel ? 2 : 0; }   /* 20261218: the PMR446 screen (pmr.c) */
        if (arg < 0 || arg >= MIF_NMODES) return 0;
        {
            int m = sheet_mode[arg];
#if BI_OWNER_BENCH
            if (m==MIF_DV) {
                snprintf_(o,cap,"%s|%s",owner_dv_selected()?owner_dv_name():"DV",bi_zh?"数字语音":"Voice");
                return owner_dv_selected()?1:arg==rad_sel?2:0;
            }
            if (m==MIF_FM && owner_dv_selected()) { snprintf_(o,cap,"FM"); return arg==rad_sel?2:0; }
#endif
            snprintf_(o,cap,"%s",rad_mname[m]);
            return m == rad_mode ? 1 : arg == rad_sel ? 2 : 0;
        }
    case B_FILTILE: {                                                                         /* "2.4k|300 - 2700 Hz"; state 1 in use, 2 selected */
        int lo, hi, k = rad_fil_edges(rad_mode, arg + 1, &lo, &hi); char wt[12];
        if (arg < 0 || arg > 2) return 0;
        width_text(hi - lo, wt, sizeof wt);
        if (k == 2) snprintf_(o, cap, "%s|+/- %d Hz", wt, hi);
        else if (k == 1) snprintf_(o, cap, "%s|%d - %d Hz", wt, lo, hi);
        else snprintf_(o, cap, "--|no filter choice");
        return arg + 1 == rad_fil && !rad_width ? 1 : arg == rad_sel ? 2 : 0; }
    case B_VFOIND: {                                                                          /* 20261218: "SPLIT  RIT +0.12  XFC" - only what is on (home screen B) */
        int n = 0; const char *r = rad_rit_text(); o[0] = 0;
        if (rec_ui_on) { n = rec_ui_ind(o, cap); if (n < 0) n = 0; }           /* 20261225 (issue 7): "REC 0:01:23" / "PLAY 0:00:12" first */
        if (rad_split) n += snprintf_(o + n, cap - n, "%sSPLIT", n ? "  " : "");
        if (r && r[0]) n += snprintf_(o + n, cap - n, "%s%s", n ? "  " : "", r);
        if (rad_xfc) n += snprintf_(o + n, cap - n, "%sXFC", n ? "  " : "");
        if (xvtr_act >= 0) n += snprintf_(o + n, cap - n, "%sTRV %s", n ? "  " : "", ui_xv[xvtr_act].name);   /* 20261218v30: the TRV band in use */
        return 0;
    }
    case B_RDS: {   /* 20261218v33 (home screen B): RDS in WFM on the rows of vfo.ind (rds:0) and msg (rds:1); their own text comes first */
        int st = ui_bind_text(arg ? B_MSG : B_VFOIND, 0, o, cap);
        if (o[0] || rad_mode != MIF_WFM || !rad_on) return st;
        dg_rds_line(arg, o, cap);
        return st;
    }
    case B_BANDSHEET:
        if (owner_rx_tab && ui_cur==SC_BAND && (unsigned)arg<15) {
            const struct owner_rx_band *p=owner_rx_bands+arg;
            uint32_t f=owner_rx_last(arg);
            snprintf_(o,cap,"%s|%u.%03u %s",bi_zh?p->zh:p->en,f/1000000u,f/1000u%1000u,rad_mname[p->mode]);
            return arg==owner_rx_index(rad_hz) && rad_band_of(rad_hz)<0 ? 1 : arg==rad_sel ? 2 : 0;
        }
        if (arg >= 0 && arg < RAD_NBAND) {
            const struct rad_vfo *v = &rad_stack[arg][rad_stack_pos[arg]];
            uint32_t f = v->hz ? v->hz : rad_bands[arg].def;
            snprintf_(o, cap, "%s|%u.%03u %s", rad_bands[arg].name, f / 1000000u, f / 1000u % 1000u, rad_mname[v->hz ? v->mode : rad_bands[arg].mode]);
            return arg == xvtr_band_cur() ? 1 : arg == rad_sel ? 2 : 0;
        }
        if (arg >= XVTR_BAND0 && arg < XVTR_NSHEET && xvtr_ok(arg - XVTR_BAND0)) {             /* 20261218v30: a TRV band "10G|10368.100 USB" (its RF) */
            int p = arg - XVTR_BAND0; const struct rad_vfo *v = xvtr_reg(p);
            uint64_t f = (uint64_t)((int64_t)(v->hz ? v->hz : ui_xv[p].if_khz * 1000u) + xvtr_offset_hz(p));
            uint32_t k = (uint32_t)(f / 1000u);
            snprintf_(o, cap, "%s|%u.%03u %s", ui_xv[p].name, k / 1000u, k % 1000u, rad_mname[v->hz ? v->mode : MIF_USB]);
            return arg == xvtr_band_cur() ? 1 : arg == rad_sel ? 2 : 0;
        }
        return 0;                                                   /* (an unused profile: no tile, view.c) */
    case B_MUTE: return rad_muted;
    case B_NB: return rad_nb;
    case B_NR: return rad_nr;
    case B_PRE: return rfp_preamp();
    case B_ATT: return rfp_att();
    case B_SCOPE_ON: return rad_scope;
    case B_3D: return rad_scope3d;
    case B_NIGHT: return rad_night;
    case B_ON: return rad_on;
    case B_SELBAND: return rad_sel;
    case B_FN_TILE: { int on = fn_tile(arg, o, cap); return on ? 1 : arg == rad_sel ? 2 : 0; }   /* v24: state 1 on, 2 selected (MULTI) */
    case B_MPOP_TITLE: snprintf_(o, cap, "%s", ui_cur == SC_SCOPE ? "MULTI - scope" : "MULTI"); return 0;
    case B_MPOP_NAME: case B_MPOP_VALUE: {
        char n[40], v[40];
        rad_mpop_row(arg, n, v, sizeof n);
        snprintf_(o, cap, "%s", b == B_MPOP_NAME ? n : v);
        return arg == rad_mpop_sel(); }
    /* 20261222v95: the value chips of SCOPE (home-screen style: the value, as short as it reads; the chip of a function that is on is
     * marked by on= in the layout). AGC "AGC F" / "AGC M" / "AGC S" / "AGC off" (state: off); P.AMP "P.AMP1" / "P.AMP2" / "ATT" /
     * "P1 ATT" / "P.AMP" dimmed (state: either on); the span "48k" / "100k" / "1M"; the view "2D" / "3D" */
    case B_AGCV: { static const char *const a[4] = { "AGC off", "AGC F", "AGC M", "AGC S" }; snprintf_(o, cap, "%s", a[rad_agc & 3]); return rad_agc == 0; }
    case B_PAMPV: { int p = rfp_preamp(), at = rfp_att();
        if (p && at) snprintf_(o, cap, "P%d ATT", p); else if (p) snprintf_(o, cap, "P.AMP%d", p); else snprintf_(o, cap, "%s", at ? "ATT" : "P.AMP");   /* (off: the name, dimmed by view.c) */
        return p || at; }
    case B_SPANV: { const char *t = rad_span_text(rad_span); int n = 0, mhz;
        while (t[n] && t[n] != ' ' && n < cap - 2) { o[n] = t[n]; n++; }
        mhz = t[n] == ' ' && t[n + 1] == 'M';
        o[n] = mhz ? 'M' : 'k'; o[n + 1] = 0;
        return rad_scope; }
    case B_VIEWV: snprintf_(o, cap, "%s", rad_scope3d ? "3D" : "2D"); return rad_scope3d;
    case B_METER_LINE:                                              /* the METER screen's bottom line: transmitting = the TX meters, else as home's message line */
        if (rad_tx_st == 2) {
            static const uint8_t m[5] = { MT_PO, MT_SWR, MT_ALC, MT_ID, MT_VDPA }; int n = 0;
            for (int i = 0; i < 5 && n < cap - 1; i++) { char v[24]; rad_meter_text_of(m[i], v, sizeof v); n += snprintf_(o + n, cap - n, "%s%s", i ? "   " : "", v); }
            return 0;
        }
        { int st = ui_bind_text(B_RDS, 1, o, cap); if (!o[0]) { ui_bind_text(B_VFOIND, 0, o, cap); st = 1; } return st; }
    default: return 0;
    }
}

/* ---------------------------------------------------------------- v24: the FUNCTION tiles (FUNC.LAY: fn.tile:N / fn.go:N; MULTI turns
 * select, push runs the selected one): "NAME|state", returns 1 when the function is on */
/* FM puts APRS and AUTO BCN on the original two first-page cells.
 * The two displaced functions move to the same cells on page 2. */
int owner_fn_id(int slot)
{
    if (ui_scr[SC_FUNC].sd) return slot;
    int swap = rad_mode==MIF_FM && (slot==3 || slot==4);
    return slot+((rad_fn_page!=swap)?RAD_FN_N:0);
}
static int fn_tile(int i, char *o, int cap)
{
    if ((unsigned)i>=RAD_FN_N) { o[0]=0;return 0; }
    i=owner_fn_id(i);
    static const char agcn[4][5] = { "OFF", "FAST", "MID", "SLOW" };
    switch (i) {
    case 0: snprintf_(o, cap, "P.AMP|%s", rfp_preamp() ? "ON" : "OFF"); return rfp_preamp() != 0;
    case 1: snprintf_(o, cap, "ATT|%s", rfp_att() ? "ON" : "OFF"); return rfp_att() != 0;
    case 2: snprintf_(o, cap, "NB|%s", rad_nb ? "ON" : "OFF"); return rad_nb;
    case 3: snprintf_(o, cap, "NR|%s", rad_nr ? "ON" : "OFF"); return rad_nr;
    case 4: snprintf_(o, cap, "AGC|%s", agcn[rad_agc & 3]); return 0;
    case 5:
#if BI_OWNER_BENCH
        if (dv_channel()) { snprintf_(o,cap,"%s|%s",owner_dv_name(),dv_channel()==6250?"CH 6.25k":"CH 12.5k");return 0; }
#endif
        { char wt[16]; width_text(rad_fil_hz(),wt,sizeof wt); snprintf_(o, cap, "FILTER|FIL%d %s", rad_fil, wt); } return 0;
    case 6: snprintf_(o, cap, "MUTE|%s", rad_muted ? "ON" : "OFF"); return rad_muted;
    case 7: snprintf_(o, cap, "VFO A/B|now %c", rad_vfo ? 'B' : 'A'); return 0;
    case 8: snprintf_(o, cap, "SCOPE|%s", rad_scope3d ? "3D" : "2D"); return 0;
    case 9: snprintf_(o, cap, "EQ|TX %s|RX %s", rad_eq_on[0] ? "on" : "off", rad_eq_on[1] ? "on" : "off"); return 0;
    case 10: snprintf_(o,cap,"MAP"); return 0;
    case 11: snprintf_(o,cap,"RX LIST"); return 0;
    case 12: snprintf_(o,cap,"ATV"); return 0;
    case 13: {
        int on=aprs_m_get(0);
        snprintf_(o,cap,"APRS|%s",on?(bi_zh?"仅接收":"RX Only"):"OFF");
        return on;
    }
    case 14: snprintf_(o,cap,"%s|%s",bi_zh?"自动信标":"AUTO BCN",bi_zh?"禁发":"TX OFF"); return 0;
    case 15: snprintf_(o,cap,"FT8/4"); return 0;
    case 16: snprintf_(o,cap,"SSTV"); return 0;
    case 17: snprintf_(o,cap,"CW|DECODE"); return 0;
    case 18: snprintf_(o,cap,"CW|SKIMMER"); return 0;
    case 19: snprintf_(o,cap,"Decode"); return 0;
    default: o[0] = 0; return 0;
    }
}
void rad_fn_go(int i)
{
    static const uint8_t act[RAD_FN_N] = { A_PRE, A_ATT, A_NB, A_NR, A_AGC_NEXT, A_FIL_NEXT, A_MUTE, A_VFO_SWAP, A_SCOPE3D, A_GROUP_OPEN };
    if (ui_cur==SC_FUNC && !ui_scr[SC_FUNC].sd && (i==10 || i==11)) {
        rad_sel=i;
        if(i==11)aprsv_open(1);
        else if(rad_fn_page)owner_pmr_open();
        else rad_quick_open();
        return;
    }
    if (i < 0 || i >= RAD_FN_N) return;
    rad_sel = i;
    i=owner_fn_id(i);
    switch (i) {
    case 10: aprsv_open(5);return;
    case 11: aprsv_open(2);return;
    case 12: av_open();return;
    case 13: aprsv_open(3);return;
    case 14: aprsv_open(4);return;
    case 15: owner_ft_open(0);return;
    case 16: owner_sstv_open();return;
    case 17: cwv_open(0);return;
    case 18: cwv_open(1);return;
    case 19: ui_go(SC_DGMODE);return;
    }
    ui_action(act[i], i == 9 ? 10 : 0, 0);                          /* (9: MENU > Equalizer = group 10) */
}

/* ---------------------------------------------------------------- actions */
const char *ui_na_text = "This";            /* A_NA: what is not available (the key's label) */
int ui_action(int a, int arg, int is_long)
{
    (void)is_long;
    if (bi_aprs_input==2 && (a==A_ENTRY_DIGIT || a==A_ENTRY_DOT || a==A_ENTRY_CLR || a==A_ENTRY_DEL)) bi_aprs_input=1;
    switch (a) {                                                    /* the ones that need no receiver */
    case A_NONE: return 0;
    case A_MENU: ui_go(SC_MENU); return 1;
    case A_SCREEN: if (rad_on || (arg != SC_BAND && arg != SC_SCOPE)) { ui_go(arg); return 1; } break;   /* (BAND / SCOPE: receiver first) */
    case A_BACK: {                                                  /* (a home screen on the stack is the one chosen NOW: the menu may have changed it) */
        if (cwv_exit() || owner_digi_back() || aprsv_back()) return 1;
        if (ui_cur == SC_KBD && set_editing()) { set_edit_cancel(); return 1; }   /* (v04: EXIT / BACK on the keyboard = CANCEL) */
        if (set_group_back()) return 1;                             /* 20261216v05: MENU > Bluetooth > Headset -> MENU > Bluetooth */
        int to = sp ? stack[--sp] : ui_home;
        struct nav_state pos=positions[sp];
        /* EXIT returns to the precise M.SCOPE view that opened the panel.
         * Honour an explicit change of the startup view made in Display. */
        if (ui_is_home(to) && ui_home!=pos.home) to=ui_home;
        int from=ui_cur;
        ui_go(to); if (sp) sp--;
        if (to==SC_BAND) { owner_rx_tab=pos.rx; rad_sel=pos.selection; }
        if (to==SC_FUNC) { rad_fn_page=pos.fn; rad_sel=pos.selection; }
        if (to==SC_GROUP && (from==SC_MOTION || from==SC_GPS || from==SC_MAP || from==SC_APRS || from==SC_DIGI || from==SC_DGIMG)) {
            set_grp=pos.group;
            rad_menu_page=pos.page; rad_sel=pos.selection;
        }
        if (to==SC_MENU && bi_menu_index(pos.selection)>=0) bi_menu_pick(bi_menu_index(pos.selection));
        return 1; }
    case A_TX: rad_tx_pressed(); return 1;
    case A_TUNE: rad_tune_pressed(); return 1;                      /* v12 */
    case A_NA: rad_say("%s not available yet", ui_na_text); return 1;
    case A_RADIO: if (rad_on) rad_ui_stop(); else rad_ui_start(); return 1;
    case A_THEME_NEXT: ui_theme_set(ui_color_id((ui_color_row()+1)%UI_COLOR_COUNT)); return 1;
    case A_HOME_NEXT: ui_home = ui_home == SC_MAIN ? SC_ANALOG : ui_home == SC_ANALOG ? SC_DUAL : SC_MAIN; ui_go(ui_home); return 1;
    case A_METER_PEAK: am_peak_on = !am_peak_on; set_dirty = 1; rad_say("peak needle %s", am_peak_on ? "on" : "off"); rad_view_meter_reset(); rad_ui_mark(); return 1;   /* 20261222v95 */
    case A_MENU_PREV: case A_MENU_NEXT: {
        if (ui_cur == SC_MENU) { bi_menu_flip(a==A_MENU_NEXT?1:-1); return 1; }
        if (bi_update_page()) { if (a == A_MENU_PREV) bi_cancel_task(); return 1; }
        int rows=owner_list_rows();
        int pages=(rad_menu_count()+rows-1)/rows;
        if (!pages) return 1;
        rad_menu_page = (rad_menu_page + (a == A_MENU_NEXT ? 1 : pages - 1)) % pages;
        if (ui_cur == SC_GROUP) rad_sel = rad_menu_page * rows;
        rad_ui_mark(); return 1; }
    case A_XVTR_PREV: xv_cur = (xv_cur + 3) % 4; rad_ui_mark(); return 1;
    case A_XVTR_NEXT: xv_cur = (xv_cur + 1) % 4; rad_ui_mark(); return 1;
    case A_FREQ_ENTRY:
        bi_aprs_input=arg==1 && bi_aprs_choice();
        ent_n=0; ent[0]=0;
        ui_go(SC_FREQ); return 1;
    case A_GROUP_OPEN:
        if (bi_menu_index(arg)<0) return 1;
        if (ui_cur==SC_MENU) rad_sel=arg;
        if (arg==9 && ui_cur==SC_MENU && (rad_mode==MIF_CW || rad_mode==MIF_CWR)) { cwv_open(2);return 1; }
        if (arg==PORT_FT) owner_ft_load();
        if (arg==PORT_PICTURE) { owner_picture_open();return 1; }
        if (arg==PORT_DIGI) { ui_go(SC_DGMODE);return 1; }
        if (arg==PORT_CW || arg==PORT_SKIMMER) { cwv_open(arg==PORT_SKIMMER);return 1; }
        if (arg==PORT_MAP) { aprsv_open(5);return 1; }
        set_grp=arg; ui_go(SC_GROUP);rad_sel=rad_menu_page=0; return 1;
    case A_FN_PAGE:
        if (ui_cur==SC_FUNC && (unsigned)arg<2) {rad_fn_page=arg;rad_sel=0;rad_ui_fresh();}
        return 1;
    case A_FUNC: if (ui_cur == SC_FUNC) ui_action(A_BACK, 0, 0); else ui_go(SC_FUNC); return 1;   /* v24: FUNCTION again = back */
    case A_QUICK: rad_quick_open(); return 1;                       /* v24 */
    case A_MPOP: rad_mpop_push(); return 1;                         /* v24: the MULTI push */
    case A_FN_GO: rad_fn_go(arg); return 1;                         /* v24: a FUNCTION tile */
    case A_DG_SET:
        /* The extra tile opens an RX overlay. Never pass it to the decoder enum. */
        if(ui_cur==SC_DGMODE && !ui_scr[SC_DGMODE].sd &&
           (unsigned)arg<DGV_PAGE && arg+rad_sel/DGV_PAGE*DGV_PAGE==DG_NMODES-DG_FT8) {
            rad_sel=DG_NMODES-DG_FT8;
            av_open(); return 1;
        }
        if (ui_cur==SC_DGMODE && sp && stack[sp-1]!=SC_DIGI && stack[sp-1]!=SC_DGIMG) {
            int index=arg+rad_sel/DGV_PAGE*DGV_PAGE;
            if (index>=0 && index<dgv_ntiles()) {
                ui_action(A_BACK,0,0);
                owner_digi_open(DG_FT8+index);
            }
            return 1;
        }
        return dgv_action(a,arg);
    case A_DG_MODE: case A_DG_BAND: case A_DG_CLR: case A_DG_TIME: case A_DG_SUB: case A_DG_PAGE: return dgv_action(a, arg);     /* M3: the DIGI screen (dgview.c) */
    case A_DATV_SR: case A_DATV_FEC: case A_DATV_INFO: return datv_action(a, arg);    /* 20261219: the DATV screen (datvview.c) */
    case A_FDV: return fdvw_action(a, arg);                         /* 20261218: FreeDV (fdview.c) */
    case A_APRS: return aprsv_action(a, arg);                        /* 20261218: the APRS / MAP screens (aprsview.c) */
    case A_KBD_KEY: case A_KBD_SHIFT: case A_KBD_DEL: case A_KBD_PAGE: case A_KBD_SPACE: case A_KBD_SHOW: return kbd_action(a, arg);   /* v04 (menu.c) */
    case A_EDIT_DEC: set_edit_step(-1); rad_ui_mark(); return 1;
    case A_EDIT_INC: set_edit_step(1); rad_ui_mark(); return 1;
    case A_EDIT_LEFT: set_edit_cursor(-1); rad_ui_mark(); return 1;
    case A_EDIT_RIGHT: set_edit_cursor(1); rad_ui_mark(); return 1;
    case A_EDIT_OK: set_edit_ok(); return 1;
    case A_EDIT_CANCEL: set_edit_cancel(); return 1;
    case A_XVTR_EDIT: if (XVTR_ENABLED) set_xvtr_open(arg); return 1;
    case A_SCOPE_SPEED: {                                          /* the shown view's history speed: 20 -> 10 -> .. -> 0.5 -> 20 */
        int *spd = rad_scope3d ? &rad_3d_speed : &rad_wf_speed;
        *spd = (*spd + 1) % 6; set_dirty = 1;
        rad_say("%s speed %s lines", rad_scope3d ? "3D" : "waterfall", rad_speed_text(*spd)); rad_ui_mark(); }
        return 1;
    case A_LANGUAGE: bi_switch(); return 1;
    case A_CFG_SAVE: { char why[64]; if (bi_update_page()) return 1; if (set_save(why, sizeof why)) rad_say("not saved: %s", why); else bi_request_save(); rad_ui_mark(); } return 1;
    case A_ENTRY_UNIT: case A_ENTRY_ENTER:
        if (!bi_aprs_input) break;
        /* Save the FM target only. QSY is an independent operator action. */
        if (!bi_aprs_set_hz(ent_hz(a==A_ENTRY_UNIT && arg>0?(uint32_t)arg:1000000u))) {
            bi_aprs_input=2; rad_ui_mark(); return 1;
        }
        ent_n=0; ent[0]=0;
        ui_action(A_BACK,0,0);
        if (bi_aprs_choice()) set_edit_cancel();
        return 1;
    case A_ENTRY_DIGIT: if (ent_n < 10) { ent[ent_n++] = (char)('0' + (arg % 10)); ent[ent_n] = 0; } rad_ui_mark(); return 1;
    case A_ENTRY_DOT: { int d = 0; for (int i = 0; i < ent_n; i++) d |= ent[i] == '.'; if (!d && ent_n < 10) { ent[ent_n++] = '.'; ent[ent_n] = 0; } } rad_ui_mark(); return 1;
    case A_ENTRY_DEL: if (ent_n) ent[--ent_n] = 0; rad_ui_mark(); return 1;
    case A_ENTRY_CLR: ent_n = 0; ent[0] = 0; rad_ui_mark(); return 1;
    default: break;
    }
    if (!rad_on) { rad_ui_start(); return 1; }                      /* receiver off: every other action starts it */
    switch (a) {
    case A_MODE_NEXT: rad_mode_next(); break;
    case A_MODE_PREV: for (int i = 0; i < 4; i++) rad_mode_next(); break;
    case A_FIL_NEXT:
        if (dv_channel()) return ui_action(A_GROUP_OPEN,PORT_VOICE,0);
        rad_fil_next(); break;
    case A_FIL_PREV: rad_fil_next(); rad_fil_next(); break;
    case A_AGC_NEXT: rad_agc_next(); break;
    case A_AGC_OFF: rad_agc_set_off(); break;
    case A_PRE: rad_pre_toggle(); break;
    case A_ATT: rad_att_toggle(); break;
    case A_NB: rad_nb_toggle(); break;
    case A_NR: rad_nr_toggle(); break;
    case A_MUTE: rad_mute_toggle(); break;
    case A_KNOB_NEXT: rad_kfn = (rad_kfn + 1) % RAD_KF_N; rad_knob_t = ms_stamp_of(ms_now()); rad_pop(rad_kfn == RAD_KF_RF ? 2 : rad_kfn == RAD_KF_SQL ? 3 : 1); break;
    case A_VFO_SWAP: rad_vfo_swap(); break;
    case A_VFO_COPY: rad_vfo_copy(); break;
    case A_STEP_NEXT: rad_step_next(); break;
    case A_STEP_PREV: rad_step_next(); rad_step_next(); rad_step_next(); break;
    case A_SCOPE:
        if (ui_cur == SC_SCOPE) ui_go(ui_home);                     /* MAIN: back; the panorama keeps running in the home strip */
        else if (rad_scope) ui_go(SC_SCOPE);
        else { rad_scope_set(1); if (rad_scope) ui_go(SC_SCOPE); }  /* (refused with ICOM's IF-DSP program: the message says why; v24: started = the SCOPE screen at once) */
        break;
    case A_SCOPE3D: rad_scope3d = !rad_scope3d; rad_say("scope %s", rad_scope3d ? "3D waterfall" : "2D spectrum + waterfall"); break;
    case A_SPAN_NEXT: rad_span_next(); break;
    case A_REF_NEXT: rad_scope_ref = rad_scope_ref >= 20 ? -10 : rad_scope_ref + 10; rad_say("scope REF %d dB", rad_scope_ref); break;
    case A_METER_NEXT:
        if ((ui_is_home(ui_cur)||ui_cur==SC_SCOPE) && !ui_scr[ui_cur].sd) {
            if (!is_long) bi_pair_open();
            return 1;
        } else rad_meter_sel=(rad_meter_sel+1)%MT_N;
        rad_view_meter_reset();break;
    case A_METER_STYLE: rad_meter_style = !rad_meter_style; rad_view_meter_reset(); break;
    case A_METER_SEL: rad_meter_sel = arg % MT_N; rad_view_meter_reset(); break;
    case A_BAND_STACK: rad_band_pick(xvtr_band_cur()); break;
    case A_BAND_TAB:
        if (ui_cur==SC_BAND && !ui_scr[SC_BAND].sd && (unsigned)arg<2 && owner_rx_tab!=arg) {
            owner_rx_tab=arg;
            int i=arg?owner_rx_index(rad_hz):xvtr_band_cur();
            rad_sel=(unsigned)i<15?i:0;
            rad_ui_fresh();
        }
        return 1;
    case A_BAND_GO: {
        int list=ui_cur==SC_BAND && owner_rx_tab;
        if (!list && arg>=XVTR_BAND0 && !xvtr_ok(arg-XVTR_BAND0)) break;
        if (ui_cur==SC_BAND) ui_action(A_BACK,0,0);
        else ui_go(ui_home);
        if (list) owner_rx_pick(arg); else rad_band_pick(arg);
        break;
    }
    case A_SHEET:                                                   /* 20261218: a home screen B sheet (BAND / MODE / FILTER): the same again = closed,
                                                                     * another one = replaces the one shown (the header stays) */
        /* (owner 2026-12-18: the MODE key of every screen opens the MODE sheet: closing a sheet goes back to the screen it was
         * opened from - home, SCOPE, ANALOG, DUAL - by the screen stack, as EXIT) */
        if (ui_cur == arg) { ui_action(A_BACK, 0, 0); break; }
        if (ui_sheet(ui_cur)) ui_action(A_BACK, 0, 0);
        ui_go(arg); break;
    case A_MODE_SET:
#if BI_OWNER_BENCH
        if (ui_cur==SC_MODE && !ui_scr[SC_MODE].sd) {
            if (arg==MODE_ATV) { rad_sel=arg; av_open(); return 1; }
            if ((unsigned)arg>=OWNER_MODE_N || rad_tx_st==2) return 1;
            if (arg>=MODE_VOICE && arg<MODE_FT8) owner_dv_set(arg-MODE_VOICE+1);
            else {
                if (dv_mode) owner_dv_set(VOFF);
                if (arg<MODE_VOICE) rad_mode_set(compact_mode[arg]);
            }
            ui_action(A_BACK,0,0);
            switch (arg) {
            case MODE_FT8: case MODE_FT4: owner_ft_open(arg==MODE_FT4); break;
            case MODE_FDV: ui_go(SC_FDV); break;
            case MODE_DIGI: ui_go(SC_DGMODE); break;
            }
            return 1;
        }
        if (arg>=0 && arg<MIF_NMODES && sheet_mode[arg]==MIF_DV) {
            if (ui_cur==SC_MODE) ui_action(A_BACK,0,0);
            ui_action(A_GROUP_OPEN,PORT_VOICE,0);
            return 1;
        }
        if (dv_mode && arg>=0 && arg<=MIF_NMODES+2) owner_dv_set(VOFF);
#endif
        if (arg==MIF_NMODES+1 || arg==MIF_NMODES+2) {
            if (ui_cur==SC_MODE) ui_action(A_BACK,0,0);
            if (arg==MIF_NMODES+1) owner_ft_open(0); else ui_go(SC_DGMODE);
            return 1;
        }
        if (arg == MIF_NMODES) { pmr_action(0, 0); break; }   /* 20261218: tile 11 = PMR (MULTI push on it) */
                     if (arg >= 0 && arg < MIF_NMODES) { rad_mode_set(sheet_mode[arg]); rad_sel = arg; } if (ui_sheet(ui_cur)) ui_action(A_BACK, 0, 0); break;
    case A_FIL_SET: for (int k = 0; k < 3 && (rad_fil != arg || rad_width); k++) rad_fil_next(); if (ui_sheet(ui_cur)) ui_action(A_BACK, 0, 0); break;
    case A_PMR: pmr_action(arg, is_long); break;                    /* 20261218: the PMR446 screen (pmr.c) */
    case A_ACCEL: motion_action(arg); break;                        /* 20261220 (motion.c) */
    case A_GNSS: gnssv_action(arg); break;                          /* 20261220 (gnssview.c) */
    case A_BAND_NEXT: rad_band_go(1); break;
    case A_BAND_PREV: rad_band_go(-1); break;
    case A_ENTRY_UNIT: case A_ENTRY_ENTER: {
        uint32_t f;
        if (xvtr_act >= 0) {                                        /* 20261218v30: on a TRV band the typed number is the RF: tuned as its IF */
            uint64_t rf = ent_hz64(a == A_ENTRY_UNIT && arg > 0 ? (uint64_t)arg : 1000000u);
            if (!rf || xvtr_rf_to_if(rf, &f)) { rad_say("%s: IF outside the radio (TRV %s)", ent[0] ? ent : "nothing typed", ui_xv[xvtr_act].name); break; }
        } else f = ent_hz(a == A_ENTRY_UNIT && arg > 0 ? (uint32_t)arg : 1000000u);
        if (!f || rad_set_freq(f)) { if (!f || o705_rx_ok(f) || f > MIF_F_MAX) rad_say("%s: not a frequency of this receiver", ent[0] ? ent : "nothing typed"); break; }   /* (the gap: rad_set_freq said why) */
        ent_n=0; ent[0]=0;
        ui_action(A_BACK,0,0);
        if (ui_sheet(ui_cur)) ui_action(A_BACK,0,0);
        break; }
    default: return 0;
    }
    rad_ui_mark();
    return 1;
}

#if 0   /* the console `ui` command and the SD-card layout files are the service image's (diag): no file system in main/firmware/app */
/* ---------------------------------------------------------------- console `ui` */
static void list(void)
{
    for (int s = 0; s < SC_N; s++) dprintf("ui: %-6s %2d widgets, %s%s", ui_scr_name[s], ui_scr[s].n, ui_scr[s].sd ? "\\OPEN705\\UI\\" : "built-in ", ui_scr_name[s]);
    dprintf("ui: screen %s, home %s, theme %s, layout set %s", ui_scr_name[ui_cur], ui_scr_name[ui_home], theme_name[rad_theme], rad_uiset ? "SD card first" : "built-in only");
    dprintf("ui: %s", ui_err[0] ? ui_err : "no layout / theme errors");
}
static void export(void)                    /* the built-in files to \OPEN705\UI\ (for editing on a PC) */
{
    static FIL f; char path[48]; UINT n; int ok = 0;
    if (sd_use() || !sd_mounted) { dprintf("ui: no SD card"); return; }
    f_mkdir("/OPEN705"); f_mkdir("/OPEN705/UI");
    for (int i = 0; i < UI_NBUILTIN; i++) {
        snprintf_(path, sizeof path, "/OPEN705/UI/%s", ui_builtin[i].name);
        if (f_open(&f, path, FA_CREATE_ALWAYS | FA_WRITE) != FR_OK) { dprintf("ui: %s not written", path); continue; }
        if (f_write(&f, ui_builtin[i].text, (UINT)strlen(ui_builtin[i].text), &n) == FR_OK) ok++;
        f_close(&f);
    }
    dprintf("ui: %d of %d built-in files written to \\OPEN705\\UI\\", ok, UI_NBUILTIN);
}
uint32_t ui_sheet_t;                        /* a glyph sheet is on the LCD since (RADIO does not draw for 20 s) */
static void fonts_sheet(int n)              /* `ui fonts [n]`: every character of font n at its size, or a sample line of each font */
{
    char s[100]; int y = 4;
    if (!ui_lcd_ok) { dprintf("ui: no LCD"); return; }
    ui_sheet_t = ms_stamp_of(ms_now());
    gfx_fill(ui_pal[K_BG]);
    uf_clip(0, 0, LCD_W, LCD_H);
    if (n >= 0 && n < uf_nfonts()) {
        int x = 6, f = n, lh = uf_ascent(f) + uf_descent(f);
        snprintf_(s, sizeof s, "%s: Nunito %d px, ascent %d descent %d cap %d (from the font)", uf_name(f), lh, uf_ascent(f), uf_descent(f), uf_cap(f));
        uf_text(F_SMALL, 6, y + uf_cap(F_SMALL), ui_pal[K_DIM], UF_BLEND, s);
        y += 14 + uf_ascent(f);
        for (int c = 32; c < 127; c++) {
            char g[2] = { (char)c, 0 }; int w = uf_width(f, g);
            if (!w) continue;
            if (x + w > LCD_W - 6) { x = 6; y += lh + 2; if (y > LCD_H) break; }
            gfx_rect(x, y, w, 1, ui_pal[K_LINE]);                   /* the baseline under each glyph */
            uf_text(f, x, y, ui_pal[K_TEXT], UF_BLEND, g);
            x += w + 4;
        }
        goto done;
    }
    for (int f = 0; f < uf_nfonts(); f++) {
        y += uf_ascent(f);
        if (y + uf_descent(f) > LCD_H) break;
        snprintf_(s, sizeof s, f >= F_DIGL && f <= F_DIGS ? "14.074.000" : "%s: Agj pqy 0123456789", uf_name(f));
        gfx_rect(0, y, LCD_W, 1, ui_pal[K_LINE]);
        uf_text(f, 6, y, f == F_DIGL ? ui_pal[K_ACCENT] : ui_pal[K_TEXT], UF_BLEND, s);
        y += uf_descent(f) + 2;
    }
done:
    gfx_present(0, 0, LCD_W, LCD_H);
    dprintf("ui: glyph sheet %s on the LCD (RADIO draws again after 20 s)", n >= 0 ? uf_name(n) : "of every font");
}
void m_ui_cmd(char *arg)
{
    char *a = arg ? arg : (char *)"", *b;
    while (*a == ' ') a++;
    for (b = a; *b && *b != ' '; b++) { }
    if (*b) { *b++ = 0; while (*b == ' ') b++; }
    if (!loaded) ui_load();
    if (streq(a, "list")) list();
    else if (streq(a, "reload")) { ui_load(); list(); }
    else if (streq(a, "export")) export();
    else if (streq(a, "check") && *b) {
        static struct uiscr tmp; uint16_t p[K_N]; char err[64]; int r = sd_text(b), pal = 0;
        for (const char *q = b; *q; q++) if (*q == '.' && (q[1] == 'P' || q[1] == 'p')) pal = 1;
        if (r <= 0) { dprintf("ui: \\OPEN705\\UI\\%s %s", b, r < 0 ? "unreadable (or longer than 6 KB)" : "not on the card"); return; }
        if (pal ? parse_pal(fbuf, p, err, sizeof err) : parse_layout(fbuf, &tmp, err, sizeof err)) dprintf("ui: %s: %s", b, err);
        else if (pal) dprintf("ui: %s OK (theme)", b);
        else dprintf("ui: %s OK, %d widgets", b, tmp.n);
    }
    else if (streq(a, "screen") && find(ui_scr_name, SC_N, b) >= 0) { ui_go(find(ui_scr_name, SC_N, b)); dprintf("ui: screen %s", b); }
    else if (streq(a, "theme") && find(theme_name, TH_N, b) >= 0) { ui_theme_set(find(theme_name, TH_N, b)); dprintf("ui: theme %s", b); }
    else if (streq(a, "home") && (streq(b, "MAIN") || streq(b, "ANALOG") || streq(b, "DUAL"))) { ui_home = find(ui_scr_name, SC_N, b); ui_go(ui_home); dprintf("ui: home %s", b); }
    else if (streq(a, "set") && (streq(b, "sd") || streq(b, "builtin"))) { rad_uiset = streq(b, "sd"); ui_load(); list(); }
    else if (streq(a, "aa") && (streq(b, "on") || streq(b, "off"))) { extern int rad_aa; rad_aa = streq(b, "on"); rad_ui_fresh(); dprintf("ui: anti-aliasing %s", b); }
    else if (streq(a, "fonts") && streq(b, "check")) {             /* descenders below the baseline, the rest on it (from the glyphs) */
        for (int f = 0; f < uf_nfonts(); f++) {
            if (f >= F_DIGL && f <= F_DIGS) { dprintf("ui: font %-5s digits: '0' bottom %d, ',' bottom %d", uf_name(f), uf_glyph_bottom(f, '0'), uf_glyph_bottom(f, ',')); continue; }
            dprintf("ui: font %-5s ascent %d descent %d cap %d: bottom g %d j %d p %d q %d y %d | a %d x %d H %d", uf_name(f), uf_ascent(f), uf_descent(f), uf_cap(f),
                    uf_glyph_bottom(f, 'g'), uf_glyph_bottom(f, 'j'), uf_glyph_bottom(f, 'p'), uf_glyph_bottom(f, 'q'), uf_glyph_bottom(f, 'y'),
                    uf_glyph_bottom(f, 'a'), uf_glyph_bottom(f, 'x'), uf_glyph_bottom(f, 'H'));
        }
    }
    else if (streq(a, "fonts")) fonts_sheet(*b ? b[0] - '0' : -1);
    else dprintf("usage: ui list | reload | check <file on \\OPEN705\\UI\\> | export | screen <MAIN|SCOPE|ANALOG|DUAL|BAND|MENU|XVTR|FREQ> | theme <DAY|NIGHT|PHOSPHOR|AMBER> | home <MAIN|ANALOG|DUAL> | set sd|builtin");
}
#endif
