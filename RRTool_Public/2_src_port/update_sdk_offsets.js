const fs = require("fs");
const path = require("path");

const dumpPath = process.argv[2] || path.join(__dirname, "..", "..", "dumps", "robrun_live_latest", "dump.cs");
const srcDir = __dirname;

function parseDump(txt) {
  const classes = new Map();
  let curNs = "", curCls = null;
  for (const line of txt.split(/\r?\n/)) {
    if (line.startsWith("// Namespace: ")) curNs = line.slice(14).trim();
    const cm = line.match(/^(?:public|internal|private|protected)?\s*(?:sealed|abstract|static|\s)*(?:class|struct)\s+([^\s:<{]+)/);
    if (cm) {
      curCls = (curNs ? curNs + "." : "") + cm[1];
      if (!classes.has(curCls)) classes.set(curCls, []);
    } else if (line === "}") {
      curCls = null;
    } else if (curCls) {
      const fm = line.match(/^\s+(?:public|private|internal|protected)\s+(.+?);\s+\/\/\s+(0x[0-9A-Fa-f]+)/);
      if (fm) classes.get(curCls).push({ decl: fm[1].trim(), off: fm[2] });
    }
  }
  return classes;
}

const dumpTxt = fs.readFileSync(dumpPath, "utf8");
const classes = parseDump(dumpTxt);

const scriptJsonPath = path.join(path.dirname(dumpPath), "script.json");
const typeInfoAddrs = new Map();
if (fs.existsSync(scriptJsonPath)) {
  const scriptData = JSON.parse(fs.readFileSync(scriptJsonPath, "utf8"));
  for (const m of (scriptData.ScriptMetadata || [])) {
    if (m.Name && m.Name.endsWith("_TypeInfo")) {
      typeInfoAddrs.set(m.Name, "0x" + m.Address.toString(16).toUpperCase() + "ULL");
    }
  }
}

const skipMacros = new Set(["RR_OFF_REF_MAP_ITEMS", "RR_OFF_ICON_REVEAL_DURATION", "RR_OFF_SHINE_REVEAL_DURATION"]);

for (const file of ["robrun_sdk_offsets.h", "robrun_offsets.h"]) {
  const fp = path.join(srcDir, file);
  const lines = fs.readFileSync(fp, "utf8").split(/\r?\n/);
  let changed = 0;
  const out = lines.map(line => {
    const ti = line.match(/^(#define\s+(RR_TI_\w+)\s+)(0x[0-9A-Fa-f]+ULL)(\s+\/\*\s*([^\s\*]+).*)$/);
    if (ti) {
      const [, prefix, macro, oldOff, suffix, tiName] = ti;
      const newOff = typeInfoAddrs.get(tiName);
      if (newOff && oldOff.toLowerCase() !== newOff.toLowerCase()) {
        console.log(`[${file}] ${macro}: ${oldOff} -> ${newOff}`);
        changed++;
        return prefix + newOff + suffix;
      }
      return line;
    }
    const m = line.match(/^(#define\s+(RR_OFF_\w+)\s+)(0x[0-9A-Fa-f]+u?)(\s+\/\*\s*([^\s\*]+).*)$/);
    if (!m) return line;
    const [, prefix, macro, oldOff, suffix, pathStr] = m;
    if (skipMacros.has(macro) || oldOff === "0x0u") return line;
    const parts = pathStr.split(".");
    const field = parts.pop();
    const clsFull = parts.join(".");
    let fields = classes.get(clsFull);
    if (!fields) {
      const shortCls = parts[parts.length - 1];
      for (const [k, v] of classes) {
        if (k === shortCls || k.endsWith("." + shortCls)) { fields = v; break; }
      }
    }
    if (!fields) return line;
    const f = fields.find(x => x.decl.endsWith(" " + field) || x.decl.includes("<" + field + ">k__BackingField"));
    if (!f) return line;
    const newOff = f.off + "u";
    if (oldOff.toLowerCase() !== newOff.toLowerCase()) {
      console.log(`[${file}] ${macro}: ${oldOff} -> ${newOff}`);
      changed++;
      return prefix + newOff + suffix;
    }
    return line;
  });
  fs.writeFileSync(fp, out.join("\r\n"), "utf8");
  console.log(`${file}: ${changed} offset(s) updated.`);
}
