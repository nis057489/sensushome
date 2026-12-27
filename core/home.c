/* home.c - Home Assistant: its address, signing in to it, the things chosen for the screen, doing something with one of them, and
 * the one thing that is done when the car comes home (arrive.c says when that is).
 *
 * One thread does everything on the network, one thing after the other. Nothing goes online before the user has said yes.
 *
 * The user signs in on the screen with name and password, as in Home Assistant's own app. The password is used once and
 * not kept; what is kept is the "refresh token" that Home Assistant gives for it, and with that an access token is asked
 * for every half hour. Neither ever goes into the log or to the screen, and over plain http only to an address in a home network. */
#include "app.h"
#include "platform/platform.h"
#include "net/net.h"

#define SHOWN_MS 10000u
#define THINGS_MAX 400
#define TILES_MAX 8
#define OBJECT_MAX (256u << 10)                       /* one thing with all its attributes; a bigger one is left out */
#define STATES_MAX (24u << 20)                        /* read piece by piece, never kept */
#define FAR_FROM_HOME 3000                            /* farther away than this the address at home is not even tried */

typedef struct { char id[100], name[64], state[24], cls[20]; } thing;
typedef struct { char id[100], what[8]; } wish;

static const struct { const char *name, *on, *off; } DOMAIN[] = {      /* the service for switching on and off; off 0: it can only be started */
  { "cover", "open_cover", "close_cover" }, { "lock", "unlock", "lock" }, { "light", "turn_on", "turn_off" }, { "switch", "turn_on", "turn_off" },
  { "fan", "turn_on", "turn_off" }, { "input_boolean", "turn_on", "turn_off" }, { "scene", "turn_on", 0 }, { "script", "turn_on", 0 },
  { "button", "press", 0 }, { "input_button", "press", 0 },
};
enum { DOMAINS = sizeof DOMAIN / sizeof DOMAIN[0], COVER = 0, LOCK = 1 };

static int g_online, g_asked, g_test;
static int g_vpn, g_tunnel, g_drop_tunnel;            /* wanted; in use for what is being asked now: that never counts as being at home */
static u16 g_vpn_port;
static char g_local[140], g_remote[140];              /* addresses without a / at the end */
static char g_refresh[300], g_client[142];            /* what signing in gave; the address it was done at, which goes with it */
static char g_access[600];                            /* good for half an hour, never saved */
static u32 g_access_at, g_access_ms;
/* Signing in. Set by the screen, taken by the thread */
static enum { S_NONE, S_START, S_BUSY, S_CODE, S_GO_CODE, S_ADDRESS, S_DONE } g_sign;
static char g_sign_base[140], g_sign_flow[80], g_sign_error[200], g_user[120], g_password[260], g_code[20];
static int g_sign_home;
static char g_drop[300], g_drop_base[140];            /* a sign-in that Home Assistant is to forget */
static thing g_tile[TILES_MAX], g_thing[THINGS_MAX];
static u32 g_tiles, g_things, g_things_at, g_shown_at, g_ever_shown, g_stamp = 1;
static char g_arrive_id[100], g_arrive_name[64];
static int g_want_list, g_busy, g_force;
static wish g_wish;                                   /* what the user has tapped; id "": nothing */
static char g_error[260], g_said[160];                /* what is wrong; what came of the last tap */
static u32 g_said_n;                                  /* grows with each g_said */
static enum { NOWHERE_, AT_HOME, REMOTE, BY_VPN } g_where;    /* how it was reached the last time */
static u32 g_local_at, g_local_bad, g_polled_at, g_quick_until, g_fail, g_gps_seq;
static int g_lat, g_lon;
static arrival g_arr;
static arrive_times g_times = { 30000, 180000, 900000 };
static u32 g_probe_at, g_last_at;                     /* the last arrival, seconds since 1970 */
static int g_arr_tries;
static char g_last[160];                              /* and what came of it */

static int stopped(void) { return !g_online; }
/* how long ago; times are kept with their last bit set (0 is "never"), so one may be a millisecond ahead */
static u32 since(u32 t) { u32 d = pl_ticks() - t; return (int)d < 0 ? 0 : d; }
static int shown(void) { return g_ever_shown && since(g_shown_at) < (g_test ? 2000u : SHOWN_MS); }
static int set_up(void) { return g_refresh[0] && (g_local[0] || g_remote[0]); }
static void changed(void) { g_stamp++; }

static int domain_of(const char *id)
{
  u32 i, n;
  for (i = 0; i < DOMAINS; i++) { n = st_len(DOMAIN[i].name); if (st_starts(id, DOMAIN[i].name) && id[n] == '.' && id[n + 1]) return (int)i; }
  return -1;
}

/* it goes into addresses and JSON as it is */
static int id_ok(const char *id)
{
  const char *p;
  if (domain_of(id) < 0 || st_len(id) >= sizeof g_wish.id) return 0;
  for (p = id; *p; p++) if (!st_isdigit(*p) && !(*p >= 'a' && *p <= 'z') && *p != '_' && *p != '.') return 0;
  return 1;
}

/* ---- the disk ------------------------------------------------------------------------- */

static void save(void)
{
  st_buf b;
  char path[340];
  u32 i;
  sb_init(&b);
  sb_fmt(&b, "{\"online\":%s,\"asked\":%s,\"vpn\":%s,\"local\":", g_online ? "true" : "false", g_asked ? "true" : "false", g_vpn ? "true" : "false");
  sb_json(&b, g_local); sb_str(&b, ",\"remote\":"); sb_json(&b, g_remote);
  sb_str(&b, ",\"refresh\":"); sb_json(&b, g_refresh); sb_str(&b, ",\"client\":"); sb_json(&b, g_client);
  if (g_arr.known) sb_fmt(&b, ",\"home\":true,\"lat\":%d,\"lon\":%d", g_arr.home_lat, g_arr.home_lon);
  sb_str(&b, ",\"arrive\":"); sb_json(&b, g_arrive_id); sb_str(&b, ",\"arrive_name\":"); sb_json(&b, g_arrive_name);
  sb_str(&b, ",\"tiles\":[");
  for (i = 0; i < g_tiles; i++) {
    sb_str(&b, i ? ",{\"id\":" : "{\"id\":"); sb_json(&b, g_tile[i].id);
    sb_str(&b, ",\"name\":"); sb_json(&b, g_tile[i].name); sb_str(&b, ",\"cls\":"); sb_json(&b, g_tile[i].cls); sb_str(&b, "}");
  }
  sb_str(&b, "]}\n");
  st_fmt(path, sizeof path, "%s\\home.json", g_data);
  if (b.failed || pl_write_all(path, b.p, b.len)) pl_log("the settings could not be saved");
  sb_free(&b);
}

