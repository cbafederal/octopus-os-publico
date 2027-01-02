/* La misma pantalla sirve en el banco de Windows (octo-banco.py --web: token en la página) y en OCTOPUS
   (octo-panel: /api/ia/..., token en la dirección #t=... como la pantalla de inicio). */
const $=s=>document.querySelector(s), feed=$("#feed"), BANCO=document.body.dataset.token!=="__"+"TOKEN__";
let TOKEN=document.body.dataset.token;
if(!BANCO){const f=new URLSearchParams(location.hash.slice(1));   // el perfil de Firefox es solo de OCTOPUS: localStorage sirve para todas sus ventanas
  try{if(f.get("t"))localStorage.setItem("octo_t",f.get("t"));TOKEN=localStorage.getItem("octo_t")}catch(e){TOKEN=f.get("t")}
  if(location.hash)history.replaceState(null,"",location.pathname)}
const BASE=BANCO?"":"/api/ia", CAB=BANCO?"X-Octo-Token":"X-Octopus-Token";
let desde=0, planActual=null, escribiendo=null, burbuja=null, pregunta=null, ocupado=false;
let permiso=null,permisoYa="";      // lo que pide una IA conectada o el sistema (octo-panel): se contesta acá, en la charla
const h=(tag,cls,txt)=>{const e=document.createElement(tag);if(cls)e.className=cls;if(txt!=null)e.textContent=txt;return e};
const abajo=()=>{const c=document.scrollingElement;if(c.scrollHeight-c.scrollTop-innerHeight<260)c.scrollTop=c.scrollHeight};
const api=(ruta,cuerpo)=>fetch(BASE+ruta,{method:cuerpo?"POST":"GET",headers:{[CAB]:TOKEN||"","Content-Type":"application/json"},body:cuerpo?JSON.stringify(cuerpo):undefined,cache:"no-store"})
  .then(r=>r.json()).then(j=>j&&j.error&&j.error.message?{error:j.error.message}:j);
function poner(e){if($("#bienvenida")){$("#octo").append(OC.v);$("#bienvenida").remove()}feed.append(e);abajo();return e}
function trabajando(si){ocupado=si;document.body.classList.toggle("trabajando",si);if(!si){$("#fase").textContent="";soltarCola()}cronometro(si)}
/* cuánto lleva, cuánto calculó octo-agent para esta máquina, y un botón para frenar siempre a la vista */
let desdeCuando=0,calculo=0,tic=0;const lapso=s=>s<60?s+" s":Math.floor(s/60)+" min"+(s%60?" "+s%60+" s":"");
function cronometro(si){clearInterval(tic);tic=0;desdeCuando=Date.now();calculo=0;$("#tiempo").textContent="";$("#cortar").hidden=!si||BANCO;$("#cortar").disabled=false;$("#cortar").textContent="Frenar";
  if(si)tic=setInterval(()=>{if(pregunta){$("#tiempo").textContent="";return}const s=Math.round((Date.now()-desdeCuando)/1000);$("#tiempo").textContent=s<4?"":lapso(s)+(calculo>5?s>calculo*1.3?" · tarda más de lo que calculé; podés frenarlo":" de unos "+lapso(calculo):"")},1000)}
/* lo que escribís mientras trabaja no se pierde: espera su turno. Si quedó una pregunta tuya por contestar, vuelve al casillero: un pedido nuevo no puede pasar por un «sí» */
const cola=[];function devolver(t){if($("#texto").value.trim())return false;$("#texto").value=t;ajustar();return true}
function verCola(){const c=$("#enCola");c.hidden=!cola.length;c.textContent="";cola.forEach((t,i)=>{const d=h("div","","Cuando termine, sigo con: «"+t+"»"),x=h("button","boton peq","Sacarlo");x.onclick=()=>{cola.splice(i,1);devolver(t);verCola()};d.append(x);c.append(d)})}
function soltarCola(){if(cola.length)setTimeout(async()=>{if(!cola.length||ocupado)return;if(pregunta){if(devolver(cola[0])){cola.shift();verCola()}return}const t=cola[0],r=await api("/orden",{texto:t});if(!r.error){cola.shift();verCola()}},600)}
/* OCTO cambia de forma con lo que pasa de verdad (octo-vivo.js). "base" es cómo está; lo que dura un momento (tinta, aprender) vuelve solo a la base */
const OC=new OctoVivo.Octo($("#octoGrande"),{talla:1,modo:"media"});let base="quieto",baseO={},plazo=0,enPlan=[],hechosPlan=0,aprendido=0,pedido="";
const reposo=()=>{base="quieto";baseO={};delete document.body.dataset.octo};
function forma(n,o,ms){document.body.dataset.octo=n;if(ms){clearTimeout(plazo);plazo=setTimeout(()=>{plazo=0;OC.pose(base,baseO)},ms);OC.pose(n,o);return}base=n;baseO=o||{};if(!plazo||n==="alerta"){clearTimeout(plazo);plazo=0;OC.pose(n,o)}}
const BUSCA=/^(buscar_web|leer_web|escanear_red)$/,brazos=()=>enPlan.length>1?{pasos:Math.min(8,enPlan.length),activos:Math.min(8,hechosPlan)}:{};
function pulpo(e){const t=e.tipo;
  if(t!=="pregunta")OC.gesto(t==="inicio"&&/^\W*(hola|buen|gracias|che\b)/i.test(e.texto||"")?"hola":"");if(t==="inicio"){pedido=e.texto||"";enPlan=[];hechosPlan=0;forma("piensa")}
  else if(t==="plan"){enPlan=e.pasos;hechosPlan=0;forma("trabaja",brazos())}
  else if(t==="paso"){const p=enPlan[e.i]||{};if(e.estado==="corriendo")forma(BUSCA.test(p.accion)||/buscar|get-networks|search/.test(p.dato||"")?"busca":/archivo|carpeta/.test(p.accion)?"archivos":"trabaja",brazos());
    else if(e.estado==="ok"){hechosPlan=Math.max(hechosPlan,e.i+1);forma("trabaja",brazos())}else if(e.estado==="fallo"){forma("tinta",{},2600);OC.gesto("duda")}}
  else if(t==="fase")forma(/^(Busc|Baj|Leyend|Escane)/.test(e.texto)?"busca":/^(Entend|Pens|Verif|Despert)/.test(e.texto)?"piensa":"trabaja",brazos());
  else if(t==="escribiendo"||t==="codigo")forma(/\bjueg/i.test(pedido)?"juega":"trabaja",brazos());
  else if((t==="prueba"||t==="ejemplos")&&!e.ok)forma("tinta",{},2200);
  else if(t==="pregunta"){forma("alerta");OC.gesto("pide")}else if(t==="respondido")forma("piensa");
  else if(t==="aprendio"){OC.ajustar({manchas:++aprendido});forma("aprende",{},4200);logro=1}
  else if(t==="fin"){const n=hechosPlan,gana=logro;logro=0;reposo();if(!plazo)OC.pose("quieto");if(gana)festejar(true);else if(n&&n>=enPlan.length)festejar(false)}}
