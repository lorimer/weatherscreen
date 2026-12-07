#!/usr/bin/env python3
"""Serves the station's web page (from src/web_page.h) with a mock API backed by 14 months
of synthetic data, for testing the UI in a browser without hardware.
    python3 mock_server.py [port]      then open http://localhost:8765/
"""
import json, math, random, re, sys, time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from urllib.parse import urlparse, parse_qs

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent.parent.parent / "tools"))
import analyze as A  # same algorithm as the device

page = (HERE.parent.parent / "src" / "web_page.h").read_text()
PAGE = re.search(r'R"HTML\((.*)\)HTML"', page, re.S).group(1)
# The device serves this from flash; read the generated source so the mock matches.
FAVICON = bytes(int(b, 16) for b in re.findall(
    r"0x([0-9A-F]{2})", (HERE.parent.parent / "src" / "favicon.h").read_text()))
INHG = 0.02953
OFF = -7 * 3600
NOW = int(time.time()) // 600 * 600
START = NOW - 425 * 86400
random.seed(7)

# Pressure: slow random weather systems plus occasional sharp fronts.
pres, p, v = [], 1015.0, 0.0
for t in range(START, NOW + 1, 600):
    v += random.gauss(0, 0.02) - 0.0015 * (p - 1015) - 0.02 * v
    if random.random() < 0.0009: v -= random.uniform(0.25, 0.5)   # front arriving
    p += v
    pres.append((t, p))
ptimes = [t for t, _ in pres]

def p_at(t, win=1800):
    import bisect
    lo, hi = bisect.bisect_left(ptimes, t - win), bisect.bisect_right(ptimes, t + win)
    vals = [x for _, x in pres[lo:hi]]
    return sum(vals) / len(vals) if vals else None

# Pain: baseline + response to the 12 h pressure fall 8 h earlier; uneven logging.
taps = []
for d in range(425):
    day0 = START + d * 86400
    mode = random.choices(["none", "one", "few", "many"], [0.2, 0.25, 0.4, 0.15])[0]
    n = {"none": 0, "one": 1, "few": random.randint(2, 5), "many": random.randint(12, 45)}[mode]
    for _ in range(n):
        t = day0 + random.randint(14 * 3600, 28 * 3600)  # ~7am-9pm local
        a, b = p_at(t - 8 * 3600 - 12 * 3600), p_at(t - 8 * 3600)
        fall = (a - b) if a and b else 0
        lvl = 2.2 + 0.35 * math.sin(d / 40) + 0.25 * fall + random.gauss(0, 0.5)
        s = max(1, min(5, round(lvl)))
        if random.random() < 0.04: s = random.choice([1, 5])          # mis-tap
        taps.append((t, s))
        if mode == "many" and random.random() < 0.3:                   # quick double tap
            taps.append((t + random.randint(2, 40), s))
taps.sort()
print(f"{len(taps)} taps, {len(pres)} pressure samples")
R = A.Result(taps)