static void load(void)
{
  char path[340], *t;
  u32 n = 0;
  js_arena a;
  js_node *o, *r;
  st_fmt(path, sizeof path, "%s\\home.json", g_data);
  t = pl_read_all(path, &n, 65536);
  if (!t) { st_cat(path, sizeof path, ".tmp"); t = pl_read_all(path, &n, 65536); }      /* the power went between the old and the new one */
  if (!t) return;
  if ((o = js_parse(t, n, &a)) != 0) {
    g_online = js_bool(o, "online", 0); g_asked = js_bool(o, "asked", 0); g_vpn = js_bool(o, "vpn", 0);
    st_copy(g_local, sizeof g_local, js_str(o, "local", "")); st_copy(g_remote, sizeof g_remote, js_str(o, "remote", ""));
    st_copy(g_refresh, sizeof g_refresh, js_str(o, "refresh", "")); st_copy(g_client, sizeof g_client, js_str(o, "client", ""));
    g_arr.known = js_bool(o, "home", 0); g_arr.home_lat = (int)js_real(o, "lat", 0); g_arr.home_lon = (int)js_real(o, "lon", 0);
    if (id_ok(js_str(o, "arrive", ""))) { st_copy(g_arrive_id, sizeof g_arrive_id, js_str(o, "arrive", "")); st_copy(g_arrive_name, sizeof g_arrive_name, js_str(o, "arrive_name", "")); }
    for (r = js_get(o, "tiles") ? js_get(o, "tiles")->child : 0; r && g_tiles < TILES_MAX; r = r->next) {
      thing *x = &g_tile[g_tiles];
      if (!id_ok(js_str(r, "id", ""))) continue;
      st_copy(x->id, sizeof x->id, js_str(r, "id", "")); st_copy(x->name, sizeof x->name, js_str(r, "name", "")); st_copy(x->cls, sizeof x->cls, js_str(r, "cls", ""));
      g_tiles++;
    }
    js_free(&a);
  } else pl_log("home.json cannot be read: starting anew");
  pl_free(t);
}

/* ---- addresses, as people type them ------------------------------------------------------------------------ */

/* "192.168.1.10" -> "http://192.168.1.10:8123", "my.house.example" -> "https://my.house.example"; what comes after the name is
 * dropped. 0: fine, else why not */
static const char *take_address(const char *typed, char *out, u32 cap, int *home)
{
  char url[200], host[128];
  u32 i, start, h = 0, n;
  int schemed, numbers;
  while (*typed == ' ') typed++;
  schemed = st_istarts(typed, "http://") || st_istarts(typed, "https://");
  for (i = schemed ? (st_istarts(typed, "https://") ? 8 : 7) : 0; typed[i] && typed[i] != ':' && typed[i] != '/' && typed[i] != ' ' && h + 1 < sizeof host; i++) host[h++] = st_lower(typed[i]);
  host[h] = 0;
  if (!h) return "Type the address of your Home Assistant.";
  numbers = http_private(host) || (g_test && st_eq(host, "127.0.0.1"));
  if (h > 6 && st_eq(host + h - 6, ".local")) return "The car cannot look up .local names. Type the address in numbers, such as 192.168.1.10.";
  if (st_len(typed) >= 130) return "This address is too long.";
  st_fmt(url, sizeof url, "%s%s", schemed ? "" : numbers ? "http://" : "https://", typed);
  start = st_istarts(url, "https://") ? 8 : 7;
  for (i = start; url[i] && url[i] != '/' && url[i] != '?' && url[i] != '#' && url[i] != ' '; i++) {}
  url[i] = 0;
  if (!schemed && numbers && !st_find(url + start, ":")) st_cat(url, sizeof url, ":8123");
  n = st_len(url);
  for (i = 0; i < n; i++) url[i] = st_lower(url[i]);
  if (!http_url_ok(url)) return start == 7 && url[7] ? "From outside only https:// is safe. An address at home must be in numbers, such as 192.168.1.10." : "This is not an address.";
  *home = numbers;
  st_copy(out, cap, url);
  return 0;
}

static u16 port_of(const char *url)
{
  int tls = st_starts(url, "https://");
  const char *p;
  u32 v = 0;
  if (!url[0]) return 0;
  for (p = url + (tls ? 8 : 7); *p && *p != ':'; p++) {}
  if (!*p) return tls ? 443 : 80;
  for (p++; st_isdigit(*p); p++) v = v * 10 + (u32)(*p - '0');
  return (u16)v;
}

static int allow(int on) { return pl_allow_out(on, port_of(g_local), port_of(g_remote)); }

/* ---- talking to it ---------------------------------------------------------------------- */

static int into_buf(void *ctx, const u8 *p, u32 n) { sb_add(ctx, p, n); return ((st_buf *)ctx)->failed; }

/* The address at home is only worth a try near home. Elsewhere another thing might have the same address in somebody else's
 * network, and it is not to be shown the token. Without a position there is nothing to go by. */
static int home_worth_it(void) { return g_local[0] && !(g_arr.known && g_arr.metres > FAR_FROM_HOME && since(g_arr.fix_at) < 600000u); }

static void sb_form(st_buf *b, const char *key, const char *v)
{
  sb_str(b, b->len ? "&" : ""); sb_str(b, key); sb_str(b, "=");
  for (; *v; v++) {
    if (st_isdigit(*v) || (st_lower(*v) >= 'a' && st_lower(*v) <= 'z') || *v == '-' || *v == '_' || *v == '.') sb_add(b, v, 1);
    else sb_fmt(b, "%%%x%x", (u32)(u8)*v >> 4, (u32)(u8)*v & 15);
  }
}

static void wipe(st_buf *b) { if (b->p) memset(b->p, 0, b->len); sb_free(b); }

/* A question that needs no token. 0: answered with 200, *o has it (js_free(a), then wipe(out)); else the status, or -1 */
static int plain(const char *base, const char *path, st_buf *body, int form, st_buf *out, js_arena *a, js_node **o)
{
  char url[240], err[260] = "";
  st_sink s;
  int rc;
  *o = 0;
  sb_init(out);
  if (body->failed) return -1;
  memset(&s, 0, sizeof s);
  st_fmt(url, sizeof url, "%s%s", base, path);
  sb_add(body, "", 1); body->len--;
  s.data = into_buf; s.ctx = out; s.max = 65536; s.body = body->p; s.form = form;
  http_background(stopped);
  rc = body->failed ? -1 : http_get(url, &s, err, sizeof err);
  if (!rc) {
    sb_add(out, "", 1);
    if (!out->failed) *o = out->len > 1 ? js_parse(out->p, out->len - 1, a) : 0;
    return 0;
  }
  if (!s.status) pl_log("signing in: %s", err);
  return s.status ? (int)s.status : -1;
}