/* OCTO festeja cuando terminó de verdad (pedido de Nicolás, 2026-12-27): sube, levanta los tentáculos, hace «ok» con el pulgar, larga burbujas y, si es un programa nuevo, lo entrega con el botón para abrirlo.
   Solo con el trabajo comprobado; si fallo, no. Si estás escribiendo no aparece. Máquina liviana: sale quieto, sin burbujas. */
let logro=0,conocidos=null,fiesta=0,enVivo=false;      // enVivo: lo que ya pasó antes de abrir la ventana no se festeja de nuevo
async function festejar(grande){if(!enVivo||$("#texto").value||pregunta)return;let p=null;
  if(grande){const s=await api("/estado"),l=s.programas||[];if(conocidos)p=l.find(x=>!conocidos.has(x.id))||null;conocidos=new Set(l.map(x=>x.id))}
  clearTimeout(fiesta);$("#fiesta")?.remove();const c=h("div");c.id="fiesta";c.setAttribute("role","status");const o=h("div","pulpito");c.append(o);
  const oc=new OctoVivo.Octo(o,{modo:document.body.classList.contains("liviana")?"liviana":"media"});oc.pose(grande?"aprende":"quieto");
  if(!document.body.classList.contains("liviana"))for(let i=0;i<(grande?16:7);i++){const b=h("i");b.style.cssText=`left:${6+Math.random()*88}%;width:${6+Math.random()*16}px;--d:${(Math.random()*.9).toFixed(2)}s;--x:${(Math.random()*70-35).toFixed(0)}px;--y:${(-110-Math.random()*170).toFixed(0)}px`;c.append(b)}
  if(grande){const v=p&&p.ventana||{},k=h("div","regalo");k.append(h("span","icono",v.icono||"✓"),h("b","",p?`«${v.titulo||p.id}» está listo`:"¡Listo! Quedó guardado"));if(p&&p.interfaz){const b=h("button","boton prim","Abrir");b.onclick=()=>{c.remove();abrirVentana(p)};k.append(b)}c.append(k)}
  document.body.append(c);if(grande){oc.gesto("festeja",1900);setTimeout(()=>oc.gesto("ok",6000),2100)}else oc.gesto("ok",2400);fiesta=setTimeout(()=>{c.classList.add("chau");setTimeout(()=>c.remove(),400)},grande?(p&&p.interfaz?7000:5000):2600)}
let saludo=false,reloj=0;
function adaptar(s){const r=s.ram||0,l=s.local||{},hora=new Date().getHours(),carga=/^(cargando|preparando)$/.test(l.estado||"");aprendido=s.aprendido??s.programas.length;
  OC.ajustar({talla:r&&r<5000?.8:r>=12000?1.1:1,modo:s.potencia||(BANCO&&navigator.hardwareConcurrency>=6?"alta":"media"),tono:s.acento&&s.acento!=="#b79bff"?s.acento:"",noche:hora>=20||hora<7,manchas:aprendido});
  if(!ocupado&&!pregunta){base=s.cerebro!=="sin IA"?"quieto":carga?"piensa":"duerme";baseO={};
    if(!saludo&&r&&(r<5000||r>=12000))forma(r<5000?"rendija":"grande",{},2400);else if(!plazo)OC.pose(base);if($("#bienvenida")){if(base==="duerme")OC.gesto("duerme");else if(!saludo)setTimeout(()=>{if($("#bienvenida"))OC.gesto("hola",3400)},2600);else if(OC.ges&&OC.ges.dataset.gesto==="duerme")OC.gesto("hola")}}
  const ej=$("#bienvenida i");if(ej&&s.cerebro==="IA local"&&l.nivel===2)ej.textContent="Ej.: poné el volumen al 40 y decime cuánta batería queda";saludo=true;clearTimeout(reloj);if(carga)reloj=setTimeout(cargarProgs,5000)}
