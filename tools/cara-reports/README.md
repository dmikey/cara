# Cara game reports

On iOS the app bundles the form and passes a draft to the local page in memory.
Only Send report invokes the native HTTPS client. The Mac library opens the
hosted form with editable diagnostics in a URL fragment that the form removes.
Run `node test_form.cjs` for offline review, editing and removal tests.
Keep the form compatible with installed versions when changing the API.

## In-game capture

The iOS GLES emulation thread owns 30 one-second buckets. Pause time is
excluded. The oldest bucket rolls off at the next active second. Missing
game FPS samples show a dash. Refresh times include pacing. The shader,
blocking fence, present and readback totals are CPU time inside those calls
on this thread. They cannot give GPU utilization or the length of a GPU pass.
Only the report request reads the stacked LCDs for a report. It restores the
read framebuffer and pixel pack state. The preview does not include the skin.
If the worker does not respond within two seconds, the form can still open
with basic information. After termination the in-memory history is gone.
A local title marker can flag an interrupted session, including a force quit.
A marker does not establish crash cause. No stack traces or raw logs are sent.

## Access

Anyone with the emailed viewer link can read that report for 14 days. Treat links
as secrets. Do not log request bodies, links or screenshots.

## Host setup

- Install Python 3, Pillow, Gunicorn, nginx and systemd. Run
  `python3 test_inbox.py` from this directory with a temporary test database.
- Install inbox.py and public/ under /opt/cara-reports. Copy
  site/assets/cara-citrus.png from the repository to public/cara.png there.
- Provision /etc/cara-reports/mail as a root-only file (0600) containing the
  SendGrid key. Only the mail service loads it. Keep it outside source and builds.
- Install both services and the timer in /etc/systemd/system. Reload systemd,
  enable and start cara-reports.service and cara-reports-mail.timer. Restart
  the web service after updating Python. Preserve the private state directory.
- Provision the TLS certificate and trusted Cloudflare proxy ranges referenced by
  nginx.conf. Install the site, check with `nginx -t` and reload nginx. Keep
  the origin API bound to loopback and bypass caching for the entire hostname.

The timer deletes expired reports and retries pending notifications. Check
the mail service journal for errors. SendGrid acceptance does not prove inbox
delivery. Test production with synthetic data only. Each new submission triggers
a real notification to hello@therad.ninja.

## M4 check

WarioWare Gold USA, 2,100 paced refreshes, iPad16,3, GLES 1×, CaraInterp,
fixed 100% guest CPU, adaptive presentation off. Use the development build
with the game in Documents/Roms, launch with `-rom` and its file name, and set
`CARA_BENCHMARK_FRAMES=2100 CARA_PACED_BENCHMARK=1 CARA_PROFILE_GUEST_CPU_PERCENT=100 CARA_PROFILE_NO_ADAPTIVE_PRESENTATION=1 CARA_BENCHMARK_CAPTURE=1`.
Compare Documents/cara/benchmark-status.json and benchmark-frame.rgba locally.

| Build | Seconds | Refreshes/s | Late pacing deadlines |
| --- | ---: | ---: | ---: |
| 20 | 35.0997 | 59.8297 | 3 |
| 22 | 35.0989 | 59.8310 | 4 |

Both submitted 2,100 presentations, 7,052 GPU vertex draws and 158,580 vertices.
The final stacked captures matched byte for byte. One paced pair cannot establish
zero CPU overhead or identical tails. A separate temporary device check at refresh
2,040 verified 30 history rows, a 400×480 JPEG, review, editing, and exclusion of
both attachments on second review. No player report was submitted.
