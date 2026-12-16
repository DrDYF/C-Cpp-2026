import { initBoard, renderWinChart } from "./board.js";
import { paintSpace } from "./stars.js";
import { initSkyStreaks } from "./sky-streaks.js";

const $ = (id) => document.getElementById(id);
// 首屏 fallback；收到 api/state 的 levels 后由 syncLevels 覆盖。
let levels = [
  ["入门", "0.5"], ["初级", "3"], ["中级", "7"],
  ["高级", "15"], ["宗师", "20"], ["GomoCup", "60"]
];
let levelsSignature = "";
const labels = {
  player: "轮到你", preparing: "AI 准备中", queued: "等待思考", thinking: "AI 思考中",
  won: "你赢了", lost: "AI 获胜", draw: "和棋", archived: "已归档", error: "引擎异常"
};
const gameDialog = $("game-dialog");
const difficulty = $("difficulty");
const difficultyPanel = $("difficulty-panel");
const modelTrigger = $("model-trigger");
const modelPanel = $("model-panel");
const modelChoices = [...modelPanel.querySelectorAll("[data-model]")];
const modelNames = new Map(modelChoices.map(button => [button.dataset.model, button.querySelector(".model-name").textContent]));
const defaultModel = "alert-einstein";
const levelSlider = $("level-slider");
levelSlider.max = String(levels.length - 1);
levelSlider.value = String(levels.length - 1);
const levelControl = $("level-control");
const levelThumb = levelControl.querySelector(".level-thumb");
const confirmDialog = $("confirm-dialog");
const menu = $("row-menu");
const shell = document.querySelector(".shell");
const rowCache = new Map();
const seenAiMoves = new Map();
const nameSizes = new ResizeObserver(entries => entries.forEach(({ target }) => sizeGameName(target)));
const storageKey = `gomoku:${location.pathname}`;
const icon = (name) => `<svg class="icon" aria-hidden="true"><use href="#i-${name}"/></svg>`;

let selected = null;
try {
  const stored = Number(sessionStorage.getItem(storageKey));
  if (stored > 0 && Number.isSafeInteger(stored)) selected = stored;
} catch {  }
let state = null;
let current = null;
let chartVersion = "";
let timer = 0;
let ongoingRead = null;
let writing = false;
let disconnected = false;
let closed = false;
let noticeTimer = 0;
let formTarget = null;
let menuTarget = null;
let menuButton = null;
let confirmAction = null;
let levelGameId = null;
let savingLevel = false;
let queuedLevel = null;
let levelPointer = null;

paintSpace($("space"));
const setSkyStreaks = initSkyStreaks($("sky-streaks"));
const syncLevelSparks = initLevelSparks($("level-sparks"));
const playSound = initGameSound($("sound-toggle"));
const drawBoard = initBoard((x, y) => {
  if (writing || disconnected || current?.phase !== "player") return;
  if (current.moves.some(move => move.x === x && move.y === y)) return;
  void act("move", { id: current.id, revision: current.revision, x, y });
}, playSound);
initRailResize();
renderWinChart(null);

