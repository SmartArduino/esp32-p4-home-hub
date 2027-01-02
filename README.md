[中文](README.zh-CN.md) | English

# P4 Home Hub

**A smart-home hub that fits on one ESP32-P4 board. No Raspberry Pi, no Python, no Linux.** Plug it in, pick your Wi-Fi on the touch screen, and your MQTT devices show up by themselves.

<p align="center"><img src="docs/web-ui.png" width="640" alt="The hub's web page: device tiles and two automations"></p>
<p align="center"><sub>The hub's own web page, running in a browser against sample data.</sub></p>

Home Assistant is excellent, and it needs a computer that is always on, a Python stack and regular care. For a flat with a dozen plugs, lamps and sensors that is a lot. P4 Home Hub keeps the core and drops the rest:

| Core function | How the hub does it |
| --- | --- |
| **Talk to devices** | A built-in MQTT broker (Mosquitto). Devices connect straight to the hub. |
| **Find devices** | Understands Home Assistant's MQTT discovery format, so devices that can announce themselves to Home Assistant appear here without configuration. |
| **Show and control** | Tiles on the 5-inch touch screen and on a web page. Tap to switch. |
| **Automate** | Rules of the form "when *this* turns on / off / rises above / falls below, turn *that* on / off", edited on the web page and kept across restarts. |
| **Manage** | Everything through the two interfaces. Wi-Fi is set up on the touch screen. There is no configuration file and no `menuconfig` step. |

It starts in seconds, draws about as much as a phone charger, and the whole firmware is one flash image.

> **Status:** builds cleanly with ESP-IDF v5.5.3. The device registry and the automation rules are covered by tests that run on a PC, and the web page was exercised in a browser against a mock API. The on-board test of this first version is still pending, so expect rough edges and please [report what you see](../../issues).

