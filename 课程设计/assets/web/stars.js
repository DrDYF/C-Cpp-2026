const TAU = Math.PI * 2;
const MAX_PIXELS = 4_000_000;
const DUST_PIXELS = 200_000;
const DUST_FRAMES = 4;
const DUST_RATE = 20;
const DUST_FOLDS = [
    { x: 0.13, offset: -0.034, rx: 0.21, ry: 0.16, period: 9.7, start: 0.08, direction: 0.38 },
    { x: 0.36, offset:  0.043, rx: 0.19, ry: 0.14, period: 13.1, start: 0.54, direction: 2.41 },
    { x: 0.59, offset: -0.028, rx: 0.19, ry: 0.15, period: 11.3, start: 0.28, direction: -1.21 },
    { x: 0.85, offset:  0.036, rx: 0.21, ry: 0.17, period: 15.9, start: 0.83, direction: 3.00 }
];

function seededRandom(seed) {
    let state = seed >>> 0;
    return () => {
        state = (state + 0x6d2b79f5) >>> 0;
        let bits = state;
        bits = Math.imul(bits ^ (bits >>> 15), bits | 1);
        bits ^= bits + Math.imul(bits ^ (bits >>> 7), bits | 61);
        return ((bits ^ (bits >>> 14)) >>> 0) / 4294967296;
    };
}

function hash(x, y, seed) {
    let bits = Math.imul(x, 374761393) ^ Math.imul(y, 668265263) ^ seed;
    bits = Math.imul(bits ^ (bits >>> 13), 1274126177);
    return ((bits ^ (bits >>> 16)) >>> 0) / 4294967295;
}

function noise(x, y, seed) {
    const i = Math.floor(x), j = Math.floor(y);
    const a = x - i, b = y - j;
    const u = a * a * (3 - 2 * a), v = b * b * (3 - 2 * b);
    const top = hash(i, j, seed) * (1 - u) + hash(i + 1, j, seed) * u;
    const bottom = hash(i, j + 1, seed) * (1 - u) + hash(i + 1, j + 1, seed) * u;
    return top * (1 - v) + bottom * v;
}

function spine(x) {
    return 0.83 - 0.69 * x + 0.085 * Math.sin(5.8 * x + 0.6);
}

function offscreen(document, width, height) {
    const texture = document.createElement("canvas");
    texture.width = width;
    texture.height = height;
    const context = texture.getContext("2d");
    if (!context) throw new Error("Canvas texture unavailable");
    return { texture, context };
}

