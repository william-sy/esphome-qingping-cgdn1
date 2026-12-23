# Reading the stock firmware out of the unit (optional)

Only useful while **stock is still in the other OTA slot**, i.e. before the first ESPHome-to-
ESPHome OTA ([install.md](install.md) step 5). That OTA overwrites the stock slot for good.
The dump build serves that slot once over TCP, so you can keep a copy of the stock image
without opening the case.

## Before you start

- **Never use ESPHome's own OTA** (dashboard Install, `esphome run`/`upload`, HA update entity,
  captive portal) for this: it writes the other slot, which is the one you want to read.
- Pick a throwaway token and put it in `secrets.yaml` (16-64 characters, not `change-me...`):
  ```yaml
  dump_token: "some-random-string-1234"
  ```

## 1. Build

Use the same options as your current install, plus `dump`. Keep `trial_mode true` so any
reboot returns to stock while you work:

```sh
esphome -s trial_mode true -s dump true compile cgdn1.yaml
```

(Add your other `-s` options too, e.g. `-s portable true`.) The image to push is
`.esphome/build/cgdn1/build/firmware.ota.bin`, never `firmware.factory.bin`.
`pytest tests/test_esphome_image.py -rs` should pass.

## 2. Get the unit back to stock, then push

The push tool talks to the *stock* firmware, so the unit must be running stock:

- Currently on ESPHome in trial mode: press **Restart** in HA (or leave it 15 min without an
  API client). It boots stock.
- Check stock is up: it publishes on its MQTT "up" topic (install.md step 1).

Then, exactly as in install.md step 3 (stock writes the *inactive* slot, which holds your old
ESPHome build, so the stock slot is untouched):

```sh
python3 tools/cgdn1_ota_push.py .esphome/build/cgdn1/build/firmware.ota.bin --append-crc \
    --broker <broker> --mac <WIFIMAC> --pw-file <file with the broker password>
```

Wait for `monitor acknowledged all N bytes`.

## 3. Check the log, then dump

The unit boots the dump build. Watch the log (`esphome -s trial_mode true -s dump true logs cgdn1.yaml`):

- `Trial mark result: OK` must show (as in install.md step 4).
- On the first connection the log prints `inactive slot holds "<project_name>" <version>`. A
  stock image names something other than `esphome...`. If you see
  `inactive slot unreadable or not a different firmware, refusing`, stop: that slot is not stock
  (or its descriptor is unreadable) and nothing was sent.

Dump it (port 8266, token as the first line, then keep the connection open while it streams):

```sh
(echo "some-random-string-1234"; sleep 90) | nc <device-ip> 8266 > stock_slot.bin
ls -l stock_slot.bin      # 1966080 bytes (0x1E0000)
```

The log ends with `dump complete` and `listener closed`. After one complete dump the listener
shuts down until the next reboot. The file is the whole partition: the stock image followed by
0xFF/old data. `strings stock_slot.bin | less` works directly.

## 4. Clean up

- The dump only serves a slot whose app descriptor says exactly `miio_app` (the stock 4.8.5 name,
  set as `expect_project` in `packages/dump_true.yaml`); anything else, such as an older ESPHome build
  with your credentials, is refused.
- Rebuild **without** `-s dump true` and push it the same way (step 2: Restart to stock, push),
  so the listener is gone.
- The token travels in cleartext on your LAN. Use a throwaway one and don't reuse it.

## If it doesn't work

- Connection refused/times out: the listener starts ~15 s after boot, and only with the dump
  build running. Port 8266 must be reachable from your PC.
- Dump aborted: reconnect (the listener stays up after a failed attempt).
- Stock slot already overwritten by an ESPHome OTA: the dump is refused. Ask the
  noxend/qingping-cgdn1 project for a stock image instead.