/* a new access token, from the address that is to be used next. 0 ok, else the status, or -1 */
static int renew(const char *base)
{
  st_buf b, out;
  js_arena a;
  js_node *o;
  u32 life;
  int rc;
  sb_init(&b);
  sb_form(&b, "grant_type", "refresh_token"); sb_form(&b, "refresh_token", g_refresh); sb_form(&b, "client_id", g_client);
  rc = plain(base, "/auth/token", &b, 1, &out, &a, &o);
  g_access[0] = 0;
  if (!rc) {
    rc = -1;
    if (o) {
      const char *t = js_str(o, "access_token", "");
      if (t[0] && st_len(t) < sizeof g_access) {
        st_copy(g_access, sizeof g_access, t);
        life = js_num(o, "expires_in", 1800);
        g_access_ms = (life < 120 ? life / 2 : life > 86400 ? 86400 : life - 60) * 1000u; g_access_at = pl_ticks() | 1u;
        rc = 0;
      }
      js_free(&a);
    }
  }
  wipe(&b); wipe(&out);
  return rc;
}

/* One request to one of the addresses. 0 ok; *sent: it may have arrived, though there was no good answer */
static int ask(const char *base, const char *path, const char *body, int (*data)(void *, const u8 *, u32), void *ctx, u32 max, int *sent)
{
  char url[300], header[660], err[260] = "";
  st_sink s;
  int rc, again, old = 0;
  if (sent) *sent = 0;
  for (again = 0; ; again++) {
    memset(&s, 0, sizeof s);
    if (!g_access[0] || since(g_access_at) >= g_access_ms) {
      rc = renew(base);
      if (rc) { if (rc > 0) s.status = (u32)rc; old = rc == 400 || rc == 401; st_copy(err, sizeof err, "no access"); break; }
    }
    st_fmt(url, sizeof url, "%s%s", base, path);
    st_copy(header, sizeof header, "Authorization: Bearer "); st_cat(header, sizeof header, g_access);
    s.data = data; s.ctx = ctx; s.max = max; s.header = header; s.body = body;
    http_background(stopped);
    rc = http_get(url, &s, err, sizeof err);
    memset(header, 0, sizeof header);
    if (sent) *sent = !st_starts(err, "Cannot reach");
    if (!rc) { g_where = g_tunnel ? BY_VPN : base == g_local ? AT_HOME : REMOTE; if (g_where == AT_HOME) g_local_at = pl_ticks() | 1u; return 0; }
    if (s.status != 401) break;
    g_access[0] = 0;                                  /* refused, so nothing was done: once more with a new one */
    if (again) { old = 1; break; }
  }
  pl_lock();
  if (old) st_copy(g_error, sizeof g_error, "Home Assistant no longer accepts the car. Sign in again in Settings.");
  else if (s.status == 403) st_copy(g_error, sizeof g_error, "Home Assistant has blocked the car, or this user may not do this.");
  else if (s.status == 404) st_copy(g_error, sizeof g_error, "Home Assistant does not know this any more.");
  else if (s.status >= 400) st_fmt(g_error, sizeof g_error, "Home Assistant answered %u.", s.status);
  else if (st_find(err, "ertificate") || st_find(err, "ecure")) st_copy(g_error, sizeof g_error, err);
  else st_copy(g_error, sizeof g_error, "Home Assistant cannot be reached.");
  pl_unlock();
  pl_log("%s: %s", g_tunnel ? "through the VPN" : base == g_local ? "at home" : "from outside", s.status ? g_error : err);
  return s.status ? (int)s.status : -1;
}

/* ---- signing in: Home Assistant's own login flow, https://developers.home-assistant.io/docs/auth_api ------------------- */

static void sign_end(const char *error)
{
  pl_lock();
  g_sign = error ? S_NONE : S_DONE;
  st_copy(g_sign_error, sizeof g_sign_error, error ? error : "");
  memset(g_password, 0, sizeof g_password); memset(g_code, 0, sizeof g_code); g_sign_flow[0] = 0;
  changed();
  pl_unlock();
  pl_log("signing in: %s", error ? error : "done");
}

static const char *why_not(int rc)
{
  return rc < 0 ? (g_sign_home ? "Nothing answers at this address. Is the car on your home Wi-Fi?" : "Nothing answers at this address, or the connection is not secure.")
       : rc == 403 ? "Home Assistant has blocked the car or this user." : rc >= 500 ? "Home Assistant has a problem. Try again later." : "There is no Home Assistant at this address.";
}

/* Is it a Home Assistant? Asked before it is told anything. 0: yes, and flow has the number of the sign-in that it began */
static int begin(const char *base, const char *client, char *flow, u32 cap)
{
  st_buf b, out;
  js_arena a;
  js_node *o;
  const char *p;
  int rc;
  sb_init(&b);
  sb_str(&b, "{\"client_id\":"); sb_json(&b, client); sb_str(&b, ",\"redirect_uri\":"); sb_json(&b, client); sb_str(&b, ",\"handler\":[\"homeassistant\",null]}");
  rc = plain(base, "/auth/login_flow", &b, 0, &out, &a, &o);
  if (!rc) {
    st_copy(flow, cap, o ? js_str(o, "flow_id", "") : "");
    for (p = flow; st_isdigit(*p) || (st_lower(*p) >= 'a' && st_lower(*p) <= 'z') || *p == '-' || *p == '_'; p++) {}      /* it becomes part of an address */
    if (!flow[0] || *p) { flow[0] = 0; rc = 404; }
    if (o) js_free(&a);
  }
  wipe(&b); wipe(&out);
  return rc;
}

static void forget_there(const char *base, const char *token)
{
  st_buf b, out;
  js_arena a;
  js_node *o;
  int rc;
  sb_init(&b); sb_form(&b, "token", token); sb_form(&b, "action", "revoke");
  rc = plain(base, "/auth/token", &b, 1, &out, &a, &o);
  if (o) js_free(&a);
  wipe(&b); wipe(&out);
  pl_log("signed out in Home Assistant: %d", rc);
}

