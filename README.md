# Smart Home for the Sensus

Your own [Home Assistant](https://www.home-assistant.io/) on the Volvo Sensus head unit (IHU, Windows Embedded Compact 7 with Qt 5.1): the garage, lights, locks, switches, scenes and scripts as big buttons. If you want, it **opens the garage when you get home**.

**0.2.0-beta. Not tried in a car yet**, only on a PC and in an emulator of the unit's processor, against a stand-in for Home Assistant. It is built for software 3.0 and 3.2.

> [!CAUTION]
> Unofficial software can damage the head unit, and this app can open your home. You use it at your own risk. Do not use it while driving.

| Full screen | Half screen |
|---|---|
| <img src="docs/screenshots/things.png" alt="Garage door, hall light, front door, pump and a scene as big buttons" width="360"> | <img src="docs/screenshots/half.png" alt="The first four of them on the half screen" width="360"> |
| **Doors and locks ask first** | **Choosing what is shown** |
| <img src="docs/screenshots/confirm.png" alt="Open, Close, Stop or Cancel for the garage door" width="360"> | <img src="docs/screenshots/choose.png" alt="The list of things in Home Assistant" width="360"> |

## Setting it up

Everything is done on the car's screen, once:

1. Open the app and allow it to go online.
2. Tap **Sign in** and type the address of your Home Assistant, your user name and your password. If you use an authenticator app, its code is asked for next.
3. Choose up to eight things.

| Signing in | Settings |
|---|---|
| <img src="docs/screenshots/signin.png" alt="Fields for the address, the user name and the password above a keyboard" width="360"> | <img src="docs/screenshots/settings.png" alt="The settings, with opening the garage on arrival" width="360"> |

**The address at home** has to be in numbers, such as `192.168.1.10`, because the car cannot look up names like `homeassistant.local`. Home Assistant shows it under *Settings, System, Network*. Give it a fixed address in your router. Port 8123 is used unless you type another.

**From outside** the address must be one with `https`, such as `my-house.duckdns.org`. One address is enough. The other can be added in Settings, without the password.

**Or through a VPN**, with nothing at home open to the internet: set up the app [VPN](https://github.com/nis057489/sensusvpn), then switch on *Use the VPN app away from home* in Settings. The address at home is then used from everywhere. A connection through the VPN never counts as coming home, so it does not open the garage.

Better than your own user: make **a user for the car that is not an administrator**. The keyboard has the characters of a US keyboard, so its password should have no others.

## Opening the garage when you get home

*Settings, When I get home.* Choose it **at home**, with the car on your home Wi-Fi: that is how the app learns where home is. It can be a door, a light, a scene or a script, but never a lock. A script lets Home Assistant add conditions of its own, such as the time of day.

The Wi-Fi alone is not enough to go by. Home Assistant also comes back after a restart while the car stands in the garage, and the unit does not tell apps which Wi-Fi it is on. So all of this has to be true:

* the car has been more than 700 m away for at least half a minute,
* it is back within 400 m,
* Home Assistant answers at its address at home within 15 minutes of that.

It is done once for each trip, **without asking**. If the unit restarts on the way, the car has to be 700 m away again after that.

> [!IMPORTANT]
> Not known yet: whether the unit lets the app go on while another app is on the screen. If it does not, the garage only opens while Smart Home is on the screen. The app also has to have been opened once since the unit started. Its log says how long it was stopped (`[alive]`).

## What to know about safety

* **Your password is not kept.** It is used once, to sign in. The app keeps what Home Assistant gives it for that: an access of its own, which you can end in your Home Assistant profile under *Security*.
* **That access opens your home.** It is in the app's folder on the unit, where other homebrew apps can read it. That is why the user should not be an administrator. Sign out in Settings before you sell the car: Home Assistant is told as well, if it can be reached.
* If the app is not used for 90 days, Home Assistant ends the access and you sign in again.
* Over plain `http`, as at home, it goes only to an address in a home network, and so does the password. Once the app knows where home is, it does not even try that address more than 3 km away. Without a position it cannot tell, so another network with a device at the same address could be shown the access.
* Neither the password, the access, the address, the position nor the names of your things are in the log.
* It talks to your Home Assistant and to nothing else.

## Building

    pip install ziglang
    python build.py all            the service for the PC, and build/pkg for the unit
    python build.py car <XX>       build/car/*.vbf; XX = two capital letters, higher every time (HOME_PART=<number> for another Gracenote part)
    python tools/preview.py        try it on the PC (needs PySide6)

Tests: `tests/test_service.py`, `tests/test_screens.py` (PySide6), and `tests/emulate.py`, which runs the unit's own ARM program (unicorn, pefile). [docs/technical.md](docs/technical.md) has the rest.

## Licences

Made from [Weather for Sensus](https://github.com/aaayd/SensusWeather) by aaayd, and under the same licence: PolyForm Noncommercial 1.0.0, `LICENSE.md`. All of it: [THIRD-PARTY.md](THIRD-PARTY.md).
Required Notice: Copyright (c) 2026 aaayd (https://github.com/aaayd)