// el código va apareciendo mientras la IA lo escribe: se saca del JSON a medio llegar
function codigoParcial(t){const m=t.match(/"codigo"\s*:\s*"/);if(!m)return null;let s=t.slice(m.index+m[0].length),o="";
  for(let i=0;i<s.length;i++){const c=s[i];if(c==='"')return {cod:o,fin:true};if(c!=="\\"){o+=c;continue}const n=s[++i];if(n===undefined)break;
    if(n==="n")o+="\n";else if(n==="t")o+="\t";else if(n==="u"){if(i+4>=s.length)break;o+=String.fromCharCode(parseInt(s.substr(i+1,4),16));i+=4}else o+=n}
  return {cod:o,fin:false}}
// avance del trabajo: un tentáculo; cada ventosa que se prende es un paso hecho
for(let i=0;i<8;i++)$("#ventosas").append(h("i"));
function avance(e){$("#trabajo").hidden=!e;if(!e)return;const v=e.hechos?((e.hechos-1)%8)+1:0;[...$("#ventosas").children].forEach((x,i)=>x.classList.toggle("si",i<v));
  $("#cuenta").textContent=`${e.hechos===1?"1 paso hecho":e.hechos+" pasos hechos"}${e.cambios?` · ${e.cambios===1?"1 cambio":e.cambios+" cambios"}`:""}${e.ronda>1?` · vuelta ${e.ronda}`:""}`;$("#frenar").disabled=false;$("#frenar").textContent="Frenar"}
$("#cortar").onclick=()=>{$("#cortar").disabled=true;$("#cortar").textContent="Frenando…";api("/frenar",{})};$("#frenar").hidden=BANCO;$("#frenar").onclick=()=>{$("#frenar").disabled=true;$("#frenar").textContent="Frenando…";api("/frenar",{})};
function ico(estado){const e=h("span","ico "+estado);e.textContent={ok:"✓",fallo:"✕",rechazado:"✕",espera:"!"}[estado]||"";return e}
const manejar={
  inicio(e){burbuja=null;planActual=null;$("#aMedias")?.remove();const ar=/^archivo="([^"]+)" ?([^]*)$/.exec(e.texto||"");poner(h("div","yo",ar?"Archivo: "+ar[1].split("/").pop()+(ar[2]?"\n"+ar[2]:""):e.texto));document.scrollingElement.scrollTop=1e9;trabajando(true)},
  avance(e){avance(e)},
  fin(){trabajando(false);avance(null);escribiendo=null;burbuja=null;cargarProgs()},
  fase(e){$("#fase").textContent=e.texto},espera(e){desdeCuando=Date.now();calculo=e.seg||0},
  texto(e){if(!e.texto||e.texto.startsWith("» "))return;if(escribiendo&&!escribiendo.dataset.final){escribiendo.remove();escribiendo=null}
    if(!burbuja){burbuja=poner(h("div","ia",""))}burbuja.textContent+=(burbuja.textContent?"\n":"")+e.texto;abajo()},
  plan(e){burbuja=null;const t=poner(h("div","tarjeta"));const ti=h("div","tit",e.titulo||(e.intento>1?`Plan · intento ${e.intento}`:"Plan"));t.append(ti);
    if(e.entendi)t.append(h("div","",e.entendi));planActual=[];
    e.pasos.forEach(p=>{const f=h("div","paso"),i=ico(""),c=h("div");c.append(h("b","",p.titulo||p.accion));
      if(p.riesgo==="CONFIRMAR")c.append(h("span","permiso","pide permiso"));if(p.riesgo==="PROHIBIDO")c.append(h("span","permiso","prohibido"));
      if(p.dato)c.append(h("div","det",p.dato));const d=h("div","det");c.append(d);f.append(i,c);t.append(f);planActual.push({i,d})})},
  paso(e){const p=planActual&&planActual[e.i];if(!p)return;p.i.replaceWith(p.i=ico(e.estado));if(e.salida)p.d.textContent=e.salida;abajo()},
  escribiendo(e){const pc=codigoParcial(e.texto);burbuja=null;
    if(!escribiendo){escribiendo=poner(h("div","tarjeta"));escribiendo.append(h("div","tit","Pensando"),h("div","pensando"),h("pre","codigo cursor"));escribiendo.querySelector("pre").hidden=true}
    const [ti,pe,pre]=escribiendo.children;
    if(pc){ti.textContent=`Escribiendo el código · ${pc.cod.split("\n").length} renglones`;pe.hidden=true;pre.hidden=false;pre.textContent=pc.cod;pre.scrollTop=pre.scrollHeight}
    else{pe.textContent=e.texto.slice(-600)}
    if(e.fin){pre.classList.remove("cursor");if(!pc)escribiendo.remove();escribiendo=null}abajo()},
  codigo(e){const t=poner(h("div","tarjeta"));t.dataset.final=1;const d=h("details");d.open=e.intento===1&&!e.archivo;
    const s=h("summary","",(e.archivo?`${e.archivo} · `:"")+(e.guardado?`Código «${e.nombre}» · ${e.renglones} renglones`:`Código «${e.nombre}» · ${e.renglones} renglones`+(e.intento>1?` · corrección ${e.intento-1}`:` · intento 1`)));const pre=h("pre","codigo",e.codigo);d.append(s,pre);t.append(d);
    document.querySelectorAll(".tarjeta pre.codigo:not(details pre)").forEach(p=>p.closest(".tarjeta").remove())},
  prueba(e){const t=poner(h("div","tarjeta"));t.append(h("div","tit "+(e.ok?"ok":"mal"),e.ok?"Prueba en la jaula ✓":"Prueba en la jaula ✕"));
    if(e.datos)t.append(h("div","det",e.datos));t.append(h("div","prueba",e.salida.trim()))},
  ejemplos(e){const t=poner(h("div","tarjeta"));t.append(h("div","tit "+(e.ok?"ok":"mal"),e.ok?"Tus ejemplos ✓":"Tus ejemplos ✕"),h("div","prueba",e.informe))},
  revision(e){const t=poner(h("div","tarjeta"));t.append(h("div","tit "+(e.ok?"ok":"mal"),(e.etapa==="lectura"?"Pasada 1 · lectura: ":e.etapa==="pruebas"?"Pasada 2 · resultados: ":"Revisor: ")+(e.ok?"está bien":"encontró un error")),h("div","prueba",e.texto))},
  pregunta(e){burbuja=null;const t=poner(h("div","tarjeta pregunta"));t.append(h("div","tit","Necesito tu permiso"));
    t.append(h("div","",e.texto.replace(/\s*\(si\/no\).*$/s,"").replace(/¿Lo guardo\?.*$/s,"¿Lo guardo?").replace(/¿Los hago\?.*$/s,"¿Los hago?")));
    const a=h("div","acciones");const b=(txt,val,cls)=>{const x=h("button","boton "+(cls||""),txt);x.onclick=()=>responder(val);a.append(x)};
    b("Sí","si","prim");b("No","no");if(/uno por uno/.test(e.texto))b("De a uno","uno por uno");if(/ver codigo/.test(e.texto))b("Ver código","ver codigo");t.append(a);
    if(/qué le cambio/.test(e.texto))t.append(h("div","det","O escribí abajo qué le cambio (podés sumar «ejemplo: 15.000; 21 => $ 18.150»)."));
    pregunta=t;document.body.classList.remove("trabajando");$("#texto").placeholder="Respondé o decí qué cambiar…";$("#fase").textContent=CANDADO;aLaVista(t)},
  respondido(e){if(pregunta){pregunta.querySelector(".acciones")?.remove();pregunta.append(h("div","det","Respondiste: "+e.texto));pregunta=null}document.body.classList.toggle("trabajando",ocupado);$("#texto").placeholder="Pedile algo a OCTOPUS…"}
};
// conectar Groq con el celular (solo OCTOPUS): QR con una dirección de este equipo; la clave viene cifrada desde el teléfono
manejar.qr=async e=>{burbuja=null;document.querySelector("#qr")?.remove();const t=poner(h("div","tarjeta"));t.id="qr";t.append(h("div","tit","Conectar Groq con el celular"),h("div","","Escaneá con la cámara, estando en el mismo Wi-Fi. Vence en 5 minutos."));
  if(!window.qrcode)await new Promise((si,no)=>{const s=document.createElement("script");s.src="qr.js";s.onload=si;s.onerror=no;document.head.append(s)});
  const q=qrcode(0,"M");q.addData(e.texto);q.make();const n=q.getModuleCount(),N="http://www.w3.org/2000/svg",v=document.createElementNS(N,"svg");v.setAttribute("viewBox",`-4 -4 ${n+8} ${n+8}`);v.setAttribute("class","qr");v.setAttribute("role","img");v.setAttribute("aria-label","Código QR para conectar Groq");
  let d="";for(let y=0;y<n;y++)for(let x=0;x<n;x++)if(q.isDark(y,x))d+=`M${x} ${y}h1v1h-1z`;const f=document.createElementNS(N,"rect");for(const [k,x] of [["x",-4],["y",-4],["width",n+8],["height",n+8],["fill","#fff"]])f.setAttribute(k,x);
  const p=document.createElementNS(N,"path");p.setAttribute("d",d);p.setAttribute("fill","#000");v.append(f,p);t.append(v);abajo()};