function initGameSound(button) {
  const Audio = window.AudioContext || window.webkitAudioContext;
  if (!Audio) {
    button.hidden = true;
    return () => {};
  }
  const key = "gomoku:muted";
  let muted = false;
  try { muted = localStorage.getItem(key) === "true"; } catch {}
  let audio, volume, noise;
  const update = () => {
    button.setAttribute("aria-pressed", String(muted));
    button.title = muted ? "开启音效" : "静音";
    button.querySelector("use").setAttribute("href", muted ? "#i-volume-off" : "#i-volume");
    if (volume) volume.gain.value = muted ? 0 : .42;
  };
  const unlock = () => {
    if (muted) return;
    try {
      if (!audio) {
        audio = new Audio();
        volume = audio.createGain();
        volume.connect(audio.destination);
        noise = audio.createBuffer(1, Math.ceil(audio.sampleRate * .06), audio.sampleRate);
        const samples = noise.getChannelData(0);
        for (let i = 0; i < samples.length; ++i) samples[i] = 2 * Math.random() - 1;
        update();
      }
      if (audio.state !== "running") void audio.resume().catch(() => {});
    } catch {}
  };
  update();
  // 浏览器要求实际交互后才可播放；轮询回包不能负责解锁。
  document.addEventListener("click", unlock, { capture: true });
  button.addEventListener("click", () => {
    muted = !muted;
    try { localStorage.setItem(key, String(muted)); } catch {}
    update();
    if (!muted) unlock();
  });

  function voice(source, at, length, peak, filter) {
    const envelope = audio.createGain();
    envelope.gain.setValueAtTime(.001, at);
    envelope.gain.exponentialRampToValueAtTime(peak, at + .003);
    envelope.gain.exponentialRampToValueAtTime(.001, at + length);
    envelope.connect(volume);
    if (filter) {
      source.connect(filter);
      filter.connect(envelope);
    } else source.connect(envelope);
    source.onended = () => { source.disconnect(); filter?.disconnect(); envelope.disconnect(); };
    source.start(at);
    source.stop(at + length);
  }
  function note(at, hz, end, length, peak) {
    const tone = audio.createOscillator();
    tone.frequency.setValueAtTime(hz, at);
    tone.frequency.exponentialRampToValueAtTime(end, at + length);
    voice(tone, at, length, peak);
  }
  return (moves, phase) => {
    if (muted || audio?.state !== "running" || document.hidden) return;
    const start = audio.currentTime + .015;
    moves.forEach(({ color }, i) => {
      const at = start + i * .09;
      const black = color === "black";
      const hz = black ? 235 : 385;
      note(at, hz, hz * .63, .085, .34);
      const tap = audio.createBufferSource();
      tap.buffer = noise;
      const band = audio.createBiquadFilter();
      band.type = "bandpass";
      band.frequency.value = black ? 980 : 1740;
      voice(tap, at, .045, .23, band);
    });
    const notes = phase === "won" ? [392, 494, 587] : phase === "lost" ? [392, 330, 262] : [];
    notes.forEach((hz, i) => note(start + moves.length * .09 + i * .075, hz, hz, .24, .18));
  };
}

function initRailResize() {
  const handle = $("rail-resize"), rail = $("sidebar");
  const min = 180;
  let drag = null;
  const maxWidth = () => Math.max(min, Math.min(440, Math.floor(shell.clientWidth * 0.4)));
  function report() {
    handle.setAttribute("aria-valuemin", min);
    handle.setAttribute("aria-valuemax", maxWidth());
    handle.setAttribute("aria-valuenow", rail.offsetWidth);
  }
  function setWidth(width) {
    const next = Math.round(Math.max(min, Math.min(width, maxWidth())));
    shell.style.setProperty("--rail-width", `${next}px`);
    report();
    placeDifficulty();
  }
  handle.addEventListener("pointerdown", event => {
    if (!event.isPrimary || event.button !== 0) return;
    event.preventDefault();
    handle.focus({ preventScroll: true });
    drag = { id: event.pointerId, x: event.clientX, width: rail.offsetWidth };
    handle.setPointerCapture(event.pointerId);
    shell.classList.add("rail-resizing");
  });
  handle.addEventListener("pointermove", event => {
    if (drag?.id === event.pointerId) setWidth(drag.width + event.clientX - drag.x);
  });
  function end(event) {
    if (drag?.id !== event.pointerId) return;
    drag = null;
    shell.classList.remove("rail-resizing");
  }
  for (const type of ["pointerup", "pointercancel", "lostpointercapture"]) handle.addEventListener(type, end);
  handle.addEventListener("keydown", event => {
    const widths = { ArrowLeft: rail.offsetWidth - 16, ArrowRight: rail.offsetWidth + 16, Home: min, End: maxWidth() };
    if (!Object.hasOwn(widths, event.key)) return;
    event.preventDefault();
    setWidth(widths[event.key]);
  });
  new ResizeObserver(report).observe(rail);
  window.addEventListener("resize", report);
  report();
}

function remember(id) {
  selected = id;
  try {
    if (id == null) sessionStorage.removeItem(storageKey);
    else sessionStorage.setItem(storageKey, `${id}`);
  } catch {  }
}