/* the last step: the code for the tokens, and all of it is kept */
static void sign_finish(const char *client, const char *code)
{
  st_buf b, out;
  js_arena a;
  js_node *o;
  const char *t = "";
  int rc;
  sb_init(&b);
  sb_form(&b, "grant_type", "authorization_code"); sb_form(&b, "code", code); sb_form(&b, "client_id", client);
  rc = plain(g_sign_base, "/auth/token", &b, 1, &out, &a, &o);
  if (!rc && o) t = js_str(o, "refresh_token", "");
  if (rc || !t[0] || st_len(t) >= sizeof g_refresh) sign_end(rc ? why_not(rc) : "Home Assistant's answer could not be read.");
  else {
    char *here = g_sign_home ? g_local : g_remote, *other = g_sign_home ? g_remote : g_local;
    pl_lock();
    if (g_refresh[0]) { st_copy(g_drop, sizeof g_drop, g_refresh); st_copy(g_drop_base, sizeof g_drop_base, g_sign_base); }
    if (!st_eq(here, g_sign_base)) {                  /* perhaps another house: nothing of the old one stays */
      if (here[0] || other[0]) { g_tiles = 0; g_arrive_id[0] = g_arrive_name[0] = 0; g_arr.known = g_arr.left = 0; }
      other[0] = 0; st_copy(here, sizeof g_local, g_sign_base);
    }
    st_copy(g_refresh, sizeof g_refresh, t); st_copy(g_client, sizeof g_client, client);
    g_access[0] = g_error[0] = 0; g_fail = 0; g_local_bad = 0; g_force = g_want_list = 1; g_things = 0; g_where = NOWHERE_;
    allow(1);
    save();
    pl_unlock();
    sign_end(0);
  }
  if (o) js_free(&a);
  wipe(&b); wipe(&out);
}

static void do_sign(int from)
{
  char client[142], path[120], code[200] = "", flow[80];
  const char *error = 0;
  st_buf b, out;
  js_arena a;
  js_node *o;
  int rc, step;
  st_fmt(client, sizeof client, "%s/", g_sign_base);
  pl_allow_out(1, port_of(g_sign_base), port_of(g_local[0] && !g_sign_home ? g_local : g_remote));
  if (from == S_START) {
    rc = begin(g_sign_base, client, flow, sizeof flow);
    if (rc) { sign_end(why_not(rc)); return; }
    st_copy(g_sign_flow, sizeof g_sign_flow, flow);
  }
  st_fmt(path, sizeof path, "/auth/login_flow/%s", g_sign_flow);
  for (step = 0; step < 3 && !error && !code[0]; step++) {
    const char *type, *id, *wrong;
    sb_init(&b);
    sb_str(&b, "{\"client_id\":"); sb_json(&b, client);
    if (from == S_START) { sb_str(&b, ",\"username\":"); sb_json(&b, g_user); sb_str(&b, ",\"password\":"); sb_json(&b, g_password); }
    else if (from == S_GO_CODE) { sb_str(&b, ",\"code\":"); sb_json(&b, g_code); }
    else sb_str(&b, ",\"multi_factor_auth_module\":\"totp\"");      /* of several second steps, the app with the codes */
    sb_str(&b, "}");
    rc = plain(g_sign_base, path, &b, 0, &out, &a, &o);
    wipe(&b);
    if (rc) error = rc == 404 ? "That took too long. Sign in again." : why_not(rc);
    else if (!o) error = "Home Assistant's answer could not be read.";
    else {
      type = js_str(o, "type", ""); id = js_str(o, "step_id", ""); wrong = js_str(js_get(o, "errors"), "base", "");
      if (st_eq(type, "create_entry")) { st_copy(code, sizeof code, js_str(o, "result", "")); if (!code[0]) error = "Home Assistant's answer could not be read."; }
      else if (st_eq(type, "form") && st_eq(wrong, "invalid_auth")) error = "The user name or the password is wrong.";
      else if (st_eq(type, "form") && st_eq(id, "mfa")) {
        pl_lock(); g_sign = S_CODE; memset(g_password, 0, sizeof g_password); memset(g_code, 0, sizeof g_code);
        st_copy(g_sign_error, sizeof g_sign_error, st_eq(wrong, "invalid_code") ? "That code is not right." : ""); changed(); pl_unlock();
        js_free(&a); wipe(&out);
        return;
      }
      else if (st_eq(type, "form") && st_eq(id, "select_mfa_module") && !wrong[0]) from = S_NONE;
      else error = "Home Assistant ended the sign-in. Try again.";
      js_free(&a);
    }
    wipe(&out);
  }
  if (error || !code[0]) sign_end(error ? error : "Home Assistant ended the sign-in. Try again.");
  else sign_finish(client, code);
  memset(code, 0, sizeof code);
  if (g_online) allow(1);
}

/* Another address of the same Home Assistant: it is the same if it knows this sign-in */
static void do_address(void)
{
  char flow[80];
  int rc;
  pl_allow_out(1, port_of(g_sign_base), port_of(g_sign_home ? g_remote : g_local));
  rc = begin(g_sign_base, g_client, flow, sizeof flow);
  if (rc) sign_end(why_not(rc));
  else if ((rc = renew(g_sign_base)) != 0) sign_end(rc == 400 ? "This is another Home Assistant, or it no longer knows the car. Sign in there." : why_not(rc));
  else {
    pl_lock();
    st_copy(g_sign_home ? g_local : g_remote, sizeof g_local, g_sign_base);
    g_local_bad = 0; g_force = 1; g_fail = 0; g_error[0] = 0;
    save();
    pl_unlock();
    sign_end(0);
  }
  if (g_online) allow(1);
}

static int by_vpn(const char *path, const char *body, int (*data)(void *, const u8 *, u32), void *ctx, u32 max, int *sent)
{
  int rc;
  g_tunnel = 1; http_via(g_vpn_port);
  rc = ask(g_local, path, body, data, ctx, max, sent);
  g_tunnel = 0; http_via(0);
  return rc;
}

/* by the way that is there: home first, then the VPN, then the address from outside */
static int reach(const char *path, const char *body, int (*data)(void *, const u8 *, u32), void *ctx, u32 max, int *sent)
{
  int rc = -1, s = 0;
  /* where home did not answer, the other one is used for a minute: every try takes seconds */
  if (home_worth_it() && !((g_remote[0] || g_vpn) && g_local_bad && since(g_local_bad) < 60000u)) {
    rc = ask(g_local, path, body, data, ctx, max, &s);
    g_local_bad = rc < 0 ? pl_ticks() | 1u : 0;
    if (sent) *sent = s;
    if (rc >= 0 || (s && body)) return rc;            /* answered, or maybe done: not twice */
  }
  if (g_vpn && g_local[0] && shown()) {
    rc = by_vpn(path, body, data, ctx, max, &s);
    if (sent) *sent = s;
    if (rc >= 0 || (s && body)) return rc;
  }
  if (g_remote[0] && shown()) { rc = ask(g_remote, path, body, data, ctx, max, &s); if (sent) *sent = s; }
  return rc;
}

