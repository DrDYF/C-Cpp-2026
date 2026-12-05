const random = (min, max) => min + Math.random() * (max - min);
const initialThinkingSpeed = 1.85, maxThinkingSpeed = 3.2;

export function initSkyStreaks(canvas) {
  const context = canvas.getContext("2d");
  if (!context) return () => {};
  const document = canvas.ownerDocument;
  const view = document.defaultView;
  const reduced = view.matchMedia("(prefers-reduced-motion: reduce)");
  let width = 0, height = 0, lines = [], enabled = false;
  let targetSpeed = 1, speedFactor = 1;
  let frame = 0, previous = null, fadeTimer = 0;

  function makeLine(direction, initial = false) {
    const length = random(26, Math.min(178, Math.max(72, width * 0.14)));
    return {
      direction, length, speed: random(590, 1510),
      y: random(0.015, 0.985) * height,
      x: initial ? random(-length, width) : -length - random(20, width * 0.42),
      opacity: random(0.17, 0.43),
      thickness: Math.random() < 0.19 ? 1.35 : 0.9
    };
  }

  function resize() {
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (!w || !h) return false;
    const scale = Math.min(view.devicePixelRatio || 1, 1.5, Math.sqrt(1_400_000 / (w * h)));
    const dw = Math.max(1, Math.round(w * scale)), dh = Math.max(1, Math.round(h * scale));
    if (w === width && h === height && canvas.width === dw && canvas.height === dh) return true;
    width = w;
    height = h;
    canvas.width = dw;
    canvas.height = dh;
    context.setTransform(dw / w, 0, 0, dh / h, 0, 0);
    const count = 6 * Math.round(Math.min(26, Math.max(12, h / 37)));
    lines = Array.from({ length: count }, (_, i) => makeLine(i % 2 ? -1 : 1, true));
    return true;
  }

  function paint(dt) {
    context.clearRect(0, 0, width, height);
    speedFactor += (targetSpeed - speedFactor) * (1 - Math.exp(-dt * 12));
    for (let i = 0; i < lines.length; ++i) {
      let line = lines[i];
      line.x += line.speed * dt * speedFactor;

      if (line.x >= width) line = lines[i] = makeLine(line.direction);
      if (line.x + line.length <= 0) continue;
      const left = line.direction > 0 ? line.x : width - line.x - line.length;
      const right = left + line.length;
      const y = Math.round(line.y);
      const tail = line.direction > 0 ? left : right;
      const head = line.direction > 0 ? right : left;
      const ink = context.createLinearGradient(tail, y, head, y);
      ink.addColorStop(0, "#eef5ff00");
      ink.addColorStop(0.42, "#eef5ff70");
      ink.addColorStop(0.9, "#f7faff");
      ink.addColorStop(1, "#f7faffb3");
      context.globalAlpha = line.opacity;
      context.fillStyle = ink;
      context.fillRect(left, y, line.length, line.thickness);
    }
    context.globalAlpha = 1;
  }

  function animate(now) {
    paint(previous === null ? 0 : Math.min(50, now - previous) / 1000);
    previous = now;
    frame = view.requestAnimationFrame(animate);
  }

  function sync() {
    view.cancelAnimationFrame(frame);
    frame = 0;
    previous = null;
    if ((!enabled && !fadeTimer) || reduced.matches || document.hidden || !resize()) return;
    frame = view.requestAnimationFrame(animate);
  }

  function finishFade() {
    view.clearTimeout(fadeTimer);
    fadeTimer = 0;
    if (!enabled) sync();
  }

  function refresh() {
    canvas.classList.toggle("is-active", enabled && !reduced.matches);
    sync();
  }

  canvas.addEventListener("transitionend", event => {
    if (!enabled && event.propertyName === "opacity") finishFade();
  });
  view.addEventListener("resize", sync);
  document.addEventListener("visibilitychange", sync);
  reduced.addEventListener("change", refresh);

  return (show, thinkingProgress = null) => {
    targetSpeed = thinkingProgress == null ? 1
      : initialThinkingSpeed + (maxThinkingSpeed - initialThinkingSpeed) *
        Math.max(0, Math.min(1, thinkingProgress));
    if (show == null || show === enabled) return;
    finishFade();
    enabled = show;
    if (show && thinkingProgress == null) speedFactor = 1;
    if (!show && !reduced.matches) fadeTimer = view.setTimeout(finishFade, 900);
    refresh();
  };
}
