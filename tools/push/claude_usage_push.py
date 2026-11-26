#!/usr/bin/env python3
"""Push the Claude account's weekly usage limits to the HU-061 clock.

Run it every minute (systemd timer, see README.md in this folder). Each run:
  1. Asks the clock for its state (GET /api/push?slot=claude): free, LAN only.
  2. Reads the account usage from Anthropic at most every POLL_MINUTES (cached in between).
  3. Pushes to the clock only when the clock restarted or has no data, when the numbers
     changed, or when FULL_PUSH_MINUTES passed since the last push.

The usage comes from the endpoint Claude Code's /usage screen uses (not a documented
API, so it may change). It needs a normal Claude Code login on this machine: a token
from `claude setup-token` is refused (it lacks the user:profile scope). The script only
reads ~/.claude/.credentials.json and never renews or writes the login.

Python 3.8+, standard library only. Settings: ~/.config/hu061/push.env (KEY=value lines):
  CLOCK_URL=http://weatherclock.local     the clock (required)
  CLOCK_PASSWORD=                         the settings page password, if one is set
  POLL_MINUTES=20                         how often to ask Anthropic
  FULL_PUSH_MINUTES=30                    push at least this often even if nothing changed
  TOKEN_REFRESH_CMD=                      run when the login has expired, e.g. "claude auth status"
"""
import argparse
import base64
import json
import os
import shlex
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime

CONFIG = os.path.expanduser("~/.config/hu061/push.env")
STATE = os.environ.get("HU061_PUSH_STATE", os.path.expanduser("~/.cache/hu061/claude-usage-state.json"))
CREDENTIALS = os.path.expanduser("~/.claude/.credentials.json")
USAGE_URL = "https://api.anthropic.com/api/oauth/usage"
SLOT = "claude"
TTL = 6 * 3600  # the clock marks the data stale after this


def log(msg):
    print(msg, file=sys.stderr, flush=True)


def load_config():
    cfg = {"CLOCK_URL": "", "CLOCK_PASSWORD": "", "POLL_MINUTES": "20", "FULL_PUSH_MINUTES": "30",
           "TOKEN_REFRESH_CMD": ""}
    try:
        with open(CONFIG) as f:
            for line in f:
                line = line.strip()
                if line and not line.startswith("#") and "=" in line:
                    k, v = line.split("=", 1)
                    cfg[k.strip()] = v.strip().strip('"').strip("'")
    except FileNotFoundError:
        pass
    for k in cfg:  # environment wins
        cfg[k] = os.environ.get(k, cfg[k])
    return cfg


def load_state():
    try:
        with open(STATE) as f:
            return json.load(f)
    except (FileNotFoundError, ValueError):
        return {}


def save_state(state):
    os.makedirs(os.path.dirname(STATE), exist_ok=True)
    tmp = STATE + ".tmp"
    with open(tmp, "w") as f:
        json.dump(state, f)
    os.replace(tmp, STATE)


# ---------------------------------------------------------------- Anthropic
def read_token():
    with open(CREDENTIALS) as f:
        o = json.load(f)["claudeAiOauth"]
    return o["accessToken"], o.get("expiresAt", 0) / 1000


def fetch_usage(cfg):
    token, expires = read_token()
    if expires and expires < time.time() + 60 and cfg["TOKEN_REFRESH_CMD"]:
        log("login expired or about to: running TOKEN_REFRESH_CMD")
        subprocess.run(shlex.split(cfg["TOKEN_REFRESH_CMD"]), capture_output=True, timeout=120)
        token, expires = read_token()
    req = urllib.request.Request(USAGE_URL, headers={
        "Authorization": "Bearer " + token,
        "anthropic-beta": "oauth-2025-04-20",
        "User-Agent": "hu061-clock-push",
    })
    with urllib.request.urlopen(req, timeout=20) as r:
        return json.load(r)


def iso_to_unix(s):
    return int(datetime.fromisoformat(s.replace("Z", "+00:00")).timestamp()) if s else 0


def usage_to_bars(usage):
    """Weekly limits as [label, percent, resets_at]: "All" first, then per-model ones.
    Lists, not tuples, so they compare equal to the copy saved in the JSON state file."""
    bars = []
    for lim in usage.get("limits") or []:
        if lim.get("group") != "weekly":
            continue
        if lim.get("kind") == "weekly_all":
            label = "All"
        else:
            scope = lim.get("scope") or {}
            label = ((scope.get("model") or {}).get("display_name") or (scope.get("surface") or "")
                     or lim.get("kind", "?"))
        bars.append([label[:8], int(round(lim.get("percent") or 0)), iso_to_unix(lim.get("resets_at"))])
    if not bars and usage.get("seven_day"):  # older reply format
        sd = usage["seven_day"]
        bars.append(["All", int(round(sd.get("utilization") or 0)), iso_to_unix(sd.get("resets_at"))])
    bars.sort(key=lambda b: b[0] != "All")
    return bars[:3]