function setRail(open) {
  const visible = open && matchMedia("(max-width: 720px)").matches;
  shell.classList.toggle("rail-open", visible);
  $("rail-toggle").setAttribute("aria-expanded", String(visible));
  $("rail-backdrop").hidden = !visible;
}

function showNotice(text, hold = false) {
  clearTimeout(noticeTimer);
  $("notice").textContent = text;
  $("notice").hidden = !text;
  if (text && !hold) noticeTimer = setTimeout(() => { $("notice").hidden = true; }, 4000);
}

function select(id) {
  setRail(false);
  if (id === selected && current?.id === id) return;
  if (difficultyPanel.matches(":popover-open")) difficultyPanel.hidePopover();
  remember(id);
  current = null;
  render();
  refresh();
}

function makeRow(id) {
  const row = document.createElement("div");
  row.className = "game-row";
  row.innerHTML = `<button class="game-select" type="button"><span class="game-name"><span class="game-name-text"></span></span></button>
    <span class="phase-dot" aria-hidden="true" hidden></span>
    <button class="icon-button" type="button" popovertarget="row-menu" aria-haspopup="true" aria-expanded="false" title="对局设置" aria-label="对局设置">${icon("more")}</button>`;
  const [open, more] = row.querySelectorAll("button");
  open.addEventListener("click", () => select(id));
  more.addEventListener("click", (event) => {

    event.preventDefault();
    showMenu(id, more);
  });
  const name = row.querySelector(".game-name");
  nameSizes.observe(name);
  return { row, open, name, text: name.firstElementChild, marker: row.querySelector(".phase-dot") };
}

function sizeGameName(name) {
  const travel = Math.max(0, name.firstElementChild.offsetWidth - name.clientWidth);
  name.classList.toggle("name-overflow", travel > 1);
  name.style.setProperty("--name-travel", `${-travel}px`);
  name.style.setProperty("--name-duration", `${Math.max(2.5, travel / 32 + 1.7)}s`);
}

function renderList(games) {
  const columns = [$("game-list"), $("archived-games")];
  const offset = [0, 0];
  const activeIds = new Set();
  for (const game of games) {
    activeIds.add(game.id);
    let item = rowCache.get(game.id);
    if (!item) {
      item = makeRow(game.id);
      rowCache.set(game.id, item);
    }
    const text = labels[game.phase] ?? "";
    const isCurrent = selected === game.id;
    const busy = ["thinking", "queued", "preparing"].includes(game.phase);
    const latest = game.lastAiMove ?? 0;
    // 当前对局的落子已读，切走后不再补亮绿点。
    if (isCurrent) seenAiMoves.set(game.id, latest);
    const ready = !isCurrent && latest > (seenAiMoves.get(game.id) ?? 0) &&
      ["player", "won", "lost", "draw"].includes(game.phase);
    item.row.dataset.phase = game.phase;
    item.row.classList.toggle("selected", isCurrent);
    item.open.setAttribute("aria-current", String(isCurrent));
    item.open.setAttribute("aria-label", ready ? `${game.name}，AI 已落子` : text ? `${game.name}，${text}` : game.name);
    item.marker.dataset.state = busy ? "busy" : ready ? "ready" : game.phase === "error" ? "error" : "";
    item.marker.hidden = !item.marker.dataset.state;
    const nameChanged = item.text.textContent !== game.name;
    if (nameChanged) item.text.textContent = game.name;
    const bucket = Number(game.phase === "archived");
    const at = columns[bucket].children[offset[bucket]++] ?? null;
    if (at !== item.row) columns[bucket].insertBefore(item.row, at);
    if (nameChanged) sizeGameName(item.name);
  }
  for (const [id, item] of rowCache) if (!activeIds.has(id)) {
    nameSizes.unobserve(item.name);
    item.row.remove();
    rowCache.delete(id);
    seenAiMoves.delete(id);
  }
  $("archive-count").textContent = `${offset[1]}`;
  $("archive-list").hidden = offset[1] === 0;
}

function formatBudget(ms) {
  return ms < 1000 ? (ms / 1000).toFixed(1) : String(ms / 1000);
}

