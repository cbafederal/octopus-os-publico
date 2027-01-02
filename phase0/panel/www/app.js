/* Pantalla de inicio de OCTOPUS: habla solo con octo-panel (mismo origen, 127.0.0.1). Sin dependencias.
   Reglas: todo texto se muestra como texto (nunca HTML), nada de datos inventados ("No disponible" si falta),
   los permisos los contesta el asistente con el broker; acá solo se manda la decisión de la persona. */
(() => {
"use strict";
const $ = id => document.getElementById(id);
const ND = "No disponible";
let token = null, last = 0, online = false, pending = null, busy = false, sending = false, inChat = false, inSys = false;

/* el token llega en el fragmento (#t=...), que no viaja al servidor; se saca de la dirección enseguida */
const h = new URLSearchParams(location.hash.slice(1));
try { if (h.get("t")) localStorage.setItem("octo_t", h.get("t")); token = localStorage.getItem("octo_t"); } catch (e) { token = h.get("t"); }
if (location.hash) history.replaceState(null, "", location.pathname);

function toast(m) { const t = $("toast"); t.textContent = m; t.classList.add("show"); clearTimeout(toast.t); toast.t = setTimeout(() => t.classList.remove("show"), 3500); }
async function api(path, body) {
  const o = { headers: { "Accept": "application/json", "X-Octopus-Token": token || "" }, cache: "no-store", credentials: "same-origin" };
  if (body !== undefined) { o.method = "POST"; o.headers["Content-Type"] = "application/json"; o.body = JSON.stringify(body); }
  const r = await fetch("/api" + path, o);
  let d = null; try { d = await r.json(); } catch (e) {}
  if (!r.ok) { const err = new Error((d && d.error && d.error.message) || ("Error " + r.status)); err.status = r.status; throw err; }
  return d;
}
const pct = v => Number.isFinite(v) && v >= 0 && v <= 100 ? Math.round(v) : null;
const txt = (v, f = ND) => typeof v === "string" && v.trim() ? v : f;
function ring(n, v, detail) { const p = pct(v); $(n + "Value").textContent = p === null ? "—" : p + "%"; $(n + "Detail").textContent = txt(detail); $(n + "Ring").style.setProperty("--p", (p ?? 0) + "%"); }
function dot(id, cls) { $(id).className = "status-dot" + (cls ? " " + cls : ""); }

function setConn(ok, label) {
  online = ok; $("connectionLabel").textContent = label; dot("connDot", ok ? "ok" : "bad"); dot("footDot", ok ? "ok" : "bad");
  $("liveTag").textContent = ok ? "● EN VIVO" : "SIN DATOS"; $("liveTag").className = "live-tag" + (ok ? " ok" : "");
  if (!ok) state("off", "SIN CONEXIÓN", "Sin conexión con el sistema");
}
function state(cls, label, sub) { const s = $("agentState"); s.textContent = label; s.className = "state-pill" + (cls ? " " + cls : ""); if (sub) $("agentSub").textContent = sub; }

/* ---------- datos del equipo ---------- */
function renderSystem(s) {
  ring("cpu", s.cpu && s.cpu.percent, s.cpu && s.cpu.detail);
  ring("ram", s.ram && s.ram.percent, s.ram && s.ram.detail);
  ring("disk", s.disk && s.disk.percent, s.disk && s.disk.detail);
  $("temperature").textContent = s.temperature && Number.isFinite(s.temperature.celsius) ? s.temperature.celsius + " °C" : ND;
  const b = s.battery, bp = b ? pct(b.percent) : null;
  $("batteryValue").textContent = bp === null ? "—" : bp + "%"; $("batteryState").textContent = b ? txt(b.state) : "Sin batería";
  $("batteryMeter").style.width = (bp ?? 0) + "%"; $("batteryMeter").style.background = bp !== null && bp <= 20 ? "var(--red)" : "var(--green)";
  const w = s.wifi || {};
  if (!w.present) { $("wifiName").textContent = "Wi-Fi: no hay placa"; $("wifiSignal").textContent = "—"; dot("wifiDot", ""); }
  else if (w.connected) { $("wifiName").textContent = "Wi-Fi: " + txt(w.ssid); $("wifiSignal").textContent = (w.signal_percent != null ? "Señal " + w.signal_percent + "%" : "Señal: " + ND) + (w.ip ? " · " + w.ip : ""); dot("wifiDot", "ok"); }
  else { $("wifiName").textContent = "Wi-Fi: desconectado"; $("wifiSignal").textContent = "Tocá Wi-Fi para conectarte"; dot("wifiDot", "warn"); }
  $("ethernet").textContent = "Cable: " + txt(s.network && s.network.ethernet_state);
}
function renderMcp(m) {
  $("mcpStatus").textContent = "Puerta MCP: " + (m.active ? "activa · " + m.tools + " herramientas" : "apagada") + (m.ssh ? " · SSH prendido" : "");
  $("mcpInfo").textContent = m.pending ? m.pending + " pedido(s) de permiso esperando" : "Los permisos los decide el broker; vos contestás.";
  const loc = { lista: "lista", cargando: "cargando", apagada: "apagada" }[m.ai_local] || txt(m.ai_local);
  $("aiStatus").textContent = "IA local: " + loc + " · IA externa: " + txt(m.ai_external) + (m.ai_external === "activa" ? " (" + txt(m.ai_provider) + ")" : "");
}
function renderActivity(lines) {
  const ul = $("activityList"); ul.replaceChildren();
  if (!Array.isArray(lines) || !lines.length) { const li = document.createElement("li"); li.textContent = "No hay actividad registrada."; ul.append(li); return; }
  for (const l of lines) { const li = document.createElement("li"), b = document.createElement("b"); b.textContent = txt(l.time, ""); li.append(b, txt(l.event, "") + (l.detail ? " · " + l.detail : "")); li.title = li.textContent; ul.append(li); }
}

/* ---------- charla (la del asistente, la misma que en su ventana) ---------- */
const QUIEN = { 0: "persona", 1: "octopus", 2: "sistema", 3: "ia", 4: "web" };
function addMsg(m) {
  if (m.quien === -1) { $("conversation").replaceChildren(); return; }
  const p = document.createElement("p"); p.className = "msg " + (QUIEN[m.quien] || "octopus"); p.textContent = txt(m.texto, ""); $("conversation").append(p);
}
function scrollEnd() { const c = $("conversation"); c.scrollTop = c.scrollHeight; }
function renderPending(p) {
  pending = p; const box = $("permission");
  if (!p) { box.hidden = true; return; }
  $("permissionTitle").textContent = txt(p.action, "Pedido de permiso"); $("permWho").textContent = txt(p.who, "OCTOPUS");
  $("permReason").textContent = txt(p.reason, "—"); $("permRisk").textContent = txt(p.risk, "—"); $("codePermission").hidden = !p.code;
  if (box.hidden) { box.hidden = false; scrollEnd(); $("allowPermission").focus(); }
}
let inicio = null;
async function pollChat() {
  if (!token || inChat) return;                     /* una consulta por vez: en equipos lentos se cruzaban y duplicaban */
  inChat = true;
  try {
    const [c, p] = await Promise.all([api("/chat?since=" + last), api("/permissions/pending")]);
    if (!online) setConn(true, "Sistema conectado");
    const atBottom = $("conversation").scrollHeight - $("conversation").scrollTop - $("conversation").clientHeight < 40;
    const nuevos = (c.messages || []).filter(m => Number.isFinite(m.n) && m.n > last), first = last === 0;
    for (const m of nuevos) { addMsg(m); last = m.n; }
    if (nuevos.length && (atBottom || first)) scrollEnd();
    busy = !!c.busy;
    if (inicio !== null && c.inicio > inicio) window.dispatchEvent(new Event("octo-inicio"));     /* tocaron Inicio en la barra */
    inicio = c.inicio || 0;
    renderPending(p.pending);
    if (!c.assistant) state("off", "APAGADO", "El asistente no está corriendo");
    else if (busy) state("busy", "PENSANDO", "Trabajando en tu pedido…");
    else if (p.pending) state("wait", "ESPERA TU OK", "Necesito tu autorización");
    else state("", "LISTA", "Asistente del sistema · la IA propone, vos decidís");
  } catch (e) { if (e.status === 401 || e.status === 403) noToken(); else setConn(false, "Sin conexión"); }
  finally { inChat = false; }
}
/* aspecto elegido por el dueño (octo-aspecto): tema, tamaño de letra y fondo */
function aspecto(l) {
  if (!l) return; const r = document.documentElement;
  r.dataset.tema = ["azul", "verde", "violeta", "rojo"].includes(l.tema) ? l.tema : "azul";
  r.dataset.fondo = ["laboratorio", "oscuro"].includes(l.fondo) ? l.fondo : "";
  document.body.style.zoom = l.letra >= 80 && l.letra <= 160 ? l.letra / 100 : 1;
  document.body.style.setProperty("--alto", (100 / (l.letra >= 80 && l.letra <= 160 ? l.letra / 100 : 1)) + "vh");
}
async function pollSystem() {
  if (!token || inSys) return;
  inSys = true;
  try { const [s, m] = await Promise.all([api("/system"), api("/mcp/status")]); renderSystem(s); renderMcp(m); aspecto(s.look); $("version").textContent = txt(s.version, ""); if (!online) setConn(true, "Sistema conectado"); }
  catch (e) { if (e.status === 401 || e.status === 403) noToken(); else setConn(false, "Sin conexión"); }
  finally { inSys = false; }
}
async function pollActivity(n = 12) { if (!token) return; try { renderActivity((await api("/activity?limit=" + n)).lines); } catch (e) {} }
function noToken() { token = null; setConn(false, "Sin acceso"); state("off", "SIN ACCESO", "Abrí esta pantalla con el botón Inicio de la barra"); }

async function say(text) {
  text = text.trim(); if (!text || sending) return;
  if (!token) { toast("Abrí esta pantalla con el botón Inicio de la barra."); return; }
  sending = true; $("prompt").disabled = true;
  try { await api("/chat", { message: text }); $("prompt").value = ""; state("busy", "ENVIADO", "Le pasé tu pedido al asistente…"); setTimeout(pollChat, 300); }
  catch (e) { toast(e.message || "No pude mandar el mensaje."); }
  finally { sending = false; $("prompt").disabled = false; $("prompt").focus(); }
}
async function decide(decision) {
  if (!pending) return;
  try { await api("/permissions/decision", { id: pending.id, decision }); if (decision !== "show_code") $("permission").hidden = true; setTimeout(pollChat, 300); }
  catch (e) { toast(e.status === 409 ? "Ese pedido ya venció; no se hizo nada." : "No pude mandar tu decisión. No se concedió nada."); pollChat(); }
}
async function launch(app) {
  if (!token) { toast("Sin acceso al sistema."); return; }
  try { await api("/apps/launch", { app }); toast({ firefox: "Abriendo el navegador…", terminal: "Abriendo la terminal…", files: "Abriendo Archivos…", wifi: "Abriendo Wi-Fi…", menu: "Abriendo aplicaciones…", assistant: "Mostrando la ventana del asistente…" }[app] || "Abriendo…"); }
  catch (e) { toast("No se pudo abrir: " + (e.message || "")); }
}

$("promptForm").addEventListener("submit", e => { e.preventDefault(); say($("prompt").value); });
document.querySelectorAll("[data-say]").forEach(b => b.addEventListener("click", () => say(b.dataset.say)));
document.querySelectorAll("[data-poner]").forEach(b => b.addEventListener("click", () => { const p = $("prompt"); p.value = b.dataset.poner; p.focus(); }));
document.querySelectorAll("[data-app]").forEach(b => b.addEventListener("click", () => launch(b.dataset.app)));
$("allowPermission").addEventListener("click", () => decide("allow"));
$("rejectPermission").addEventListener("click", () => decide("deny"));
$("codePermission").addEventListener("click", () => decide("show_code"));
$("activityButton").addEventListener("click", () => pollActivity(60));
document.addEventListener("keydown", e => {
  if (e.key === "Escape" && pending && $("progVista").hidden) { decide("deny"); return; }
  const a = document.activeElement;                 /* escribir en cualquier parte va a la caja de texto */
  if (e.key.length === 1 && !e.ctrlKey && !e.altKey && !e.metaKey && a !== $("prompt") && !(a && /^(INPUT|TEXTAREA|SELECT)$/.test(a.tagName)) && $("progVista").hidden && !(a && a.tagName === "BUTTON" && e.key === " ")) $("prompt").focus();
});
window.addEventListener("focus", () => { pollChat(); if (!pending && $("progVista").hidden) $("prompt").focus(); });

window.octo = { api, say, toast, $, hayToken: () => !!token };
const hr = new Date().getHours();
$("greeting").textContent = hr < 6 ? "Buenas noches" : hr < 13 ? "Buen día" : hr < 20 ? "Buenas tardes" : "Buenas noches";
if (!token) noToken(); else { setConn(false, "Conectando…"); pollSystem(); pollChat(); pollActivity(); }
setInterval(pollChat, 1000); setInterval(pollSystem, 5000); setInterval(() => pollActivity(), 10000);
$("prompt").focus();
})();
/* cada pantalla tiene su ventana: si ya está abierta, viene al frente. Antes cambiaba esta y quedaban dos iguales */
document.addEventListener("click",async e=>{const a=e.target.closest&&e.target.closest("a[href]"),v=a&&{"ia.html":"ia","brazos.html":"brazos","index.html":"panel"}[a.getAttribute("href")];if(!v||e.defaultPrevented)return;e.preventDefault();const r=await fetch("/api/apps/launch",{method:"POST",headers:{"X-Octopus-Token":token||"","Content-Type":"application/json"},body:JSON.stringify({app:v})}).catch(()=>0);if(!r||!r.ok)location.href=a.href});