function dustTexture(document, w, h, area, fold = null, phase = 0) {
    const { texture, context } = offscreen(document, w, h);
    const image = context.createImageData(w, h);
    const dx = fold ? Math.cos(fold.direction) : 0;
    const dy = fold ? Math.sin(fold.direction) : 0;
    const columns = Array.from({ length: w }, (_, x) => {
        const u = area.left + (x + 0.5) / w * area.width;
        return {
            u, center: spine(u),
            localX: fold ? (u - fold.x) / fold.rx : 0,
            spread: 0.12 + 0.055 * noise(u * 7, 0.4, 219),
            rift: 0.026 * Math.sin(23 * u),
            ribbon: 0.072 + 0.025 * Math.sin(14 * u),
            rose: 0.28 + 0.72 * noise(u * 7, 0.8, 343)
        };
    });
    for (let y = 0; y < h; y++) {
        const v = area.top + (y + 0.5) / h * area.height;
        for (let x = 0; x < w; x++) {
            const col = columns[x];
            const u = col.u;
            const across = v - col.center;
            const localY = fold ? (across - fold.offset) / fold.ry : 0;
            const envelope = Math.max(0, 1 - col.localX ** 2 - localY ** 2);
            if (fold && !envelope) continue;
            const curl = 0.075 * (noise(u * 11, v * 8, 562) - 0.5);
            const cloud = across + curl;
            const band = Math.exp(-1.2 * (cloud / col.spread) ** 2);
            const coarse = noise(u * 11 + 5 * cloud, cloud * 27, 781);
            let driftX = 0, driftY = 0, density = 0;
            if (fold) {

                const bend = phase + 2.4 * col.localX - 1.5 * localY + 0.67 * coarse;
                const curlAlong = 0.037 * Math.sin(bend), curlAcross = 0.019 * Math.cos(bend);
                driftX = dx * curlAlong - dy * curlAcross;
                driftY = dy * curlAlong + dx * curlAcross;
                density = 0.152 * Math.sin(bend + 2.1 * localY) * (0.55 + 0.45 * coarse);
            }
            const middle = noise((u + driftX) * 29, (cloud + driftY) * 69, 9127);
            const fine = noise((u + 0.61 * driftX) * 91, (cloud + 0.48 * driftY) * 148, 417);
            const filament = 0.50 * coarse + 0.30 * middle + 0.20 * fine + density;
            const rift = Math.exp(-(((cloud - col.rift) / 0.020) ** 2));
            const light = band * Math.max(0, filament - 0.15) * (1 - 0.7 * rift);
            const ribbon = Math.exp(-1.3 * ((cloud + col.ribbon) / 0.059) ** 2);
            const color = noise(u * 6, v * 6, 31);
            const indigo = light * (1 - color);
            const turquoise = (light + 0.19 * ribbon * middle) * color ** 2;
            const rose = light * ribbon * col.rose;
            const ember = light * Math.max(0, 1 - u * 2) * Math.max(0, middle - 0.3);
            const grain = (hash(Math.floor(u * 320), Math.floor(v * 230), 9719) - 0.5) * 3;
            const shadow = noise(u * 3.7, v * 3.1, 517) * 3;
            const k = 4 * (x + y * w);
            image.data[k] = 7 + shadow + 66 * indigo + 147 * rose + 158 * ember + grain;
            image.data[k + 1] = 9 + shadow + 59 * light + 175 * turquoise + 58 * ember + grain;
            image.data[k + 2] = 18 + shadow + 159 * indigo + 119 * turquoise + 75 * rose + grain;
            image.data[k + 3] = fold ? 255 * envelope ** 2 : 255;
        }
    }
    context.putImageData(image, 0, 0);
    return texture;
}

function makeDust(document, width, height, moving) {
    const w = Math.max(112, Math.min(320, width));
    const h = Math.max(80, Math.min(230, height));
    const base = dustTexture(document, w, h, { left: 0, top: 0, width: 1, height: 1 });
    const folds = !moving ? [] : DUST_FOLDS.map(fold => {
        const left = Math.max(0, fold.x - fold.rx), right = Math.min(1, fold.x + fold.rx);
        const top = Math.max(0, spine(right) + fold.offset - fold.ry);
        const bottom = Math.min(1, spine(left) + fold.offset + fold.ry);
        const area = { left, top, width: right - left, height: bottom - top };
        const patchWidth = Math.ceil(w * area.width), patchHeight = Math.ceil(h * area.height);
        const frames = Array.from({ length: DUST_FRAMES }, (_, i) =>
            dustTexture(document, patchWidth, patchHeight, area, fold, TAU * i / DUST_FRAMES));
        return { ...fold, area, frames, blend: offscreen(document, patchWidth, patchHeight) };
    });
    return { base, folds };
}

function paintDust(context, canvas, clouds, time) {
    const { width, height } = canvas;
    context.drawImage(clouds.base, 0, 0, width, height);
    for (const { area, frames, period, start, blend } of clouds.folds) {
        const mark = ((time / period + start) % 1) * frames.length;
        const index = Math.floor(mark), mix = mark - index;

        const layer = blend.context;
        layer.globalCompositeOperation = "copy";
        layer.globalAlpha = 1 - mix;
        layer.drawImage(frames[index], 0, 0);
        layer.globalCompositeOperation = "lighter";
        layer.globalAlpha = mix;
        layer.drawImage(frames[(index + 1) % frames.length], 0, 0);
        context.drawImage(blend.texture, area.left * width, area.top * height,
            area.width * width, area.height * height);
    }
}

