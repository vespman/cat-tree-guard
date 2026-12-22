# Cat Tree Guard

Keeps two tuxedo cats (Jumper – black, Jellybean – grey) off an artificial Christmas tree. Instead of a steady fan (cats ignore it), a sudden motion/vibration-triggered burst fires a USB fan, Modulino Pixels strobe and buzzer chirp. Every detection is logged with a timestamp.

## Web UI (`docs/index.html`, hosted on GitHub Pages)
One page, two sources with the same JSON API:
- **Demo** – in-browser simulator (drag cats, tug branch). Default on GitHub Pages.
- **Real Arduino** – polls the board's `/api/status`.

Detections are stored in `localStorage` and shown as a log plus a 24h-by-hour chart.

Because an https page can't call an http device (mixed content), open **`http://<arduino-ip>/`**. The board serves a tiny loader that fetches the UI from Pages and auto-connects to itself.

## Firmware (`firmware/CatTreeGuard`)
Arduino UNO R4 WiFi + Modulino Distance/Movement/Knob/Buttons/Pixels/Buzzer; fan via relay or N-MOSFET on D7. Libraries: `Arduino_Modulino`, `WiFiS3` (bundled). Copy `secrets.h.example` to `secrets.h`, set WiFi and your Pages URL. Serial Monitor: 115200 baud. Buttons: A arm/disarm, B test, C mode (full/silent/night). Knob sets the 15–95 cm trigger.

API: `GET /api/status`, `/api/arm?on=1`, `/api/mode?m=0..2`, `/api/threshold?cm=50`, `/api/test`.
> The firmware has not been compiled against hardware; verify on your board.

## Mobile/iOS notes
Inline SVG (no canvas), `viewport-fit=cover`, safe-area padding, `100dvh`, `touch-action:none` on draggables, scrollable tab pills. The Diagnostics tab reports viewport, DPR, touch support and overflow.
