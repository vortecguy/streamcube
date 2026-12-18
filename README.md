# StreamCube

Firmware for the ESP8266 "Smart Weather Clock" cube (240×240) that shows the live state of your
YouTube stream: a coloured frame for stream health, the stream's title and running time, viewers
with a graph over the whole stream, a small live frame of the video, likes, views, the resolution
YouTube receives, and YouTube's own warnings and errors. It finds the live stream by itself. The
only setup is WiFi and one sign-in with a QR code.

Website: [vortecguy.github.io/streamcube-site](https://vortecguy.github.io/streamcube-site/) ·
[Privacy policy](https://vortecguy.github.io/streamcube-site/privacy.html)

<p align="center"><img src="docs/screenshots/live.png" width="320" alt="StreamCube's live screen: a green health frame, LIVE 1:42:13, the stream title, 1,284 viewers up 39, a viewer graph, the stream's live frame, 412 likes, 9.8K views and 1080p60"></p>

![Four StreamCube screens: live and healthy, live with a "bitrate low" warning, not live, and sign-in by QR code](docs/screenshots/screens.png)

*Screens rendered by the firmware's own drawing code with sample data (`make -C test/host preview`).*

| Frame | Meaning |
|---|---|
| Green | Live, YouTube reports no problems |
| Yellow | Live, with warnings (e.g. bitrate low) |
| Red | Live, with errors. **Flashing** red: YouTube stopped receiving your encoder |
| Blue | Preview / testing: the stream reaches YouTube but isn't public yet |
| Gray | Live, no health data yet |
| Dashed gray | The cube can't reach YouTube. After 3 minutes the numbers are crossed out |
| None | Not live: a clock and your last stream's length and peak viewers |

## One-time Google setup

Everything is done from the cube's settings page (http://<cube-ip>/ or http://streamcube-xxxxxx.local/):

1. The **YouTube** section has step-by-step instructions for creating the free "YouTube app" (an
   OAuth client of type **TVs and Limited Input devices**) in your own Google Cloud account. It must be
   published (**In production**): in "Testing", Google ends the sign-in every 7 days.
2. Paste its client ID and secret into the page and click **Save YouTube app**.
3. Sign in: the page shows a code and a link to google.com/device, and the cube shows the same
   sign-in as a QR code. Use either one.

The cube asks only for read-only access (`youtube.readonly`). "Google hasn't verified this app" is
expected for a personal project. A client can also be built in from `include/secrets.h` (see
`include/secrets.h.example`); one entered on the page takes precedence.

## Build, preview, flash

```sh
pio run -e weather_clock                 # firmware: .pio/build/weather_clock/firmware.bin
make -C test/host test                   # parser and frame-colour tests
make -C test/host preview                # every screen as PNG, in test/host/build
gzip -9k .pio/build/weather_clock/firmware.bin
curl -F firmware=@.pio/build/weather_clock/firmware.bin.gz http://<cube-ip>/update
```

Releases are made with `tools/make-release.sh`: it builds `release/<version>/` for the GitHub release and
puts `latest.json` and the update file in `site/firmware/`, which the update page's button reads from the
project site.

### Hardware

The "Smart Weather Clock" desk cube, also sold as "Mini Clock": about $11, with a 1.54" 240×240
colour screen, an ESP8266 with 4 MB of flash, and USB-C for power. StreamCube was built and tested on
a TAPDRA "Mini Clock" [from Walmart](https://www.walmart.com/ip/seort/5366534943?selectedSellerId=101340848). Lookalike cubes from other sellers may use
different parts.

### Installing

Download `streamcube-<version>.bin.gz` from the [releases page](../../releases), or build it as above.

- **A stock cube:** the "Smart Weather Clock" ships with an ElegantOTA update page at
  `http://<cube's address>/update`. Upload the `.bin.gz` there. That page only has room for the
  compressed file.
- **A cube already running StreamCube:** open its update page at `http://<cube's address>/update`
  (or **Update firmware** on the settings page). From 0.1.7 the page checks for a newer release and
  installs it with one button, **Download and install**: your browser downloads the file, checks its
  checksum, and sends it to the cube. You can still upload a file yourself there, or use the `curl`
  line above. Files for another board are refused before anything is written.
- **Over a USB-serial adapter** (recovery, or a cube without the update page): write the plain
  `.bin` at address 0, e.g. `esptool --port <port> write-flash 0x0 streamcube-<version>.bin`.

There is no way back to the stock firmware unless you back it up first over a serial adapter
(`tools/flash-backup.sh`); its maker doesn't publish it. After the install, join the
**StreamCube-Setup** WiFi network from a phone to set up WiFi, then follow the settings page.

## Quota

YouTube gives 10,000 API units a day, and each call costs 1. StreamCube asks which broadcast is live
every 2 minutes. While a stream is live it also reads health and viewers every 20 seconds, which
allows about 25 hours of live time a day. `/api/status` shows `quotaUnitsToday`. The live frame comes
from YouTube's thumbnail server and costs no quota.

## Limits

YouTube's public API has no bitrate graph or dropped-frame figures, so Studio's numbers for those
are not shown. Bitrate problems still appear, as YouTube's own "BITRATE LOW" or "BITRATE HIGH"
warnings.

The live frame is YouTube's thumbnail of the stream, which YouTube renews about every 5 minutes; the
cube checks each minute. There is no way to show the moving video on this hardware.

A stream key set to "variable" resolution (the default) reports no resolution, so the cube shows
AUTO. The viewer graph covers the whole stream by default; the settings page can limit it to the
last 10 minutes to 2 hours.

## License

MIT, see [LICENSE](LICENSE). The bundled libraries keep their own licences: QRCode (MIT, in
`lib/QRCode`) and TJpgDec (ChaN's licence, in `lib/tjpgd`).