static void take(thing *t, js_node *o)
{
  js_node *a = js_get(o, "attributes");
  const char *name = js_str(a, "friendly_name", "");
  st_copy(t->id, sizeof t->id, js_str(o, "entity_id", ""));
  st_copy(t->name, sizeof t->name, name[0] ? name : t->id);
  st_copy(t->state, sizeof t->state, js_str(o, "state", ""));
  st_copy(t->cls, sizeof t->cls, js_str(a, "device_class", ""));
}

/* All things come as one long list, megabytes in a big house. It is cut into its objects as it arrives. */
typedef struct { st_buf b; int depth, text, escaped, over; u32 n; thing *out; } cutter;

static int cut(void *ctx, const u8 *p, u32 n)
{
  cutter *c = ctx;
  u32 i, from = 0;
  for (i = 0; i < n; i++) {
    u8 ch = p[i];
    if (c->text) { if (c->escaped) c->escaped = 0; else if (ch == '\\') c->escaped = 1; else if (ch == '"') c->text = 0; continue; }
    if (ch == '"') c->text = 1;
    else if (ch == '{' || ch == '[') { if (c->depth++ == 1) { sb_free(&c->b); sb_init(&c->b); c->over = 0; from = i; } }
    else if ((ch == '}' || ch == ']') && c->depth && --c->depth == 1) {
      js_arena a;
      js_node *o;
      if (!c->over && c->b.len + i + 1 - from <= OBJECT_MAX) {
        sb_add(&c->b, p + from, i + 1 - from); sb_add(&c->b, "", 1);
        if (!c->b.failed && (o = js_parse(c->b.p, c->b.len - 1, &a)) != 0) {
          if (id_ok(js_str(o, "entity_id", "")) && c->n < THINGS_MAX) take(&c->out[c->n++], o);
          js_free(&a);
        }
      }
      sb_free(&c->b); sb_init(&c->b); c->over = 0; from = i + 1;
    }
  }
  if (c->depth > 1 && !c->over) { if (c->b.len + n - from > OBJECT_MAX) { c->over = 1; sb_free(&c->b); sb_init(&c->b); } else sb_add(&c->b, p + from, n - from); }
  return 0;
}

static void read_all(void)
{
  static thing fresh[THINGS_MAX];
  cutter c;
  u32 i, k;
  int rc;
  memset(&c, 0, sizeof c); sb_init(&c.b); c.out = fresh;
  rc = reach("/api/states", 0, cut, &c, STATES_MAX, 0);
  sb_free(&c.b);
  pl_lock();
  g_want_list = 0;
  if (!rc && c.depth) { rc = -1; st_copy(g_error, sizeof g_error, "The answer was not complete."); }
  if (!rc) {
    memcpy(g_thing, fresh, c.n * sizeof *fresh); g_things = c.n; g_things_at = pl_unix(); g_error[0] = 0;
    for (i = 0; i < g_tiles; i++) for (k = 0; k < c.n; k++) if (st_eq(g_tile[i].id, fresh[k].id)) g_tile[i] = fresh[k];
    pl_log("%u things to choose from", c.n);
  }
  changed();
  pl_unlock();
}

/* what the chosen ones are doing; 0 ok */
static int read_tiles(void)
{
  thing now[TILES_MAX];
  u32 n, i, k;
  int rc = 0;
  pl_lock(); n = g_tiles; memcpy(now, g_tile, sizeof now); pl_unlock();
  if (!n) { st_buf b; sb_init(&b); rc = reach("/api/", 0, into_buf, &b, 4096, 0); sb_free(&b); }
  for (i = 0; i < n && !rc; i++) {
    char path[140];
    st_buf b;
    js_arena a;
    js_node *o;
    sb_init(&b);
    st_fmt(path, sizeof path, "/api/states/%s", now[i].id);
    rc = reach(path, 0, into_buf, &b, OBJECT_MAX, 0);
    sb_add(&b, "", 1);
    if (rc == 404) { st_copy(now[i].state, sizeof now[i].state, "gone"); rc = 0; }
    else if (!rc) {
      if (!b.failed && (o = js_parse(b.p, b.len - 1, &a)) != 0) { if (st_eq(js_str(o, "entity_id", ""), now[i].id)) take(&now[i], o); js_free(&a); }
      else rc = -1;
    }
    sb_free(&b);
    if (g_wish.id[0]) break;                          /* a tap does not wait for the rest */
  }
  pl_lock();
  if (!rc) {
    int other = g_error[0] != 0;
    for (i = 0; i < n; i++) for (k = 0; k < g_tiles; k++) if (st_eq(g_tile[k].id, now[i].id) && (!st_eq(g_tile[k].state, now[i].state) || !st_eq(g_tile[k].name, now[i].name))) { g_tile[k] = now[i]; other = 1; }
    g_error[0] = 0; g_fail = 0;
    if (other) changed();
  } else { if (g_fail < 5) g_fail++; g_where = NOWHERE_; changed(); }
  pl_unlock();
  return rc;
}

/* "open", "close", "stop", "on", "off", "toggle" or "start" -> the service of its domain; 0: there is none */
static const char *service_for(const char *id, const char *what, const char *state)
{
  int d = domain_of(id);
  if (d < 0) return 0;
  if (st_eq(what, "stop")) return d == COVER ? "stop_cover" : 0;
  if (st_eq(what, "start")) return DOMAIN[d].off ? 0 : DOMAIN[d].on;
  if (!DOMAIN[d].off) return 0;
  if (st_eq(what, "toggle")) return d == COVER || d == LOCK ? 0 : st_eq(state, "on") ? DOMAIN[d].off : DOMAIN[d].on;
  if (st_eq(what, d == COVER ? "open" : d == LOCK ? "unlock" : "on")) return DOMAIN[d].on;
  if (st_eq(what, d == COVER ? "close" : d == LOCK ? "lock" : "off")) return DOMAIN[d].off;
  return 0;
}

/* tells it to do something with one of its things; home: only by the address at home */
static int call(const char *id, const char *service, int home, int *sent)
{
  char path[160], body[140];
  st_buf b;
  int rc;
  st_fmt(path, sizeof path, "/api/services/%s/%s", DOMAIN[domain_of(id)].name, service);
  st_fmt(body, sizeof body, "{\"entity_id\":\"%s\"}", id);
  sb_init(&b);
  rc = home ? ask(g_local, path, body, into_buf, &b, OBJECT_MAX, sent) : reach(path, body, into_buf, &b, OBJECT_MAX, sent);
  sb_free(&b);
  return rc;
}

