/* Ventana de un programa (octo-ventana programa NOMBRE): sus casilleros, o la página propia que le hizo la IA en un iframe aislado. */
"use strict";
const $=s=>document.querySelector(s), f=new URLSearchParams(location.hash.slice(1)), ID=f.get("p")||"";
let T=f.get("t"); try{if(T)localStorage.setItem("octo_t",T);T=localStorage.getItem("octo_t")}catch(e){}
history.replaceState(null,"",location.pathname+"#p="+encodeURIComponent(ID));       // el token no queda a la vista
const api=(ruta,cuerpo)=>fetch(ruta,{method:cuerpo?"POST":"GET",cache:"no-store",headers:{"X-Octopus-Token":T||"","Content-Type":"application/json"},body:cuerpo?JSON.stringify(cuerpo):undefined}).then(r=>r.json());
const avisar=t=>{const a=$("#aviso");a.textContent=t;a.hidden=false};
async function correr(datos){
  const b=$("#datos button"),s=$("#salida");b.disabled=true;const antes=b.textContent;b.textContent="Un momento…";
  try{const r=await api("/api/programas",{accion:"correr",nombre:ID,datos});s.textContent=r.error?r.error.message:r.texto.trim();s.className=r.ok?"":"mal"}
  catch(e){s.textContent="OCTOPUS no contestó. Probá de nuevo.";s.className="mal"}
  s.hidden=false;b.disabled=false;b.textContent=antes;s.scrollIntoView({block:"nearest"})}
function ventanaPropia(titulo){
  const w=document.createElement("iframe");w.setAttribute("sandbox","allow-scripts");w.setAttribute("referrerpolicy","no-referrer");w.title=titulo;w.src="/api/ia/app/"+encodeURIComponent(ID);
  addEventListener("message",async e=>{if(e.source!==w.contentWindow||!e.data||!["usar","guardar","leer","excel"].includes(e.data.octopus))return;const q=e.data.octopus;let r;
    if(q!=="usar"){try{r=q==="excel"&&!confirm("¿Guardo la planilla en la carpeta Programas?")?{ok:false}:await api(q==="excel"?"/api/ia/app/excel":"/api/ia/app/datos",{nombre:ID,...q==="leer"?{}:{datos:String(e.data.datos)}});if(q==="excel"&&r.ok)alert("Guardada en Programas: "+r.salida)}catch(x){r=null}
      w.contentWindow.postMessage({id:String(e.data.id||""),ok:!!(r&&r.ok),salida:String((r&&r.salida)||"")},"*");return}
    try{r=await api("/api/ia/app/usar",{nombre:ID,datos:Array.isArray(e.data.datos)?e.data.datos.slice(0,20).map(x=>String(x).slice(0,300)):[]})}catch(x){r=null}
    w.contentWindow.postMessage({id:String(e.data.id||""),ok:!!(r&&r.ok),salida:String((r&&(r.salida||(r.error&&r.error.message)))||"OCTOPUS no contestó.")},"*")});
  document.body.append(w)}
async function abrir(){
  let r;try{r=await api("/api/programas")}catch(e){return avisar("OCTOPUS no contesta. Cerrá esta ventana y abrila de nuevo.")}
  const p=(r.programas||[]).find(x=>x.id===ID);if(!p)return avisar("Este programa ya no está en Mis programas.");
  const v=p.ventana||{},titulo=v.titulo||p.id;document.title=titulo;
  if(p.interfaz)return ventanaPropia(titulo);
  $("#icono").textContent=v.icono||"⌘";$("#titulo").textContent=titulo;$("#desc").textContent=p.descripcion||"";
  const form=$("#datos"),tablas=[];
  const campo=(texto,control)=>{const l=document.createElement("label"),s=document.createElement("span");s.textContent=texto;l.append(s,control);form.append(l);return control};
  for(const c of v.campos||[]){
    let i;
    if(c.tipo==="tabla"){i=octoTabla(c);tablas.push([c,i]);const g=document.createElement("fieldset"),l=document.createElement("legend");l.textContent=c.etiqueta||c.id;g.append(l,i);form.append(g);document.body.classList.add("ancha");continue}
    if(c.tipo==="opcion"||c.tipo==="si_no"){i=document.createElement("select");(c.tipo==="opcion"?c.opciones||[]:["si","no"]).forEach(o=>i.append(new Option(o,o)))}
    else{i=document.createElement("input");i.inputMode={plata:"decimal",numero:"decimal",porcentaje:"decimal"}[c.tipo]||"text";if(c.ejemplo)i.placeholder="Ej.: "+c.ejemplo}
    i.name=c.id;i.required=!!c.obligatorio;campo(c.etiqueta||c.id,i)}
  if((p.capacidades||"").includes("archivo")){
    const s=document.createElement("select");s.name="_archivo";s.append(new Option("Elegí un archivo…",""));campo("Archivo (solo lo lee)",s);
    api("/api/ia/archivos").then(a=>(a.archivos||[]).forEach(x=>s.append(new Option(x.replace("/home/persona/",""),x)))).catch(()=>{})}
  const b=document.createElement("button");b.textContent=v.texto_boton||"Usar";form.append(b);
  form.addEventListener("submit",e=>{e.preventDefault();const d={};for(const [k,x] of new FormData(form))d[k]=x.trim();for(const [c,x] of tablas){d[c.id]=x.valor();if(c.obligatorio&&!d[c.id]){const s=$("#salida");s.textContent=(c.etiqueta||c.id)+": cargá por lo menos una fila.";s.className="mal";s.hidden=false;x.querySelector("input").focus();return}}correr(d)});
  $("#caja").hidden=false;form.querySelector("input,select,button").focus()}
abrir();
