/* ==========================================================================
   three.js scenes (loaded on demand via dynamic import, kept out of the main
   bundle). Every start function returns a cleanup function, or null when
   WebGL is unavailable so the caller can fall back to the 2D effects.
   • startGlobe3D – dotted globe with atmosphere and travelling arcs, draggable
   ========================================================================== */
import * as THREE from 'three';

const reduce = () => window.matchMedia('(prefers-reduced-motion: reduce)').matches;

function makeRenderer(canvas, maxDpr) {
  let renderer;
  try {
    renderer = new THREE.WebGLRenderer({ canvas, antialias: true, alpha: true, powerPreference: 'high-performance' });
  } catch {
    return null;
  }
  renderer.setPixelRatio(Math.min(devicePixelRatio || 1, maxDpr));
  renderer.setClearColor(0x000000, 0);
  renderer.outputColorSpace = THREE.SRGBColorSpace;
  renderer.toneMapping = THREE.ACESFilmicToneMapping;
  return renderer;
}

/** Render loop that pauses off-screen and renders a single frame for reduced motion. */
function runLoop(canvas, frame) {
  let raf = 0, visible = true, last = performance.now();
  const io = 'IntersectionObserver' in window ? new IntersectionObserver(([e]) => (visible = e.isIntersecting)) : null;
  io && io.observe(canvas);
  const loop = (now) => {
    const dt = Math.min(0.05, (now - last) / 1000); last = now;
    if (visible) frame(dt, now / 1000);
    raf = requestAnimationFrame(loop);
  };
  if (reduce()) frame(0, 0); else raf = requestAnimationFrame(loop);
  return () => { cancelAnimationFrame(raf); io && io.disconnect(); };
}

function disposeScene(scene) {
  scene.traverse((o) => {
    o.geometry && o.geometry.dispose();
    const mats = Array.isArray(o.material) ? o.material : o.material ? [o.material] : [];
    mats.forEach((m) => m.dispose());
  });
}

/* ---------------- Dotted globe with arcs ---------------- */
const DOT_VS = `
attribute float aSize; attribute float aLand;
varying float vFacing; varying float vLand;
uniform float uPx;
void main(){
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  vFacing = dot(normalize(normalMatrix * position), vec3(0.0, 0.0, 1.0));
  vLand = aLand;
  gl_PointSize = aSize * uPx * (4.0 / -mv.z);
  gl_Position = projectionMatrix * mv;
}`;
const DOT_FS = `
varying float vFacing; varying float vLand;
void main(){
  vec2 c = gl_PointCoord - 0.5;
  if (dot(c, c) > 0.25) discard;
  float a = smoothstep(-0.15, 0.6, vFacing);
  vec3 col = mix(vec3(0.16, 0.5, 0.36), vec3(1.0, 0.45, 0.48), vLand);
  gl_FragColor = vec4(col, a * mix(0.28, 1.0, vLand));
}`;
const ATMO_VS = `
varying vec3 vN; varying vec3 vV;
void main(){
  vec4 mv = modelViewMatrix * vec4(position, 1.0);
  vN = normalize(normalMatrix * normal); vV = normalize(-mv.xyz);
  gl_Position = projectionMatrix * mv;
}`;
const ATMO_FS = `
varying vec3 vN; varying vec3 vV;
void main(){
  // Back faces: 0 at the outer silhouette, strongest where it meets the globe edge
  float f = pow(smoothstep(0.0, 0.5, -dot(vN, vV)), 1.6);
  gl_FragColor = vec4(vec3(0.9, 0.22, 0.28), f * 0.75);
}`;
const ARC_VS = `
attribute float aT; varying float vT;
void main(){ vT = aT; gl_Position = projectionMatrix * modelViewMatrix * vec4(position, 1.0); }`;
const ARC_FS = `
uniform float uHead; varying float vT;
void main(){
  float tail = 0.35;
  float d = uHead - vT;
  float a = (d >= 0.0 && d <= tail) ? pow(1.0 - d / tail, 2.0) : 0.0;
  a += 0.12 * step(vT, uHead);
  gl_FragColor = vec4(1.0, 0.85, 0.5, min(1.0, a * 1.4));
}`;

function landMask(lon, lat) {
  return Math.sin(lon * 3 + 1) * Math.cos(lat * 4) + Math.sin(lon * 5 - lat * 2) * 0.6 > 0.35;
}