const chapa=si=>{let c=$("#privado");if(!si){c?.remove();return}if(c)return;c=h("button","chip");c.id="privado";c.title="No guardo esta charla. Tocá para salir y borrarla";c.append("Modo privado · salir");c.onclick=()=>{if(!ocupado)orden("salir del modo privado")};$("#cerebro").after(c)};
manejar.privado=e=>{chapa(e.si);if(!e.si){feed.textContent="";burbuja=null;planActual=null;escribiendo=null}};
manejar.conectado=()=>{document.querySelector("#qr")?.remove();document.querySelector("#sinIA")?.remove();$("#claveIA")?.remove();cargarProgs()};
const CANDADO="El candado quiere decir que espero tu permiso: no hago nada hasta que contestes.";
/* la tarjeta con los botones tiene que quedar entera a la vista, arriba de OCTO: el lugar de abajo se mide, no se supone */
const aLaVista=t=>requestAnimationFrame(()=>requestAnimationFrame(()=>t.isConnected&&t.scrollIntoView({block:"end"})));
new ResizeObserver(()=>{document.documentElement.style.setProperty("--abajo",$("#abajo").offsetHeight+"px");if(pregunta)aLaVista(pregunta);else if(permiso)aLaVista(permiso.t)}).observe($("#abajo"));
/* permisos que no nacen en la charla: una IA conectada (Claude), apagar, cambiar el sistema */
function verPermiso(p){if(permiso&&(!p||p.id!==permiso.id)){const {t,si}=permiso;permiso=null;t.querySelector(".acciones")?.remove();t.append(h("div","det",si||"Ya no espera respuesta. No se hizo nada."));t.classList.remove("pregunta");if(!pregunta){reposo();OC.gesto("");if(!plazo)OC.pose(base);if(!ocupado)$("#fase").textContent=""}}
  permisoYa=p?p.id:"";if(!p||permiso)return;const t=poner(h("div","tarjeta pregunta"));burbuja=null;t.append(h("div","tit","Necesito tu permiso"),h("div","",p.action),h("div","det",/^OCTOPUS/.test(p.who)?"Lo pide "+p.who+".":"Lo pide «"+p.who+"», una IA conectada a esta computadora."),h("div","",p.reason||""),h("div","det",(p.risk||"").replace(/^Lo pide una IA conectada por MCP\. /,"")));
  const a=h("div","acciones"),b=(x,v,c)=>{const k=h("button","boton "+(c||""),x);k.onclick=()=>decidir(v);a.append(k)};b("Sí, por esta vez","allow","prim");b("No","deny");
  if(p.code){const k=h("button","boton","Ver código");k.onclick=async()=>{k.disabled=true;const r=await fetch("/api/permissions/code",{headers:{[CAB]:TOKEN||""},cache:"no-store"}).then(x=>x.json()).catch(()=>({}));a.before(h("pre","codigo",r.codigo||"No lo pude leer."));aLaVista(t)};a.append(k)}
  t.append(a);permiso={id:p.id,t,si:""};forma("alerta");OC.gesto("pide");if(!pregunta)$("#fase").textContent=CANDADO;aLaVista(t)}
