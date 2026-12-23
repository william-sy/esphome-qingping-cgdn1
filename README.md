# ESPHome for the Qingping Air Monitor Lite (CGDN1)

> [!WARNING]
> **Installing this can brick your monitor, and there are no guarantees.** The install replaces
> the firmware over the air with no rollback. If an image fails to boot, the only way back is a
> USB-TTL (3.3 V UART) adapter wired to the ESP32 inside the case. Getting to the board means
> taking out the glued-in screen, which can break it. Use at your own risk: no warranty, no
> support, and no liability for a dead or damaged device.

ESPHome firmware for the Qingping Air Monitor Lite (CGDN1, ESP32 "Dany-ESP" hardware), with
the stock screen, touch slider, status LED and battery handling re-created. It runs fully
local, with no cloud connection.

Installed over the air from the stock firmware, without opening the case. See
**[docs/install.md](docs/install.md)** before trying.

## Optional fixed idle screen and PM power control

The **Idle screen** setting keeps the existing moving sensor page by default.
Select **CO2 + temperature** for a stationary two-reading layout: large CO2 at
fixed coordinates above temperature. **Idle screen delay** (1–300 seconds)
controls when it returns after a touch; touching still lets you browse normal
pages. The existing **Display**, **Display brightness** (1–6) and night-mode
settings still apply. Stationary OLED pixels can burn in: dimming and night mode
reduce exposure but do not eliminate that risk.

