'use strict';
// Generates the three loader UIs (embedded into the exes as RCDATA) from ui/template.html.
//   node ui/build_ui.js
// Output: ../loader.html (Bundle), ../loader_menu.html (Loader), ../loader_spoofer.html (Spoofer)
const fs = require('fs');
const path = require('path');

const here = __dirname;
const out = path.resolve(here, '..');
const template = fs.readFileSync(path.join(here, 'template.html'), 'utf8');
const banner = fs.readFileSync(path.join(here, 'robrun-banner.jpg')).toString('base64');
const bannerCss = `:root { --banner: url("data:image/jpeg;base64,${banner}"); }`;

const variants = {
  'loader.html': {
    title: 'Bundle', pill: 'BUNDLE', kind: 'External + Spoofer',
    driverLabel: 'Kernel Driver', driverDot: 'warn', driverText: 'Checking...',
    hint: 'Menu Key: <kbd>Right Shift</kbd>',
    hasLoad: true, hasSpoof: true, spoofPrimary: false, spoofSecondary: true, spoofOnly: false,
  },
  'loader_menu.html': {
    title: 'Loader', pill: 'LOADER', kind: 'External',
    driverLabel: 'Kernel Driver', driverDot: 'warn', driverText: 'Checking...',
    hint: 'Menu Key: <kbd>Right Shift</kbd>',
    hasLoad: true, hasSpoof: false, spoofPrimary: false, spoofSecondary: false, spoofOnly: false,
  },
  'loader_spoofer.html': {
    title: 'Spoofer', pill: 'SPOOFER', kind: 'Spoofer',
    driverLabel: 'Spoofer Engine', driverDot: 'ok', driverText: 'Ready',
    hint: 'Full Spoof + Deep Clean',
    hasLoad: false, hasSpoof: true, spoofPrimary: true, spoofSecondary: false, spoofOnly: true,
  },
};

function render(vars) {
  const all = { ...vars, bannerCss };
  let s = template.replace(/\{\{#if (\w+)\}\}\r?\n?([\s\S]*?)\{\{\/if\}\}\r?\n?/g, (_, key, body) => {
    if (!(key in all)) throw new Error(`unknown condition ${key}`);
    return all[key] ? body : '';
  });
  s = s.replace(/\{\{(\w+)\}\}/g, (_, key) => {
    if (!(key in all)) throw new Error(`unknown placeholder ${key}`);
    return String(all[key]);
  });
  if (s.includes('{{')) throw new Error('unresolved template marker');
  return s;
}

for (const [file, vars] of Object.entries(variants)) {
  const html = render(vars);
  fs.writeFileSync(path.join(out, file), html);
  console.log(`${file}  ${(Buffer.byteLength(html) / 1024).toFixed(1)} KB`);
}