async function decidir(v){const q=permiso;if(!q)return;q.t.querySelectorAll(".acciones button").forEach(b=>b.disabled=true);const r=await api2("/api/permissions/decision",{id:q.id,decision:v});q.si=r&&r.error?"No llegó a tiempo: el pedido ya había vencido. No se hizo nada.":v==="allow"?"Respondiste: sí.":"Respondiste: no.";if(permiso===q)verPermiso(null)}
function responder(t){api("/respuesta",{texto:t})}
/* el clip: el dueño elige un archivo de los suyos y queda puesto para preguntar varias veces, hasta que lo saca */
let adjunto="";const LEE=/\.(pdf|docx?|xls[xm]?|csv|txt|md|dxf|html?|json|xml|log|ini|py|js|c|sh)$/i;
function adjuntar(r){adjunto=r;const a=$("#adjunto");a.hidden=!r;a.textContent="";if(r){const x=h("button","boton peq","Sacarlo");x.onclick=()=>adjuntar("");a.append(h("span","","Archivo: "+r.split("/").pop()),x);$("#texto").placeholder="¿Qué querés saber de este archivo?";$("#texto").focus()}else $("#texto").placeholder="Pedile algo a OCTOPUS…"}
async function elegirArchivo(){if($("#elegirArchivo")){$("#elegirArchivo").remove();return}const t=h("div","tarjeta");t.id="elegirArchivo";const c=h("div","cabeza"),x=h("button","boton peq","Cerrar"),i=h("input"),l=h("div","lista");x.onclick=()=>t.remove();c.style.cssText="display:flex;justify-content:space-between;align-items:center";c.append(h("div","tit","¿Qué archivo leo?"),x);i.placeholder="Buscar por nombre…";i.setAttribute("aria-label","Buscar por nombre");t.append(c,h("div","det","PDF, Word, Excel, planos DXF y texto, de tu carpeta o de un pendrive. Los más nuevos, primero."),i,l);poner(t);aLaVista(t);i.focus();
  const r=await api("/archivos"),todos=(r.archivos||[]).filter(a=>LEE.test(a)),ver=()=>{const q=i.value.toLowerCase();l.textContent="";const v=todos.filter(a=>a.toLowerCase().includes(q)).slice(0,40);if(!v.length)l.append(h("div","det",todos.length?"No hay ninguno con ese nombre.":"No encontré documentos en tu carpeta. Copialos ahí con Archivos, o enchufá el pendrive donde están."));
    for(const a of v){const b=h("button","uno",a.split("/").pop());b.append(h("small","",a.replace("/home/persona/","Mi carpeta/").replace("/media/","Pendrive ").replace(/\/[^/]*$/,"")));b.onclick=()=>{t.remove();adjuntar(a)};l.append(b)}aLaVista(t)};i.oninput=ver;ver()}
async function enviar(){let t=$("#texto").value.trim();if(!t&&!(adjunto&&!pregunta))return;$("#texto").value="";ajustar();
  const suelta=!BANCO&&/^\S+$/.test(t)&&claveEn(t);if(suelta)t="clave "+suelta.clave;      /* pegó la clave directo en la charla */
  if(pregunta&&!suelta)return responder(t);
  if(adjunto&&!suelta&&!/^(fren[aá]|par[aá]|basta)/i.test(t))t=`archivo="${adjunto}" ${t}`;
  if(permiso&&/^(s[ií]|no|dale|permitir|rechazar)[.!]*$/i.test(t))return decidir(/^(s|d|p)/i.test(t)?"allow":"deny");
  if(ocupado&&!BANCO){if(/^(fren[aá]|par[aá]|cort[aá]|basta|cancel[aá])(r|lo)?[.!]*$/i.test(t))return $("#cortar").click();cola.push(t);return verCola()}
  const r=await api("/orden",{texto:t});if(r.error){if(/trabajando/.test(r.error)){cola.push(t);verCola();setTimeout(soltarCola,4000)}else poner(h("div","ia",r.error))}}