function syncLevels(source) {
  if (!Array.isArray(source) || !source.length) return;
  const signature = JSON.stringify(source);
  if (signature === levelsSignature) return;
  levelsSignature = signature;
  levels = source.map(item => [item.name, formatBudget(item.budgetMs)]);
  levelSlider.max = String(levels.length - 1);
  if (Number(levelSlider.value) > levels.length - 1) levelSlider.value = String(levels.length - 1);
}

function renderLevelBadge(level) {
  $("level-name").textContent = levels[level][0];
  difficulty.dataset.ultra = String(level === levels.length - 1);
}

function renderModel(game, enabled) {
  const model = game?.model ?? defaultModel;
  const name = modelNames.get(model) ?? modelNames.get(defaultModel);
  $("badge-model-name").textContent = name;
  $("panel-model-name").textContent = name;
  $("ai-name").textContent = modelNames.get(game?.searchModel) ?? name;
  modelTrigger.disabled = !enabled;
  for (const button of modelChoices) {
    button.disabled = !enabled;
    button.setAttribute("aria-pressed", String(button.dataset.model === model));
  }
}

function render() {
  const game = current;
  syncLevels(state?.levels);
  renderList(state?.games ?? []);
  const cpu = state?.cpu;
  $("cpu-arc").setAttribute("stroke-dasharray", `${cpu ?? 0} 100`);
  $("cpu-value").textContent = cpu == null ? "--" : `${cpu}%`;
  const meter = document.querySelector(".cpu-ring");
  if (cpu == null) meter.removeAttribute("aria-valuenow");
  else meter.setAttribute("aria-valuenow", cpu);
  $("busy-count").textContent = `${state?.thinking ?? 0} 进行中`;
  $("game-title").textContent = game?.name || "五子棋";

  const phase = closed ? "" : game?.phase ?? "";
  const status = $("turn-status");
  const statusText = closed ? "已退出" : disconnected ? "连接已断开" : labels[phase] ||
    (state && selected == null ? "未选择对局" : "正在连接");
  if (status.textContent !== statusText) status.textContent = statusText;
  status.dataset.phase = disconnected ? "error" : phase;
  const isWhite = game?.human === "white";
  $("human-indicator").querySelector(".piece-sample").className = `piece-sample ${isWhite ? "white" : "black"}`;
  $("ai-indicator").querySelector(".piece-sample").className = `piece-sample ${isWhite ? "black" : "white"}`;
  $("human-indicator").classList.toggle("is-turn", phase === "player" && !disconnected);
  $("ai-indicator").classList.toggle("is-turn", ["thinking", "queued", "preparing"].includes(phase) && !disconnected);

  const blocked = writing || disconnected || closed;
  drawBoard(game, blocked, !disconnected && !closed);
  const enabled = !blocked && !!game && phase !== "archived";
  difficulty.disabled = !enabled && !savingLevel;
  renderModel(game, enabled);
  $("undo").disabled = !enabled || !game?.canUndo;
  $("new-game").disabled = blocked;
  $("quit").disabled = blocked;
  $("retry").disabled = blocked;
  const level = game?.level ?? levels.length - 1;
  // 轮询返回的是已保存的档位，不能覆盖拖动或提交中的预览。
  const previewing = game?.id === levelGameId && (levelPointer !== null || savingLevel);
  renderLevelBadge(previewing ? levelSlider.valueAsNumber : level);
  const ultra = level === levels.length - 1;

  if (closed || game || selected == null) {
    const showStreaks = !closed && !!game && ultra;
    const budget = game?.searchBudgetMs;
    const progress = showStreaks && !disconnected && phase === "thinking" && budget > 0 && budget === game.budgetMs
      ? (game.elapsedMs ?? 0) / budget
      : null;
    setSkyStreaks(showStreaks, progress);
  } else setSkyStreaks(null);

  const version = game ? `${game.id}:${game.revision}:${game.aiWinEstimate}:${game.finished}` : "";
  if (version !== chartVersion) {
    renderWinChart(game);
    chartVersion = version;
  }
  const seconds = game?.elapsedMs == null ? "--" : `${(game.elapsedMs / 1000).toFixed(2)} 秒`;
  $("elapsed").textContent = seconds;
  $("depth").textContent = game?.depth ?? "--";
  $("ply").textContent = game?.ply ?? 0;
  const errors = game?.error ? [game.error] : [];
  $("game-error").hidden = !errors.length;
  $("game-error-text").textContent = errors.join(" · ");
  $("retry").hidden = !game?.error;
}