The **PM sensor** switch controls the physical PM module supply on GPIO13. OFF
stops its polling and marks PM1.0/PM2.5/PM10 unavailable; it does not report zero
or leave old numbers visible. ON waits 30 seconds for airflow before reading.
The switch is restored across reboots and defaults to ON for a new install.
The boot probe runs while the rail is still held on, then the saved OFF state
is applied, so a restored OFF does not permanently fail the sensor's setup.
GPIO18 and the GPIO23 power latch are not changed by this feature. The GPIO13
mapping is also used by [noxend's CGDN1 PM driver](https://github.com/noxend/qingping-cgdn1/blob/main/firmware/components/sensors/pm_sensor.c).
Verify rail isolation and fan behaviour on your board revision. Powering the PM
module off can change internal airflow/self-heating; do not assume the previous
temperature compensation is calibrated for that mode.

To optionally use HA aggregates **only on the idle screen**, enable the package:

```yaml
substitutions:
  ha_display: "true"
  ha_display_entity: sensor.cgdn1_display_feed
```

Create a Home Assistant Template sensor whose state is:

```jinja
{{ as_timestamp(now()) | int }}|{{ states('sensor.room_co2') }}|{{ states('sensor.room_temperature') }}
```

Use room helpers that already validate their physical sources. `now()` produces
a minute heartbeat even if both numbers are unchanged. The device accepts a feed
only after HA time synchronisation and rejects stale/future/malformed snapshots.
Each reading falls back independently to its own fresh local measurement; when
both sources fail it shows dashes. The feed expires after 180 seconds, and any
API client disconnect conservatively clears it until the next heartbeat.
The physical sensors exported to HA stay unchanged: do not use the screen feed
or the four **Display ...** diagnostic entities as room-aggregate inputs.

Host tests cover timeout/wraparound, invalid/partial data, recovery, fixed pixel
bounds and power/warmup cancellation. On one stock-4.3.4 CGDN1 the app was also
installed through stock OTA and tested with real partial/unavailable HA feeds
and PM OFF → ON → OFF while CO2/SHT4x continued measuring. This does not establish
support for every board revision; audible fan behaviour requires physical checking.

## Status icons, clock, unit and CO2 calibration

- **WiFi (top left) and battery (top right)** show on the sensor and clock pages, as on stock, at a
  small 16 x 10 px size. Both are drawn here (the stock WiFi bitmap is larger and does not scale
  down cleanly, and the stock battery bitmap could not be recovered): a dot and up to three arcs for
  the signal (an X when not connected), an outline with a fill for the battery, which steps up while
  charging. They move 1 px a minute on their own small track so no pixel stays lit.
- **Pixel drift** (Off / Slow 1 px per minute / Medium 1 px per 10 s / Fast 1 px per 125 ms) sets how
  the sensor pages move against burn-in. Default Slow. Off keeps everything still.
- **Clock page**: HH:MM from the wall clock (SNTP by default: the **NTP server** text entity
  picks your NTP server at runtime (default `pool.ntp.org`, or `-s ntp_server <host>` at build time; a LAN
  without internet needs its own), the **Time zone** select picks the zone with its summer-time rules; `-s clock homeassistant`
  takes time and zone from Home Assistant instead), between humidity and the info page. **Clock format**
  switches 24 h / 12 h (with AM/PM). Dashes until the clock is set.
- **Temperature unit** (Celsius / Fahrenheit) changes the temperature page and the idle layout. The
  entities exported to Home Assistant stay in Celsius; HA converts them with its own unit system.
- **CO2 automatic self-calibration** (stock `co2_asc`) is a build option, `-s co2_asc false`
  (default `true`). ESPHome applies it once at boot, so it is not a runtime switch.

## Settings page without Home Assistant

`-s web true` adds a settings page at `http://<device-ip>/` (every setting entity: temperature
offset and unit, clock format, pixel drift, brightness, night mode, ...). Login `admin` +
`web_password` from `secrets.yaml` (digest auth). `-s web open` has no login at all: anyone on the
network can change settings, and so can any website opened in a browser on that network (a page can
make the browser send requests to the unit: cross-site request forgery; router DNS-rebind protection
does not stop that, and ESPHome's web server has no switch for an Origin check). Use `open` only on a
network and with browsers you trust. In `open` mode the Restart, "Boot other firmware slot" and
"Calibrate CO2 (forced)" buttons are left out and the log stream is off. In `web: true` those buttons
stay (they are also needed from Home Assistant), so a browser that is logged in to the page can be
made to press them by a malicious site: log out (close the browser) after use. The page cannot upload
firmware in either mode (`ota: false`). It costs about 50 KB of flash.

## Heat, power and screen settings

The sensors are what matters, the board heats itself, and the temperature model can only
correct so much, so these reduce the heat (all are entities on the settings page / in HA unless
noted):

- **PM interval** (minutes, default 5; 0 = always on): the PM module (fan and laser, the biggest
  heat source) is powered for a 30 s warm-up and one reading every N minutes and off in between. The
  last values stay on screen. The temperature model is not calibrated for this, so check readings
  against a reference thermometer after a couple of hours.
- **PM sensor** switch: off entirely.
- **Screen off after** (seconds, default 60; 0 = never): the panel goes dark, a touch or the back
  button wakes it. The status LED stays on as the room indicator (CO2 level), so it shows both
  that the unit is on and the air quality. Night mode and the Display switch still turn the LED off.
- **Screen refresh** (125 ms .. 1 s, default 250 ms) and **Pixel drift** (see above).
- **Auto power off (battery)** (minutes, default 0 = never): on battery only, after this many idle
  minutes; the back button powers it on again.
- Build options: `-s cpu_mhz 80|160|240` (default 160), `-s wifi_ps none|light|high` (WiFi modem
  sleep; ESPHome may still force it off while the Bluetooth proxy is on), `-s co2_mode
  periodic|low_power_periodic` (SCD40 reading every 5 s / every 30 s, about 1/5 of its heat),
  `-s web true|open` (settings page), `-s clock
  sntp|homeassistant`.

## Calibration, LED thresholds, pages and idle screens

- **Calibration** (stock `*_offset` / `*_zoom`): offsets and zooms for temperature, humidity, CO2,
  PM2.5 and PM10. A non-zero zoom (0.1 % units) replaces the offset. **Calibrate CO2 (forced)**
  sets the SCD40 to "CO2 calibration reference" (default 420 ppm): fresh outdoor air for 3+ minutes
  first, and a wrong reference makes every later reading wrong. **CO2 interval** is how often the
  CO2 value is published.
- **LED thresholds** (stock `*_led_th`): text entities such as `1000, 2000, 3000` for CO2, the
  temperature, humidity and PM2.5 / PM10 (empty PM = the "PM standard" table). A value that is not
  that many ascending numbers is ignored.
- **Show ... page** switches pick which pages are in the ring (PM1.0, PM2.5, PM10, CO2, temperature,
  humidity, clock); the info page is always there.
- **Idle screen**: "Selected sensor", "CO2 + temperature" (fixed), "Clock" (jumps to the clock page)
  or "Carousel" (slides through the pages every **Auto page time** seconds), after **Idle screen
  delay** seconds without touch.
- **Charge screen**: a long press of the back button on USB power shows a big battery and percent for
  10 s after each touch (stock "power off" on USB); a long press again returns. On battery it powers
  off as before.

## More than one unit

Each unit needs its own name, or Home Assistant sees two devices called `cgdn1`:
`esphome -s name cgdn2 compile cgdn1.yaml`. The same `secrets.yaml` (WiFi, `api_key`, passwords) works
for all of them; each unit's settings (time zone, NTP server, calibration, ...) are its own. To
provision a new unit (BLE, then the MQTT push in [docs/install.md](docs/install.md)) you need its
Wi-Fi MAC: scan the BLE advert (the unit in pairing mode advertises its Wi-Fi MAC reversed in the
service data) or read it from your router. After the first ESPHome flash, update over WiFi with
`esphome run` / OTA as usual. [docs/dump-stock.md](docs/dump-stock.md) shows how to read the stock
firmware out of a unit before the first OTA overwrites it.

## Features

| Area        | What you get                                                                 |
|-------------|------------------------------------------------------------------------------|
| Sensors     | CO2 (SCD40), PM1.0/2.5/10 (PMSA003I), temperature/humidity (SHT4x)           |
| T/RH        | Stock self-heating compensation (`cgdn1_tcomp`) with a measured display + Bluetooth heat model, tunable from HA ("Heat model" Stock/Measured), plus offsets |
| Bluetooth   | Passive Bluetooth proxy for Home Assistant (advertisements only), switchable; optional BTHome broadcasts (see below) |
| Battery     | Voltage, stock percent table, charge current, charging state                 |
| Display     | Stock pages and digits plus a PM1.0 page, push slide on touch, burn-in drift (adjustable), brightness, night mode; WiFi (top left, the stock icons) and battery (top right) indicators; a clock page (24 h or 12 h, "Clock format"); "Temperature unit" Celsius/Fahrenheit; an info page (version, MAC, WiFi/IP, fallback AP, Bluetooth, uptime) that moves on after 10 s |
| Touch       | Taps/swipes/long touch from the ATtiny814 slider, as HA events               |
| Messages    | Optional: notifications and questions over MQTT, answered by a tap or swipe (see below) |
| LED         | Stock level colours for the reading on screen (PM standard selectable)       |
| Power       | Back button: click toggles the display, long press powers off (on battery)   |
| Safety      | Trial-mode install, "Boot other firmware slot" button                        |
| Portable    | Optional: for a unit carried around and read over BLE, without WiFi or HA (see below) |

## Layout

```
cgdn1.yaml               device configuration
components/              external components
  cgdn1_boot             power latch, stock partition table, power-off, trial mode, flash log
  cgdn1_display          OLED driver (two panel variants) + stock page renderer
  cgdn1_touch            ATtiny814 touch slider + gesture decoder
  cgdn1_tcomp            stock T/RH self-heating compensation + display/Bluetooth heat model
  cgdn1_led              stock RGB status LED logic
  cgdn1_night            stock night mode window
  cgdn1_notify           MQTT screen messages: queue, answers, word wrap
packages/mqtt_*.yaml     optional MQTT screen messages (substitution mqtt_messages)
packages/bthome_*.yaml   optional BTHome v2 BLE broadcasts (substitution bthome)
packages/portable_*.yaml optional portable build (substitutions portable, timezone)
tools/cgdn1_ota_push.py  push an image to the stock firmware over local MQTT
tools/gen_stock_icons.py regenerate stock_icons.h from a stock firmware image
tests/                   host tests (g++ for the C++ logic, image/partition checks)
docs/                    install guide, hardware map
```

## Screen messages over MQTT

Optional, off by default. Build with `esphome -s mqtt_messages true compile cgdn1.yaml` and
fill in the `mqtt_*` entries in `secrets.yaml`: next to the HA API the device then connects to
that MQTT broker for on-screen messages only (no discovery; HA keeps using the API). Publish,
not retained, to `cgdn1/notify` (the prefix is the device name):

```json
{"id": "door", "title": "Front door", "text": "Open for 10 min. Lock it?",
 "actions": {"tap_left": "Lock", "tap_right": "Ignore"}, "timeout": 60}
```

- Only `text` is needed; a plain-text payload works too. Without `actions` it is a notification
  (10 s, any touch dismisses it); with `actions` it is a question (60 s) that only a mapped
  gesture answers: `tap_left`, `tap_centre`, `tap_right`, `swipe_left` (toward the left end),
  `swipe_right`. The labels show in a hint row at the bottom.
- `timeout` 1-3600 s from when the message is first on screen; `wake` (default `true`) lights a
  dark screen for it. One message shows, up to 4 wait; the same `id` replaces a queued one.
- A message with an `id` reports how it ended on `cgdn1/notify/response`:
  `{"id": "door", "response": "tap_left", "label": "Lock"}`, or `response` `dismissed`,
  `timeout`, `cleared` or `dropped` (queue full).
- `cgdn1/notify/clear`: an id removes that message, an empty payload removes all.
- The text takes the largest font (24/20/17/14 px) that fits it whole; ASCII and Cyrillic.

<details>
<summary>Example: Home Assistant automation (ask to lock the front door)</summary>

After the door has been unlocked for 10 min it asks on the screen: tap left locks it, tap right
ignores it. If someone locks it before answering, the question is cleared from the screen.
`lock.front_door` is a placeholder.

```yaml
alias: Front door - ask on the air monitor to lock it
mode: single
triggers:
  - trigger: state
    entity_id: lock.front_door
    to: unlocked
    for: "00:10:00"
actions:
  - action: mqtt.publish
    data:
      topic: cgdn1/notify
      payload: >-
        {{ {"id": "front_door",
            "title": "Front door",
            "text": "Unlocked for 10 min. Lock it?",
            "actions": {"tap_left": "Lock", "tap_right": "Ignore"},
            "timeout": 120} | to_json }}
  # An answer on the screen, or someone locking it by hand.
  - wait_for_trigger:
      - trigger: mqtt
        id: answer
        topic: cgdn1/notify/response
        value_template: "{{ value_json.id }}"
        payload: front_door
      - trigger: state
        id: locked
        entity_id: lock.front_door
        to: locked
    timeout: "00:02:30"  # fallback: the device itself reports "timeout" after 120 s
    continue_on_timeout: false
  - choose:
      - conditions: "{{ wait.trigger.id == 'locked' }}"
        sequence:
          - action: mqtt.publish
            data:
              topic: cgdn1/notify/clear
              payload: front_door
      - conditions: "{{ wait.trigger.payload_json.response == 'tap_left' }}"
        sequence:
          - action: lock.lock
            target:
              entity_id: lock.front_door
          - action: mqtt.publish
            data:
              topic: cgdn1/notify
              payload: '{"text": "Front door locked", "timeout": 4}'
```

`to_json` keeps the payload valid whatever the text holds; the `value_template` / `payload` pair
makes the wait react to this question's id only.

</details>

## BTHome broadcasts

Optional, off by default. Build with `esphome -s bthome true compile cgdn1.yaml` and the unit
sends its readings every 5 s as passive [BTHome v2](https://bthome.io/) BLE advertisements:
battery, temperature and humidity (compensated), PM2.5, PM10 and CO2. Any BTHome receiver
nearby can read them, with no pairing or connection: a phone app such as AndroidAQL, or Home
Assistant's BTHome integration through any Bluetooth adapter or proxy. They stop while the
"Bluetooth" switch is off.

- **Unencrypted, from the unit's fixed MAC.** Anyone in range can read the values, and a unit
  carried around can be recognised wherever it goes.
- **Shown twice in Home Assistant** for a unit also added through the ESPHome integration: HA
  discovers the BTHome device too (ignore that discovery to avoid it).

## Portable use

Optional, off by default. By default the unit expects to sit on one WiFi network next to Home
Assistant: out of range it opens a fallback AP with a captive portal; after 15 min without an
API client (no WiFi included) ESPHome reboots it; its clock and time zone come from HA. For a
unit carried around and read mostly over BLE, build with
`esphome -s portable true -s bthome true compile cgdn1.yaml` (without `bthome` nothing uses
Bluetooth):

- **No WiFi/API reboot timeouts.** Out of range or without HA is normal. To manage the unit at
  more than one site, edit `wifi:` in `cgdn1.yaml` to list them under `networks:`.
- **WiFi off between searches.** Out of range ESPHome would rescan nonstop. After 5 min without
  a connection WiFi goes off ("WiFi off" on the info page), and every 30 min it looks again for
  5 min; OTA and the API come back with it.
- **Fallback AP only on a long touch.** Hold the slider still for 7 s: WiFi comes on now, and
  if it does not connect, the "cgdn1 Fallback" AP (password `ap_password`) with its captive
  portal is up for 10 min to fix the WiFi credentials. Without a WiFi connection by then the
  unit restarts. The AP never comes up on its own, so it isn't offered wherever the unit goes.
- **Clock from SNTP** (any network with internet access), in UTC unless built with
  `-s timezone <zone>` (e.g. `America/Chicago`). Night mode's hours are in that zone. Until the
  first sync after a boot, night mode does nothing.
- **No Bluetooth proxy.** With no HA to forward to, its scanning only costs radio time,
  battery and heat. The BLE stack and the "Bluetooth" switch stay for BTHome (`-s bthome true`).
  The "Bluetooth heat" term (1.6 C) was measured with the proxy scanning; the heat of BTHome
  broadcasts alone is not measured and is likely lower, so compensated temperature may read up
  to that much low. Tune "Bluetooth heat", or turn off "Bluetooth heat compensation", from HA.

In trial mode (`-s trial_mode true`) the 15 min API timeout stays, so a trial build that never
gets on WiFi, or never sees an API client, goes back to stock by itself. The restart at the end
of a long-touch AP also goes back to stock.

## Development

```sh
pip install -r requirements.txt
cp secrets.yaml.example secrets.yaml
esphome compile cgdn1.yaml
pytest -rs
```

The C++ logic in the components (`*.h` with no ESPHome includes) is unit-tested on the host
with the system C++ compiler.

## Third-party material

`components/cgdn1_display/stock_icons.h` contains bitmaps (outline digits, labels, page icons)
extracted from Qingping's stock 4.8.5 firmware, for an identical look. They are not covered by
the MIT license. `tools/gen_stock_icons.py` regenerates the header from your own copy of the
stock image.

Qingping is a trademark of its owner. This project is not affiliated with or endorsed by
Qingping.

## Physical report freshness in Home Assistant

CO2 and compensated temperature/humidity opt into `force_update`. Home
Assistant otherwise deduplicates identical native-API values before updating
`last_reported`, so a valid constant reading can appear stale to a room helper.
Use these physical exports as aggregate inputs; the optional display feed and
display diagnostics are screen-only and must not feed the same aggregates.

## License

MIT, see [LICENSE](LICENSE), except as noted above.
