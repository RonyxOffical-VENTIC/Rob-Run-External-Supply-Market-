/* ==========================================================================
   Canvas background effects. Every function returns a cleanup function.
   • startVeil      – WebGL shader: flowing diagonal blue light veils
   • startParticles – softly falling particles
   • startGlobe     – rotating dotted sphere
   ========================================================================== */
const reduce = () => window.matchMedia('(prefers-reduced-motion: reduce)').matches;

function runLoop(canvas, draw) {
  let raf = 0, visible = true;
  const io = 'IntersectionObserver' in window ? new IntersectionObserver(([e]) => (visible = e.isIntersecting)) : null;
  io && io.observe(canvas);
  const loop = () => { if (visible) draw(); raf = requestAnimationFrame(loop); };
  if (reduce()) draw(); else loop();
  return () => { cancelAnimationFrame(raf); io && io.disconnect(); };
}

/* ---------------- Veil (WebGL) ---------------- */
const FRAG = `
precision highp float;
uniform vec2 uRes; uniform float uTime; uniform vec2 uMouse; uniform float uLeftDark;
float hash(vec2 p){ p = fract(p*vec2(123.34, 456.21)); p += dot(p, p+45.32); return fract(p.x*p.y); }
float noise(vec2 p){ vec2 i=floor(p), f=fract(p); f=f*f*(3.-2.*f);
  return mix(mix(hash(i),hash(i+vec2(1,0)),f.x), mix(hash(i+vec2(0,1)),hash(i+vec2(1,1)),f.x), f.y); }
float fbm(vec2 p){ float v=0., a=.5; for(int i=0;i<5;i++){ v+=a*noise(p); p*=2.03; a*=.5; } return v; }
mat2 rot(float a){ float c=cos(a), s=sin(a); return mat2(c,-s,s,c); }
void main(){
  vec2 uv = gl_FragCoord.xy / uRes;
  vec2 p = (gl_FragCoord.xy - .5*uRes) / uRes.y + uMouse * .04;
  float t = uTime * .07;
  vec2 q = rot(-.62) * p;
  vec2 w = vec2(fbm(q*1.3 + vec2(t, -t)), fbm(q*1.3 + vec2(-t*.7, t*1.1) + 4.2));
  float col = 0.;
  for (int i = 0; i < 4; i++) {
    float fi = float(i);
    float off = (fi - 1.5) * .42 + (w.x - .5) * .9 + sin(t*2. + fi*1.7) * .08;
    float width = .05 + .05 * fi + .06 * w.y;
    float d = q.x - off;
    float band = exp(-d*d / (width*width));
    float streak = .55 + .45 * fbm(vec2(q.y*2.2 - t*3. + fi*3.1, d*6.));
    col += band * streak * (.85 - fi*.12);
  }
  col += .18 * smoothstep(.35, 1., fbm(q*2. + w*1.5 + t));
  vec3 c = vec3(.012,.02,.06) + vec3(.11,.33,1.) * col * .9 + vec3(.45,.7,1.) * pow(col, 3.) * .35;
  float vig = smoothstep(1.25, .2, length(p * vec2(.8, 1.)));
  c *= vig * mix(1. - uLeftDark, 1., smoothstep(.05, .6, uv.x));
  gl_FragColor = vec4(c, 1.);
}`;

export function startVeil(canvas, { scale = 0.5, leftDark = 0.45 } = {}) {
  const gl = canvas.getContext('webgl', { antialias: false });
  if (!gl) return null;
  const sh = (type, src) => { const s = gl.createShader(type); gl.shaderSource(s, src); gl.compileShader(s); return gl.getShaderParameter(s, gl.COMPILE_STATUS) ? s : null; };
  const vs = sh(gl.VERTEX_SHADER, 'attribute vec2 p; void main(){ gl_Position = vec4(p,0.,1.); }');
  const fs = sh(gl.FRAGMENT_SHADER, FRAG);
  if (!vs || !fs) return null;
  const prog = gl.createProgram(); gl.attachShader(prog, vs); gl.attachShader(prog, fs); gl.linkProgram(prog); gl.useProgram(prog);
  gl.bindBuffer(gl.ARRAY_BUFFER, gl.createBuffer());
  gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([-1, -1, 3, -1, -1, 3]), gl.STATIC_DRAW);
  const loc = gl.getAttribLocation(prog, 'p'); gl.enableVertexAttribArray(loc); gl.vertexAttribPointer(loc, 2, gl.FLOAT, false, 0, 0);
  const U = (n) => gl.getUniformLocation(prog, n);
  const uRes = U('uRes'), uTime = U('uTime'), uMouse = U('uMouse');
  gl.uniform1f(U('uLeftDark'), leftDark);
  let mx = 0, my = 0, cx = 0, cy = 0; const t0 = performance.now();
  const resize = () => { canvas.width = Math.max(2, canvas.clientWidth * scale); canvas.height = Math.max(2, canvas.clientHeight * scale); gl.viewport(0, 0, canvas.width, canvas.height); };
  const onMove = (e) => { mx = e.clientX / innerWidth - .5; my = .5 - e.clientY / innerHeight; };
  resize(); window.addEventListener('resize', resize); window.addEventListener('pointermove', onMove, { passive: true });
  const stop = runLoop(canvas, () => {
    cx += (mx - cx) * .04; cy += (my - cy) * .04;
    gl.uniform2f(uRes, canvas.width, canvas.height);
    gl.uniform1f(uTime, (performance.now() - t0) / 1000 + 20);
    gl.uniform2f(uMouse, cx, cy);
    gl.drawArrays(gl.TRIANGLES, 0, 3);
  });
  return () => { stop(); window.removeEventListener('resize', resize); window.removeEventListener('pointermove', onMove); };
}

