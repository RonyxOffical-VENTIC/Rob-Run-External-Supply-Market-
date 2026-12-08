/* check_menu.js - gate menu.html before it is compiled into the resource.
 *
 * The menu is one script block inside an HTML file that gets embedded as a
 * binary resource, so a syntax error in it does not fail the build: it ships,
 * and the menu silently refuses to open in the game. This runs at build time
 * and fails the build instead.
 *
 * Two checks:
 *   1. every <script> block parses
 *   2. every config key the page binds to exists in the BR_Config schema,
 *      because a key that is not in menu_bridge.h reads and writes nothing
 */
'use strict';
const fs = require('fs');
const path = require('path');

const dir = __dirname;
const htmlPath = path.join(dir, 'menu.html');
const bridgePath = path.join(dir, 'menu_bridge.h');

let fail = 0;
const html = fs.readFileSync(htmlPath, 'utf8');

/* 1. parse every script block */
const re = /<script\b[^>]*>([\s\S]*?)<\/script>/gi;
let m, blocks = 0;
while ((m = re.exec(html)) !== null) {
    const body = m[1];
    if (!body.trim()) continue;
    ++blocks;
    const line = html.slice(0, m.index).split('\n').length;
    try {
        new Function(body);
    } catch (e) {
        ++fail;
        console.error(`[menu] script block starting at line ${line}: ${e.message}`);
    }
}
if (blocks === 0) {
    ++fail;
    console.error('[menu] no script block found - menu.html is not the page this expects');
}

/* 2. every bound config key exists in the schema */
const bridge = fs.readFileSync(bridgePath, 'utf8');
const known = new Set();
for (const k of bridge.matchAll(/X\(\s*([A-Za-z_][A-Za-z0-9_]*)\s*,/g)) known.add(k[1]);
const used = new Set();
for (const k of html.matchAll(/\b[CSDK]\(\s*'[^']*'\s*,\s*'([a-z_][a-z0-9_]*)'/g)) used.add(k[1]);
const missing = [...used].filter(k => !known.has(k));
if (missing.length) {
    ++fail;
    console.error('[menu] bound to keys that are not in BR_Config: ' + missing.join(', '));
}

if (fail) {
    console.error('MENU_CHECK_FAIL');
    process.exit(1);
}
console.log(`[menu] OK - ${blocks} script block(s), ${used.size} bound keys, all in schema`);