function star(context, random, x, y, width, height, scale, inBand) {
    const magnitude = random();
    const tint = random();
    const color = tint < 0.17 ? "255,216,180" : tint < 0.44 ? "174,231,255" : tint < 0.58 ? "224,184,255" : "239,245,250";
    const px = Math.floor(x * width), py = Math.floor(y * height);
    const intensity = (0.15 + 0.73 * magnitude ** 3) * (inBand ? 0.82 : 1);
    context.fillStyle = `rgba(${color},${intensity})`;

    if (magnitude < 0.94 || inBand) {
        const size = magnitude > 0.76 && !inBand ? Math.max(1, Math.round(scale)) : 1;
        context.fillRect(px, py, size, size);
        return;
    }
    const radius = Math.max(0.6, (0.62 + 0.42 * magnitude) * scale);
    context.beginPath();
    context.arc(px + 0.5, py + 0.5, radius, 0, TAU);
    context.fill();
    if (magnitude > 0.995) {
        const arm = Math.max(1, Math.round(2 * scale));
        context.fillStyle = `rgba(${color},0.21)`;
        context.fillRect(px - arm, py, 2 * arm + 1, 1);
        context.fillRect(px, py - arm, 1, 2 * arm + 1);
    }
}

function paintFarStars(context, canvas, cssWidth, cssHeight, scale) {
    const { width, height } = canvas;


    const area = cssWidth * cssHeight;
    let random = seededRandom(0x153a7f6b);
    const scattered = Math.min(4200, Math.round(area / 1350));
    for (let i = 0; i < scattered; i++) {
        const x = random(), y = random();
        star(context, random, x, y, width, height, scale, false);
    }
    random = seededRandom(0x41e73c91);
    const concentrated = Math.min(3450, Math.round(area / 1250));
    for (let i = 0; i < concentrated; i++) {
        const x = random();
        const normal = Math.sqrt(-2 * Math.log(Math.max(1e-9, random()))) * Math.cos(TAU * random());
        const y = spine(x) + normal * (0.057 + 0.025 * noise(x * 8, 0, 517));
        if (y >= 0 && y < 1) star(context, random, x, y, width, height, scale, true);
    }
}

function makeNearStars(cssWidth, cssHeight) {
    const random = seededRandom(0x7f2e1ab5);
    const count = Math.max(55, Math.min(340, Math.round(cssWidth * cssHeight / 3200)));
    return Array.from({ length: count }, () => {
        const power = random(), tint = random();
        return {
            x: random(), y: random(), velocity: 2 + random() * 9,
            phase: TAU * random(), frequency: 0.55 + random() * 1.4,
            color: tint < 0.20 ? "#ffe0b4" : tint < 0.55 ? "#aadfff" : "#eef7fb",
            radius: 0.6 + power ** 3 * 1.58,
            light: 0.24 + 0.7 * power ** 2,
            flare: power > 0.955
        };
    });
}

function meteor(context, x, y, time, duration, vx, vy, length) {
    if (time < 0 || time >= duration) return;
    const alpha = Math.sin(Math.PI * time / duration) ** 1.4;
    const speed = Math.hypot(vx, vy);
    const dx = vx / speed * length, dy = vy / speed * length;
    const headX = x + vx * time, headY = y + vy * time;
    const trail = context.createLinearGradient(headX - dx, headY - dy, headX, headY);
    trail.addColorStop(0, "#7caeff00");
    trail.addColorStop(0.54, "#b791ff70");
    trail.addColorStop(0.86, "#a0daffff");
    trail.addColorStop(1, "#f4fcff");
    context.globalAlpha = alpha;
    context.strokeStyle = trail;
    context.lineWidth = 2;
    context.beginPath();
    context.moveTo(headX - dx, headY - dy);
    context.lineTo(headX, headY);
    context.stroke();
    context.fillStyle = "#effaff";
    context.fillRect(headX - 0.6, headY - 0.6, 1.8, 1.8);
}