static void do_wish(void)
{
  wish w;
  const char *service;
  char state[24] = "", name[64];
  u32 i;
  int rc, sent = 0;
  pl_lock();
  w = g_wish; st_copy(name, sizeof name, w.id);
  for (i = 0; i < g_things; i++) if (st_eq(g_thing[i].id, w.id)) { st_copy(name, sizeof name, g_thing[i].name); st_copy(state, sizeof state, g_thing[i].state); }
  for (i = 0; i < g_tiles; i++) if (st_eq(g_tile[i].id, w.id)) { st_copy(name, sizeof name, g_tile[i].name); st_copy(state, sizeof state, g_tile[i].state); }
  service = service_for(w.id, w.what, state);
  pl_unlock();
  rc = service ? call(w.id, service, 0, &sent) : -1;
  pl_lock();
  g_wish.id[0] = 0;
  if (!rc) st_fmt(g_said, sizeof g_said, "%s: sent", name);
  else if (rc < 0 && sent) st_fmt(g_said, sizeof g_said, "%s: no answer. Look whether it was done", name);
  else st_fmt(g_said, sizeof g_said, "Not done: %s", g_error[0] ? g_error : "it cannot do that.");
  g_said_n++;
  g_force = 1; g_quick_until = (pl_ticks() + 30000u) | 1u;      /* a door takes a while: watch it */
  changed();
  pl_unlock();
  pl_log("a tap: %s, %d", service ? service : "nothing", rc);      /* not on what */
}

/* ---- coming home ------------------------------------------------------------------------ */

static void follow_car(void)
{
  int want = set_up() && g_online && (g_arrive_id[0] || shown()), lat, lon;
  u32 seq;
  static u32 beat, beat_at, told;
  /* does the screen's program go on while something else is shown? That decides whether this can work: so it is logged. */
  if (LINK_LOAD(g_link->view_beat) != beat) {
    beat = LINK_LOAD(g_link->view_beat);
    if (told && pl_ticks() - beat_at > 5000u) pl_log("[alive] the screen's program goes on after %u s", (pl_ticks() - beat_at) / 1000u);
    beat_at = pl_ticks(); told = 1;
  } else if (told == 1 && pl_ticks() - beat_at > 5000u) { told = 2; pl_log("[alive] the screen's program has stopped"); }
  if (want != (int)LINK_LOAD(g_link->gps_want)) LINK_STORE(g_link->gps_want, (unsigned)want);
  if (!want) return;
  seq = LINK_LOAD(g_link->gps_seq);
  if (!seq || (seq & 1) || seq == g_gps_seq) return;
  lat = g_link->gps_lat; lon = g_link->gps_lon;
  if (LINK_LOAD(g_link->gps_seq) != seq) return;      /* written meanwhile: the next time */
  if (!g_gps_seq) pl_log("the unit gives a position");      /* not which: the log may go to somebody */
  g_gps_seq = seq;
  if ((!lat && !lon) || lat < -324000000 || lat > 324000000 || lon < -648000000 || lon > 648000000) return;
  g_lat = lat / 36 * 10; g_lon = lon / 36 * 10;       /* thousandths of an arcsecond -> millionths of a degree */
  {
    int left = g_arr.left;
    arrive_fix(&g_arr, &g_times, g_lat, g_lon, pl_ticks() | 1u);
    if (g_arr.left && !left) { g_arr_tries = 0; pl_log("[arrive] the car has left home"); changed(); }
  }
}

/* The car is back, now does Home Assistant answer at home? Then the one thing is done, once. */
static void come_home(void)
{
  char id[100], name[64];
  st_buf b;
  int rc, sent = 0, d;
  pl_lock();
  st_copy(id, sizeof id, g_arrive_id); st_copy(name, sizeof name, g_arrive_name);
  pl_unlock();
  sb_init(&b);
  rc = ask(g_local, "/api/", 0, into_buf, &b, 4096, 0);      /* not there yet: tried again in a moment */
  sb_free(&b);
  if (rc < 0) return;
  d = domain_of(id);
  if (!rc) rc = d < 0 ? -1 : call(id, DOMAIN[d].on, 1, &sent);
  if (rc < 0 && !sent && ++g_arr_tries < 5) return;    /* it surely did not arrive */
  pl_lock();
  g_arr.left = 0; g_last_at = pl_unix();               /* whatever came of it: not again before the next trip */
  if (!rc) st_fmt(g_last, sizeof g_last, "%s: sent", name);
  else if (rc < 0) st_fmt(g_last, sizeof g_last, "%s: no answer, perhaps not done", name);
  else st_fmt(g_last, sizeof g_last, "%s: not done. %s", name, g_error);
  st_fmt(g_said, sizeof g_said, "Welcome home. %s", g_last); g_said_n++;
  g_force = 1; g_quick_until = (pl_ticks() + 30000u) | 1u;
  changed();
  pl_unlock();
  pl_log("[arrive] home again: %d", rc);
}

/* ---- the tile on the home screen ----------------------------------------------------------- */

static void tile(void)
{
  static char last[64] = "?";
  char text[64] = "";
  u32 i, open = 0, seq;
  const char *name = "";
  for (i = 0; i < g_tiles; i++) if (domain_of(g_tile[i].id) == COVER && st_eq(g_tile[i].state, "open")) { open++; name = g_tile[i].name; }
  if (g_where != NOWHERE_ && shown()) { if (open == 1 && st_len(name) < 50) st_fmt(text, sizeof text, "%s open", name); else if (open) st_fmt(text, sizeof text, "%u open", open); }      /* only what is known now */
  if (st_eq(text, last)) return;
  st_copy(last, sizeof last, text);
  seq = g_link->tile_seq | 1;
  LINK_STORE(g_link->tile_seq, seq);
  st_copy(g_link->tile_text, sizeof g_link->tile_text, text);
  LINK_STORE(g_link->tile_seq, seq + 1);
}

/* ---- the thread ------------------------------------------------------------------------------ */

static int over(u32 t, u32 ms) { return !t || since(t) >= ms; }