def series(fr, to):
    span = to - fr
    step = max(1800, -(-((span + 598) // 599) // 1800) * 1800)
    fr -= fr % step
    ts = list(range(fr, to + 1, step))
    pr = [p_at(t, max(1800, step // 2)) for t in ts]
    pn = [R.trend(t) for t in ts]
    tp = [[t, int(v), round(w, 2)] for t, v, w in zip(R.ts, R.vs, R.robust) if fr <= t <= to] if span <= 31 * 86400 else []
    return {"start": fr, "step": step, "pressure_inhg": [None if x is None else round(x * INHG, 3) for x in pr],
            "pain": [None if x is None else round(x, 2) for x in pn], "taps": tp}

DAILY = {s: (v, n, low) for s, v, n, low in R.daily(OFF)}
def daily(fr, to):
    out = []
    d0 = (fr + OFF) // 86400
    while d0 * 86400 - OFF < to:
        ds = d0 * 86400 - OFF
        samples = [x for t, x in pres if ds <= t < ds + 86400]
        falls = []
        for t in range(ds, ds + 86400, 3600):
            a, b = p_at(t - 86400), p_at(t)
            if a and b: falls.append((a - b, b - a))
        pv = DAILY.get(ds)
        if samples or pv:
            out.append({"day": ds + OFF, "pain": round(pv[0], 2) if pv else None, "taps": pv[1] if pv else 0,
                        "low_conf": pv[2] if pv else True,
                        "p_mean": round(sum(samples) / len(samples) * INHG, 3) if samples else None,
                        "p_min": round(min(samples) * INHG, 3) if samples else None,
                        "p_max": round(max(samples) * INHG, 3) if samples else None,
                        "fall24": round(max(0, max(f for f, _ in falls)) * INHG, 3) if falls else None,
                        "rise24": round(max(0, max(r for _, r in falls)) * INHG, 3) if falls else None})
        d0 += 1
    return {"utc_offset": OFF, "days": out}

def profile(fr, to):
    sw, sv, n = [0.0] * 24, [0.0] * 24, [0] * 24
    for t, v, w in zip(R.ts, R.vs, R.robust):
        if fr <= t < to:
            h = ((t + OFF) % 86400) // 3600
            sw[h] += w; sv[h] += w * v; n[h] += 1
    return {"pain": [round(sv[h] / sw[h], 2) if sw[h] > 1e-6 else None for h in range(24)], "taps": n}

def correlation(fr, to):
    hs = list(range(fr - fr % 3600, to + 1, 3600))
    pn = [R.trend(t) for t in hs]; pr = [p_at(t) for t in hs]
    out = []
    for w in (3, 12, 24):
        dp = [None] * len(hs)
        for i in range(w, len(hs)):
            if pr[i] is not None and pr[i - w] is not None: dp[i] = pr[i] - pr[i - w]
        for lag in range(0, 49, 3):
            c, n = A.pearson(dp[:len(hs) - lag], pn[lag:])
            out.append({"window_h": w, "lag_h": lag, "r": None if c is None else round(c, 3), "n": n})
    return {"lags": out}

# ---- the diagnostic log and the health heartbeat ----
# Deliberately not a clean record: two outages (one of them crossing a bucket boundary),
# a reboot, an hour offline and a stretch of low heap, because those are the only things
# the Health tab exists to show.
EVERY = 300
OUTAGES = [(NOW - 31 * 3600, NOW - 29 * 3600), (NOW - 9 * 3600, NOW - 8 * 3600 - 1500)]
health, up = [], 0
for t in range(NOW - 32 * 86400, NOW + 1, EVERY):
    if any(a <= t < b for a, b in OUTAGES):
        up = 0
        continue
    up += EVERY
    offline = NOW - 20 * 3600 <= t < NOW - 19 * 3600
    rssi = 0 if offline else round(-55 + 12 * math.sin(t / 7000) + random.gauss(0, 3))
    heap = 180 if t < NOW - 6 * 3600 else 120 + round(20 * math.sin(t / 3000))
    health.append((t, rssi, 0 if offline else 1, heap, 6100, up))

KINDS = ["boot", "wifi", "clock", "weather", "tap", "update", "auth", "card", "error"]
events = []
for t, rssi, wifi, heap, psram, u in health[::7]:
    k = random.choice(KINDS)
    ok = not (k in ("error", "card") or (k == "weather" and random.random() < 0.3))
    msg = {"boot": "booted 1.5.0, reset: power on", "wifi": f"up on HomeNetwork, 192.168.1.50, {rssi} dBm",
           "clock": "NTP set, offset -420 min", "weather": "ok: 72F, code 0, 96 hourly" if ok else "fetch failed: connection refused",
           "tap": f"pain {random.randint(1,5)}", "update": "upload started from 192.168.1.9",
           "auth": "page opened from 192.168.1.9", "card": "assets failed: atk_b27.font: not on the card",
           "error": "3 bad passwords from 192.168.1.77"}[k]
    events.append({"t": t, "kind": k, "ok": ok, "msg": msg})
events.append({"t": 0, "kind": "boot", "ok": True, "msg": "booted 1.5.0, reset: power on"})
events.sort(key=lambda e: e["t"])

# The Screen view's source. The device sends its own frame buffer; the mock sends the
# host renderer's picture of the main screen, which is the same pixels by construction
# (firmware/test/host renders the real LVGL code), re-encoded as the same 24-bit BMP.
def screen_bmp(q):
    from PIL import Image
    sc = int(q.get("scale", 2))
    sc = sc if sc in (1, 2, 4) else 2
    src = HERE.parent.parent.parent / "docs" / "1_main.png"
    im = Image.open(src).convert("RGB")
    if im.size != (800, 480):
        im = im.resize((800, 480), Image.LANCZOS)
    if sc > 1:
        im = im.resize((800 // sc, 480 // sc), Image.BOX)
    w, h = im.size
    rows = b"".join(bytes(bytearray(
        b for px in [im.getpixel((x, y)) for x in range(w)] for b in (px[2], px[1], px[0])))
        for y in range(h - 1, -1, -1))          # BMP rows are bottom-up, pixels BGR
    hdr = (b"BM" + (54 + len(rows)).to_bytes(4, "little") + bytes(4) +      # file header
           (54).to_bytes(4, "little") +
           (40).to_bytes(4, "little") +                                     # info header
           w.to_bytes(4, "little") + h.to_bytes(4, "little") +
           (1).to_bytes(2, "little") + (24).to_bytes(2, "little") +
           bytes(4) + len(rows).to_bytes(4, "little") + bytes(16))
    assert len(hdr) == 54, len(hdr)
    return hdr + rows

def health_json(q):
    to = int(q.get("to", 0)) or NOW
    hours = int(q.get("hours", 48))
    fr = int(q.get("from", 0)) or to - hours * 3600
    NB, span = 240, max(3600, to - fr)
    b = [None] * NB
    prev_up = -1
    for t, rssi, wifi, heap, psram, u in health:
        reboot = prev_up >= 0 and u < prev_up
        prev_up = u
        if not (fr <= t < to):
            continue
        i = (t - fr) * NB // span
        if not 0 <= i < NB:
            continue
        k = b[i] = b[i] or [0, 0, 0, heap, psram, 0]
        k[0] += 1; k[1] += wifi; k[2] += rssi if wifi else 0
        k[3] = min(k[3], heap); k[4] = min(k[4], psram); k[5] += reboot
    out = [0 if k is None else [k[0], k[1], k[2] // k[1] if k[1] else 0, k[3], k[4], k[5]]
           for k in b]
    return {"from": fr, "to": to, "bucket_s": span // NB, "every_s": EVERY,
            "rows": sum(k[0] for k in b if k), "b": out}

STATUS = {"device_name": "oldmanweather-a1b2", "hostname": "oldmanweather-a1b2", "place": "Grand Junction, Colorado, United States",
          "firmware": "1.5.0", "build": "2026-12-06", "uptime_s": 86400 * 3, "ip": "192.168.1.50", "wifi": "HomeNetwork (-52 dBm)", "weather_ok": True,
          "weather_error": "", "weather_fetched": NOW - 300, "sensor": "BME280", "last_sensor": NOW - 60, "sensor_humidity": 31,
          "storage": "microSD, 3 of 15193 MB used", "taps": len(taps), "pressure_samples": len(pres), "backlight": 100,
          "touch_ok": len(taps) + 40, "touch_filtered": 37, "heap": 180000, "psram": 6100000, "pressure_inhg": 29.84,
          "trend": "falling", "temp_f": 72, "condition": "Sunny",
          "health_every_s": 300, "events": "1482 logged, 0 dropped, 61 KB on microSD"}

class H(BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, body, ctype="application/json"):
        b = body.encode() if isinstance(body, str) else body
        self.send_response(200); self.send_header("Content-Type", ctype); self.send_header("Content-Length", str(len(b)))
        self.end_headers(); self.wfile.write(b)
    def do_GET(self):
        u = urlparse(self.path); q = {k: v[0] for k, v in parse_qs(u.query).items()}
        to = int(q.get("to", 0)) or NOW; fr = int(q.get("from", 0)) or to - 2 * 86400
        fr, to = max(fr, START - 86400), min(to, NOW)
        routes = {"/api/status": lambda: STATUS, "/api/range": lambda: {"first": taps[0][0], "now": NOW},
                  "/api/series": lambda: series(fr, to), "/api/daily": lambda: daily(fr, to),
                  "/api/profile": lambda: profile(fr, to), "/api/correlation": lambda: correlation(fr, to),
                  "/api/settings": lambda: {"device_name": "oldmanweather-a1b2"},
                  "/api/health": lambda: health_json(q),
                  "/api/events": lambda: events[-min(500, max(1, int(q.get("n", 200)))):]}
        if u.path == "/": return self.send(PAGE, "text/html")
        if u.path == "/favicon.ico": return self.send(FAVICON, "image/x-icon")
        if u.path == "/screen.bmp": return self.send(screen_bmp(q), "image/bmp")
        if u.path in routes: return self.send(json.dumps(routes[u.path]()))
        self.send_response(404); self.end_headers()

if __name__ == "__main__":
    port = int(sys.argv[1]) if len(sys.argv) > 1 else 8765
    ThreadingHTTPServer(("127.0.0.1", port), H).serve_forever()
