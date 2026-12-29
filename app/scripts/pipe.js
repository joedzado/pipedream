(function () {
  "use strict";

  const S = 64;
  const COLS = 10;
  const ROWS = 7;
  const P_W = 18;
  const F_W = 10;
  const H_W = 3;
  const TIERS = [
    [1, 0, ""],
    [5, 5, "plam"],
    [9, 10, "zami"],
    [13, 15, "poom"],
    [17, 20, "dink"],
    [21, 25, "spoo"],
    [25, 30, "bork"],
    [29, 35, "tarr"],
    [33, 40, "fooz"],
  ];

  const bcv = document.getElementById("bcv");
  const qcv = document.getElementById("qcv");
  if (!bcv || !qcv) return;
  const bctx = bcv.getContext("2d", { alpha: false });
  const qctx = qcv.getContext("2d", { alpha: false });

  const elLvl = document.getElementById("s-lvl");
  const elScore = document.getElementById("s-score");
  const elDist = document.getElementById("s-dist");
  const elStat = document.getElementById("s-stat");
  const elPass = document.getElementById("s-pass");
  const elPause = document.getElementById("mi-pause");
  const elFast = document.getElementById("btn-fast");
  const elModal = document.getElementById("modal");
  const csrf = (document.querySelector('meta[name="csrf"]') || {}).content || "";
  const staticMode = location.hostname.endsWith("github.io") || location.protocol === "file:";
  const wasmUrl = new URL("./pipedream.wasm", location.href).href;

  // Offscreen 23-tile dry sprite atlas (1472 x 64), built once at startup.
  const atlas = document.createElement("canvas");
  atlas.width = 23 * S;
  atlas.height = S;
  const actx = atlas.getContext("2d", { alpha: false });

  function drawBevel(ctx, x, y, w, h, sunk) {
    ctx.fillStyle = sunk ? "#bcbcbc" : "#c6c6c6";
    ctx.fillRect(x, y, w, h);
    if (sunk) {
      ctx.strokeStyle = "#9c9c9c";
      ctx.lineWidth = 1;
      ctx.strokeRect(x + 0.5, y + 0.5, w - 1, h - 1);
    } else {
      ctx.fillStyle = "#ffffff";
      ctx.fillRect(x, y, w, 2);
      ctx.fillRect(x, y, 2, h);
      ctx.fillStyle = "#7b7b7b";
      ctx.fillRect(x, y + h - 2, w, 2);
      ctx.fillRect(x + w - 2, y, 2, h);
    }
  }

  function strokePipe(ctx, fn, color, width) {
    ctx.beginPath();
    fn(ctx);
    ctx.strokeStyle = color;
    ctx.lineWidth = width;
    ctx.lineCap = "butt";
    ctx.lineJoin = "round";
    ctx.stroke();
  }

  function drawPipeSeg(ctx, fn) {
    strokePipe(ctx, fn, "#151515", P_W);
    strokePipe(ctx, fn, "#2f2f2f", 10);
  }

  function drawFlange(ctx, dir) {
    ctx.fillStyle = "#3a3a3a";
    ctx.strokeStyle = "#111111";
    ctx.lineWidth = 1;
    let fx = 0, fy = 0, fw = 0, fh = 0;
    if (dir === 1) { fx = 19; fy = 1; fw = 26; fh = 6; }
    else if (dir === 2) { fx = 57; fy = 19; fw = 6; fh = 26; }
    else if (dir === 3) { fx = 19; fy = 57; fw = 26; fh = 6; }
    else if (dir === 4) { fx = 1; fy = 19; fw = 6; fh = 26; }
    ctx.fillRect(fx, fy, fw, fh);
    ctx.strokeRect(fx + 0.5, fy + 0.5, fw - 1, fh - 1);
  }

  function drawArrow(ctx, dir) {
    ctx.fillStyle = "#ffd644";
    ctx.strokeStyle = "#111111";
    ctx.lineWidth = 1;
    ctx.beginPath();
    if (dir === 1) { ctx.moveTo(32, 18); ctx.lineTo(25, 30); ctx.lineTo(39, 30); }
    else if (dir === 2) { ctx.moveTo(46, 32); ctx.lineTo(34, 25); ctx.lineTo(34, 39); }
    else if (dir === 3) { ctx.moveTo(32, 46); ctx.lineTo(25, 34); ctx.lineTo(39, 34); }
    else { ctx.moveTo(18, 32); ctx.lineTo(30, 25); ctx.lineTo(30, 39); }
    ctx.closePath();
    ctx.fill();
    ctx.stroke();
  }

  function drawNozzle(ctx, dir, label) {
    const fn = (c) => {
      if (dir === 1) { c.moveTo(32, 32); c.lineTo(32, 0); }
      else if (dir === 2) { c.moveTo(32, 32); c.lineTo(64, 32); }
      else if (dir === 3) { c.moveTo(32, 32); c.lineTo(32, 64); }
      else { c.moveTo(32, 32); c.lineTo(0, 32); }
    };
    drawPipeSeg(ctx, fn);
    drawFlange(ctx, dir);
    ctx.fillStyle = "#484848";
    ctx.strokeStyle = "#151515";
    ctx.lineWidth = 2;
    ctx.fillRect(18, 18, 28, 28);
    ctx.strokeRect(18, 18, 28, 28);
    ctx.fillStyle = "#ffffff";
    ctx.font = "bold 17px system-ui, sans-serif";
    ctx.textAlign = "center";
    ctx.textBaseline = "middle";
    ctx.fillText(label, 32, 33);
  }

  function buildAtlas() {
    for (let k = 0; k < 23; k++) {
      actx.save();
      actx.translate(k * S, 0);
      drawBevel(actx, 0, 0, S, S, k !== 0 && k !== 22);
      if (k === 1 || k === 8 || k === 10) {
        drawPipeSeg(actx, (c) => { c.moveTo(32, 0); c.lineTo(32, 64); });
        drawFlange(actx, 1); drawFlange(actx, 3);
        if (k === 8) drawArrow(actx, 1);
        if (k === 10) drawArrow(actx, 3);
      } else if (k === 2 || k === 9 || k === 11) {
        drawPipeSeg(actx, (c) => { c.moveTo(0, 32); c.lineTo(64, 32); });
        drawFlange(actx, 2); drawFlange(actx, 4);
        if (k === 9) drawArrow(actx, 2);
        if (k === 11) drawArrow(actx, 4);
      } else if (k === 3) {
        drawPipeSeg(actx, (c) => { c.moveTo(0, 32); c.lineTo(64, 32); });
        drawFlange(actx, 2); drawFlange(actx, 4);
        actx.fillStyle = "#111111";
        actx.fillRect(21, 18, 22, 28);
        drawPipeSeg(actx, (c) => { c.moveTo(32, 0); c.lineTo(32, 64); });
        drawFlange(actx, 1); drawFlange(actx, 3);
      } else if (k === 4) {
        drawPipeSeg(actx, (c) => { c.moveTo(32, 0); c.arcTo(32, 32, 0, 32, 20); c.lineTo(0, 32); });
        drawFlange(actx, 1); drawFlange(actx, 4);
      } else if (k === 5) {
        drawPipeSeg(actx, (c) => { c.moveTo(32, 0); c.arcTo(32, 32, 64, 32, 20); c.lineTo(64, 32); });
        drawFlange(actx, 1); drawFlange(actx, 2);
      } else if (k === 6) {
        drawPipeSeg(actx, (c) => { c.moveTo(64, 32); c.arcTo(32, 32, 32, 64, 20); c.lineTo(32, 64); });
        drawFlange(actx, 2); drawFlange(actx, 3);
      } else if (k === 7) {
        drawPipeSeg(actx, (c) => { c.moveTo(0, 32); c.arcTo(32, 32, 32, 64, 20); c.lineTo(32, 64); });
        drawFlange(actx, 3); drawFlange(actx, 4);
      } else if (k >= 12 && k <= 15) {
        drawNozzle(actx, k - 11, "S");
      } else if (k >= 16 && k <= 19) {
        drawNozzle(actx, k - 15, "E");
      } else if (k === 20) {
        drawPipeSeg(actx, (c) => { c.moveTo(32, 0); c.lineTo(32, 64); });
        drawFlange(actx, 1); drawFlange(actx, 3);
        actx.fillStyle = "#484848"; actx.strokeStyle = "#151515"; actx.lineWidth = 2;
        actx.fillRect(14, 14, 36, 36); actx.strokeRect(14, 14, 36, 36);
        actx.fillStyle = "#202020"; actx.fillRect(19, 19, 26, 26);
      } else if (k === 21) {
        drawPipeSeg(actx, (c) => { c.moveTo(0, 32); c.lineTo(64, 32); });
        drawFlange(actx, 2); drawFlange(actx, 4);
        actx.fillStyle = "#484848"; actx.strokeStyle = "#151515"; actx.lineWidth = 2;
        actx.fillRect(14, 14, 36, 36); actx.strokeRect(14, 14, 36, 36);
        actx.fillStyle = "#202020"; actx.fillRect(19, 19, 26, 26);
      } else if (k === 22) {
        actx.fillStyle = "#6f6f6f"; actx.fillRect(2, 2, 60, 60);
        actx.fillStyle = "#989898"; actx.fillRect(2, 2, 60, 3); actx.fillRect(2, 2, 3, 60);
        actx.fillStyle = "#3c3c3c"; actx.fillRect(2, 59, 60, 3); actx.fillRect(59, 2, 3, 60);
        actx.fillStyle = "#2a2a2a";
        actx.fillRect(9, 9, 5, 5); actx.fillRect(50, 9, 5, 5);
        actx.fillRect(9, 50, 5, 5); actx.fillRect(50, 50, 5, 5);
      }
      actx.restore();
    }
  }
  buildAtlas();

  function drawFloozStroke(ctx, fn, len, frac) {
    if (frac <= 0) return;
    const d = len * (frac > 1 ? 1 : frac);
    ctx.setLineDash([d, len + 8]);
    strokePipe(ctx, fn, "#00e600", F_W);
    strokePipe(ctx, fn, "#8cff8c", H_W);
    ctx.setLineDash([]);
  }

  function drawElbowFlooz(ctx, k, entrySlot, frac) {
    // entrySlot: 1=N, 2=E, 3=S, 4=W
    const fn = (c) => {
      if (k === 4) {
        if (entrySlot === 1) { c.moveTo(32, 0); c.arcTo(32, 32, 0, 32, 20); c.lineTo(0, 32); }
        else { c.moveTo(0, 32); c.arcTo(32, 32, 32, 0, 20); c.lineTo(32, 0); }
      } else if (k === 5) {
        if (entrySlot === 1) { c.moveTo(32, 0); c.arcTo(32, 32, 64, 32, 20); c.lineTo(64, 32); }
        else { c.moveTo(64, 32); c.arcTo(32, 32, 32, 0, 20); c.lineTo(32, 0); }
      } else if (k === 6) {
        if (entrySlot === 2) { c.moveTo(64, 32); c.arcTo(32, 32, 32, 64, 20); c.lineTo(32, 64); }
        else { c.moveTo(32, 64); c.arcTo(32, 32, 64, 32, 20); c.lineTo(64, 32); }
      } else {
        if (entrySlot === 4) { c.moveTo(0, 32); c.arcTo(32, 32, 32, 64, 20); c.lineTo(32, 64); }
        else { c.moveTo(32, 64); c.arcTo(32, 32, 0, 32, 20); c.lineTo(0, 32); }
      }
    };
    drawFloozStroke(ctx, fn, 56, frac);
  }

  let W = null;
  let cells = null;
  let dirty = null;
  let meta = null;
  let queue = null;
  let pwBuf = null;

  let modalKind = "";
  let modalTargetLvl = 5;
  let modalErr = "";
  let scoresCache = null;
  let scoreSubmitted = false;
  let lastPhase = -1;
  let lastLvlStr = "";
  let lastScoreStr = "";
  let lastDistStr = "";
  let lastStatStr = "";
  let lastStatCls = "";
  let lastHigh = 1;
  let rafId = 0;
  let t0 = performance.now();

  function nowMs() {
    return (performance.now() - t0) | 0;
  }

  function drawCell(idx) {
    const col = idx % COLS;
    const row = (idx / COLS) | 0;
    const x = col * S;
    const y = row * S;
    const w = cells[idx];
    const k = w & 31;
    const bonus = (w >>> 6) & 1;
    const steps = (w >>> 8) & 63;
    const hSteps = (w >>> 14) & 31;
    const vSteps = (w >>> 19) & 31;
    const entrySlot = (w >>> 24) & 7;
    const hWest = (w >>> 30) & 1;
    const vSouth = (w >>> 31) & 1;

    bctx.drawImage(atlas, k * S, 0, S, S, x, y, S, S);

    // Bombed / spill tint
    if (idx === meta[12]) {
      bctx.fillStyle = "rgba(216,130,80,0.45)";
      bctx.fillRect(x + 2, y + 2, S - 4, S - 4);
    } else if (idx === meta[13]) {
      bctx.fillStyle = "rgba(0,230,0,0.38)";
      bctx.fillRect(x + 2, y + 2, S - 4, S - 4);
    }

    // Flooz liquid
    if (steps | hSteps | vSteps) {
      bctx.save();
      bctx.translate(x, y);
      if (k === 1 || k === 8 || k === 10) {
        const fromS = entrySlot === 3;
        drawFloozStroke(bctx, (c) => { c.moveTo(32, fromS ? 64 : 0); c.lineTo(32, fromS ? 0 : 64); }, 64, steps / 16);
      } else if (k === 2 || k === 9 || k === 11) {
        const fromE = entrySlot === 2;
        drawFloozStroke(bctx, (c) => { c.moveTo(fromE ? 64 : 0, 32); c.lineTo(fromE ? 0 : 64, 32); }, 64, steps / 16);
      } else if (k === 3) {
        if (hSteps > 0) {
          drawFloozStroke(bctx, (c) => { c.moveTo(hWest ? 0 : 64, 32); c.lineTo(hWest ? 64 : 0, 32); }, 64, hSteps / 16);
        }
        if (vSteps > 0) {
          // Re-draw vertical bridge cap over horizontal flooz
          bctx.fillStyle = "#151515";
          bctx.fillRect(23, 20, 18, 24);
          drawFloozStroke(bctx, (c) => { c.moveTo(32, vSouth ? 64 : 0); c.lineTo(32, vSouth ? 0 : 64); }, 64, vSteps / 16);
        }
      } else if (k >= 4 && k <= 7) {
        drawElbowFlooz(bctx, k, entrySlot, steps / 16);
      } else if (k >= 12 && k <= 15) {
        const d = k - 11;
        drawFloozStroke(bctx, (c) => {
          c.moveTo(32, 32);
          if (d === 1) c.lineTo(32, 0);
          else if (d === 2) c.lineTo(64, 32);
          else if (d === 3) c.lineTo(32, 64);
          else c.lineTo(0, 32);
        }, 32, steps / 8);
        // Keep 'S' box crisp on top
        bctx.fillStyle = "#484848"; bctx.fillRect(20, 20, 24, 24);
        bctx.fillStyle = "#ffffff"; bctx.font = "bold 17px system-ui, sans-serif";
        bctx.textAlign = "center"; bctx.textBaseline = "middle";
        bctx.fillText("S", 32, 33);
      } else if (k >= 16 && k <= 19) {
        const d = k - 15;
        drawFloozStroke(bctx, (c) => {
          if (d === 1) c.moveTo(32, 0);
          else if (d === 2) c.moveTo(64, 32);
          else if (d === 3) c.moveTo(32, 64);
          else c.moveTo(0, 32);
          c.lineTo(32, 32);
        }, 32, steps / 8);
        bctx.fillStyle = "#484848"; bctx.fillRect(20, 20, 24, 24);
        bctx.fillStyle = "#00e600"; bctx.font = "bold 17px system-ui, sans-serif";
        bctx.textAlign = "center"; bctx.textBaseline = "middle";
        bctx.fillText("E", 32, 33);
      } else if (k === 20 || k === 21) {
        const f = steps / 48;
        if (k === 20) {
          const fromS = entrySlot === 3;
          drawFloozStroke(bctx, (c) => { c.moveTo(32, fromS ? 64 : 0); c.lineTo(32, fromS ? 0 : 64); }, 64, Math.min(1, f * 3));
        } else {
          const fromE = entrySlot === 2;
          drawFloozStroke(bctx, (c) => { c.moveTo(fromE ? 64 : 0, 32); c.lineTo(fromE ? 0 : 64, 32); }, 64, Math.min(1, f * 3));
        }
        const fillH = Math.round(26 * f);
        bctx.fillStyle = "#202020";
        bctx.fillRect(19, 19, 26, 26);
        bctx.fillStyle = "#00e600";
        bctx.fillRect(19, 45 - fillH, 26, fillH);
        bctx.fillStyle = "#8cff8c";
        bctx.fillRect(23, 45 - fillH, 4, fillH);
      }
      bctx.restore();
    }

    // Bonus 'B' badge
    if (bonus) {
      bctx.fillStyle = "#ffd644";
      bctx.fillRect(x + 44, y + 4, 16, 16);
      bctx.strokeStyle = "#111111";
      bctx.lineWidth = 1;
      bctx.strokeRect(x + 44.5, y + 4.5, 15, 15);
      bctx.fillStyle = "#111111";
      bctx.font = "bold 11px system-ui, sans-serif";
      bctx.textAlign = "center";
      bctx.textBaseline = "middle";
      bctx.fillText("B", x + 52, y + 12.5);
    }

    // Wrap-around green border indicators
    const hRows = meta[9];
    const vCols = meta[10];
    bctx.fillStyle = "#00e600";
    if (col === 0 && ((hRows >>> row) & 1)) bctx.fillRect(x, y, 4, S);
    if (col === COLS - 1 && ((hRows >>> row) & 1)) bctx.fillRect(x + S - 4, y, 4, S);
    if (row === 0 && ((vCols >>> col) & 1)) bctx.fillRect(x, y, S, 4);
    if (row === ROWS - 1 && ((vCols >>> col) & 1)) bctx.fillRect(x, y + S - 4, S, 4);
  }

  function drawQueue() {
    qctx.fillStyle = "#b5b5b5";
    qctx.fillRect(0, 0, 54, 270);
    if (meta[7]) {
      qctx.fillStyle = "#c6c6c6";
      qctx.fillRect(1, 1, 52, 268);
      qctx.fillStyle = "#000080";
      qctx.font = "bold 11px system-ui, sans-serif";
      qctx.textAlign = "center";
      qctx.textBaseline = "middle";
      qctx.fillText("SLIDE", 27, 118);
      qctx.fillText("BONUS", 27, 136);
      qctx.fillText("STAGE", 27, 154);
      return;
    }
    for (let i = 0; i < 5; i++) {
      const y = i * 54;
      qctx.drawImage(atlas, queue[i] * S, 0, S, S, 1, y + 1, 52, 52);
      if (i === 4) {
        qctx.strokeStyle = "#000080";
        qctx.lineWidth = 2;
        qctx.strokeRect(2, y + 2, 50, 50);
      }
    }
  }

  function updateHud() {
    const score = meta[0];
    const dlvl = meta[1];
    const dist = meta[3];
    const phase = meta[4];
    const cd = meta[5];
    const fast = meta[6];
    const isBonus = meta[7];
    const high = meta[14];

    const lvlStr = isBonus ? "Bonus " + dlvl : "Level: " + dlvl;
    if (lvlStr !== lastLvlStr) { elLvl.textContent = lvlStr; lastLvlStr = lvlStr; }

    const scoreStr = "Score: " + score;
    if (scoreStr !== lastScoreStr) { elScore.textContent = scoreStr; lastScoreStr = scoreStr; }

    const distStr = "Dist: " + dist;
    if (distStr !== lastDistStr) { elDist.textContent = distStr; lastDistStr = distStr; }

    let statStr = "";
    let statCls = "statbox";
    if (phase === 0) statStr = "Flooz in " + cd + "s";
    else if (phase === 1) {
      if (fast) { statStr = "FAST >>"; statCls = "statbox statfast"; }
      else if (dist === 0) { statStr = "Target met!"; statCls = "statbox statok"; }
      else statStr = "Flowing";
    } else if (phase === 2) statStr = "Paused";
    else if (phase === 3) { statStr = "Round Won!"; statCls = "statbox statok"; }
    else statStr = "Game Over";

    if (statStr !== lastStatStr) { elStat.textContent = statStr; lastStatStr = statStr; }
    if (statCls !== lastStatCls) { elStat.className = statCls; lastStatCls = statCls; }

    if (elFast) elFast.classList.toggle("btnpressed", !!fast);
    if (elPause) elPause.firstChild.textContent = phase === 2 ? "Resume" : "Pause";

    if (high !== lastHigh) {
      lastHigh = high;
      document.querySelectorAll("[data-skill-k]").forEach((el) => {
        const lv = parseInt(el.dataset.skillK, 10);
        el.textContent = lv <= high ? "\u2713" : "pw";
      });
    }

    let curPw = "";
    for (let i = TIERS.length - 1; i >= 1; i--) {
      if (high >= TIERS[i][0]) { curPw = TIERS[i][2]; break; }
    }
    if (curPw) {
      elPass.hidden = false;
      elPass.textContent = "PW: " + curPw;
    } else {
      elPass.hidden = true;
    }

    if (phase !== lastPhase) {
      if (phase === 4) {
        scoreSubmitted = false;
        fetchScores(renderModal);
      }
      lastPhase = phase;
      renderModal();
    }
  }

  function esc(s) {
    return String(s).replace(/[&<>"']/g, (c) => ({ "&": "&amp;", "<": "&lt;", ">": "&gt;", '"': "&quot;", "'": "&#39;" }[c]));
  }

  function loadLocalScores() {
    try { return JSON.parse(localStorage.getItem("pd_scores_v1") || "[]"); } catch (_) { return []; }
  }

  function saveLocalScore(name, score, level) {
    const rows = loadLocalScores();
    rows.push({ name, score, level });
    rows.sort((a, b) => b.score - a.score || b.level - a.level);
    const top = rows.slice(0, 10).map((r, i) => ({ rank: i + 1, name: r.name, level: r.level, score: r.score }));
    try { localStorage.setItem("pd_scores_v1", JSON.stringify(top)); } catch (_) {}
    return top;
  }

  function fetchScores(cb) {
    if (staticMode) {
      scoresCache = loadLocalScores();
      if (cb) cb();
      return;
    }
    fetch("/scores", { cache: "no-store" })
      .then((r) => r.json())
      .then((rows) => { scoresCache = rows; if (cb) cb(); })
      .catch(() => { scoresCache = loadLocalScores(); if (cb) cb(); });
  }

  function scoresTableHtml() {
    if (!scoresCache) return '<p class="note">Loading scores...</p>';
    if (!scoresCache.length) return '<p class="note">No scores yet.</p>';
    let h = '<table class="scoretable"><thead><tr><th>#</th><th>Player</th><th>Lvl</th><th class="scorenum">Score</th></tr></thead><tbody>';
    for (const r of scoresCache) {
      h += `<tr><td>${r.rank}</td><td>${esc(r.name)}</td><td>${r.level}</td><td class="scorenum">${r.score}</td></tr>`;
    }
    return h + "</tbody></table>";
  }

  function renderModal() {
    const phase = meta ? meta[4] : 0;
    let html = "";

    if (modalKind === "password") {
      html = `<div class="overlay" data-modal="1"><div class="dialog"><div class="dlghead"><span>Enter Skill Password</span></div><div class="dlgbody">
        <p class="note">Enter password to jump to Level ${modalTargetLvl}:</p>
        ${modalErr ? `<p class="errnote">${esc(modalErr)}</p>` : ""}
        <form id="f-pw" class="formrow"><input class="txtin" name="pw" autocomplete="off" maxlength="16" placeholder="password" autofocus><button class="winbtn" type="submit">OK</button></form>
        <div class="dlgactions"><button class="winbtn" type="button" data-op="panel" data-val="close">Cancel</button></div>
      </div></div></div>`;
    } else if (modalKind === "scores") {
      html = `<div class="overlay" data-modal="1"><div class="dialog"><div class="dlghead"><span>Pipe Dream High Scores</span></div><div class="dlgbody">
        ${scoresTableHtml()}
        <div class="dlgactions"><button class="winbtn" type="button" data-op="panel" data-val="close">Close</button></div>
      </div></div></div>`;
    } else if (modalKind === "help") {
      html = `<div class="overlay" data-modal="1"><div class="dialog"><div class="dlghead"><span>How to Play</span></div><div class="dlgbody">
        <ul class="helplist">
          <li>Click any empty tile to place the bottom-most pipe in the dispenser.</li>
          <li>Click an existing un-flooded pipe to replace it (-50 pts, brief bomb delay).</li>
          <li>Guide the green flooz through at least <strong>Dist</strong> pipe segments before it spills.</li>
          <li>Cross pipes score +500 when flowed through twice; reservoirs slow the flooz down.</li>
          <li>Every 4 levels is a 15-puzzle sliding bonus stage!</li>
        </ul>
        <div class="dlgactions"><button class="winbtn" type="button" data-op="panel" data-val="close">OK</button></div>
      </div></div></div>`;
    } else if (modalKind === "commands") {
      html = `<div class="overlay" data-modal="1"><div class="dialog"><div class="dlghead"><span>Commands &amp; Shortcuts</span></div><div class="dlgbody">
        <ul class="helplist">
          <li><strong>Click</strong> — Place pipe (or slide tile in bonus stages)</li>
          <li><strong>F2</strong> — New Game</li>
          <li><strong>F3 / P</strong> — Pause / Resume</li>
          <li><strong>F / &raquo;</strong> — Fast-Forward Flooz</li>
          <li><strong>F1</strong> — How to Play</li>
          <li><strong>Esc</strong> — Close dialog</li>
        </ul>
        <div class="dlgactions"><button class="winbtn" type="button" data-op="panel" data-val="close">OK</button></div>
      </div></div></div>`;
    } else if (modalKind === "about") {
      html = `<div class="overlay" data-modal="1"><div class="dialog"><div class="dlghead"><span>About Pipe Dream</span></div><div class="dlgbody">
        <p class="note"><strong>Pipe Dream</strong> — C++23 WASM + Canvas2D re-implementation of the 1990 Windows Entertainment Pack classic.</p>
        <p class="note">All 36 main levels, 9 sliding bonus stages, 8 tier passwords, wrap borders, reservoirs, and one-way pipes running locally at 0 RTT.</p>
        <div class="dlgactions"><button class="winbtn" type="button" data-op="panel" data-val="close">OK</button></div>
      </div></div></div>`;
    } else if (phase === 2) {
      html = `<div class="overlay pauseveil" data-modal="1"><div class="dialog"><div class="dlghead"><span>Paused</span></div><div class="dlgbody">
        <p class="note">Game paused. Board hidden to keep it fair.</p>
        <div class="dlgactions"><button class="winbtn" type="button" data-op="pause">Resume (F3)</button></div>
      </div></div></div>`;
    } else if (phase === 3) {
      const flow = meta[17], bon = meta[18], pen = meta[19], flags = meta[20], uIdx = meta[21];
      const tot = flow + bon - pen;
      const pw = uIdx > 0 && uIdx < TIERS.length ? TIERS[uIdx][2] : "";
      html = `<div class="overlay" data-modal="1"><div class="dialog"><div class="dlghead"><span>Round Complete!</span></div><div class="dlgbody">
        <div class="resgrid">
          <span>Flooz Flow</span><span>+${flow}</span>
          <span>Bonuses</span><span>+${bon}</span>
          <span>Unused Pipes</span><span>-${pen}</span>
          <span class="restotal">Round Total</span><span class="restotal">${tot >= 0 ? "+" + tot : tot}</span>
        </div>
        ${(flags & 1) ? '<p class="note"><strong>5-Cross Jackpot!</strong> +4,000</p>' : ""}
        ${(flags & 2) ? '<p class="note"><strong>Full Board Jackpot!</strong> +10,000</p>' : ""}
        ${pw ? `<div class="passbox">Password Unlocked: ${esc(pw)}</div>` : ""}
        <div class="dlgactions"><button class="winbtn" type="button" data-op="next">Next Level &raquo;</button></div>
      </div></div></div>`;
    } else if (phase === 4) {
      const score = meta[0];
      const canSubmit = !scoreSubmitted && score > 0;
      html = `<div class="overlay" data-modal="1"><div class="dialog"><div class="dlghead"><span>Game Over</span></div><div class="dlgbody">
        <p class="note">Flooz spilled on Level ${meta[1]}! Final Score: <strong>${score}</strong></p>
        ${canSubmit ? `<form id="f-score" class="formrow"><input class="txtin" name="name" maxlength="16" placeholder="Your name" required autofocus><button class="winbtn" type="submit">Save Score</button></form>` : ""}
        ${scoresTableHtml()}
        <div class="dlgactions"><button class="winbtn" type="button" data-op="new" data-val="0">New Game (F2)</button></div>
      </div></div></div>`;
    }

    elModal.innerHTML = html;
    const fpw = document.getElementById("f-pw");
    if (fpw) {
      fpw.addEventListener("submit", (ev) => {
        ev.preventDefault();
        const s = (fpw.pw.value || "").trim().toLowerCase().slice(0, 16);
        for (let i = 0; i < s.length; i++) pwBuf[i] = s.charCodeAt(i);
        if (W.pd_password(s.length, nowMs())) {
          modalKind = "";
          modalErr = "";
          render();
          ensureLoop();
        } else {
          modalErr = "Bogus password.";
          renderModal();
        }
      });
    }
    const fsc = document.getElementById("f-score");
    if (fsc) {
      fsc.addEventListener("submit", (ev) => {
        ev.preventDefault();
        const name = (fsc.name.value || "").trim().slice(0, 16);
        if (!name || scoreSubmitted) return;
        scoreSubmitted = true;
        if (staticMode) {
          scoresCache = saveLocalScore(name, meta[0], meta[1]);
          renderModal();
          return;
        }
        const body = new URLSearchParams({ name, score: String(meta[0]), level: String(meta[1]) });
        fetch("/scores", {
          method: "POST",
          headers: { "Content-Type": "application/x-www-form-urlencoded", "x-csrf-token": csrf },
          body: body.toString(),
        })
          .then((r) => r.json())
          .then((rows) => { scoresCache = rows; renderModal(); })
          .catch(() => renderModal());
      });
    }
  }

  function render() {
    for (let w = 0; w < 3; w++) {
      let m = dirty[w];
      if (!m) continue;
      const base = w << 5;
      while (m) {
        const b = 31 - Math.clz32(m);
        m &= ~(1 << b);
        drawCell(base + b);
      }
    }
    if (meta[22]) drawQueue();
    if (meta[23]) updateHud();
    W.pd_clear_dirty();
  }

  function frame() {
    rafId = 0;
    if (!W) return;
    const t = nowMs();
    if (W.pd_tick(t)) render();
    const ph = meta[4];
    if (ph === 0 || ph === 1 || meta[12] >= 0) {
      rafId = requestAnimationFrame(frame);
    }
  }

  function ensureLoop() {
    if (!rafId && W) rafId = requestAnimationFrame(frame);
  }

  function closeMenus(except) {
    document.querySelectorAll("details.menu[open]").forEach((d) => {
      if (d !== except) d.removeAttribute("open");
    });
  }

  function handleOp(op, val) {
    if (!W) return;
    const t = nowMs();
    if (op === "new") {
      modalKind = "";
      W.pd_new(parseInt(val || "0", 10) || 0, t);
      render();
      ensureLoop();
    } else if (op === "next") {
      modalKind = "";
      W.pd_next(t);
      render();
      ensureLoop();
    } else if (op === "pause") {
      modalKind = "";
      W.pd_pause(t);
      render();
      ensureLoop();
    } else if (op === "fast") {
      W.pd_fast(t);
      render();
      ensureLoop();
    } else if (op === "skill") {
      const lv = parseInt(val || "1", 10) || 1;
      if (W.pd_skill(lv, t)) {
        modalKind = "";
        render();
        ensureLoop();
      } else {
        modalKind = "password";
        modalTargetLvl = lv;
        modalErr = "";
        render();
        renderModal();
      }
    } else if (op === "panel") {
      if (val === "close") {
        modalKind = "";
        if (meta[4] === 2) W.pd_pause(t);
        render();
        renderModal();
        ensureLoop();
      } else {
        if (meta[4] === 0 || meta[4] === 1) W.pd_pause(t);
        modalKind = val;
        if (val === "scores") fetchScores(renderModal);
        render();
        renderModal();
      }
    }
  }

  // Instant pointerdown placement (< 0.1 ms click-to-pixel)
  bcv.addEventListener("pointerdown", (ev) => {
    if (!W || ev.button > 0) return;
    closeMenus(null);
    const r = bcv.getBoundingClientRect();
    const col = (((ev.clientX - r.left) * COLS) / r.width) | 0;
    const row = (((ev.clientY - r.top) * ROWS) / r.height) | 0;
    if (col < 0 || col >= COLS || row < 0 || row >= ROWS) return;
    if (W.pd_click(row * COLS + col, nowMs())) {
      render();
      ensureLoop();
    }
  });

  document.addEventListener("click", (ev) => {
    closeMenus(ev.target.closest("details.menu"));
    const btn = ev.target.closest("[data-op]");
    if (btn) {
      ev.preventDefault();
      closeMenus(null);
      handleOp(btn.dataset.op, btn.dataset.val || "");
    }
  });

  document.addEventListener("keydown", (ev) => {
    if (ev.target && (ev.target.tagName === "INPUT" || ev.target.tagName === "TEXTAREA")) return;
    const k = ev.key;
    if (k === "F2") { ev.preventDefault(); handleOp("new", "0"); }
    else if (k === "F3" || k === "p" || k === "P") { ev.preventDefault(); handleOp("pause", ""); }
    else if (k === "f" || k === "F") { ev.preventDefault(); handleOp("fast", ""); }
    else if (k === "F1") { ev.preventDefault(); handleOp("panel", "help"); }
    else if (k === "Escape") {
      closeMenus(null);
      if (modalKind) handleOp("panel", "close");
    } else if (k === "Enter" && meta && meta[4] === 3 && !modalKind) {
      ev.preventDefault();
      handleOp("next", "");
    }
  });

  async function boot() {
    const tInit0 = performance.now();
    let inst;
    if (WebAssembly.instantiateStreaming) {
      try {
        inst = (await WebAssembly.instantiateStreaming(fetch(wasmUrl, { credentials: "omit" }))).instance;
      } catch (_) {
        const buf = await (await fetch(wasmUrl, { credentials: "omit" })).arrayBuffer();
        inst = (await WebAssembly.instantiate(buf)).instance;
      }
    } else {
      const buf = await (await fetch(wasmUrl, { credentials: "omit" })).arrayBuffer();
      inst = (await WebAssembly.instantiate(buf)).instance;
    }
    W = inst.exports;
    const ptr = W.pd_state();
    const buf = W.memory.buffer;
    cells = new Uint32Array(buf, ptr, 70);
    dirty = new Uint32Array(buf, ptr + 280, 3);
    meta = new Int32Array(buf, ptr + 292, 24);
    queue = new Uint8Array(buf, ptr + 388, 5);
    pwBuf = new Uint8Array(buf, ptr + 393, 16);

    const seed = new Uint32Array(2);
    crypto.getRandomValues(seed);
    t0 = performance.now();
    W.pd_init(seed[0], seed[1], 0);
    render();
    ensureLoop();

    window.__pd = {
      W,
      initMs: performance.now() - tInit0,
      render,
      click(idx, t) { const c = W.pd_click(idx, t); if (c) render(); return c; },
      tick(t) { const c = W.pd_tick(t); if (c) render(); return c; },
      meta,
      cells,
    };
  }

  boot();
})();