# ---------------------------------------------------------------- clock
def clock_request(cfg, method, data=None, query=""):
    url = cfg["CLOCK_URL"].rstrip("/") + "/api/push" + query
    body = urllib.parse.urlencode(data).encode() if data is not None else None
    req = urllib.request.Request(url, data=body, method=method)
    if cfg["CLOCK_PASSWORD"]:
        cred = base64.b64encode(("admin:" + cfg["CLOCK_PASSWORD"]).encode()).decode()
        req.add_header("Authorization", "Basic " + cred)
    with urllib.request.urlopen(req, timeout=5) as r:
        return r.status, r.read()


def clock_state(cfg):
    status, body = clock_request(cfg, "GET", query="?slot=" + SLOT)
    return json.loads(body)


def push(cfg, bars, at):
    data = {"slot": SLOT, "title": "Claude", "ttl": TTL, "at": at}
    for i, (label, pct, resets) in enumerate(bars, 1):
        data["bar%d" % i] = "%s|%d|%d" % (label, pct, resets)
    status, body = clock_request(cfg, "POST", data)
    if status != 204:
        raise RuntimeError("clock answered %d: %s" % (status, body[:100]))


# ---------------------------------------------------------------- main
def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--dry-run", action="store_true", help="fetch the usage and print it; don't contact the clock")
    ap.add_argument("--force", action="store_true", help="fetch and push now, ignoring the timers")
    args = ap.parse_args()
    cfg = load_config()
    state = load_state()
    now = int(time.time())

    if args.dry_run:
        bars = usage_to_bars(fetch_usage(cfg))
        for b in bars:
            print("%-8s %3d%%  resets %s" % (b[0], b[1], datetime.fromtimestamp(b[2]) if b[2] else "?"))
        return 0
    if not cfg["CLOCK_URL"]:
        log("set CLOCK_URL in " + CONFIG)
        return 2

    # 1. Heartbeat: is the clock there, and did it restart?
    try:
        clock = clock_state(cfg)
    except urllib.error.HTTPError as e:
        log("clock refused the request: %s%s" % (e, " (check CLOCK_PASSWORD)" if e.code == 401 else ""))
        return 1
    except (urllib.error.URLError, OSError, ValueError) as e:
        if state.get("clock_up", True):
            log("clock not reachable: %s" % e)
        state["clock_up"] = False
        save_state(state)
        return 0
    if not state.get("clock_up", True):
        log("clock is back")
    state["clock_up"] = True

    # 2. Usage from Anthropic, at most every POLL_MINUTES.
    if args.force or now - state.get("fetched_at", 0) >= int(cfg["POLL_MINUTES"]) * 60:
        try:
            bars = usage_to_bars(fetch_usage(cfg))
            if bars:
                state["bars"], state["fetched_at"] = bars, now
            else:
                log("no weekly limits in the usage reply")
        except (urllib.error.URLError, OSError, ValueError, KeyError) as e:
            log("usage fetch failed: %s" % e)
            state["fetched_at"] = now - int(cfg["POLL_MINUTES"]) * 60 + 300  # try again in 5 min
    bars = state.get("bars")
    if not bars:
        save_state(state)
        return 0

    # 3. Push if the clock lost the data, the numbers changed, or it's been a while.
    restarted = clock.get("boot") != state.get("boot") or not clock.get("at")
    changed = bars != state.get("pushed_bars")
    due = now - state.get("pushed_at", 0) >= int(cfg["FULL_PUSH_MINUTES"]) * 60
    if args.force or restarted or changed or due:
        try:
            push(cfg, bars, state["fetched_at"])
            state.update(boot=clock.get("boot"), pushed_bars=bars, pushed_at=now)
            log("pushed (%s): %s" % ("forced" if args.force else "clock restarted" if restarted
                                     else "changed" if changed else "refresh",
                                     ", ".join("%s %d%%" % (b[0], b[1]) for b in bars)))
        except (urllib.error.URLError, OSError, RuntimeError) as e:
            log("push failed: %s" % e)
    save_state(state)
    return 0


if __name__ == "__main__":
    sys.exit(main())
