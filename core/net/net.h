/* net.h - getting online: the network permit, HTTPS */
#pragma once
#include "util/util.h"

/* ---- the network permit, asked of the view (permit.c) --------------------- */
void permit_enable(int on);
int permit_acquire(const char *host, char *why, u32 whycap);   /* 0: connect now */
void permit_release(void);
int permit_view(void);                                /* the screen is running (always so on a PC) */

/* ---- HTTPS client (http.c) ---------------------------------------------- */
typedef struct {
  int (*data)(void *ctx, const u8 *p, u32 n);         /* non-zero stops the download */
  void *ctx;
  u32 max;                                            /* refuse bodies larger than this */
  u32 total;                                          /* out: Content-Length or 0 */
  u32 got;                                            /* out: bytes delivered */
  u32 from, count;                                    /* ask for these bytes only; count 0 = everything */
  u32 *skip, skip_max;                                /* with count: how much of what comes is to be passed over (servers that send
                                                       * everything all the same); more than skip_max is not done */
  const char *header;                                 /* one more line for the request, a key for example; not sent on after a redirect */
  const char *body;                                   /* not 0: a POST with this JSON */
  int form;                                           /* the body is a form, not JSON */
  u32 status;                                         /* out: the server's last HTTP status, 0 if it never answered */
} st_sink;
int http_load_roots(const char *pem_path);            /* number of trusted roots, <=0 on failure */
int http_get(const char *url, st_sink *sink, char *err, u32 errcap);  /* 0 ok */
/* For what goes on in the background (a refresh, the pictures): short timeouts, a server that did not answer is not
 * tried again until the next call of this, and everything ends soon once stopped() says so. 0: back to normal. */
void http_background(int (*stopped)(void));
int http_stopped(void);
void http_via(u16 port);                              /* from now on through the proxy of the VPN app on this port; 0: straight */
int http_url_ok(const char *url);                     /* https://, or http:// to an address in a home network */
int http_private(const char *host);                   /* 10.x, 172.16-31.x, 192.168.x, as numbers */
void http_allow_plain(int on);
void http_test_web(u16 port);                         /* test on a PC: every other host is this port of the PC, by its own name */
void http_resolve(const char *base, const char *ref, char *out, u32 cap);