async function escuchar(){for(;;){try{const r=await api("/eventos?desde="+desde+(BANCO?"":"&permiso="+encodeURIComponent(permisoYa)));
  for(const e of r.eventos){desde=e.n+1;(manejar[e.tipo]||(()=>{}))(e);pulpo(e)}enVivo=true;if("permiso" in r)verPermiso(r.permiso);if(!r.ocupado&&ocupado){trabajando(false);if(!pregunta){reposo();if(!plazo)OC.pose("quieto")}}}catch(err){await new Promise(z=>setTimeout(z,1500))}}}
function ajustar(){const t=$("#texto");t.style.height="auto";t.style.height=Math.min(t.scrollHeight,160)+"px"}
$("#texto").addEventListener("input",()=>{ajustar();$("#fiesta")?.remove()});
$("#texto").addEventListener("keydown",e=>{if(e.key==="Enter"&&!e.shiftKey){e.preventDefault();enviar()}});
$("#enviar").onclick=enviar;
$("#abrirProgs").onclick=()=>{cargarProgs();$("#lado").classList.add("abierto")};$("#cerrarProgs").onclick=()=>$("#lado").classList.remove("abierto");
function orden(t){$("#lado").classList.remove("abierto");api("/orden",{texto:t})}
/* agregar una clave de IA: para qué sirve, la página exacta para crearla y dónde pegarla. La abre la llavecita de arriba, la tarjeta «Falta conectar una IA» o pedirlo en la charla */
const IAS={groq:{n:"Groq",ini:/gsk_[A-Za-z0-9]{20,200}/,ej:"gsk_…",det:"Gratis y sin tarjeta. Entrás con tu cuenta de Google o con tu mail."},openrouter:{n:"OpenRouter",ini:/sk-or-[A-Za-z0-9_-]{20,200}/,ej:"sk-or-…",det:"Otra opción gratis, con modelos de varias empresas. Sirve si Groq no te anda."}};
const claveEn=t=>{for(const k in IAS){const m=t.match(IAS[k].ini);if(m)return{ia:k,clave:m[0]}}return null};
function tarjetaClave(){$("#lado").classList.remove("abierto");$("#claveIA")?.remove();$("#sinIA")?.remove();const t=h("div","tarjeta");t.id="claveIA";const c=h("div","cabeza"),x=h("button","boton peq","Cerrar");x.onclick=()=>{t.remove();cargarProgs()};c.append(h("div","tit","Agregar una clave de IA"),x);
  t.append(c,h("div","","¿Para qué? OCTOPUS ya piensa solo, sin internet, con la IA de este equipo. Con una clave suma una IA mucho más grande: entiende mejor cuando le hablás en criollo y te escribe programas (en Python) más difíciles."),h("div","det","Es opcional. Cuando la usa, lo que le pedís viaja por internet a esa empresa. Si no hay internet, sigue la de este equipo."));
  let ia="groq";const op=h("div","elegir");t.append(op);const ol=h("ol","pasos"),p1=h("li"),p2=h("li"),p3=h("li");ol.append(p1,p2,p3);t.append(ol);
  const abrir=h("button","boton prim"),det=h("div","det"),inp=h("input"),av=h("div","det mal"),ya=h("button","boton prim","Conectar");inp.type="password";inp.autocomplete="off";inp.id="pegarClave";inp.setAttribute("aria-label","Pegá la clave acá");
  abrir.onclick=async()=>{av.textContent="";const r=await api2("/api/apps/launch",{app:"clave-"+ia});if(r&&r.error)av.textContent="No pude abrir el navegador. Entrá vos a "+(ia==="groq"?"console.groq.com/keys":"openrouter.ai/settings/keys")};
  const mandar=()=>{const k=claveEn(inp.value.trim());if(!k){av.textContent=/^xai-/.test(inp.value.trim())?"Esa clave es de Grok, la IA de X. OCTOPUS usa Groq, con «q» al final: es otra empresa.":"Esa no parece una clave. La de Groq empieza con gsk_ y la de OpenRouter con sk-or-. Fijate de copiarla entera.";return}inp.value="";t.remove();api("/orden",{texto:"clave "+k.clave})};
  ya.onclick=mandar;inp.onkeydown=e=>{if(e.key==="Enter")mandar()};inp.addEventListener("paste",()=>setTimeout(()=>{if(claveEn(inp.value.trim()))mandar()},0));
  const poner2=()=>{op.textContent="";for(const k in IAS){const b=h("button","boton peq"+(k===ia?" elegida":""),IAS[k].n+(k==="groq"?" (recomendada)":""));b.setAttribute("aria-pressed",k===ia);b.onclick=()=>{ia=k;poner2()};op.append(b)}
    abrir.textContent="Crear mi clave en "+IAS[ia].n;det.textContent=IAS[ia].det;inp.placeholder=IAS[ia].ej;p1.textContent="Abrí la página y entrá con tu cuenta.";p1.append(det,abrir);p2.textContent=ia==="groq"?"Tocá «Create API Key», ponele cualquier nombre y copiá la clave que aparece. Se muestra una sola vez.":"Tocá «Create Key», ponele cualquier nombre y copiá la clave que aparece. Se muestra una sola vez.";p3.textContent="Pegala acá. No se la pases a nadie.";const f=h("div","pegar");f.append(inp,ya);p3.append(f,av)};poner2();
  const o=h("div","otras");o.append(h("span","det","¿Más cómodo de otra forma?"));for(const [n,q] of [["Con el celular (Groq)","conectar groq"],["Desde un pendrive","buscar clave en el pendrive"]]){const b=h("button","boton peq",n);b.onclick=()=>{t.remove();api("/orden",{texto:q})};o.append(b)}t.append(o);
  $("#feed").append(t);t.scrollIntoView({block:"end"});return t}
