/* main.c - the service of Smart Home (SensusHomeService.exe).
 *
 * On the unit it is started by the screen; the unit could too, if the manifest named it. On a PC it runs against a
 * folder that stands in for the unit's drives:
 *   homesvc --root <folder> [--port N] [--server test] [--vpn N] [--link <name>]
 * --vpn: the port of the VPN app's proxy. --permit asks a screen for the network, as on the unit (tests/permit-test.cpp plays it).
 * --server makes everything quick and allows http://127.0.0.1, for tests; --link gives the block shared with the screen (link.h) a name of its own. */
#include "app.h"
#include "platform/platform.h"
#include "net/net.h"

char g_app[300], g_data[300];
#ifndef ST_IHU
static int g_permit;
#endif
link_block *g_link;

/* 1: ended; 0: another one runs already */
static int start(const char *root, const char *app_dir, u16 port, u16 vpn, const char *server, const wchar_t *link)
{
  char path[340];
  u32 i, last = 0;
  int n;
  pl_init(root);
  st_copy(g_app, sizeof g_app, app_dir);
  for (i = 0; app_dir[i]; i++) if (app_dir[i] == '\\') last = i;      /* ...\0x000000DF\app -> ...\0x000000DF\data */
  st_copy(g_data, last + 1 < sizeof g_data ? last + 1 : sizeof g_data, app_dir);
  st_cat(g_data, sizeof g_data, "\\data");
  if (!pl_single_instance()) {
    if (pl_net_init() || !api_take_over(port)) return 0;
    for (n = 0; !pl_single_instance(); n++) { if (n == 100) return 0; pl_sleep(100); }
  }
  pl_mkdirs(g_data);
  st_fmt(path, sizeof path, "%s\\home.log", g_data);
  pl_log_open(path);
  pl_log("Smart Home " ST_VERSION " starting in %s", g_app);
  if (link) g_link = pl_shared(link, sizeof *g_link);
  if (!g_link) g_link = pl_alloc(sizeof *g_link);     /* without the screen's half: no position, no units, no tile */
  if (!g_link) return 1;
  st_fmt(path, sizeof path, "%s\\cacert.pem", g_app);
  n = http_load_roots(path);
  if (n > 0) pl_log("%d trusted certificate roots", n); else pl_log("no trusted certificate roots in %s", path);
  if (pl_net_init()) pl_log("no network");
#ifdef ST_IHU
  permit_enable(1);
#else
  permit_enable(g_permit);
#endif
  home_start(server != 0, vpn);
  api_serve(port);
  return 1;
}

#ifdef ST_IHU
#include <ihu/ihu.h>
#include "../view/args.h"

int svc_qt_run(int *argc, char **argv);                /* view/svc_qt.cpp */
static char g_dir[300];

static DWORD serve(void *arg)
{
  (void)arg;
  /* when another one runs already this one stays, idle: the unit started it and expects it to live */
  if (start(0, g_dir, API_PORT, VPN_PORT, 0, LINK_MAP)) TerminateProcess((HANDLE)66, 0);      /* CE's pseudo handle of this process */
  return 0;
}

int ihu_main(void)
{
  static prog_args a;
  wchar_t w[260];
  DWORD tid;
  HANDLE h;
  int n = (int)GetModuleFileNameW(0, w, 260), i;
  while (n > 0 && w[n - 1] != L'\\') n--;
  if (n > 0) n--;
  for (i = 0; i < n && i < (int)sizeof g_dir - 1; i++) g_dir[i] = w[i] < 128 ? (char)w[i] : '?';
  if (!g_dir[0]) st_copy(g_dir, sizeof g_dir, "\\HDD3\\Qt\\" APP_ID "\\app");
  args_get(&a);
  if (a.argc >= 3 && (h = CreateThread(0, 0, serve, 0, 0, &tid)) != 0) { CloseHandle(h); return svc_qt_run(&a.argc, a.argv); }      /* started by the unit: register with it */
  serve(0);                                            /* started by the screen */
  return 0;
}
#else
int main(int argc, char **argv)
{
  static wchar_t name[80];
  const char *root = 0, *server = 0, *link = 0;
  u32 port = API_PORT, vpn = VPN_PORT, n = 0;
  int i;
  for (i = 1; i < argc; i++) if (st_eq(argv[i], "--permit")) g_permit = 1;
  for (i = 1; i + 1 < argc; i++) {
    if (st_eq(argv[i], "--root")) root = argv[++i];
    else if (st_eq(argv[i], "--server")) server = argv[++i];
    else if (st_eq(argv[i], "--vpn")) st_parse_u32(argv[++i], &vpn);
    else if (st_eq(argv[i], "--link")) link = argv[++i];
    else if (st_eq(argv[i], "--port")) st_parse_u32(argv[++i], &port);
  }
  if (!root) return 2;
  for (; link && link[n] && n < 79; n++) name[n] = (wchar_t)link[n];
  return start(root, "\\HDD3\\Qt\\" APP_ID "\\app", (u16)port, (u16)vpn, server, link ? name : 0) ? 0 : 1;
}
#endif
