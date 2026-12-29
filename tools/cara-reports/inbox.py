# SPDX-License-Identifier: GPL-2.0-or-later
"""Private Cara support inbox. The web process never receives a mail key."""
import base64
import hashlib
import io
import json
import os
from pathlib import Path
import re
import secrets
import sqlite3
import time
import urllib.request

from PIL import Image

ORIGIN = 'https://carareports.therad.ninja'
MAIL = 'hello@therad.ninja'
TTL = 14 * 86400
MAX = 2_000_000
DB = Path(os.environ.get('STATE_DIRECTORY', '/var/lib/cara-reports')) / 'reports.db'


def connect():
    db = sqlite3.connect(DB, timeout=5)
    db.execute('PRAGMA secure_delete=ON')
    db.execute('''CREATE TABLE IF NOT EXISTS reports (
        nonce TEXT PRIMARY KEY, ticket TEXT UNIQUE, token TEXT UNIQUE,
        created INTEGER, payload TEXT, notified INTEGER DEFAULT 0,
        attempts INTEGER DEFAULT 0, retry INTEGER DEFAULT 0)''')
    return db


def validate(data):
    limits = {'game': 120, 'description': 2000, 'diagnostics': 8192, 'screenshot': 1800000}
    if not isinstance(data, dict) or set(data) != set(limits) | {'reviewed','nonce'}:
        raise ValueError
    if data['reviewed'] is not True or not re.fullmatch('[a-f0-9]{32}', str(data['nonce'])):
        raise ValueError
    for key, size in limits.items():
        if type(data[key]) is not str or len(data[key]) > size:
            raise ValueError
    if not data['game'].strip() or not data['description'].strip():
        raise ValueError
    if data['screenshot']:
        raw = base64.b64decode(data['screenshot'], validate=True)
        with Image.open(io.BytesIO(raw), formats=['JPEG']) as im:
            if max(im.size) > 1920:
                raise ValueError
            out = io.BytesIO()
            clean = im.convert('RGB')
            clean.info.clear()
            clean.save(out, 'JPEG', quality=90)
            data['screenshot'] = base64.b64encode(out.getvalue()).decode('ascii')
    return json.dumps({k:data[k] for k in limits})


def handle(path, data, now):
    if path == '/api/view':
        if not isinstance(data, dict) or not re.fullmatch('[A-Za-z0-9_-]{43}', str(data.get('token',''))):
            return 404, {}
        with connect() as db:
            row = db.execute('SELECT ticket,payload FROM reports WHERE token=? AND created>?',
                             (str(data['token']),now-TTL)).fetchone()
        return (200, dict(json.loads(row[1]),ticket=row[0])) if row else (404,{})
    if path != '/api/reports':
        return 404, {}
    try:
        payload = validate(data)
    except (ValueError, OSError, Image.DecompressionBombError, SyntaxError, OverflowError):
        return 400, {}
    nonce = hashlib.sha256((str(data['nonce'])+payload).encode()).hexdigest()
    with connect() as db:
        db.execute('BEGIN IMMEDIATE')
        old = db.execute('SELECT ticket FROM reports WHERE nonce=?',(nonce,)).fetchone()
        if old:
            return 200, {'ticket':old[0]}
        if db.execute('SELECT count(*) FROM reports WHERE created>?',(now-3600,)).fetchone()[0] >= 80:
            return 429, {}
        ticket = secrets.token_hex(6).upper()
        db.execute('INSERT INTO reports(nonce,ticket,token,created,payload) VALUES(?,?,?,?,?)',
                   (nonce,ticket,secrets.token_urlsafe(32),now,payload))
    return 201, {'ticket':ticket}


def app(env, start):
    status, result = 403, {}
    if (env.get('REQUEST_METHOD') == 'POST' and env.get('HTTP_ORIGIN') == ORIGIN
            and env.get('CONTENT_TYPE') == 'application/json'):
        try:
            length = int(env.get('CONTENT_LENGTH') or 0)
            if not 0 < length <= MAX:
                raise ValueError
            data = json.loads(env['wsgi.input'].read(length))
            status, result = handle(env['PATH_INFO'],data,int(time.time()))
        except (ValueError, RecursionError):
            status, result = 400, {}
    start(str(status)+(' OK' if status<300 else ' Error'),
          [('Content-Type','application/json'),('Cache-Control','private, no-store')])
    return [json.dumps(result).encode()]


def deliver():
    now = int(time.time())
    with connect() as db:
        db.execute('DELETE FROM reports WHERE created<=?',(now-TTL,))
        jobs = db.execute('SELECT ticket,token,attempts FROM reports WHERE notified=0 AND retry<=? ORDER BY created LIMIT 10',(now,)).fetchall()
    if not jobs:
        return
    key = (Path(os.environ['CREDENTIALS_DIRECTORY'])/'mail').read_text().strip()
    for ticket,token,attempt in jobs:
        message = {'personalizations':[{'to':[{'email':MAIL}]}], 'from':{'email':MAIL},
                   'subject':'Cara game report '+ticket,
                   'content':[{'type':'text/plain','value':
                       f'New Cara report {ticket}\n\n{ORIGIN}/#view={token}\n\n'
                       'Anyone with this private link can read the report for 14 days from submission. Please do not forward it.'}],
                   'tracking_settings':{'click_tracking':{'enable':False,'enable_text':False},
                                        'open_tracking':{'enable':False}}}
        req = urllib.request.Request('https://api.sendgrid.com/v3/mail/send',
                data=json.dumps(message).encode(), headers={'Authorization':'Bearer '+key,'Content-Type':'application/json'})
        try:
            with urllib.request.urlopen(req,timeout=8) as response:
                sent = response.status == 202
        except OSError as exc:
            print('Notification failed',ticket,getattr(exc,'code','transport error'))
            sent = False
        with connect() as db:
            db.execute('UPDATE reports SET notified=?,attempts=attempts+1,retry=? WHERE ticket=?',
                       (int(sent),now+min(3600,60*2**min(attempt,6)),ticket))


if __name__ == '__main__':
    deliver()