const api2=(r,c)=>fetch(r,{method:"POST",headers:{[CAB]:TOKEN||"","Content-Type":"application/json"},body:JSON.stringify(c)}).then(x=>x.json()).catch(()=>({error:1}));
manejar.clave=()=>tarjetaClave();
/* mientras la IA de este equipo carga, mira cada 20 s y avisa acá cuando quedó lista: antes había que adivinar */
let sinCerebro=0,mirarCerebro=0;
function cerebroListo(s,desp){clearTimeout(mirarCerebro);if(s.cerebro==="sin IA"){if(desp)sinCerebro=1;mirarCerebro=setTimeout(()=>ocupado?cerebroListo(s,desp):cargarProgs(),20000)}else if(sinCerebro){sinCerebro=0;if(!$("#bienvenida"))poner(h("div","tarjeta","✓ El cerebro ya cargó. Pedime lo que quieras, también sin internet."))}}
async function cargarProgs(){const s=await api("/estado");if(!conocidos)conocidos=new Set((s.programas||[]).map(x=>x.id));if(s.potencia)document.body.classList.add(s.potencia);const lo=s.local||{},desp=s.cerebro==="sin IA"&&/^(cargando|preparando)$/.test(lo.estado||"");$("#cerebro").textContent=(desp?"Despertando el cerebro…":s.cerebro==="IA local"?"IA local, sin internet":s.cerebro)+" · v"+String(s.version).replace(/-alpine.*/,"");if($("#llave"))$("#llave").lastChild.data=s.cerebro==="IA externa"?"Clave de IA ✓":"Agregar clave de IA";$("#cerebro").title=lo.modelo?`${lo.modelo} (${lo.donde}): ${lo.motivo}`:lo.motivo||"";adaptar(s);if(!BANCO)chapa(s.privado);if(!BANCO)cerebroListo(s,desp);const c=$("#progs");c.textContent="";
  if(!BANCO&&s.cerebro==="sin IA"&&!desp&&!$("#sinIA")&&!$("#claveIA")&&!$("#qr")){const t=h("div","tarjeta");t.id="sinIA";t.append(h("div","tit","Falta conectar una IA"),h("div","","Elegí la forma más cómoda. Es una sola vez. Mientras tanto ya podés pedirme: cuánta memoria tengo, poné el volumen al 50, instalame la impresora o prendé el bluetooth."));
    const op=(ti,de,bo,fn)=>{const o=h("div","opcion"),d=h("div");d.append(h("b","",ti),h("div","det",de));const b=h("button","boton prim",bo);b.onclick=fn;o.append(d,b);t.append(o);return o};
    op("Una que anda sin internet","Se baja una vez, queda en este equipo y nada de lo que escribís sale de acá. Elijo la que mejor le va a esta máquina.","Bajar",()=>{t.remove();api("/orden",{texto:"bajar cerebro"})});
    op("Una más capaz, por internet","Te entiende mejor y escribe programas más difíciles. Es gratis para empezar: te llevo a la página y pegás una clave.","Agregar clave",()=>{t.remove();tarjetaClave()});
    $("#feed").append(t)}else if(s.cerebro!=="sin IA"||desp)$("#sinIA")?.remove();
  if(!s.trabajo)$("#aMedias")?.remove();else if(!$("#aMedias")&&!ocupado&&!pregunta){const t=poner(h("div","tarjeta"));t.id="aMedias";t.append(h("div","tit","Quedó un trabajo a medias"),h("div","",s.trabajo));
    const a=h("div","fila"),si=h("button","boton prim","Seguir"),no=h("button","boton","Dejarlo");si.onclick=()=>orden("seguí");no.onclick=()=>{t.remove();orden("olvidá el trabajo")};a.append(si,no);t.append(a)}
  if(!s.programas.length)c.append(h("div","vacio","Todavía no hay programas. Pedile uno."));
  s.programas.forEach(p=>{const v=p.ventana||{},el=h("div","prog"),i=h("div","icono",v.icono||"⌘"),b=h("div");b.style.flex="1";
    b.append(h("div","nom",v.titulo||p.id),h("div","ds",`${p.descripcion}${p.origen?p.origen==="plantilla"?" · 📋 plantilla":" · 🧠 escrito para vos":""} · v${p.version}${p.ejemplos?` · ${p.ejemplos} ejemplos`:""}`));
    const f=h("div");(v.campos||[]).forEach(cp=>{if(cp.tipo==="tabla"){const g=h("fieldset","campo"),t=octoTabla(cp);t.dataset.id=cp.id;g.append(h("legend","",cp.etiqueta),t);f.append(g);return}const l=h("label","campo");l.append(h("span","",cp.etiqueta));let inp;
      if(cp.tipo==="opcion"){inp=h("select");cp.opciones.forEach(o=>inp.append(new Option(o,o)))}else if(cp.tipo==="si_no"){inp=h("select");["si","no"].forEach(o=>inp.append(new Option(o,o)))}
      else{inp=h("input");inp.placeholder=cp.ejemplo?("Ej.: "+cp.ejemplo):""}inp.dataset.id=cp.id;l.append(inp);f.append(l)});
    let arch=null;
    if((p.capacidades||"").includes("archivo")){const l=h("label","campo");l.append(h("span","","Archivo"));arch=BANCO?h("input"):h("select");
      if(BANCO)arch.placeholder="Ruta del archivo";else{arch.append(new Option("Elegí un archivo…",""));api("/archivos").then(r=>(r.archivos||[]).forEach(a=>arch.append(new Option(a.replace("/home/persona/",""),a))))}
      l.append(arch);f.append(l)}
    const fila=h("div","fila"),bt=(t,fn,cls)=>{const x=h("button","boton peq "+(cls||""),t);x.onclick=fn;fila.append(x)};
    if(p.interfaz)bt("Ventana",()=>abrirVentana(p),"prim");
    bt(v.texto_boton||"Usar",()=>orden("usar "+p.id+" "+[...f.querySelectorAll("[data-id]")].map(x=>x.valor?x.valor():x.value.trim()).join("; ")+(arch&&arch.value.trim()?` archivo="${arch.value.trim()}"`:"")),"prim");
    bt("Mejorar",()=>{$("#lado").classList.remove("abierto");$("#texto").value="mejorá "+p.id+": ";$("#texto").focus()});
    bt("Ver código",()=>orden("ver codigo "+p.id));if(p.ejemplos)bt("Probar ejemplos",()=>orden("probar "+p.id));
    if(p.anterior)bt("Versión anterior",()=>orden("version anterior "+p.id));
    b.append(f,fila);el.append(i,b);c.append(el)})}
