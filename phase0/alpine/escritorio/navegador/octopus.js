// Títulos: las ventanas dicen el nombre del programa o de la página, sin «— Mozilla Firefox».
try {
  Services.obs.addObserver(w => { const g = w.gBrowser; if (!g) return; g.getWindowTitleForBrowser = b => (b.contentTitle || "").trim() || (Services.prefs.getBoolPref("octopus.navegador", false) ? "OCTOPUS for Firefox" : "OCTOPUS"); g.updateTitlebar(); }, "browser-delayed-startup-finished");
} catch (e) { Components.utils.reportError(e); }
// Botón de OCTO y pestaña nueva. Solo actúa en el perfil del navegador (octopus.navegador); las ventanas del sistema quedan igual.
try {
  const Cc_ = Components.classes, Ci_ = Components.interfaces, S = Services, INI = "file:///usr/share/octopus/navegador/inicio.html";
  const SOLO_HOY = 8, SIEMPRE = 1, NUNCA = 2;                       // nsICookiePermission: hasta cerrar / también después de cerrar / nada
  const estricto = () => S.prefs.getBoolPref("octopus.estricto", false), modo = () => S.prefs.setIntPref("network.cookie.cookieBehavior", estricto() ? 2 : 1);
  const estado = s => { const v = s ? S.perms.testPermissionFromPrincipal(s.p, "cookie") : 0; return !s ? "nada" : v === SIEMPRE ? "siempre" : v === NUNCA ? "no" : v === SOLO_HOY || !estricto() ? "hoy" : "no"; };
  const CARTEL = { nada: "OCTO", siempre: "Te recuerda", hoy: "Se borra al cerrar", no: "Sin cookies" };
  const TEXTO = { nada: "Lo que guardan los sitios se borra cuando cerrás el navegador.", siempre: "Este sitio te recuerda aunque cierres el navegador.", hoy: "Lo que guarda este sitio se borra cuando cerrás el navegador.", no: "Este sitio no puede guardar nada. Si no te deja entrar o se ve mal, habilitalo." };
  const principal = (e, h, u) => S.scriptSecurityManager.createContentPrincipal(S.io.newURI(e + "://" + h + (u.port > 0 ? ":" + u.port : "")), {});
  const sitio = w => { const u = w.gBrowser.currentURI; if (!/^https?$/.test(u.scheme)) return null; let h; try { h = S.eTLD.getBaseDomain(u); } catch (e) { h = u.host; } return { h, p: principal(u.scheme, h, u), dos: ["http", "https"].map(e => principal(e, h, u)) }; };
  const pintar = w => { const b = w.document.getElementById("octo-cookies"); if (!b) return; const e = estado(sitio(w)); b.setAttribute("octo", e); b.setAttribute("label", CARTEL[e]); b.setAttribute("tooltiptext", TEXTO[e]); };
  let reloj = null, filtro = false;                                 // filtro de páginas peligrosas: estricto si Quad9 contesta; si la red lo bloquea, se apaga para no dejarte sin internet y se avisa
  const probar = async () => {
    const w = S.wm.getMostRecentWindow("navigator:browser"); if (!w) return; let si = false;
    try { const r = await w.fetch(S.prefs.getStringPref("network.trr.uri") + "?dns=AAABAAABAAAAAAAAB2V4YW1wbGUDY29tAAABAAE", { cache: "no-store", credentials: "omit", signal: w.AbortSignal.timeout(6000) }); si = r.ok; } catch (e) {}
    filtro = si; if (S.prefs.getIntPref("network.trr.mode", 0) !== (si ? 3 : 5)) S.prefs.setIntPref("network.trr.mode", si ? 3 : 5); reloj.initWithCallback(probar, si ? 60000 : 15000, Ci_.nsITimer.TYPE_ONE_SHOT);
  };
  const abrir = (w, b) => {
    const d = w.document; let p = d.getElementById("octo-panel"); if (p) p.remove();
    p = d.createXULElement("panel"); p.id = "octo-panel"; p.setAttribute("type", "arrow"); p.setAttribute("orient", "vertical");
    const c = d.createElementNS("http://www.w3.org/1999/xhtml", "div"), s = sitio(w), v = estado(s); c.id = "octo-caja";
    const t = (n, x) => { const e = d.createElementNS("http://www.w3.org/1999/xhtml", n); e.textContent = x; c.append(e); return e; };
    const boton = (x, f, k) => { const e = t("button", x); if (k) e.className = k; e.addEventListener("click", () => { p.hidePopup(); f(); pintar(w); }); };
    const poner = n => { for (const q of s.dos) if (n) S.perms.addFromPrincipal(q, "cookie", n, n === SOLO_HOY ? Ci_.nsIPermissionManager.EXPIRE_SESSION : Ci_.nsIPermissionManager.EXPIRE_NEVER); else S.perms.removeFromPrincipal(q, "cookie"); for (const q of s.dos) if (n === SIEMPRE) S.perms.addFromPrincipal(q, "persist-data-on-shutdown", 1); else S.perms.removeFromPrincipal(q, "persist-data-on-shutdown"); if (!n || n === NUNCA) { S.clearData.deleteDataFromSite(s.h, {}, true, Ci_.nsIClearDataService.CLEAR_COOKIES | Ci_.nsIClearDataService.CLEAR_DOM_STORAGES, { onDataDeleted() {} }); } w.gBrowser.selectedBrowser.reload(); };
    t("h2", s ? s.h : "OCTO te cuida");
    t("p", TEXTO[v]);
    t("p", filtro ? "Filtro de páginas peligrosas: puesto." : "Filtro de páginas peligrosas: esta red no lo deja andar. Cuidado con lo que abrís.").className = filtro ? "bien" : "ojo";
    if (s) { if (v === "no") boton("Permitir hasta que cierre", () => poner(SOLO_HOY), "si"); if (v !== "siempre") boton("Que me recuerde", () => poner(SIEMPRE)); if (v === "siempre") boton("Que no me recuerde", () => poner(0)); if (v !== "no") boton("Que no guarde nada", () => poner(NUNCA)); }
    boton("Borrar todo ahora", () => { const f = Ci_.nsIClearDataService; S.perms.removeByType("cookie"); S.perms.removeByType("persist-data-on-shutdown"); S.clearData.deleteData(f.CLEAR_COOKIES | f.CLEAR_DOM_STORAGES | f.CLEAR_ALL_CACHES, { onDataDeleted() { w.gBrowser.selectedBrowser.reload(); pintar(w); } }); });
    boton(estricto() ? "Salir del modo estricto" : "Modo estricto: ningún sitio guarda nada", () => { S.prefs.setBoolPref("octopus.estricto", !estricto()); modo(); if (s) w.gBrowser.selectedBrowser.reload(); }, "chico");
    p.append(c); d.getElementById("mainPopupSet").append(p); p.openPopup(b, "bottomright topright");
  };
  let listo = false;
  S.obs.addObserver(w => {
    if (!S.prefs.getBoolPref("octopus.navegador", false) || !w.gBrowser) return;
    const { CustomizableUI: C } = ChromeUtils.importESModule("moz-src:///browser/components/customizableui/CustomizableUI.sys.mjs");
    if (!listo) {
      listo = true; modo(); reloj = Cc_["@mozilla.org/timer;1"].createInstance(Ci_.nsITimer); probar(); S.obs.addObserver(() => reloj.initWithCallback(probar, 1500, Ci_.nsITimer.TYPE_ONE_SHOT), "network:link-status-changed"); ChromeUtils.importESModule("resource:///modules/AboutNewTab.sys.mjs").AboutNewTab.newTabURL = INI;
      C.createWidget({ id: "octo-cookies", type: "button", label: "OCTO", tooltiptext: "OCTO te cuida", defaultArea: C.AREA_NAVBAR, removable: false, onCommand: e => abrir(e.target.ownerDocument.defaultView, e.target) });
    }
    w.gBrowser.addProgressListener({ QueryInterface: ChromeUtils.generateQI(["nsIWebProgressListener", "nsISupportsWeakReference"]), onLocationChange: () => pintar(w) }); pintar(w);
    if (w.gInitialPages && !w.gInitialPages.includes(INI)) w.gInitialPages.push(INI);
  }, "browser-delayed-startup-finished");
} catch (e) { Components.utils.reportError(e); }