/* ---------------- Falling particles ---------------- */
export function startParticles(canvas, { density = 1 } = {}) {
  const ctx = canvas.getContext('2d');
  let W = 0, H = 0, dots = [], t = 0;
  const make = (anyY) => { const z = Math.random(); return { x: Math.random() * W, y: anyY ? Math.random() * H : -10, r: .6 + z * 1.8, z, vy: .15 + z * .55, sway: Math.random() * 6.28, a: .25 + z * .6 }; };
  const resize = () => {
    const DPR = Math.min(devicePixelRatio || 1, 2);
    W = canvas.clientWidth; H = canvas.clientHeight; canvas.width = W * DPR; canvas.height = H * DPR; ctx.setTransform(DPR, 0, 0, DPR, 0, 0);
    dots = Array.from({ length: Math.round(Math.min(180, (W * H) / 9000) * density) }, () => make(true));
  };
  resize(); window.addEventListener('resize', resize);
  const stop = runLoop(canvas, () => {
    t += .01; ctx.clearRect(0, 0, W, H); ctx.fillStyle = '#fff';
    for (const d of dots) {
      d.y += d.vy; d.x += Math.sin(t * 1.2 + d.sway) * .18 * d.z;
      if (d.y > H + 10) Object.assign(d, make(false));
      ctx.globalAlpha = d.a; ctx.beginPath(); ctx.arc(d.x, d.y, d.r, 0, 6.283); ctx.fill();
    }
    ctx.globalAlpha = 1;
  });
  return () => { stop(); window.removeEventListener('resize', resize); };
}

/* ---------------- Dotted globe ---------------- */
export function startGlobe(canvas) {
  const ctx = canvas.getContext('2d');
  const N = 1600, pts = [], ga = Math.PI * (3 - Math.sqrt(5));
  for (let i = 0; i < N; i++) {
    const y = 1 - (i / (N - 1)) * 2, r = Math.sqrt(1 - y * y), th = ga * i;
    const lon = Math.atan2(Math.sin(th), Math.cos(th)), lat = Math.asin(y);
    pts.push([Math.cos(th) * r, y, Math.sin(th) * r, Math.sin(lon * 3 + 1) * Math.cos(lat * 4) + Math.sin(lon * 5 - lat * 2) * .6 > .35]);
  }
  let W = 0, H = 0, rotY = 0;
  const resize = () => { const DPR = Math.min(devicePixelRatio || 1, 2); W = canvas.clientWidth; H = canvas.clientHeight; canvas.width = W * DPR; canvas.height = H * DPR; ctx.setTransform(DPR, 0, 0, DPR, 0, 0); };
  resize(); window.addEventListener('resize', resize);
  const stop = runLoop(canvas, () => {
    rotY += .0016; ctx.clearRect(0, 0, W, H);
    const R = Math.min(W, H) * .46, cx = W / 2, cy = H / 2;
    const g = ctx.createRadialGradient(cx, cy, R * .7, cx, cy, R * 1.12);
    g.addColorStop(0, 'rgba(37,99,235,0)'); g.addColorStop(.85, 'rgba(37,99,235,.22)'); g.addColorStop(1, 'rgba(37,99,235,0)');
    ctx.fillStyle = g; ctx.beginPath(); ctx.arc(cx, cy, R * 1.12, 0, 6.283); ctx.fill();
    const cs = Math.cos(rotY), sn = Math.sin(rotY), ct = Math.cos(-.35), st = Math.sin(-.35);
    for (const [x, y, z, land] of pts) {
      const x1 = x * cs + z * sn, z1 = -x * sn + z * cs, y2 = y * ct - z1 * st, z2 = y * st + z1 * ct;
      if (z2 < -.15) continue;
      const a = (z2 + .15) / 1.15, s = land ? 1.9 : 1.2;
      ctx.fillStyle = land ? `rgba(96,165,250,${.25 + a * .75})` : `rgba(59,130,246,${a * .28})`;
      ctx.fillRect(cx + x1 * R - s / 2, cy - y2 * R - s / 2, s, s);
    }
  });
  return () => { stop(); window.removeEventListener('resize', resize); };
}
