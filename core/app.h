/* app.h - the service of Smart Home: Home Assistant's things, and what happens when the car comes home */
#pragma once
#include "util/util.h"
#include "link.h"

#define APP_ID "0x000000DF"
#define API_PORT 47148
#define VPN_PORT 47150                                /* the proxy of the VPN app, https://github.com/nis057489/sensusvpn */

extern char g_app[300], g_data[300];                  /* the app's folder and the one for its data, without a \ at the end */
extern link_block *g_link;

/* ---- arrive.c: has the car come home? Knows nothing of the network or of Home Assistant. ---------------- */
#define NEAR_M 400                                    /* so close to home counts as at home */
#define AWAY_M 700                                    /* so far away counts as having left */
typedef struct {
  int home_lat, home_lon, known;                      /* millionths of a degree; known 0: not told yet where home is */
  int left;                                           /* the car has really been away */
  int metres;                                         /* from home, at the last position; -1: none yet */
  u32 fix_at, far_at, far_n, near_at;                 /* pl_ticks() of the last position; since when far, how often; since when near again */
} arrival;
typedef struct { u32 away_ms, fix_ms, near_ms; } arrive_times;
void arrive_fix(arrival *a, const arrive_times *t, int lat, int lon, u32 now);      /* a new position */
int arrive_due(arrival *a, const arrive_times *t, u32 now);      /* 1: it has been away and is back near home; Home Assistant's answer is all that is lacking */
int geo_metres(int lat, int lon, int lat2, int lon2);

/* ---- home.c ------------------------------------------------------------------------------------------ */
void home_start(int test, u16 vpn);
void home_shown(void);                                /* the screen has just asked: somebody is looking */
void home_state_json(st_buf *b);
void home_things_json(st_buf *b);
/* 0: done, else why not */
const char *home_online(int on);
const char *home_vpn(int on);                         /* away from home, use the address at home through the VPN app */
const char *home_sign_in(const char *address, const char *user, const char *password);      /* begins it; home_state_json tells what comes of it */
const char *home_code(const char *code);              /* the second step, for users who have one */
const char *home_address(const char *address);        /* a second address of the same Home Assistant, or another one in place of the old */
const char *home_forget(void);
const char *home_tile(const char *id, int on);
const char *home_list(void);                          /* reads all things anew */
const char *home_act(const char *id, const char *what);
const char *home_arrive(const char *id);              /* what to do on coming home; "" for nothing */
const char *home_refresh(void);

int api_serve(u16 port);
int api_take_over(u16 port);                          /* 1: the service of another version ran, and ends */