function abrirVentana(p){$("#lado").classList.remove("abierto");$("#ventanaApp")?.remove();
  const fondo=h("div","");fondo.id="ventanaApp";const caja=h("div","caja-app"),cab=h("div","cab-app"),f=document.createElement("iframe");
  f.setAttribute("sandbox","allow-scripts");f.setAttribute("referrerpolicy","no-referrer");f.title=(p.ventana||{}).titulo||p.id;f.src=BASE+"/app/"+encodeURIComponent(p.id);
  const x=h("button","boton peq","Cerrar");cab.append(h("b","",f.title),x);caja.append(cab,f);fondo.append(caja);document.body.append(fondo);
  const oir=async e=>{if(e.source!==f.contentWindow||!e.data||!["usar","guardar","leer","excel"].includes(e.data.octopus))return;const q=e.data.octopus;let r;
    if(q==="usar")r=await api("/app/usar",{nombre:p.id,datos:Array.isArray(e.data.datos)?e.data.datos.slice(0,20).map(String):[]});
    else if(q==="excel"){r=confirm("¿Guardo la planilla en la carpeta Programas?")?await api("/app/excel",{nombre:p.id,datos:String(e.data.datos)}):{ok:false};if(r&&r.ok)alert("Guardada en Programas: "+r.salida)}
    else r=await api("/app/datos",{nombre:p.id,...q==="guardar"?{datos:String(e.data.datos)}:{}});
    f.contentWindow.postMessage({id:String(e.data.id||""),ok:!!(r&&r.ok),salida:String((r&&r.salida)||"")},"*")};
  addEventListener("message",oir);x.onclick=()=>{removeEventListener("message",oir);fondo.remove()}}
const SR=window.SpeechRecognition||window.webkitSpeechRecognition;
if(SR){const m=$("#mic");m.hidden=false;let rec=null;m.onclick=()=>{if(rec){rec.stop();return}rec=new SR();rec.lang="es-AR";rec.interimResults=true;m.classList.add("oye");
  rec.onresult=e=>{$("#texto").value=[...e.results].map(r=>r[0].transcript).join("");ajustar()};rec.onend=()=>{m.classList.remove("oye");rec=null};rec.start()}}
cargarProgs();escuchar();
if(!BANCO){
/* cada pantalla tiene su ventana: si ya está abierta, viene al frente. Antes cambiaba esta y quedaban dos iguales */
document.addEventListener("click",async e=>{const a=e.target.closest&&e.target.closest("a[href]"),v=a&&{"ia.html":"ia","brazos.html":"brazos","index.html":"panel"}[a.getAttribute("href")];if(!v||e.defaultPrevented)return;e.preventDefault();const r=await fetch("/api/apps/launch",{method:"POST",headers:{"X-Octopus-Token":TOKEN||"","Content-Type":"application/json"},body:JSON.stringify({app:v})}).catch(()=>0);if(!r||!r.ok)location.href=a.href});
const l=h("button","boton");l.id="llave";l.title="Suma una IA más grande, gratis";const g=h("span","llavecita");g.setAttribute("aria-hidden","true");l.append(g,"Agregar clave de IA");l.onclick=tarjetaClave;$("header").insertBefore(l,$("#abrirProgs"));$("#clip").hidden=false;$("#clip").onclick=elegirArchivo;const mal=h("button","boton","Algo anda mal");mal.title="Arma un informe de la falla, sin claves ni datos tuyos. No se manda a ningún lado";mal.onclick=()=>{if(!ocupado&&!pregunta)orden("algo anda mal")};$("header").insertBefore(mal,$("#abrirProgs"));for(const [t,u] of [["Brazos","brazos.html"],["Panel","index.html"]]){const a=h("a","boton",t);a.href=u;$("header").insertBefore(a,$("#abrirProgs"))}if(/programas/.test(location.search)){$("#lado").classList.add("abierto");document.title="OCTOPUS — Mis programas"}}
