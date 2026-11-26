# Push senders

Scripts that run on a computer and send data to the clock's push API
(`POST /api/push`, described at the top of `hu061_weather_clock/push.h`).

## Claude usage (`claude_usage_push.py`)

Shows the Claude account's weekly limits (all models, plus per-model limits such as
Fable) on the clock's `claude` page. One always-on machine (a home server, Pi, or LXC
container) runs it; the limits belong to the account, so it doesn't matter where
Claude Code is used.

How it works, every minute:

1. Asks the clock whether it is up and whether it restarted (LAN only, no cost).
2. Reads the usage from Anthropic every 20 minutes (`POLL_MINUTES`), cached in between.
3. Pushes when the clock restarted or has no data, the numbers changed, or 30 minutes
   (`FULL_PUSH_MINUTES`) passed.

The usage comes from the endpoint behind Claude Code's `/usage` screen. It isn't a
documented API, so it may change. It costs no tokens.

### Setup (Debian/Ubuntu container, as a normal user)

1. Install Claude Code and log in **on this machine**, so it has its own login:
   `claude auth login`. A `claude setup-token` token does not work: it can only send
   prompts, not read usage (HTTP 403, missing `user:profile`).
2. Copy the script: `mkdir -p ~/hu061 && cp claude_usage_push.py ~/hu061/`
3. Settings in `~/.config/hu061/push.env`:
   ```
   CLOCK_URL=http://weatherclock.local
   CLOCK_PASSWORD=          # the clock's settings password, if you set one
   ```
   If `.local` names don't resolve in the container, use the clock's IP address.
4. Test: `python3 ~/hu061/claude_usage_push.py --dry-run` prints the limits;
   `python3 ~/hu061/claude_usage_push.py --force` pushes them to the clock.
5. Every minute, with systemd user units:
   ```
   mkdir -p ~/.config/systemd/user
   cp claude-usage-push.service claude-usage-push.timer ~/.config/systemd/user/
   systemctl --user daemon-reload
   systemctl --user enable --now claude-usage-push.timer
   sudo loginctl enable-linger $USER   # keep user timers running without a login session
   journalctl --user -u claude-usage-push -f
   ```

### Keeping the login fresh

The login's access token lasts about 8 hours and only Claude Code renews it; the script
never writes the login file. On a machine where Claude Code isn't used, set
`TOKEN_REFRESH_CMD` in `push.env` to a command that makes Claude Code renew it, for
example `claude auth status` (to be confirmed: whether that renews an expired token
without using any quota). If the login can't be renewed, the clock shows the last
numbers as "stale".
