(function () {
  "use strict";
  var timer = null, rev = "0", act = "-1", ph = "-1", busy = false;
  function send(vals) {
    if (window.htmx) window.htmx.ajax("POST", "/act", { source: document.body, target: "#stage", swap: "innerHTML", values: vals });
  }
  function closeMenus(except) {
    document.querySelectorAll("details.menu[open]").forEach(function (d) { if (d !== except) d.removeAttribute("open"); });
  }
  function patchHtml(html) {
    var t = document.createElement("template"); t.innerHTML = html;
    t.content.querySelectorAll("[id]").forEach(function (n) {
      var old = document.getElementById(n.id);
      if (old) { old.replaceWith(n); if (window.htmx) window.htmx.process(n); }
    });
  }
  function poll() {
    var el = document.querySelector("[data-live]");
    if (!el || busy) return;
    busy = true;
    fetch(el.dataset.live + "?r=" + rev + "&a=" + act + "&p=" + ph, { credentials: "same-origin" })
      .then(function (r) {
        rev = r.headers.get("X-Rev") || rev; act = r.headers.get("X-Act") || act; ph = r.headers.get("X-Ph") || ph;
        var next = parseInt(r.headers.get("X-Next") || "0", 10);
        return (r.status === 200 ? r.text().then(patchHtml) : Promise.resolve()).then(function () { return next; });
      })
      .then(function (next) { busy = false; if (next > 0) timer = setTimeout(poll, next); })
      .catch(function () { busy = false; timer = setTimeout(poll, 500); });
  }
  function wake() { clearTimeout(timer); rev = "0"; timer = setTimeout(poll, 60); }
  if (!window.__pdBound) {
    window.__pdBound = true;
    document.addEventListener("click", function (ev) {
      closeMenus(ev.target.closest("details.menu"));
      var c = ev.target.closest("[data-c]"), a = ev.target.closest("[data-op]");
      if (c) { ev.preventDefault(); send({ op: "cell", c: c.dataset.c }); }
      else if (a) { ev.preventDefault(); closeMenus(null); send({ op: a.dataset.op, val: a.dataset.val || "" }); }
    });
    document.addEventListener("keydown", function (ev) {
      if (ev.target && (ev.target.tagName === "INPUT" || ev.target.tagName === "TEXTAREA")) return;
      var k = ev.key, m = { F2: { op: "new", val: "0" }, F3: { op: "pause" }, p: { op: "pause" }, P: { op: "pause" }, f: { op: "fast" }, F: { op: "fast" }, F1: { op: "panel", val: "help" } };
      if (m[k]) { ev.preventDefault(); send(m[k]); }
      else if (k === "Escape") { closeMenus(null); if (document.querySelector("[data-modal]")) send({ op: "panel", val: "close" }); }
    });
    document.addEventListener("DOMContentLoaded", wake); document.addEventListener("htmx:afterSettle", wake);
  }
  wake();
})();
