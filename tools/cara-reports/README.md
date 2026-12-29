# Cara game reports

The Apple clients put editable diagnostics in a URL fragment. The browser removes
the fragment and prepares the screenshot locally. Sending requires a review step.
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
