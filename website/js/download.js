/* Escolhe o pacote do sistema de quem está lendo e aponta os botões para os
 * arquivos da última release publicada no GitHub.
 *
 * O HTML traz as três opções; este script só marca qual é a do visitante, e o
 * CSS esconde as outras. Sem JavaScript, ou num sistema que não reconhecemos,
 * as três continuam visíveis — que é uma página de download perfeitamente boa.
 *
 * Os links para os assets são resolvidos pela API de releases do GitHub em vez
 * de fixar a versão da URL: cada release nova atualiza os botões sozinha. Até
 * existir uma release (ou se a API falhar), os links continuam apontando para
 * as instruções de instalação ou para a página de releases.
 */
(function () {
  "use strict";

  var RELEASE_API = "https://api.github.com/repos/AlefRP/openpixstudio/releases/latest";
  var CACHE_KEY = "op:latest-release-assets";
  var CACHE_TTL = 10 * 60 * 1000;
  var RELEASE_LINKS = "[data-release-download], [data-op-download] .op-hero__download[data-os]";

  function each(selector, fn) {
    Array.prototype.forEach.call(document.querySelectorAll(selector), fn);
  }

  function detect() {
    var nav = window.navigator || {};
    var hint = (nav.userAgentData && nav.userAgentData.platform) || nav.platform || "";
    var text = (hint + " " + (nav.userAgent || "")).toLowerCase();
    // Android vem antes: o `platform` dele também diz "Linux", e não há pacote
    // de celular para oferecer.
    if (/android|iphone|ipad|ipod/.test(text)) return "";
    if (/mac|darwin/.test(text)) return "macos";
    if (/win/.test(text)) return "windows";
    if (/linux|x11|cros|ubuntu|fedora/.test(text)) return "linux";
    return "";
  }

  function markOS() {
    var os = detect();
    if (!os) return;
    each("[data-op-download]", function (group) {
      group.setAttribute("data-op-os", os);
    });
    each(".op-card[data-os]", function (card) {
      if (card.getAttribute("data-os") === os) {
        card.classList.add("op-card--current");
      }
    });
    // Na página de instalação, o sistema detectado vira o cartão em destaque e
    // os outros dois encolhem. Sem JavaScript os três ficam iguais, que é o
    // estado honesto: nada foi detectado.
    each(".op-install-download[data-release-download]", function (card) {
      if (card.getAttribute("data-release-download") === os) {
        card.classList.add("op-install-download--mine");
        var group = card.parentNode;
        if (group) group.classList.add("op-install-downloads--picked");
      }
    });
  }

  function findAsset(assets, patterns) {
    for (var p = 0; p < patterns.length; p++) {
      for (var i = 0; i < assets.length; i++) {
        if (patterns[p].test(String(assets[i].name || ""))) return assets[i];
      }
    }
    return null;
  }

  function pickLinks(release) {
    var assets = release && Array.isArray(release.assets) ? release.assets : [];
    var patterns = {
      windows: [/^OpenPixStudio-Setup-.*\.exe$/i, /-windows-.*\.zip$/i],
      macos: [/-macos-.*\.dmg$/i, /\.dmg$/i],
      linux: [/-linux-.*\.tar\.gz$/i, /\.tar\.gz$/i]
    };
    var links = {};
    Object.keys(patterns).forEach(function (os) {
      var asset = findAsset(assets, patterns[os]);
      if (asset && asset.browser_download_url) {
        links[os] = { name: asset.name, url: asset.browser_download_url };
      }
    });
    return links;
  }

  function applyLinks(links) {
    each(RELEASE_LINKS, function (link) {
      var os = link.getAttribute("data-release-download") || link.getAttribute("data-os");
      if (!os || !links[os]) return;
      link.href = links[os].url;
      link.setAttribute("data-release-asset", links[os].name);
    });
  }

  function recallLinks() {
    try {
      var stored = JSON.parse(window.sessionStorage.getItem(CACHE_KEY) || "null");
      if (stored && stored.links && Date.now() - stored.time < CACHE_TTL) return stored.links;
    } catch (e) {
      // sessionStorage pode estar desligado; segue sem cache.
    }
    return null;
  }

  function rememberLinks(links) {
    try {
      window.sessionStorage.setItem(CACHE_KEY, JSON.stringify({ time: Date.now(), links: links }));
    } catch (e) {
      // Sem cache também funciona.
    }
  }

  function resolveReleaseLinks() {
    if (!document.querySelector(RELEASE_LINKS)) return;
    var cached = recallLinks();
    if (cached) {
      applyLinks(cached);
      return;
    }
    if (typeof window.fetch !== "function") return;
    window.fetch(RELEASE_API, {
      headers: { Accept: "application/vnd.github+json" },
      cache: "no-store"
    }).then(function (response) {
      if (!response.ok) return null;
      return response.json();
    }).then(function (release) {
      if (!release) return;
      var links = pickLinks(release);
      applyLinks(links);
      // Não guarda resultado vazio: logo depois de publicar a primeira release
      // o próximo carregamento já precisa encontrá-la.
      if (Object.keys(links).length) rememberLinks(links);
    }).catch(function () {
      // A API tem limite anônimo e pode falhar; os links de fallback continuam.
    });
  }

  function init() {
    markOS();
    resolveReleaseLinks();
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", init);
  } else {
    init();
  }
})();