function paintMotion(context, width, height, stars, time, moving) {
    context.clearRect(0, 0, width, height);
    for (const star of stars) {
        const x = ((star.x * width + time * star.velocity) % width + width) % width;
        const y = ((star.y * height - time * star.velocity * 0.37) % height + height) % height;
        const pulse = 0.71 + 0.29 * Math.sin(time * star.frequency + star.phase);
        context.globalAlpha = star.light * pulse;
        context.fillStyle = star.color;
        context.fillRect(x, y, star.radius, star.radius);
        if (star.flare) {
            context.globalAlpha *= 0.33;
            context.fillRect(x - 2.5, y + 0.3, 6.4, 0.8);
            context.fillRect(x + 0.3, y - 2.5, 0.8, 6.4);
        }
    }
    if (moving) {
        const cycle = Math.floor(time / 8);
        const sway = Math.sin(cycle * 2.39996);
        const span = Math.min(width, height * 1.75);
        const moment = time % 8;
        const from = cycle % 2 ? 0.11 : 0.68;
        meteor(context, width * (from + sway * 0.045), height * (0.14 + sway * 0.055),
            moment - 0.8, 1.07, span * 0.30, height * 0.24, Math.min(span * 0.17, 220));
        meteor(context, width * (0.02 + (1 - sway) * 0.04), height * (0.65 - sway * 0.13),
            moment - 4.5, 0.66, span * 0.23, height * 0.16, Math.min(span * 0.09, 100));
    }
    context.globalAlpha = 1;
}

function createLayer(document) {
    try {
        const canvas = document.createElement("canvas");
        const context = canvas.getContext("2d");
        if (!context) return null;
        canvas.className = "space-motion";
        canvas.setAttribute("aria-hidden", "true");
        return { canvas, context };
    } catch {
        return null;
    }
}

