/* Escolhe o pacote do sistema de quem está lendo.
 *
 * O HTML traz as três opções; este script só marca qual é a do visitante, e o
 * CSS esconde as outras. Sem JavaScript, ou num sistema que não reconhecemos,
 * as três continuam visíveis — que é uma página de download perfeitamente boa.
 */
(function () {
  "use strict";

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

  function apply() {
    var os = detect();
    if (!os) return;
    var each = function (selector, fn) {
      Array.prototype.forEach.call(document.querySelectorAll(selector), fn);
    };
    each("[data-op-download]", function (group) {
      group.setAttribute("data-op-os", os);
    });
    each(".op-card[data-os]", function (card) {
      if (card.getAttribute("data-os") === os) {
        card.classList.add("op-card--current");
      }
    });
  }

  if (document.readyState === "loading") {
    document.addEventListener("DOMContentLoaded", apply);
  } else {
    apply();
  }
})();