export function startGlobe3D(canvas, { arcs = 9 } = {}) {
  const renderer = makeRenderer(canvas, 1.5);
  if (!renderer) return null;
  renderer.toneMapping = THREE.NoToneMapping;
  const scene = new THREE.Scene();
  const camera = new THREE.PerspectiveCamera(30, 1, 0.1, 50);
  camera.position.set(0, 0, 4.1);

  const tilt = new THREE.Group(); tilt.rotation.x = 0.35; scene.add(tilt);
  const globe = new THREE.Group(); tilt.add(globe);

  // Occluder hides back-facing dots
  globe.add(new THREE.Mesh(new THREE.SphereGeometry(0.985, 64, 48), new THREE.MeshBasicMaterial({ color: 0x0a1612 })));

  const N = 2600, ga = Math.PI * (3 - Math.sqrt(5));
  const pos = new Float32Array(N * 3), size = new Float32Array(N), land = new Float32Array(N), landIdx = [];
  for (let i = 0; i < N; i++) {
    const y = 1 - (i / (N - 1)) * 2, r = Math.sqrt(1 - y * y), th = ga * i;
    const lon = Math.atan2(Math.sin(th), Math.cos(th)), lat = Math.asin(y);
    const isLand = landMask(lon, lat);
    pos.set([Math.cos(th) * r, y, Math.sin(th) * r], i * 3);
    size[i] = isLand ? 1.15 : 0.7; land[i] = isLand ? 1 : 0;
    if (isLand) landIdx.push(i);
  }
  const dotGeo = new THREE.BufferGeometry();
  dotGeo.setAttribute('position', new THREE.BufferAttribute(pos, 3));
  dotGeo.setAttribute('aSize', new THREE.BufferAttribute(size, 1));
  dotGeo.setAttribute('aLand', new THREE.BufferAttribute(land, 1));
  const dotMat = new THREE.ShaderMaterial({ vertexShader: DOT_VS, fragmentShader: DOT_FS, transparent: true, depthWrite: false, uniforms: { uPx: { value: 1 } } });
  globe.add(new THREE.Points(dotGeo, dotMat));

  const atmo = new THREE.Mesh(
    new THREE.SphereGeometry(1.12, 64, 48),
    new THREE.ShaderMaterial({ vertexShader: ATMO_VS, fragmentShader: ATMO_FS, transparent: true, side: THREE.BackSide, blending: THREE.AdditiveBlending, depthWrite: false }),
  );
  tilt.add(atmo);

  // Travelling arcs between random "land" dots
  const SEG = 64;
  const pointAt = (i) => new THREE.Vector3(pos[i * 3], pos[i * 3 + 1], pos[i * 3 + 2]);
  const endGeo = new THREE.SphereGeometry(0.014, 10, 8);
  const arcList = Array.from({ length: landIdx.length > 1 ? arcs : 0 }, () => {
    const mat = new THREE.ShaderMaterial({ vertexShader: ARC_VS, fragmentShader: ARC_FS, transparent: true, depthWrite: false, blending: THREE.AdditiveBlending, uniforms: { uHead: { value: 0 } } });
    const geo = new THREE.BufferGeometry();
    geo.setAttribute('position', new THREE.BufferAttribute(new Float32Array((SEG + 1) * 3), 3));
    const tAttr = new Float32Array(SEG + 1); for (let i = 0; i <= SEG; i++) tAttr[i] = i / SEG;
    geo.setAttribute('aT', new THREE.BufferAttribute(tAttr, 1));
    const line = new THREE.Line(geo, mat);
    const endMat = new THREE.MeshBasicMaterial({ color: 0xf1d48a, transparent: true, opacity: 0 });
    const end = new THREE.Mesh(endGeo, endMat);
    globe.add(line, end);
    return { line, mat, end, endMat, t: 0, dur: 1, delay: 0 };
  });

  const rand = (n) => Math.floor(Math.random() * n);
  const resetArc = (arc, initial) => {
    let a, b, guard = 0;
    do { a = pointAt(landIdx[rand(landIdx.length)]); b = pointAt(landIdx[rand(landIdx.length)]); }
    while (a.distanceTo(b) < 0.5 && ++guard < 20);
    const dist = a.distanceTo(b);
    const mid = a.clone().add(b).multiplyScalar(0.5).normalize().multiplyScalar(1 + dist * 0.32);
    const curve = new THREE.QuadraticBezierCurve3(a.multiplyScalar(1.003), mid, b.multiplyScalar(1.003));
    const attr = arc.line.geometry.getAttribute('position');
    curve.getPoints(SEG).forEach((p, i) => attr.setXYZ(i, p.x, p.y, p.z));
    attr.needsUpdate = true;
    arc.line.geometry.computeBoundingSphere();
    arc.end.position.copy(b);
    arc.t = 0; arc.dur = 2.2 + dist * 1.2; arc.delay = initial ? Math.random() * 4 : 0.4 + Math.random() * 1.6;
  };
  // Idle view: arcs start mid-flight so the still globe already shows some
  arcList.forEach((a) => { resetArc(a, true); a.delay = 0; a.t = 0.3 + Math.random() * 0.45; });

  const resize = () => {
    const W = canvas.clientWidth, H = canvas.clientHeight;
    if (!W || !H) return;
    renderer.setSize(W, H, false);
    camera.aspect = W / H;
    // Keep the globe radius at ~46% of the shorter side, like the 2D version
    const halfH = (1 / 0.92) * Math.max(1, H / W);
    camera.fov = THREE.MathUtils.radToDeg(2 * Math.atan(halfH / camera.position.z));
    camera.updateProjectionMatrix();
    dotMat.uniforms.uPx.value = Math.min(W, H) * renderer.getPixelRatio() / 260;
  };
  resize();
  const ro = new ResizeObserver(resize); ro.observe(canvas);

  // Drag to spin, with inertia. Vertical drags stay with the page (touch-action: pan-y).
  let dragging = false, hovering = false, lastX = 0, vel = 0;
  const IDLE_SPIN = 0.0016 * 60;
  const onDown = (e) => { dragging = true; lastX = e.clientX; canvas.setPointerCapture?.(e.pointerId); canvas.classList.add('grabbing'); };
  const onMoveDrag = (e) => {
    if (!dragging) return;
    const dx = e.clientX - lastX; lastX = e.clientX;
    globe.rotation.y += dx * 0.005; vel = dx * 0.3;
  };
  const onUp = () => { dragging = false; canvas.classList.remove('grabbing'); };
  const onEnter = () => { hovering = true; };
  const onLeave = () => { hovering = false; };
  canvas.addEventListener('pointerenter', onEnter);
  canvas.addEventListener('pointerleave', onLeave);
  canvas.addEventListener('pointerdown', onDown);
  canvas.addEventListener('pointermove', onMoveDrag);
  canvas.addEventListener('pointerup', onUp);
  canvas.addEventListener('pointercancel', onUp);

  const stop = runLoop(canvas, (dt) => {
    // Nothing moves on its own: spin and arcs only run while the pointer is over the globe
    const live = hovering || dragging;
    const sdt = live ? dt : 0;
    if (!dragging) {
      vel += ((hovering ? IDLE_SPIN : 0) - vel) * Math.min(1, dt * 2);   // ease in and out of the spin
      globe.rotation.y += vel * dt;
    }
    for (const arc of arcList) {
      if (arc.delay > 0) { arc.delay -= sdt; arc.mat.uniforms.uHead.value = -1; arc.endMat.opacity = 0; continue; }
      arc.t += sdt / arc.dur;
      const head = arc.t * 1.35;                              // head runs past 1 so the tail drains
      arc.mat.uniforms.uHead.value = head;
      arc.endMat.opacity = head >= 1 ? Math.max(0, 1 - (head - 1) / 0.35) : 0;
      arc.end.scale.setScalar(1 + Math.max(0, head - 1) * 4);
      if (head > 1.4) resetArc(arc, false);
    }
    renderer.render(scene, camera);
  });

  return () => {
    stop(); ro.disconnect();
    canvas.removeEventListener('pointerenter', onEnter);
    canvas.removeEventListener('pointerleave', onLeave);
    canvas.removeEventListener('pointerdown', onDown);
    canvas.removeEventListener('pointermove', onMoveDrag);
    canvas.removeEventListener('pointerup', onUp);
    canvas.removeEventListener('pointercancel', onUp);
    disposeScene(scene); renderer.dispose();
  };
}