static void worker(void *arg)
{
  (void)arg;
  for (;; pl_sleep(100)) {
    int what = 0, sign = S_NONE;
    u32 every;
    pl_lock();
    follow_car();
    if (g_online && (g_sign == S_START || g_sign == S_GO_CODE || g_sign == S_ADDRESS)) { sign = g_sign; g_sign = S_BUSY; }
    if (sign) {}
    else if (g_online && set_up()) {
      every = g_test ? 300u : g_quick_until && (int)(g_quick_until - pl_ticks()) > 0 ? 2000u : g_fail ? 5000u * g_fail : g_where == REMOTE || g_where == BY_VPN ? 15000u : 5000u;
      if (g_wish.id[0]) what = 1;
      else if (g_arrive_id[0] && g_local[0] && arrive_due(&g_arr, &g_times, pl_ticks()) && over(g_probe_at, g_test ? 200u : 3000u)) { what = 2; g_probe_at = pl_ticks() | 1u; }
      else if (g_want_list && shown()) what = 3;
      else if (shown() && (g_force || over(g_polled_at, every))) what = 4;
      if (what) g_busy = what;
      if (what == 4) g_force = 0;
    } else if (g_wish.id[0]) g_wish.id[0] = 0;
    tile();
    pl_unlock();
    if (sign == S_ADDRESS) do_address(); else if (sign) do_sign(sign);
    if (g_drop[0] && g_online) { http_via(g_drop_tunnel ? g_vpn_port : 0); forget_there(g_drop_base, g_drop); http_via(0); g_drop_tunnel = 0; memset(g_drop, 0, sizeof g_drop); }
    if (what == 1) do_wish(); else if (what == 2) come_home(); else if (what == 3) read_all(); else if (what == 4) { read_tiles(); g_polled_at = pl_ticks() | 1u; }
    g_busy = 0;
    if (!shown()) permit_release();
  }
}

void home_start(int test, u16 vpn)
{
  g_test = test; g_vpn_port = vpn;
  if (test) { http_allow_plain(1); g_times.away_ms = 600; g_times.fix_ms = 4000; g_times.near_ms = 5000; }
  g_arr.metres = -1;
  load();
  if (g_online) pl_log("going online is allowed: %x", (u32)allow(1));
  pl_thread(worker, 0);
}

void home_shown(void) { g_shown_at = pl_ticks(); g_ever_shown = 1; }

/* ---- what the screen asks for ------------------------------------------------------------------- */

const char *home_online(int on)
{
  int r = allow(on);
  pl_lock();
  g_online = on; g_asked = 1; g_error[0] = 0; g_fail = 0; g_force = 1; if (on && !g_things) g_want_list = 1;
  if (!on) g_where = NOWHERE_;
  save(); changed();
  pl_unlock();
  pl_log("going online: %s (%x)", on ? "allowed" : "no longer allowed", (u32)r);
  return 0;
}

const char *home_vpn(int on)
{
  const char *e = 0;
  pl_lock();
  if (on && !g_local[0]) e = "This needs Home Assistant's address at home, such as 192.168.1.10.";
  else { g_vpn = on; g_force = 1; g_fail = 0; g_error[0] = 0; if (!on && g_where == BY_VPN) g_where = NOWHERE_; save(); changed(); }
  pl_unlock();
  if (!e) pl_log("the VPN app: %s", on ? "used away from home" : "not used");
  return e;
}

static const char *sign_with(const char *address, int how)
{
  const char *e;
  char base[140];
  int home = 0;
  if (!g_online) return "The app may not go online.";
  if ((e = take_address(address, base, sizeof base, &home)) != 0) return e;
  if (g_sign != S_NONE && g_sign != S_DONE && g_sign != S_CODE) return "One moment, it is still being tried.";
  st_copy(g_sign_base, sizeof g_sign_base, base); g_sign_home = home; g_sign_error[0] = 0; g_sign = how;
  changed();
  return 0;
}

const char *home_sign_in(const char *address, const char *user, const char *password)
{
  const char *e = 0;
  pl_lock();
  if (!user[0] || !password[0]) e = "Type your user name and your password.";
  else if ((e = sign_with(address, S_START)) == 0) { st_copy(g_user, sizeof g_user, user); st_copy(g_password, sizeof g_password, password); }
  pl_unlock();
  return e;
}

const char *home_code(const char *code)
{
  const char *e = 0;
  pl_lock();
  if (g_sign != S_CODE) e = "Sign in again.";
  else if (!code[0]) e = "Type the code.";
  else { st_copy(g_code, sizeof g_code, code); g_sign_error[0] = 0; g_sign = S_GO_CODE; changed(); }
  pl_unlock();
  return e;
}

const char *home_address(const char *address)
{
  const char *e;
  pl_lock();
  e = !set_up() ? "Sign in first." : sign_with(address, S_ADDRESS);
  pl_unlock();
  return e;
}

const char *home_forget(void)
{
  pl_lock();
  if (g_refresh[0]) { st_copy(g_drop, sizeof g_drop, g_refresh); st_copy(g_drop_base, sizeof g_drop_base, g_where == REMOTE || !g_local[0] ? g_remote : g_local); g_drop_tunnel = g_where == BY_VPN; }      /* Home Assistant is told too, if it can be reached */
  memset(g_refresh, 0, sizeof g_refresh); memset(g_access, 0, sizeof g_access); g_client[0] = 0; g_sign = S_NONE; g_sign_error[0] = 0; g_local[0] = g_remote[0] = g_arrive_id[0] = g_arrive_name[0] = g_error[0] = g_last[0] = g_wish.id[0] = 0;
  g_tiles = g_things = 0; g_last_at = 0; g_where = NOWHERE_;
  memset(&g_arr, 0, sizeof g_arr); g_arr.metres = -1;
  save(); changed();
  pl_unlock();
  pl_log("signed out");
  return 0;
}

static const thing *find(const char *id)
{
  u32 i;
  for (i = 0; i < g_tiles; i++) if (st_eq(g_tile[i].id, id)) return &g_tile[i];
  for (i = 0; i < g_things; i++) if (st_eq(g_thing[i].id, id)) return &g_thing[i];
  return 0;
}

const char *home_tile(const char *id, int on)
{
  const char *e = 0;
  const thing *t;
  u32 i, at;
  pl_lock();
  t = find(id);
  for (at = 0; at < g_tiles && !st_eq(g_tile[at].id, id); at++) {}
  if (on && at == g_tiles) {
    if (!t) e = "Home Assistant has no such thing.";
    else if (g_tiles == TILES_MAX) e = "There is room for eight. Take one away first.";
    else g_tile[g_tiles++] = *t;
  } else if (!on && at < g_tiles) { for (i = at; i + 1 < g_tiles; i++) g_tile[i] = g_tile[i + 1]; g_tiles--; }
  if (!e) { save(); changed(); }
  pl_unlock();
  return e;
}

