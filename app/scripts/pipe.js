(function () {
  "use strict";
  var es = null;
  function send(vals) {
    if (window.htmx) window.htmx.ajax("POST", "/act", { source: document.body, target: "#stage", swap: "innerHTML", values: vals });
  }
  function closeMenus(except) {
    document.querySelectorAll("details.menu[open]").forEach(function (d) { if (d !== except) d.removeAttribute("open"); });
  }
  function syncLive() {
    var el = document.querySelector("[data-live]");
    if (!el) { if (es) { es.close(); es = null; } return; }
    if (es) return;
    es = new EventSource(el.dataset.live);
    es.addEventListener("patch", function (e) {
      var t = document.createElement("template");
      t.innerHTML = e.data;
      t.content.querySelectorAll("[id]").forEach(function (n) {
        var old = document.getElementById(n.id);
        if (old) { old.replaceWith(n); if (window.htmx) window.htmx.process(n); }
      });
    });
  }
  if (!window.__pdBound) {
    window.__pdBound = true;
    document.addEventListener("click", function (ev) {
      var det = ev.target.closest("details.menu");
      closeMenus(det);
      var cell = ev.target.closest("[data-c]");
      if (cell) { ev.preventDefault(); send({ op: "cell", c: cell.dataset.c }); return; }
      var act = ev.target.closest("[data-op]");
      if (act) {
        ev.preventDefault();
        closeMenus(null);
        send({ op: act.dataset.op, val: act.dataset.val || "" });
      }
    });
    document.addEventListener("keydown", function (ev) {
      if (ev.target && (ev.target.tagName === "INPUT" || ev.target.tagName === "TEXTAREA")) return;
      if (ev.key === "F2") { ev.preventDefault(); send({ op: "new", val: "0" }); }
      else if (ev.key === "F3" || ev.key === "p" || ev.key === "P") { ev.preventDefault(); send({ op: "pause" }); }
      else if (ev.key === "f" || ev.key === "F") { ev.preventDefault(); send({ op: "fast" }); }
      else if (ev.key === "F1") { ev.preventDefault(); send({ op: "panel", val: "help" }); }
      else if (ev.key === "Escape") { closeMenus(null); if (document.querySelector("[data-modal]")) send({ op: "panel", val: "close" }); }
    });
    document.addEventListener("DOMContentLoaded", syncLive);
    document.addEventListener("htmx:afterSettle", syncLive);
  }
  syncLive();
})();