export function paintSpace(canvas) {
    const noop = Object.assign(() => {}, { setActive() {} });
    if (!canvas || !canvas.ownerDocument?.defaultView) return noop;
    const view = canvas.ownerDocument.defaultView;
    let context;
    try {
        context = canvas.getContext("2d");
    } catch {
        return noop;
    }
    if (!context) return noop;

    const document = canvas.ownerDocument;
    const reduced = view.matchMedia("(prefers-reduced-motion: reduce)");
    const far = createLayer(document);
    const near = createLayer(document);
    if (far) canvas.after(far.canvas);
    if (near) (far?.canvas || canvas).after(near.canvas);

    let lastSize = "", timer = 0, observer, disposed = false, active = true;
    let frame = 0, previousFrame = null, elapsed = 0;
    let stars = [], clouds, lastDustFrame = -1, fieldWidth = 0, fieldHeight = 0;
    const canAnimate = () => clouds && (far || near) && active &&
        !document.hidden && !reduced.matches && !disposed;
    function animate(now) {
        frame = 0;
        if (!canAnimate()) return;
        if (previousFrame == null) previousFrame = now;
        else if (now - previousFrame >= 1000 / 30 - 2) {
            elapsed += Math.min(now - previousFrame, 100) / 1000;
            previousFrame = now;
            const dustFrame = Math.floor(elapsed * DUST_RATE);
            if (far && dustFrame !== lastDustFrame) {
                paintDust(context, canvas, clouds, elapsed);
                lastDustFrame = dustFrame;
            }
            if (near)
                paintMotion(near.context, fieldWidth, fieldHeight, stars, elapsed, true);
        }
        frame = view.requestAnimationFrame(animate);
    }
    function syncMotion() {
        view.cancelAnimationFrame(frame);
        frame = 0;
        previousFrame = null;
        if (document.hidden || disposed || !active || !clouds) return;
        const time = reduced.matches ? 0 : elapsed;
        if (far) paintDust(context, canvas, clouds, time);
        lastDustFrame = Math.floor(time * DUST_RATE);
        if (near) paintMotion(near.context, fieldWidth, fieldHeight, stars, time, !reduced.matches);
        if (canAnimate()) frame = view.requestAnimationFrame(animate);
    }
    function render() {
        if (disposed || !active || document.hidden) return false;
        try {
            const bounds = canvas.getBoundingClientRect();
            const cssWidth = Math.round(bounds.width), cssHeight = Math.round(bounds.height);
            if (cssWidth < 1 || cssHeight < 1) return false;

            const scale = Math.min(view.devicePixelRatio || 1, 1.75,
                Math.sqrt(MAX_PIXELS / (cssWidth * cssHeight)));
            const width = Math.max(1, Math.floor(cssWidth * scale));
            const height = Math.max(1, Math.floor(cssHeight * scale));
            const size = `${cssWidth}:${cssHeight}:${width}:${height}`;
            if (size === lastSize) return false;
            const dustScale = far ? Math.min(scale, 1, Math.sqrt(DUST_PIXELS / (cssWidth * cssHeight))) : scale;
            const dustWidth = Math.max(1, Math.floor(cssWidth * dustScale));
            const dustHeight = Math.max(1, Math.floor(cssHeight * dustScale));
            const textures = makeDust(document, dustWidth, dustHeight, Boolean(far));
            canvas.width = dustWidth;
            canvas.height = dustHeight;
            clouds = textures;
            if (far) {
                far.canvas.width = width;
                far.canvas.height = height;
                paintFarStars(far.context, far.canvas, cssWidth, cssHeight, scale);
            } else {
                paintDust(context, canvas, clouds, 0);
                paintFarStars(context, canvas, cssWidth, cssHeight, scale);
            }
            fieldWidth = cssWidth;
            fieldHeight = cssHeight;
            if (near) {
                const motionScale = Math.min(scale, 1, Math.sqrt(1_400_000 / (cssWidth * cssHeight)));
                near.canvas.width = Math.max(1, Math.floor(cssWidth * motionScale));
                near.canvas.height = Math.max(1, Math.floor(cssHeight * motionScale));
                stars = makeNearStars(cssWidth, cssHeight);
                near.context.setTransform(near.canvas.width / cssWidth, 0, 0,
                    near.canvas.height / cssHeight, 0, 0);
            }
            lastSize = size;
            syncMotion();
            return true;
        } catch {

            clouds = null;
            view.cancelAnimationFrame(frame);
            try { context.clearRect(0, 0, canvas.width, canvas.height); } catch {}
            return false;
        }
    }
    function refresh() {
        if (!render()) syncMotion();
    }
    function setActive(enabled) {
        const next = Boolean(enabled);
        if (disposed || active === next) return;
        active = next;
        if (active) refresh();
        else {
            view.clearTimeout(timer);
            syncMotion();
        }
    }
    function schedule() {
        if (!active || document.hidden) return;
        view.clearTimeout(timer);
        timer = view.setTimeout(render, 140);
    }
    render();
    view.addEventListener("resize", schedule);
    document.addEventListener("visibilitychange", refresh);
    reduced.addEventListener("change", syncMotion);
    if (typeof view.ResizeObserver === "function") {
        try {
            observer = new view.ResizeObserver(schedule);
            observer.observe(canvas);
        } catch {}
    }
    const cleanup = () => {
        disposed = true;
        observer?.disconnect();
        view.clearTimeout(timer);
        view.cancelAnimationFrame(frame);
        view.removeEventListener("resize", schedule);
        document.removeEventListener("visibilitychange", refresh);
        reduced.removeEventListener("change", syncMotion);
        far?.canvas.remove();
        near?.canvas.remove();
    };
    return Object.assign(cleanup, { setActive });
}
