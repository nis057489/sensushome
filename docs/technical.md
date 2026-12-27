# How it works

| | |
|---|---|
| `SensusHome.exe` (`view/`) | shows `qml/main.qml` with the unit's own Qt 5.1 and talks to the unit: where the app may draw, the network permit, the car's position |
| `SensusHomeService.exe` (`core/`) | plain C without a C library: settings, Home Assistant, arriving, HTTPS with BearSSL. Its address for the screen is `127.0.0.1:47148` (`core/api.c`) |

The start-up, HMI, network and position code is that of Weather for Sensus and Fuel. New here:

* `core/arrive.c`: has the car come home? It knows positions and times only, so it can be read and tested alone.
* `core/home.c`: signing in, the things, what is done with them, and the request on arriving.
* `core/net/http.c`: also small POSTs, as JSON and as forms, and plain http to 10.x, 172.16-31.x and 192.168.x, given as numbers.

Home Assistant's [REST API](https://developers.home-assistant.io/docs/api/rest/) is used: `GET /api/`, `GET /api/states`, `GET /api/states/<id>`, `POST /api/services/<domain>/<service>`. The list of all states can be megabytes, so it is cut into its objects as it arrives, and only names and states of what can be tapped are kept (400 at most).

Signing in uses Home Assistant's own [login flow](https://developers.home-assistant.io/docs/auth_api/): `POST /auth/login_flow`, then the user name and password, then perhaps a code, and `POST /auth/token` for the tokens. The address is asked for a login flow before it is told anything, so a wrong one learns no password. A wrong password is never tried twice, because Home Assistant may block the car for it. The access token lasts half an hour and is only in memory; the refresh token is in `home.json`.

A request that may have reached Home Assistant is never sent again: starting a script twice would be wrong.

# To find out in a car

* Whether the unit's firewall lets the app reach an address in the home network. A rule for its port is added, and the permit of the network framework is only asked for when the unit refuses (error 10013).
* Whether the view, which gets the position, goes on while something else is on the screen: lines with `[alive]` in `home.log`.
* How long after arriving the car has joined the Wi-Fi: `[arrive]`.

Logs: `view.log` and `home.log` in `\HDD3\Qt\0x000000DF\data`, copied to a USB stick that has a folder `SmartHome-logs`.

## Through the VPN app

When it is switched on and the address at home does not answer directly, the service connects to `127.0.0.1:47150` and asks with `CONNECT` for the address at home (`through()` in `core/net/http.c`). That is the third state, `vpn`, next to `home` and `away`. Only `home` counts for arriving. `test_service.py by_vpn` checks it.
