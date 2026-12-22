# Agent notes
- UI is a single file: `docs/index.html` (Pages serves `/docs`). Demo `SimBackend` must keep the same JSON shape as the firmware `/api/status`.
- Keep inline SVG (viewBox 0 0 800 440), no `<canvas>`; keep both tuxedo cats (white bibs, muzzles, paws, tail tips).
- Never commit `secrets.h`.
- Suggested next steps: per-cat identification, notifications, NTP/RTC timestamps, persistent device log.