**Board site:** [wiring and ESP-IDF setup](https://p4a.doit.am/en/docs/) · [pins and schematic](https://p4a.doit.am/en/hardware/) · [project page](https://p4a.doit.am/en/apps/hub/)

## What works with it

Any device or bridge that publishes **Home Assistant MQTT discovery** messages, for example Zigbee2MQTT, ESPHome in MQTT mode, Tasmota with Home Assistant discovery enabled, and OpenMQTTGateway.

Supported entity types: **switch**, **light** (on / off), **sensor**, **binary_sensor**. Up to 48 entities and 16 rules.

Not supported: brightness and colour, climate, covers, cameras, scripts, scenes, history, users, add-ons and integrations other than MQTT. Templates are understood only when they pick a field (`{{ value_json.temperature }}`). If you need those, you need Home Assistant.

## Hardware

One board, nothing to wire:

- **ESPP4-A dev board** (ESP32-P4 DevKit v1.1) with its 4.96" MIPI-DSI touch screen.
- A USB-C cable or 5 V supply.

Where to buy: [Doiting store](https://www.doiting.com/product/esp32-p4-development-board-with-espp4-a-module-dual-core-risc-v-dual-band-wi-fi-6-bluetooth-5-4-mipi/) (international) · [Taobao](https://item.taobao.com/item.htm?id=1095988190697) (China).

The module has 2.4 GHz and 5 GHz Wi-Fi built in, so the hub can sit on your 5 GHz network while your devices stay on 2.4 GHz, as long as the router bridges the two (home routers do).

## Install

You need ESP-IDF v5.5 or later (built here with v5.5.3).

```sh
git clone --recursive https://github.com/SmartArduino/esp32-p4-home-hub
cd esp32-p4-home-hub
idf.py build
idf.py -p /dev/ttyUSB0 flash monitor
```

On boards with ESP32-P4 revision v3.x, flashing needs esptool 4.12.0 or later (`pip install -U esptool` inside the ESP-IDF environment).

## First start

1. On the touch screen open **Settings → Wi-Fi setup**, tap your network and type the password. The hub remembers it.
2. **Settings** now shows the hub's address. Give the hub a fixed address in your router, because your devices will point at it.
3. In each device (or in Zigbee2MQTT), set the MQTT server to that address, port `1883`, no user name, and switch on Home Assistant discovery.
4. The devices appear on the screen. Open `http://<hub address>` in a browser to add automations.

## Good to know

- The broker and the web page have **no password**. Run the hub on a home network you trust and never forward its ports to the internet.
- Discovered devices are kept in memory. After a restart the hub announces itself (`homeassistant/status: online`) and devices that follow the convention report in again within seconds.
- A rule acts once, at the moment its condition becomes true. "Above 26" fires when the temperature crosses 26, not on every later reading.
- Names in common Chinese characters display on the touch screen.

## The same board runs PXA: apps and games

<p align="center"><img src="https://raw.githubusercontent.com/SmartArduino/pxa-workspace/master/docs/images/pxa-store-install-espp4-a.gif" width="220" alt="ESPP4-A running PXA: opening the store and installing an app"></p>

P4 Home Hub is a single-purpose firmware. The same ESPP4-A board also runs [PXA](https://pxa.doit.am), an open-source app system with a desktop and an app store, where apps and games install over Wi-Fi without reflashing. The board runs one of the two at a time, and you switch by flashing.

- Flash PXA from the browser: [pxa.doit.am/flash](https://pxa.doit.am/flash)
- Source: [pxa-system](https://github.com/SmartArduino/pxa-system) · [pxa-apps](https://github.com/SmartArduino/pxa-apps) · [pxa-workspace](https://github.com/SmartArduino/pxa-workspace)

## How it is built

| File | Job |
| --- | --- |
| [`main/core.c`](main/core.c) | Device registry from discovery messages, state tracking, rules. Plain C, no ESP-IDF calls. |
| [`main/hub.c`](main/hub.c) | Runs the broker, connects the hub to it as a client, stores rules in NVS. |
| [`main/ui.c`](main/ui.c) | LVGL 9 touch screen, including Wi-Fi setup with an on-screen keyboard. |
| [`main/web.c`](main/web.c), [`main/web/index.html`](main/web/index.html) | The management page and a five-route JSON API. |
| [`main/net.c`](main/net.c) | Wi-Fi with the standard `esp_wifi` API. |

The core has no hardware dependencies, so its tests run on any PC with gcc:

```sh
IDF_PATH=~/esp/esp-idf sh test/run.sh
```

Rules are a JSON array, which is also what `POST /api/rules` accepts:

```json
[{"when": "bedroom_temperature", "is": "above", "value": 26, "then": "fan_relay", "turn": "on"}]
```

The board definitions and the wireless component come from the [ESPP4-A repository](https://github.com/SmartArduino/ESPP4-A), included as a submodule under `third_party/`.

## Wish list

- Time-based rules (sunrise, schedules) and rules with more than one condition.
- Brightness for lights, and cover and climate tiles.
- A password for the broker and the web page.
- Keep discovered devices across restarts.
- Bluetooth sensors read directly through the module's BLE, without a bridge.

Pull requests are welcome.

## Related

- [esp32-p4-ha-panel](https://github.com/SmartArduino/esp32-p4-ha-panel): if you keep Home Assistant, a touch panel and camera for it on the same board.
- [esp32-p4-airscope](https://github.com/SmartArduino/esp32-p4-airscope): dual-band Wi-Fi and BLE scanner.
- [esp32-p4-mijia-panel](https://github.com/SmartArduino/esp32-p4-mijia-panel): an unofficial Mi Home (Mijia) touch panel for the same board, logged in by QR code from the Mi Home app.
- [esp32-p4-music-player](https://github.com/SmartArduino/esp32-p4-music-player): a touch-screen music player for the same board, with MP3/WAV from a TF card, album art and synced lyrics.
- [xiaozhi-esp32-p4-a](https://github.com/SmartArduino/xiaozhi-esp32-p4-a): the XiaoZhi AI voice assistant ported to the same board.
- [esp32-p4-wifi-csi](https://github.com/SmartArduino/esp32-p4-wifi-csi): camera-free activity recognition from 5 GHz Wi-Fi CSI, with inference on an ESP32-P4 (built for the Espressif Function EV Board).
- [esp32-p4-live-voice](https://github.com/SmartArduino/esp32-p4-live-voice): live voice and video conversation with the OpenAI Live API, with Wi-Fi and API key set over Bluetooth from a web page (unofficial, not run on the board yet).
- [esp32-p4-cast](https://github.com/SmartArduino/esp32-p4-cast): a wireless display for Android phone mirroring, a PC screen shared from the browser, photos, and AirPlay and DLNA music (it builds, not run on the board yet).
- [esp32-p4-matter-panel](https://github.com/SmartArduino/esp32-p4-matter-panel): a Matter controller with a touch screen: scan a device's QR code with the camera, then control lights, blinds, climate, locks and sensors over the local network (it builds, not run on the board yet).
- [tessera-deck](https://github.com/SmartArduino/tessera-deck/tree/espp4-a): a touch macro panel for your PC on the same board, connected over USB (port of an MIT project; it builds, not run on the board yet).
- [tiny386](https://github.com/SmartArduino/tiny386/tree/espp4-a/esp/espp4a): a DOS PC with its keyboard on the touch screen; starts FreeDOS without a card (builds, not run on the board yet).
- [esp32flight](https://github.com/SmartArduino/esp32flight/tree/espp4-a): a desk flight radar with the aircraft around you, their routes, heights and types (builds, not run on the board yet).
- [draftling](https://github.com/SmartArduino/draftling/tree/espp4-a): a distraction-free writing device for Markdown, for a USB or Bluetooth keyboard (builds, not run on the board yet).
- [esp32-usb-to-airprint](https://github.com/SmartArduino/esp32-usb-to-airprint/tree/espp4-a): makes a USB printer an AirPrint printer (builds, not run on the board yet).
- [esp32-p4-airscope-pro](https://github.com/SmartArduino/esp32-p4-airscope-pro): Wi-Fi air-time analyzer and packet recorder for Wireshark (builds, not run on the board yet).
- [awesome-esp32-p4](https://github.com/SmartArduino/awesome-esp32-p4): 130+ open-source projects for the ESP32-P4.

## License

Apache-2.0, see [LICENSE](LICENSE). The MQTT broker is Eclipse Mosquitto (EPL-2.0 / EDL-1.0), pulled in as the `espressif/mosquitto` component. The wireless component in the ESPP4-A submodule is a prebuilt library under its own licence; see that repository's NOTICE.

Home Assistant is a trademark of its owners. This project is independent: it reads the public MQTT discovery format and is not affiliated with or endorsed by the Home Assistant project.
