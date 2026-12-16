/* Pequenos comportamentos do tema que não dependem do Material.
 *
 * 1. O mosaico do hero é a mesma arte determinística da referência (32 × 18
 *    "pixels"); sem JS a caixa continua com um gradiente de reserva.
 * 2. A faixa de filtros ganha uma segunda cópia para o laço não pular.
 * 3. Ctrl/⌘+K abre a busca do Material, que já cuida de filtrar e fechar.
 * 4. Os menus nativos (idioma, documentação, navegação móvel) fecham juntos.
 */
(function () {
  "use strict";

  function initMosaic() {
    var grids = document.querySelectorAll("[data-op-mosaic]");
    if (!grids.length) return;

    var rgb = function (hex) {
      return [1, 3, 5].map(function (i) { return parseInt(hex.slice(i, i + 2), 16); });
    };
    var mix = function (a, b, t) {
      return a.map(function (v, i) { return Math.round(v + (b[i] - v) * t); });
    };
    var stops = [[0, rgb("#170f33")], [0.42, rgb("#4b33c9")], [0.76, rgb("#ff6f8e")], [1, rgb("#ffc58a")]];
    var sky = function (v) {
      for (var i = 1; i < stops.length; i++) {
        if (v <= stops[i][0]) {
          var t = (v - stops[i - 1][0]) / (stops[i][0] - stops[i - 1][0]);
          return mix(stops[i - 1][1], stops[i][1], t);
        }
      }
      return stops[stops.length - 1][1];
    };
    var hill = [[0, 0.70], [0.14, 0.58], [0.30, 0.68], [0.48, 0.50], [0.66, 0.64], [0.82, 0.55], [1, 0.62]];
    var horizon = function (u) {
      for (var i = 1; i < hill.length; i++) {
        if (u <= hill[i][0]) {
          var t = (u - hill[i - 1][0]) / (hill[i][0] - hill[i - 1][0]);
          return hill[i - 1][1] + (hill[i][1] - hill[i - 1][1]) * t;
        }
      }
      return 0.62;
    };

    var cols = 32;
    var rows = 18;
    var cells = [];
    for (var y = 0; y < rows; y++) {
      for (var x = 0; x < cols; x++) {
        var u = x / (cols - 1);
        var v = y / (rows - 1);
        var n = Math.abs(Math.sin(x * 12.9898 + y * 78.233) * 43758.5453) % 1;
        var colour;
        if (v > horizon(u)) {
          colour = mix(rgb("#0d0f1c"), rgb("#1e2334"), n * 0.6);
        } else if (Math.hypot((u - 0.62) * 1.78, v - 0.5) < 0.13) {
          colour = rgb("#ffd9a0");
        } else {
          colour = mix(sky(Math.min(1, v * 1.15)), [255, 255, 255], (n - 0.5) * 0.08);
        }
        colour = colour.map(function (k) { return Math.max(0, Math.min(255, k)); });
        var cell = document.createElement("span");
        cell.className = "op-mosaic__cell";
        cell.style.backgroundColor = "rgb(" + colour.join(",") + ")";
        cell.style.animationDelay = ((x + y) * 0.035 + n * 0.25).toFixed(2) + "s";
        cells.push(cell);
      }
    }
    for (var i = 0; i < grids.length; i++) {
      var fragment = document.createDocumentFragment();
      cells.forEach(function (cell) { fragment.appendChild(cell.cloneNode(false)); });
      grids[i].appendChild(fragment);
    }
  }

  function initFilterStrip() {
    var tracks = document.querySelectorAll("[data-op-filters]");
    Array.prototype.forEach.call(tracks, function (track) {
      var group = track.querySelector(".op-filters__group");
      if (!group || track.querySelectorAll(".op-filters__group").length > 1) return;
      var duplicate = group.cloneNode(true);
      duplicate.setAttribute("aria-hidden", "true");
      track.appendChild(duplicate);
      track.classList.add("is-ready");
    });
  }

  function initMenus() {
    var menus = document.querySelectorAll("details.op-docs-menu, details.op-lang, details.op-mobile-nav");
    if (!menus.length) return;

    document.addEventListener("click", function (event) {
      Array.prototype.forEach.call(menus, function (menu) {
        if (menu.open && !menu.contains(event.target)) menu.open = false;
      });
    });

    document.addEventListener("keydown", function (event) {
      if (event.key !== "Escape") return;
      Array.prototype.forEach.call(menus, function (menu) { menu.open = false; });
    });
  }

  function initSearchShortcut() {
    var toggle = document.getElementById("__search");
    if (!toggle) return;

    toggle.addEventListener("change", function () {
      if (!toggle.checked) return;
      window.setTimeout(function () {
        var input = document.querySelector(".md-search__input");
        if (input) input.focus();
      }, 30);
    });

    document.addEventListener("keydown", function (event) {
      if (!(event.ctrlKey || event.metaKey) || event.key.toLowerCase() !== "k") return;
      event.preventDefault();
      if (!toggle.checked) toggle.click();
      window.setTimeout(function () {
        var input = document.querySelector(".md-search__input");
        if (input) input.focus();
      }, 30);
    });
  }

  function init() {
    initMosaic();
    initFilterStrip();
    initMenus();
    initSearchShortcut();
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", init);
  } else {
    init();
  }
})();
