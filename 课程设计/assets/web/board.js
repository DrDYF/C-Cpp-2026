const NS = "http://www.w3.org/2000/svg";
const SIZE = 15;
const axis = "ABCDEFGHIJKLMNO";

function svgNode(tag, attributes = {}) {
  const element = document.createElementNS(NS, tag);
  for (const [key, value] of Object.entries(attributes)) element.setAttribute(key, value);
  return element;
}

export function initBoard(play, playSound) {
  const board = document.querySelector("#board");
  const points = document.querySelector("#board-points");
  const grid = document.querySelector("#board-grid");
  const coordinates = document.querySelector("#coordinates");
  const effects = svgNode("svg", { viewBox: "0 0 140 140", class: "board-effects", "aria-hidden": "true" });
  const winLines = svgNode("g", { class: "win-lines" });
  const flashes = svgNode("g");
  effects.append(winLines, flashes);
  points.after(effects);
  const reducedMotion = matchMedia("(prefers-reduced-motion: reduce)");
  const cells = [];
  let tab = 7 * SIZE + 7;
  let last = -1;
  let candidate = -1;
  let renderedPosition = "";
  let previous = null;
  const fragments = document.createDocumentFragment();
  const pointAt = (x, y) => x + y * SIZE;
  const label = (x, y) => `${axis[x]}${y + 1}`;
  const inside = (x, y) => x >= 0 && x < SIZE && y >= 0 && y < SIZE;

  let rules = "";
  for (let i = 0; i < SIZE; ++i) {
    const line = i * 10;
    rules += `M0 ${line}h140M${line} 0v140`;
    for (const [edge, value] of [["top", axis[i]], ["left", `${i + 1}`]]) {
      const mark = document.createElement("span");
      mark.className = `coordinate ${edge}`;
      mark.style.setProperty("--offset", `${7.5 + i * 85 / 14}%`);
      mark.textContent = value;
      coordinates.append(mark);
    }
  }
  grid.append(svgNode("path", { d: rules, class: "grid-lines" }));
  for (const [x, y] of [[3, 3], [11, 3], [7, 7], [3, 11], [11, 11]]) {
    grid.append(svgNode("circle", { cx: x * 10, cy: y * 10, r: 1.05, class: "grid-star" }));
  }

  for (let y = 0; y < SIZE; ++y) {
    for (let x = 0; x < SIZE; ++x) {
      const button = document.createElement("button");
      button.type = "button";
      button.className = "intersection";
      button.dataset.point = label(x, y);
      button.setAttribute("aria-label", label(x, y));
      button.tabIndex = pointAt(x, y) === tab ? 0 : -1;
      button.addEventListener("click", () => play(x, y));
      button.addEventListener("focus", () => {
        cells[tab].tabIndex = -1;
        tab = pointAt(x, y);
        button.tabIndex = 0;
      });
      button.addEventListener("keydown", (event) => {
        const direction = { ArrowLeft: [-1, 0], ArrowRight: [1, 0], ArrowUp: [0, -1], ArrowDown: [0, 1] }[event.key];
        if (!direction) return;
        event.preventDefault();
        const nextX = Math.max(0, Math.min(SIZE - 1, x + direction[0]));
        const nextY = Math.max(0, Math.min(SIZE - 1, y + direction[1]));
        cells[pointAt(nextX, nextY)].focus({ preventScroll: true });
      });
      cells.push(button);
      fragments.append(button);
    }
  }
  points.append(fragments);

  function flash({ x, y, color }, delay) {
    const effect = svgNode("g", { transform: `translate(${x * 10} ${y * 10})` });
    const burst = svgNode("g", { class: "stone-flash", "data-color": color });
    burst.style.animationDelay = `${delay}ms`;
    burst.append(svgNode("circle", { r: 4.8, class: "stone-ring" }),
      svgNode("path", { d: "M-8 -1h2m-1-1v2M5-5h3m-1.5-1.5v3M5 5h2m-1-1v2M-4 7h1.5m-.75-.75v1.5" }));
    effect.append(burst);
    flashes.append(effect);
    setTimeout(() => effect.remove(), delay + 650);
  }

  return (game, blocked, connected) => {
    const allowed = !blocked && game?.phase === "player";
    board.dataset.enabled = String(allowed);
    board.dataset.human = game?.human ?? "black";
    const revision = game ? `${game.id}:${game.revision}` : "";
    if (revision !== renderedPosition) {
      renderedPosition = revision;
      const moves = game?.moves ?? [];
      const added = moves.length - (previous?.moves.length ?? 0);
      // 只播当前对局新增的棋子，切局、重开、悔棋和恢复连接时不重播历史。
      const fresh = connected && !document.hidden && game && game.id === previous?.id &&
        added > 0 && added <= 2 && game.revision - previous.revision === added &&
        previous.moves.every((move, i) => move.x === moves[i].x && move.y === moves[i].y && move.color === moves[i].color);
      winLines.replaceChildren();
      if (!fresh) flashes.replaceChildren();
      if (last >= 0) cells[last].classList.remove("last-move");
      last = -1;
      for (const cell of cells) {
        if (!cell.dataset.stone) continue;
        delete cell.dataset.stone;
        cell.classList.remove("winning");
        cell.setAttribute("aria-label", cell.dataset.point);
      }
      for (const move of moves) {
        last = pointAt(move.x, move.y);
        const cell = cells[last];
        cell.dataset.stone = move.color;
        cell.setAttribute("aria-label", `${cell.dataset.point} ${move.color === "black" ? "黑子" : "白子"}`);
      }
      if (last >= 0) cells[last].classList.add("last-move");
      if (last >= 0 && ["won", "lost"].includes(game.phase)) {
        winLines.dataset.result = game.phase;
        const { x, y, color } = moves.at(-1);
        for (const [dx, dy] of [[1, 0], [0, 1], [1, 1], [1, -1]]) {
          const line = [last];
          const ends = [];
          for (const sign of [-1, 1]) {
            let xx = x + sign * dx, yy = y + sign * dy;
            while (inside(xx, yy) && cells[pointAt(xx, yy)].dataset.stone === color) {
              line.push(pointAt(xx, yy));
              xx += sign * dx;
              yy += sign * dy;
            }
            ends.push([(xx - sign * dx) * 10, (yy - sign * dy) * 10]);
          }
          if (line.length >= 5) {
            for (const index of line) cells[index].classList.add("winning");
            const [[x1, y1], [x2, y2]] = ends;
            winLines.append(svgNode("line", { x1, y1, x2, y2, pathLength: 100,
              class: fresh ? "win-trace reveal" : "win-trace" }));
          }
        }
      }
      if (fresh) {
        const latest = moves.slice(-added);
        if (!reducedMotion.matches) latest.forEach((move, i) => flash(move, i * 90));
        playSound(latest, game.phase);
      }
    }
    previous = connected ? game : null;
    let nextCandidate = -1;
    if (game?.phase === "thinking" && game.candidate) {
      const [x, y] = game.candidate;
      const index = pointAt(x, y);
      if (cells[index] && !cells[index].dataset.stone) {
        nextCandidate = index;
      }
    }
    if (candidate !== nextCandidate) {
      if (candidate >= 0) cells[candidate].classList.remove("root-candidate");
      candidate = nextCandidate;
      if (candidate >= 0) cells[candidate].classList.add("root-candidate");
    }
    points.setAttribute("aria-disabled", String(!allowed));
  };
}

export function renderWinChart(game) {
  const ai = game?.aiWinEstimate;
  const hasEstimate = Number.isFinite(ai);
  document.getElementById("win-chart-title").textContent = game?.finished
    ? (ai === 50 ? "和棋" : "对局结果") : "估算胜率";
  document.getElementById("win-ai").textContent = hasEstimate ? `${ai}%` : "--";
  document.getElementById("win-player").textContent = hasEstimate ? `${100 - ai}%` : "--";
  document.getElementById("win-pie").classList.toggle("has-estimate", hasEstimate);
  document.getElementById("win-pie-ai").setAttribute("stroke-dasharray", hasEstimate ? `${ai} 100` : "0 100");
}
