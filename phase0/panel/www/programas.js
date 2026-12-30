/* Mis programas: listado y ventana de los programas que creó la IA. Diseño: ChatGPT (aportes/mis-programas).
   La ventana se arma con datos declarativos; todo se muestra con textContent. Correr, borrar y volver atrás los hace
   octo-agent a través de octo-panel; mejorar pasa por la charla, con el permiso de siempre. */
(() => {
"use strict";
const { api, say, toast, $, hayToken } = window.octo;
let lista = [], actual = null, trabajando = false;
const nodo = (tag, clase, texto) => { const e = document.createElement(tag); if (clase) e.className = clase; if (texto !== undefined) e.textContent = String(texto); return e; };
const titulo = p => p.ventana.titulo || p.id.replace(/_/g, " ").replace(/^./, c => c.toUpperCase());

function dibujar() {
  const q = $("progBuscar").value.trim().toLocaleLowerCase("es"), cont = $("progLista"); cont.replaceChildren();
  const ver = lista.filter(p => !q || (titulo(p) + " " + p.descripcion + " " + p.ventana.categoria).toLocaleLowerCase("es").includes(q));
  if (!ver.length) { cont.append(nodo("p", "prog-vacio", lista.length ? "No encontré programas con esa búsqueda." : "Todavía no tenés programas. Tocá «Crear uno nuevo» y contale a OCTOPUS qué necesitás.")); return; }
  for (const p of ver) {
    const b = nodo("button", "prog-tarjeta"), cab = nodo("span"), t = nodo("span"); b.type = "button";
    const tx = nodo("div"); tx.append(nodo("strong", "", titulo(p)), nodo("small", "", p.ventana.categoria + " · versión " + p.version)); cab.append(nodo("i", "prog-icono", p.ventana.icono), tx);
    b.append(cab, nodo("p", "", p.descripcion)); b.addEventListener("click", () => abrir(p)); cont.append(b);
  }
}
async function cargar() {
  try { lista = (await api("/programas")).programas; } catch (e) { lista = []; toast(e.message || "No pude leer los programas."); }
  dibujar(); return lista;
}
function campo(c) {
  if (c.tipo === "tabla") { const g = nodo("fieldset", "prog-campo ancho"), t = window.octoTabla(c); t.id = "c-" + c.id; g.append(nodo("legend", "", c.etiqueta), t); return g; }
  const w = nodo("div", "prog-campo" + (c.tipo === "texto" ? " ancho" : "")), l = nodo("label", "", c.etiqueta + (c.obligatorio ? "" : c.tipo === "si_no" ? "" : " (opcional)")); let e;
  if (c.tipo === "opcion") { e = nodo("select"); for (const o of c.opciones || []) { const x = nodo("option", "", o); x.value = o; e.append(x); } if ((c.opciones || []).includes(c.ejemplo)) e.value = c.ejemplo; }
  else { e = nodo("input"); e.type = c.tipo === "si_no" ? "checkbox" : "text"; e.autocomplete = "off"; if (c.tipo !== "si_no") { if (c.tipo === "porcentaje") e.value = c.ejemplo.replace("%", ""); const j = c.ejemplo || (c.tipo === "fecha" ? "16/12/2026" : ""); e.placeholder = j ? "Ej.: " + j : ""; e.maxLength = 1900; } if (["plata", "numero", "porcentaje"].includes(c.tipo)) e.inputMode = "decimal"; }
  e.id = "c-" + c.id; l.htmlFor = e.id;
  if (c.tipo === "si_no") { w.classList.add("tilde"); w.append(e, l); } else w.append(l, e);
  return w;
}
function salida(texto, clase) { const s = $("venSalida"); s.hidden = !texto; s.className = "prog-salida" + (clase ? " " + clase : ""); s.textContent = texto; }
function abrir(p) {
  actual = p; $("venIcono").textContent = p.ventana.icono; $("venTitulo").textContent = titulo(p); $("venDesc").textContent = p.descripcion;
  $("venCampos").replaceChildren(...p.ventana.campos.map(campo)); $("venUsar").textContent = p.ventana.texto_boton; $("venEstado").textContent = "";
  $("venAnterior").hidden = !p.anterior; $("venMejorar").hidden = true; $("venPedido").value = ""; salida("");
  $("progFondo").hidden = false; const f = $("venCampos").querySelector("input,select"); (f || $("venUsar")).focus();
}
function cerrar() { $("progFondo").hidden = true; actual = null; }
async function pedir(accion, datos, aviso) {
  if (!actual || trabajando) return null;
  trabajando = true; $("venEstado").textContent = aviso; $("venUsar").disabled = true;
  try { return await api("/programas", { accion, nombre: actual.id, datos }); }
  catch (e) { salida(e.message || "No pude hacerlo.", "mal"); return null; }
  finally { trabajando = false; $("venEstado").textContent = ""; $("venUsar").disabled = false; }
}
$("venForm").addEventListener("submit", async e => {
  e.preventDefault(); if (!actual) return;
  const d = {}; for (const c of actual.ventana.campos) { const x = $("c-" + c.id); d[c.id] = c.tipo === "tabla" ? x.valor() : c.tipo === "si_no" ? (x.checked ? "si" : "no") : x.value.trim(); }
  const falta = actual.ventana.campos.find(c => c.obligatorio && c.tipo !== "si_no" && !d[c.id]);
  if (falta) { salida("Falta completar: " + falta.etiqueta, "mal"); (falta.tipo === "tabla" ? $("c-" + falta.id).querySelector("input") : $("c-" + falta.id)).focus(); return; }
  const r = await pedir("correr", d, "Calculando…"); if (r) salida(r.texto.trim().replace(/^\[archivo creado: .*\/([^/]+)\]$/gm, "Archivo guardado en tu carpeta Programas: $1") || "Listo.", r.ok ? "" : "mal");
});
$("venCodigo").addEventListener("click", async () => { const r = await pedir("codigo", undefined, "Leyendo…"); if (r) salida(r.texto, "codigo"); });
$("venAnterior").addEventListener("click", async () => {
  const id = actual.id, r = await pedir("anterior", undefined, "Volviendo atrás…"); if (!r) return;
  const p = (await cargar()).find(x => x.id === id); if (p) abrir(p); salida(r.texto.trim(), r.ok ? "" : "mal");
});
$("venBorrar").addEventListener("click", async () => {
  const b = $("venBorrar"); if (!b.dataset.seguro) { b.dataset.seguro = "1"; b.textContent = "¿Seguro? Tocá de nuevo"; setTimeout(() => { delete b.dataset.seguro; b.textContent = "Borrar"; }, 4000); return; }
  const r = await pedir("borrar", undefined, "Borrando…"); if (r) { toast(r.texto.trim()); cerrar(); cargar(); }
});
$("venBotMejorar").addEventListener("click", () => { $("venMejorar").hidden = !$("venMejorar").hidden; if (!$("venMejorar").hidden) $("venPedido").focus(); });
$("venMejorar").addEventListener("submit", e => {
  e.preventDefault(); const t = $("venPedido").value.trim().replace(/\s+/g, " "); if (!t || !actual) return;
  const id = actual.id; cerrar(); $("progVista").hidden = true; say("modificá el programa " + id + ": " + t);      /* el resultado y el permiso aparecen en la charla */
});
$("abrirProgramas").addEventListener("click", () => { if (!hayToken()) { toast("Abrí esta pantalla con el botón Inicio de la barra."); return; } $("progVista").hidden = false; cargar(); $("progBuscar").focus(); });
window.addEventListener("octo-inicio", () => { cerrar(); $("progVista").hidden = true; $("conFondo").hidden = true; $("prompt").focus(); });
$("progCerrar").addEventListener("click", () => { $("progVista").hidden = true; $("prompt").focus(); });
$("progNuevo").addEventListener("click", () => { $("progVista").hidden = true; const p = $("prompt"); p.value = "Creá un programa que "; p.focus(); });
$("progBuscar").addEventListener("input", dibujar);
$("venCerrar").addEventListener("click", cerrar);
$("progFondo").addEventListener("click", e => { if (e.target === $("progFondo")) cerrar(); });
document.addEventListener("keydown", e => { if (e.key !== "Escape") return; if (!$("progFondo").hidden) cerrar(); else if (!$("progVista").hidden) $("progVista").hidden = true; });
})();