const char *home_list(void) { pl_lock(); g_want_list = 1; pl_unlock(); return 0; }

const char *home_act(const char *id, const char *what)
{
  const char *e = 0;
  const thing *t;
  pl_lock();
  t = find(id);
  if (!g_online || !set_up()) e = "Not connected to Home Assistant.";
  else if (!t) e = "Home Assistant has no such thing.";
  else if (!service_for(id, what, t->state)) e = "It cannot do that.";
  else if (g_wish.id[0]) e = "One moment, the last tap is still being sent.";
  else { st_copy(g_wish.what, sizeof g_wish.what, what); st_copy(g_wish.id, sizeof g_wish.id, id); changed(); }
  pl_unlock();
  return e;
}

static int at_home_now(void) { return g_local_at && since(g_local_at) < 30000u && g_where == AT_HOME; }
static int position_now(void) { return g_arr.fix_at && since(g_arr.fix_at) < g_times.fix_ms; }

/* Choosing it also tells where home is: so it has to be done there. */
const char *home_arrive(const char *id)
{
  const char *e = 0;
  const thing *t;
  pl_lock();
  t = id[0] ? find(id) : 0;
  if (!id[0]) { g_arrive_id[0] = g_arrive_name[0] = 0; g_arr.left = 0; }
  else if (!t) e = "Home Assistant has no such thing.";
  else if (domain_of(id) == LOCK) e = "Locks are never opened by themselves.";
  else if (!g_local[0]) e = "This needs Home Assistant's address at home, such as http://192.168.1.10:8123.";
  else if (!g_arr.known && !at_home_now()) e = "Do this at home, with the car on your home Wi-Fi.";
  else if (!g_arr.known && !position_now()) e = "The car does not know where it is yet. Try again in a moment, outside if need be.";
  else {
    if (at_home_now() && position_now()) { g_arr.known = 1; g_arr.home_lat = g_lat; g_arr.home_lon = g_lon; g_arr.left = 0; g_arr.metres = 0; g_arr.far_n = 0; g_arr.near_at = 0; }
    st_copy(g_arrive_id, sizeof g_arrive_id, id); st_copy(g_arrive_name, sizeof g_arrive_name, t->name);
  }
  if (!e) { save(); changed(); pl_log("[arrive] %s", id[0] ? "switched on" : "switched off"); }
  pl_unlock();
  return e;
}

const char *home_refresh(void) { if (!g_online) return "The app may not go online."; pl_lock(); g_force = 1; g_fail = 0; g_local_bad = 0; pl_unlock(); return 0; }

/* ---- the answers ------------------------------------------------------------------------------- */

static void thing_json(st_buf *b, const thing *t)
{
  int d = domain_of(t->id);
  sb_str(b, "{\"id\":"); sb_json(b, t->id); sb_str(b, ",\"name\":"); sb_json(b, t->name);
  sb_fmt(b, ",\"domain\":\"%s\",\"cls\":", d < 0 ? "" : DOMAIN[d].name); sb_json(b, t->cls); sb_str(b, ",\"state\":"); sb_json(b, t->state);
  sb_fmt(b, ",\"sending\":%s", st_eq(g_wish.id, t->id) ? "true" : "false");
}

void home_state_json(st_buf *b)
{
  u32 i;
  pl_lock();
  sb_fmt(b, "{\"version\":\"%s\",\"now\":%u,\"online\":%s,\"asked\":%s,\"set_up\":%s,\"busy\":%d,\"vpn\":%s,\"where\":\"%s\",\"error\":", ST_VERSION, pl_unix(), g_online ? "true" : "false", g_asked ? "true" : "false", set_up() ? "true" : "false", g_busy, g_vpn ? "true" : "false",
         g_where == AT_HOME ? "home" : g_where == REMOTE ? "away" : g_where == BY_VPN ? "vpn" : "");
  sb_json(b, g_error);
  sb_fmt(b, ",\"sign\":\"%s\",\"sign_error\":", g_sign == S_NONE ? "" : g_sign == S_DONE ? "done" : g_sign == S_CODE ? "code" : "busy"); sb_json(b, g_sign_error);
  sb_str(b, ",\"local\":"); sb_json(b, g_local); sb_str(b, ",\"remote\":"); sb_json(b, g_remote);
  sb_fmt(b, ",\"stamp\":%u,\"listing\":%s,\"things\":%u,\"has_local\":%s,\"has_remote\":%s,\"said_n\":%u,\"said\":", g_stamp, g_want_list ? "true" : "false", g_things, g_local[0] ? "true" : "false", g_remote[0] ? "true" : "false", g_said_n);
  sb_json(b, g_said);
  sb_fmt(b, ",\"arrive\":{\"known\":%s,\"left\":%s,\"position\":%s,\"at\":%u,\"id\":", g_arr.known ? "true" : "false", g_arr.left ? "true" : "false", position_now() ? "true" : "false", g_last_at);
  sb_json(b, g_arrive_id); sb_str(b, ",\"name\":"); sb_json(b, g_arrive_name); sb_str(b, ",\"last\":"); sb_json(b, g_last);
  sb_str(b, "},\"tiles\":[");
  for (i = 0; i < g_tiles; i++) { if (i) sb_str(b, ","); thing_json(b, &g_tile[i]); sb_str(b, "}"); }
  sb_str(b, "]}");
  pl_unlock();
}

static int before(const thing *a, const thing *b)
{
  int d = domain_of(a->id) - domain_of(b->id);
  const char *p = a->name, *q = b->name;
  if (d) return d < 0;
  while (*p && st_lower(*p) == st_lower(*q)) { p++; q++; }
  return (u8)st_lower(*p) < (u8)st_lower(*q);
}

void home_things_json(st_buf *b)
{
  static u16 order[THINGS_MAX];
  u32 i, j, k;
  pl_lock();
  for (i = 0; i < g_things; i++) { for (j = i; j && before(&g_thing[i], &g_thing[order[j - 1]]); j--) order[j] = order[j - 1]; order[j] = (u16)i; }
  sb_str(b, "{\"items\":[");
  for (i = 0; i < g_things; i++) {
    const thing *t = &g_thing[order[i]];
    for (k = 0; k < g_tiles && !st_eq(g_tile[k].id, t->id); k++) {}
    if (i) sb_str(b, ",");
    thing_json(b, t);
    sb_fmt(b, ",\"chosen\":%s}", k < g_tiles ? "true" : "false");
  }
  sb_str(b, "]}");
  pl_unlock();
}
