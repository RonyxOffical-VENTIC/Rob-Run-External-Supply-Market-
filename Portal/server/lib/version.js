/** Release versions look like 1.2.0 or 1.2.0-beta.3 (letters, digits, dots, plus, dash). */
export const isValidVersion = (v) => /^[0-9A-Za-z.+-]{1,32}$/.test(String(v || '')) && /\d/.test(String(v));

const parse = (v) => {
  const [core, pre = ''] = String(v).split('-', 2);
  return { nums: core.split('.').map((p) => (/^\d+$/.test(p) ? Number(p) : NaN)), pre };
};

/** Compares two versions: <0 if a<b, 0 if equal, >0 if a>b. A prerelease sorts below its release. */
export function compareVersions(a, b) {
  const x = parse(a), y = parse(b);
  const n = Math.max(x.nums.length, y.nums.length);
  for (let i = 0; i < n; i++) {
    const p = x.nums[i] ?? 0, q = y.nums[i] ?? 0;
    if (Number.isNaN(p) || Number.isNaN(q)) return String(a).localeCompare(String(b));
    if (p !== q) return p < q ? -1 : 1;
  }
  if (x.pre === y.pre) return 0;
  if (!x.pre) return 1;
  if (!y.pre) return -1;
  return x.pre.localeCompare(y.pre, undefined, { numeric: true });
}