function refresh() {
  clearTimeout(timer);
  ongoingRead?.abort();
  ongoingRead = null;
  if (!closed && !writing) timer = setTimeout(read, 0);
}

async function read() {
  const controller = new AbortController();
  const timeout = setTimeout(() => controller.abort("timeout"), 4500);
  ongoingRead = controller;
  try {
    const query = selected == null ? "" : `?id=${selected}`;
    const response = await fetch(`api/state${query}`, { signal: controller.signal, cache: "no-store" });
    if (!response.ok) throw new Error("无法读取对局。");
    const snapshot = await response.json();
    if (ongoingRead !== controller || closed) return;
    if (selected != null && !snapshot.game && !snapshot.games.some(game => game.id === selected)) {
      remember(null);
      refresh();
      return;
    }

    if (!state) for (const game of snapshot.games) seenAiMoves.set(game.id, game.lastAiMove ?? 0);
    state = snapshot;
    current = snapshot.game;
    if (current && selected !== current.id) remember(current.id);
    if (disconnected) showNotice("");
    disconnected = false;
    render();
  } catch {
    if (ongoingRead !== controller || closed) return;
    if (!disconnected) showNotice("无法连接本地游戏。", true);
    disconnected = true;
    render();
  } finally {
    clearTimeout(timeout);
    if (ongoingRead === controller) {
      ongoingRead = null;
      if (!closed && !writing) {
        const active = state?.games.some(game => ["thinking", "preparing", "queued"].includes(game.phase));
        timer = setTimeout(read, disconnected ? 1300 : document.hidden ? 1100 : active ? 100 : 500);
      }
    }
  }
}

async function act(action, details = {}, onSuccess = null, errorTarget = null) {
  if (writing || disconnected || closed) return false;
  writing = true;
  clearTimeout(timer);
  ongoingRead?.abort();
  ongoingRead = null;
  if (errorTarget) errorTarget.hidden = true;
  render();
  try {
    const response = await fetch("api/action", {
      method: "POST", headers: { "X-Gomoku-Request": "1" },
      body: new URLSearchParams({ action, ...details }), signal: AbortSignal.timeout(6000)
    });
    const reply = await response.json();
    if (!response.ok) throw new Error(reply.error || "操作未完成。");
    onSuccess?.(reply);
    return true;
  } catch (error) {
    const text = error.name === "TimeoutError" || error instanceof TypeError ? "请求失败，请稍后重试。" : error.message;
    if (errorTarget) {
      errorTarget.textContent = text;
      errorTarget.hidden = false;
    } else showNotice(text);
    return false;
  } finally {
    writing = false;
    render();
    refresh();
  }
}

function editGame(game = null) {
  formTarget = game?.id ?? null;
  $("game-dialog-title").textContent = game ? "重命名对局" : "新建对局";
  $("game-name").value = game?.name ?? "";
  $("game-name").placeholder = game ? "" : "自动命名";
  $("game-name").required = !!game;
  $("side-choice").hidden = !!game;
  $("game-form").elements.human.value = "black";
  $("form-error").hidden = true;
  $("form-submit").textContent = game ? "保存" : "开始对局";
  gameDialog.showModal();
  $("game-name").focus();
  if (game) $("game-name").select();
}

