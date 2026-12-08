/* inject.js - splice the Premium Menu shell into menu.html (idempotent).
 *   node ui_premium/inject.js [path	o\menu.html]
 * Re-run it after editing pm.css / pm.html / pm.js, then build_port.bat. */
'use strict';
const fs = require('fs');
const path = require('path');

const target = process.argv[2] || path.resolve(__dirname, '..', 'menu.html');
const src = __dirname;
const html = fs.readFileSync(target, 'utf8');

const css = fs.readFileSync(path.join(src, 'pm.css'), 'utf8').trimEnd();
const markup = fs.readFileSync(path.join(src, 'pm.html'), 'utf8').trimEnd();
const js = fs.readFileSync(path.join(src, 'pm.js'), 'utf8').trimEnd();

let out = html;
out = out.replace(/\n?<!-- PM:BEGIN -->[\s\S]*?<!-- PM:END -->\n?/g, '\n');
out = out.replace(/\n?\/\* PM:BEGIN \*\/[\s\S]*?\/\* PM:END \*\/\n?/g, '\n');

const bak = target + '.pre-premium';
if (!fs.existsSync(bak)) fs.writeFileSync(bak, html);

const headIdx = out.lastIndexOf('</head>');
if (headIdx < 0) throw new Error('no </head>');
out = out.slice(0, headIdx) + '<!-- PM:BEGIN -->\n' + css + '\n<!-- PM:END -->\n' + out.slice(headIdx);

/* The markup has to exist before the script block runs, so it goes in front
   of the opening <script>, not in front of </body>. */
const openIdx = out.lastIndexOf('<script>');
if (openIdx < 0) throw new Error('no <script>');
out = out.slice(0, openIdx) + '<!-- PM:BEGIN -->\n' + markup + '\n<!-- PM:END -->\n' + out.slice(openIdx);

const scriptIdx = out.lastIndexOf('</script>');
if (scriptIdx < 0) throw new Error('no </script>');
out = out.slice(0, scriptIdx) + '/* PM:BEGIN */\n' + js + '\n/* PM:END */\n' + out.slice(scriptIdx);

fs.writeFileSync(target, out);
console.log('injected: +' + (out.length - html.length) + ' bytes');
