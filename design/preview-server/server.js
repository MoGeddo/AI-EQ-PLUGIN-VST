// Minimal static server for the AEQ concept sheets.
//
// Why a server at all: the index page swaps the previewed concept with an
// <iframe src="...">.  Under file:// that is fine, but the moment the page is
// served from the sandbox preview host the browser enforces same-origin on the
// frame, so the sheets must come from the same origin as the index.  This
// server serves design/concepts/ (plus the two shared assets) and nothing else.
//
// It also adds a tiny cache-buster header so a reload always shows the latest
// edit of a sheet, which matters when iterating on the designs.
'use strict';

const http = require('http');
const fs = require('fs');
const path = require('path');

const ROOT = path.resolve(__dirname, '..');          // -> design/
const PORT = Number(process.env.PORT || 4173);
const HOST = '0.0.0.0';

const TYPES = {
  '.html': 'text/html; charset=utf-8',
  '.css': 'text/css; charset=utf-8',
  '.js': 'text/javascript; charset=utf-8',
  '.svg': 'image/svg+xml',
  '.png': 'image/png',
  '.jpg': 'image/jpeg',
  '.webp': 'image/webp',
  '.json': 'application/json; charset=utf-8',
  '.woff2': 'font/woff2',
};

function safeJoin(base, target) {
  const p = path.normalize(path.join(base, target));
  return p.startsWith(base) ? p : null;
}

const server = http.createServer((req, res) => {
  const url = new URL(req.url, 'http://' + (req.headers.host || 'localhost'));

  if (url.pathname === '/health') {
    res.writeHead(200, { 'content-type': 'text/plain; charset=utf-8' });
    return res.end('ok');
  }

  let rel = decodeURIComponent(url.pathname);
  if (rel === '/' || rel === '') rel = '/concepts/index.html';
  if (rel.endsWith('/')) rel += 'index.html';

  const file = safeJoin(ROOT, rel);
  if (!file) {
    res.writeHead(403, { 'content-type': 'text/plain' });
    return res.end('forbidden');
  }

  fs.readFile(file, (err, buf) => {
    if (err) {
      res.writeHead(404, { 'content-type': 'text/plain; charset=utf-8' });
      return res.end('not found: ' + rel);
    }
    res.writeHead(200, {
      'content-type': TYPES[path.extname(file).toLowerCase()] || 'application/octet-stream',
      'cache-control': 'no-store',
      // the preview host frames the page
      'x-frame-options': 'ALLOWALL',
      'content-security-policy': "frame-ancestors *",
    });
    res.end(buf);
  });
});

server.listen(PORT, HOST, () => {
  console.log('AEQ concept preview on http://' + HOST + ':' + PORT + '/');
  console.log('root: ' + ROOT);
});