function showMenu(id, anchor) {
  if (menu.matches(":popover-open")) {
    const sameGame = menuTarget === id;
    menu.hidePopover();
    if (sameGame) return;
  }
  const game = state?.games.find(g => g.id === id);
  if (!game || disconnected || closed) return;
  menuTarget = id;
  menuButton = anchor;
  const archived = game.phase === "archived";
  for (const button of menu.querySelectorAll("button")) {
    button.hidden = (button.dataset.operation === "restore") !== archived;
  }
  const bounds = anchor.getBoundingClientRect();
  menu.showPopover({ source: anchor });
  anchor.setAttribute("aria-expanded", "true");
  const rect = menu.getBoundingClientRect();

  const gap = 7, inset = 8;
  const right = bounds.right + gap;
  const left = right + rect.width + inset <= innerWidth ? right : bounds.left - gap - rect.width;
  menu.style.left = `${Math.max(inset, left)}px`;
  menu.style.top = `${Math.max(inset, Math.min(bounds.top, innerHeight - rect.height - inset))}px`;
  menu.querySelector("button:not([hidden])").focus({ preventScroll: true });
}

function ask(title, label, callback, quit = false) {
  $("confirm-title").textContent = title;
  $("confirm").textContent = label;
  confirmDialog.classList.toggle("confirm-quit", quit);
  confirmDialog.querySelector("header [data-dismiss]").hidden = quit;
  confirmAction = callback;
  confirmDialog.showModal();
}

function initLevelSparks(canvas) {
  const ink = canvas.getContext("2d");
  if (!ink) return () => {};
  const reduced = matchMedia("(prefers-reduced-motion: reduce)");
  const visible = () => !document.hidden && difficultyPanel.dataset.ultra === "true" &&
    difficultyPanel.matches(":popover-open");
  const randomSigned = () => 2 * Math.random() - 1;
  let width = 0, height = 0, frame = 0, last = 0, particles = [];

  function draw(dt) {
    const kick = Math.sqrt(dt);
    const margin = 2;
    ink.clearRect(0, 0, width, height);
    for (const dot of particles) {

      dot.vx += (1.25 - dot.vx) * dt * 2.6 + randomSigned() * kick * 11;
      dot.vy += -dot.vy * dt * 2.6 + randomSigned() * kick * 12;
      dot.x = (dot.x + dot.vx * dt + width) % width;
      dot.y += dot.vy * dt;
      if (dot.y < margin || dot.y > height - margin) {
        dot.vy = dot.y < margin ? Math.abs(dot.vy) : -Math.abs(dot.vy);
        dot.y = Math.max(margin, Math.min(height - margin, dot.y));
      }
      ink.globalAlpha = dot.light;
      ink.beginPath();
      ink.arc(dot.x, dot.y, dot.radius, 0, 2 * Math.PI);
      ink.fill();
    }
  }

  function animate(now) {
    frame = 0;
    if (!visible()) return;
    if (now - last >= 31) {
      draw(last ? Math.min((now - last) / 1000, 0.06) : 0);
      last = now;
    }
    frame = requestAnimationFrame(animate);
  }

  function sync() {
    cancelAnimationFrame(frame);
    frame = 0;
    last = 0;
    if (!visible()) return;
    const w = canvas.clientWidth, h = canvas.clientHeight;
    if (w < 1 || h < 5) return;
    const scale = Math.min(devicePixelRatio || 1, 2);
    const pixelsX = Math.round(w * scale), pixelsY = Math.round(h * scale);
    if (w !== width || h !== height || canvas.width !== pixelsX || canvas.height !== pixelsY) {
      width = w;
      height = h;
      canvas.width = pixelsX;
      canvas.height = pixelsY;
      ink.setTransform(pixelsX / w, 0, 0, pixelsY / h, 0, 0);
      ink.fillStyle = "#ffffff";
      const count = Math.max(10, Math.round(w / 13));
      particles = Array.from({ length: count }, (_, i) => ({
        x: (i + Math.random()) * w / count, y: 2 + Math.random() * (h - 4),
        vx: 1.25 + randomSigned() * 2.5, vy: randomSigned() * 3,
        radius: 0.55 + Math.random() * 0.75, light: 0.35 + Math.random() * 0.58
      }));
    }
    draw(0);
    if (!reduced.matches) frame = requestAnimationFrame(animate);
  }

  document.addEventListener("visibilitychange", sync);
  window.addEventListener("resize", sync);
  reduced.addEventListener("change", sync);
  return sync;
}

