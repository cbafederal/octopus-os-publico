/* Conectar con Claude: un clic del dueño prende la puerta SSH/MCP de esta sesión. Al reiniciar arranca apagada. */
(() => {
"use strict";
const { api, $, toast, hayToken } = window.octo;
let ocupado = false, aviso = "", antes = null, seguro = 0;
function mostrar(r) {
  const p = r.prendida, hay = r.llaves > 0;
  if (antes && antes.codigo && !r.codigo) aviso = r.llaves > antes.llaves || p && !antes.prendida ? "Listo: tu PC quedó vinculada. Ya podés usar OCTOPUS desde Claude." : "El código venció o ya se usó. Si hace falta, pedí otro.";
  antes = r;
  $("conEstado").textContent = p ? (r.sesiones ? "Prendida · Claude está conectado" : "Prendida") : "Apagada";
  $("conIp").textContent = r.ips.length ? r.ips.join("  o  ") : "Sin red: conectá el Wi-Fi o el cable";
  $("conHuella").textContent = r.huella || "Aparece al prender";
  $("conLlaves").textContent = hay ? r.llaves : "Ninguna todavía";
  $("conPrender").hidden = p || !hay; $("conApagar").hidden = !p; $("conOlvidar").hidden = !hay;
  $("conVincular").classList.toggle("primary", !hay);
  $("conCodigo").hidden = !r.codigo; $("conCodigo").textContent = r.codigo;
  $("conAyuda").textContent = r.codigo ? `En Claude, en tu PC, escribí:\nvinculá OCTOPUS con el código ${r.codigo}\nVence en ${Math.ceil(r.vence / 60)} min y sirve una sola vez.`
    : aviso || (!hay ? "Para empezar, vinculá tu PC. Hace falta una sola vez y tener instalada la extensión OCTOPUS en Claude."
    : p ? "Ya podés usar OCTOPUS desde Claude, en tu PC." : "La puerta arranca siempre apagada. Prendela cuando quieras usar Claude.");
}
async function pedir(accion) {
  if (ocupado) return; ocupado = true; const bs = ["conPrender", "conApagar", "conVincular", "conOlvidar"].map($);
  if (accion) { aviso = ""; bs.forEach(b => b.disabled = true); }
  try { const r = await api("/puerta", accion ? { accion } : undefined); if (accion && !r.ok) aviso = r.aviso.trim() || "No se pudo."; mostrar(r); } catch (e) { $("conAyuda").textContent = e.message || "No pude leer el estado."; }
  finally { ocupado = false; bs.forEach(b => b.disabled = false); }
}
const cerrar = () => { $("conFondo").hidden = true; $("prompt").focus(); };
$("abrirConexion").addEventListener("click", () => { if (!hayToken()) { toast("Abrí esta pantalla con el botón Inicio de la barra."); return; } $("conFondo").hidden = false; $("conCerrar").focus(); aviso = ""; pedir(); });
$("conPrender").addEventListener("click", () => pedir("prender"));
$("conApagar").addEventListener("click", () => pedir("apagar"));
$("conVincular").addEventListener("click", () => pedir("vincular"));
$("conOlvidar").addEventListener("click", () => {                 /* dos toques: es fácil apretarlo sin querer */
  if (Date.now() - seguro > 5000) { seguro = Date.now(); $("conAyuda").textContent = "Tocá «Olvidar las PC» otra vez para confirmar: vas a tener que vincularlas de nuevo."; return; }
  seguro = 0; pedir("olvidar");
});
$("conCerrar").addEventListener("click", cerrar);
$("conFondo").addEventListener("click", e => { if (e.target === $("conFondo")) cerrar(); });
document.addEventListener("keydown", e => { if (e.key === "Escape" && !$("conFondo").hidden) cerrar(); });
setInterval(() => { if (!$("conFondo").hidden) if (Date.now() - seguro > 5000) pedir(); }, 2000);
})();