function previewLevel(index, position = index) {
  const [name, seconds] = levels[index];
  levelSlider.value = index;
  levelSlider.setAttribute("aria-valuetext", `${name}，${seconds} 秒`);
  $("difficulty-title").textContent = name;
  renderLevelBadge(index);
  levelControl.style.setProperty("--level-progress", position / Number(levelSlider.max));
  const ultra = String(index === Number(levelSlider.max));
  if (difficultyPanel.dataset.ultra !== ultra) {
    difficultyPanel.dataset.ultra = ultra;
    syncLevelSparks();
  }
}

function positionLevel(event) {
  const bounds = levelControl.getBoundingClientRect();
  const radius = levelThumb.offsetWidth / 2;
  const ratio = Math.max(0, Math.min(1, (event.clientX - bounds.left - radius) / (bounds.width - 2 * radius)));
  const position = ratio * Number(levelSlider.max);
  previewLevel(Math.round(position), position);
}

function commitLevel() {
  if (current?.id !== levelGameId || current.phase === "archived" || (writing && !savingLevel)) return;
  queuedLevel = { id: levelGameId, level: levelSlider.valueAsNumber };
  void saveLevel();
}

function finishLevelDrag(event, commit) {
  if (event.pointerId !== levelPointer) return;
  if (commit) positionLevel(event);
  levelPointer = null;
  levelControl.classList.remove("dragging");
  const level = commit ? levelSlider.valueAsNumber : (queuedLevel?.level ?? current?.level ?? levels.length - 1);
  previewLevel(level);
  if (commit) commitLevel();
}

function placeDifficulty() {
  if (!difficultyPanel.matches(":popover-open")) return;
  const anchor = difficulty.getBoundingClientRect();
  const { width, height } = difficultyPanel.getBoundingClientRect();
  const gutter = 12, gap = 8;
  const above = anchor.top - height - gap;
  const below = anchor.bottom + gap;
  const top = above >= gutter ? above : below;
  const left = Math.max(gutter, Math.min(anchor.right - width, innerWidth - width - gutter));
  const clampedTop = Math.max(gutter, Math.min(top, innerHeight - height - gutter));
  difficultyPanel.style.left = `${left}px`;
  difficultyPanel.style.top = `${clampedTop}px`;
  if (modelPanel.matches(":popover-open")) {
    const menuHeight = modelPanel.offsetHeight;
    modelPanel.style.left = `${left}px`;
    modelPanel.style.top = `${Math.max(gutter, Math.min(clampedTop + height - menuHeight, innerHeight - menuHeight - gutter))}px`;
  }
}

async function saveLevel() {
  if (savingLevel || writing) return;
  savingLevel = true;
  try {

    while (queuedLevel) {
      const { id, level } = queuedLevel;
      queuedLevel = null;
      if (current?.id !== id || current.level === level) continue;
      const ok = await act("level", { id, level }, () => {
        if (current?.id === id) current.level = level;
      }, $("level-error"));
      if (!ok && current?.id === id && !queuedLevel && levelPointer === null && difficultyPanel.matches(":popover-open")) {
        previewLevel(current.level);
        placeDifficulty();
      }
    }
  } finally {
    savingLevel = false;
    render();
  }
}

$("rail-toggle").addEventListener("click", () => setRail(!shell.classList.contains("rail-open")));
$("rail-backdrop").addEventListener("click", () => setRail(false));
matchMedia("(max-width: 720px)").addEventListener("change", () => setRail(false));
document.addEventListener("keydown", (event) => {
  if (event.key === "Escape" && !menu.matches(":popover-open")) setRail(false);
});
document.addEventListener("visibilitychange", () => { if (!document.hidden) refresh(); });
document.querySelectorAll("[data-dismiss]").forEach(button => {
  button.addEventListener("click", () => button.closest("dialog").close());
});
$("new-game").addEventListener("click", () => editGame());
$("game-form").addEventListener("submit", (event) => {
  event.preventDefault();
  const details = { name: $("game-name").value.trim() };
  const target = formTarget;
  if (target != null) details.id = target;
  else details.human = $("game-form").elements.human.value;
  void act(target == null ? "new" : "rename", details, (reply) => {
    gameDialog.close();
    if (target == null) select(reply.id);
  }, $("form-error"));
});
$("confirm").addEventListener("click", () => {
  confirmDialog.close();
  confirmAction?.();
});
$("undo").addEventListener("click", () => { if (current) void act("undo", { id: current.id }); });
$("retry").addEventListener("click", () => { if (current) void act("retry", { id: current.id }); });
function restart(id) { ask("重开这盘棋？", "重开", () => void act("restart", { id })); }
difficultyPanel.addEventListener("beforetoggle", (event) => {
  if (event.newState !== "open") return;
  if (!current || writing) {
    event.preventDefault();
    return;
  }
  levelGameId = current.id;
  previewLevel(current.level);
  $("level-error").hidden = true;
});
difficultyPanel.addEventListener("toggle", () => {
  const open = difficultyPanel.matches(":popover-open");
  difficulty.setAttribute("aria-expanded", String(open));
  syncLevelSparks();
  if (!open) {
    levelPointer = null;
    levelControl.classList.remove("dragging");
    if (!savingLevel) renderLevelBadge(current?.level ?? levels.length - 1);
    return;
  }
  placeDifficulty();
  levelSlider.focus({ preventScroll: true });
});
modelPanel.addEventListener("toggle", () => {
  const open = modelPanel.matches(":popover-open");
  modelTrigger.setAttribute("aria-expanded", String(open));
  if (open) {
    placeDifficulty();
    modelPanel.querySelector('[aria-pressed="true"]')?.focus({ preventScroll: true });
  }
});
modelPanel.addEventListener("click", async event => {
  const button = event.target.closest("[data-model]");
  if (!button || !current || current.id !== levelGameId || writing) return;
  const id = current.id, model = button.dataset.model;
  modelPanel.hidePopover();
  if (current.model !== model) {
    await act("model", { id, model }, () => {
      if (current?.id === id) current.model = model;
    }, $("level-error"));
  }
  if (current?.id === id && difficultyPanel.matches(":popover-open")) {
    placeDifficulty();
    modelTrigger.focus({ preventScroll: true });
  }
});
levelSlider.addEventListener("input", () => previewLevel(levelSlider.valueAsNumber));
levelSlider.addEventListener("change", commitLevel);
levelControl.addEventListener("pointerdown", (event) => {
  if (!event.isPrimary || event.button !== 0 || levelPointer !== null) return;
  event.preventDefault();
  levelPointer = event.pointerId;
  levelControl.setPointerCapture(event.pointerId);
  levelControl.classList.add("dragging");
  levelSlider.focus({ preventScroll: true });
  positionLevel(event);
});
levelControl.addEventListener("pointermove", (event) => {
  if (event.pointerId === levelPointer) positionLevel(event);
});
levelControl.addEventListener("pointerup", (event) => finishLevelDrag(event, true));
levelControl.addEventListener("pointercancel", (event) => finishLevelDrag(event, false));
levelControl.addEventListener("lostpointercapture", (event) => finishLevelDrag(event, false));
window.addEventListener("resize", placeDifficulty);
window.addEventListener("scroll", placeDifficulty, { passive: true });
menu.addEventListener("beforetoggle", (event) => {
  if (event.newState === "closed") {
    menuButton?.setAttribute("aria-expanded", "false");
    menuButton = null;
    menuTarget = null;
  }
});
menu.addEventListener("click", (event) => {
  const operation = event.target.closest("button")?.dataset.operation;
  const game = state?.games.find(g => g.id === menuTarget);
  if (!operation || !game) return;
  menu.hidePopover();
  if (operation === "rename") editGame(game);
  else if (operation === "restart") restart(game.id);
  else if (operation === "archive") void act("archive", { id: game.id }, () => {
    if (selected === game.id) select(null);
  });
  else if (operation === "restore") void act("restore", { id: game.id }, () => select(game.id));
});
$("quit").addEventListener("click", () => ask("退出？", "退出", () => {
  void act("quit", {}, () => {
    closed = true;
    setRail(false);
    showNotice("五子棋已退出，可以手动关闭此标签页。", true);
    window.close();
  });
}, true));

refresh();
