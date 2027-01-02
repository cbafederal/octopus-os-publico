/* Los brazos de OCTO: cada uno se enciende con la información que ya tiene. Los datos los escribe octo_brazos.py; acá solo se muestran y se mandan los pedidos del dueño. */
const $=s=>document.querySelector(s),NS="http://www.w3.org/2000/svg";let TOKEN="",firma="",elegido=0,espera=0,E=null;
{const f=new URLSearchParams(location.hash.slice(1));try{if(f.get("t"))localStorage.setItem("octo_t",f.get("t"));TOKEN=localStorage.getItem("octo_t")}catch(e){TOKEN=f.get("t")}if(location.hash)history.replaceState(null,"",location.pathname)}
const h=(t,c,x)=>{const e=document.createElement(t);if(c)e.className=c;if(x!=null)e.textContent=x;return e},el=(t,a,p)=>{const e=document.createElementNS(NS,t);for(const k in a)e.setAttribute(k,a[k]);if(p)p.append(e);return e};
const api=c=>fetch("/api/brazos",{method:c?"POST":"GET",headers:{"X-Octopus-Token":TOKEN||"","Content-Type":"application/json"},body:c?JSON.stringify(c):undefined,cache:"no-store"}).then(r=>r.json());
const pedir=c=>{firma="";return api(c).then(()=>setTimeout(mirar,900))},gb=m=>m>=1000?(m/1000).toFixed(1).replace(".",",")+" GB":m+" MB";
const boton=(t,fn,prim)=>{const b=h("button","boton peq"+(prim?" prim":""),t);b.onclick=()=>{b.disabled=true;fn()};return b};
const LIV=(navigator.hardwareConcurrency||2)<3,QUIETO=matchMedia("(prefers-reduced-motion:reduce)").matches;if(LIV||QUIETO)document.body.classList.add("quieto");
/* ---------- el pulpo es el dibujo de Nicolás (arte/armar-brazos.py): cada brazo está apagado hasta que tiene información, y la luz avanza del cuerpo a la punta ---------- */
/* brazo: punto del dibujo (sobre 1000x620) y dónde va su nombre */
const G=[[1,216,189,150,130,-1],[5,216,413,130,372,-1],[7,333,520,170,540,-1],[3,424,476,330,600,-1],[2,771,225,850,130,1],[6,796,451,870,372,1],[8,765,518,830,540,1],[4,605,494,670,600,1]];
const V={},svg=$("#brazos"),LUZ={listo:"#7ff0b8",bajando:"#ffd08a",parcial:"#ffd08a",error:"#ffb3a8",vacio:"#ff7d70",pronto:"#9d90b8"},TINTE={listo:[70,235,165],bajando:[255,190,80],parcial:[255,190,80],error:[255,190,80],usa:[110,215,255]};
for(const [n,x,y,a,b,l] of G){const g=el("g",{class:"br",tabindex:0,role:"button"},svg),v=V[n]={n,g,t:0,meta:0,estado:"",usa:false};el("line",{x1:x,y1:y,x2:a,y2:b},g);v.punta=el("circle",{class:"punta",cx:a,cy:b,r:21,stroke:"#1d1433","stroke-width":3},g);v.num=el("text",{class:"num",x:a,y:b+6},g);v.nom=el("text",{x:a+l*30,y:b+7,"text-anchor":l<0?"end":"start"},g);
  const f=()=>{elegido=n;ficha();marcar();if(despierto)miraBrazo(n)};g.onclick=f;g.onkeydown=e=>{if(e.key==="Enter"||e.key===" "){e.preventDefault();f()}}}
const cu=$("#cuerpo").getContext("2d"),lu=$("#luz").getContext("2d");let base=null,mapa=null;
const foto=u=>new Promise(si=>{const i=new Image();i.onload=()=>{const c=document.createElement("canvas");c.width=768;c.height=682;const x=c.getContext("2d",{willReadFrequently:true});x.drawImage(i,0,0,768,682);si(x.getImageData(0,0,768,682))};i.src=u});
Promise.all([foto("brazos-pulpo.webp"),foto("brazos-mapa.png")]).then(([a,b])=>{base=a;mapa=[];const d=b.data;for(let i=0;i<d.length;i+=4)if(d[i+2]>7)mapa.push(i,Math.round(d[i]/25),d[i+1]/255,d[i+2]/255);pintar();if(!antes)requestAnimationFrame(mover)});
function pintar(){if(!base)return;const o=new ImageData(new Uint8ClampedArray(base.data),768,682),l=new ImageData(768,682),D=o.data,L=l.data;
  for(let k=0;k<mapa.length;k+=4){const i=mapa[k],v=V[mapa[k+1]],u=mapa[k+2],f=mapa[k+3];if(!v)continue;const si=v.t>0?Math.max(0,Math.min(1,(v.t-u)*14+.5)):0,g=(D[i]*.35+D[i+1]*.45+D[i+2]*.2),no=(1-si)*f;       // apagado: gris y oscuro
    for(let c=0;c<3;c++)D[i+c]=D[i+c]*(1-no)+(g*.42+[10,8,22][c])*no;
    if(si>0){const T=TINTE[v.usa?"usa":v.estado]||TINTE.listo,b=f*si*(v.usa?.85:.8)*(.35+g/150),fr=v.t<.995&&v.t-u<.05?1.5:1;for(let c=0;c<3;c++)L[i+c]=Math.min(255,T[c]*b*fr);L[i+3]=255}}
  cu.putImageData(o,0,0);lu.putImageData(l,0,0)}
let antes=0;function mover(ms){let sigue=false;if(ms-antes>40){antes=ms;for(const v of Object.values(V)){const d=v.meta-v.t;if(Math.abs(d)>.004){v.t+=QUIETO?d:d*(LIV?.35:.11);sigue=true}else v.t=v.meta}pintar()}else sigue=true;if(sigue)requestAnimationFrame(mover);else antes=0}
function marcar(){for(const v of Object.values(V))v.g.classList.toggle("elegido",v.n===elegido)}
/* ---------- la ficha del brazo tocado ---------- */
const DICE={falta:"",buscando:"Buscando",comprobando:"Comprobando",ordenando:"Ordenando",listo:"Listo",error:"Reintento solo",sin_lugar:"No entra",no_va:"No hace falta"};
function ficha(){const b=E&&E.brazos.find(x=>x.n===elegido),c=$("#ficha");if(!b){c.replaceChildren();return}const l=h("ul");b.partes.forEach(p=>{const i=h("li",p.estado==="listo"?"ok":""),n=h("span","",p.nombre);if(p.nota||p.detalle)n.append(h("small","",p.nota||p.detalle));i.append(n,h("span","",p.estado==="bajando"?p.pct+" %":DICE[p.estado]||gb(p.mb)));l.append(i)});
  const e=b.estado==="pronto"?"Todavía no funciona: llega más adelante.":b.estado==="listo"?"Cargado. Funciona sin internet.":b.estado==="bajando"?`Cargando: ${b.pct} %`:b.estado==="parcial"?`Cargado a medias: ${b.pct} %`:`Le falta energía: ${gb(b.total_mb)}`;
  c.replaceChildren(h("h2","",b.nombre),h("p","",b.para),h("p","",e));if(b.aviso)c.append(h("p","aviso",b.aviso));if(b.partes.length)c.append(l);
  if(!/listo|pronto|bajando/.test(b.estado)){const f=h("div","fila"),hay=E.pendrives.some(x=>x.estado==="brazo");if(hay)f.append(boton("Cargar este primero",()=>pedir({accion:"primero",brazo:b.n}),1));else c.append(h("p","","Primero elegí arriba dónde guardarlo."));c.append(f)}}
/* ---------- dónde se guardan: lo elige el dueño, viendo lo que hay libre y lo que ocupa la descarga ---------- */
let verLugares=false,pide="";
function lugares(s,si){const L=$("#lugares");L.hidden=!si||!s.pendrives.length;if(L.hidden)return;L.replaceChildren(...s.pendrives.map(x=>{
  const c=h("article","tarjeta lugar"+(x.elegido?" este":"")+(x.estado==="no"&&!x.preparar?" no":"")),f=h("div","fila"),pct=x.todo_mb?Math.round(100*x.entra_mb/x.todo_mb):100;c.append(h("h2","",x.nombre));
  if(x.estado==="sacar")c.append(h("p","","Ya lo podés sacar."));
  else if(x.estado==="vaciando"){c.append(h("p","aviso",x.aviso));return c}
  else if(x.estado==="no")c.append(h("p","",x.aviso));
  else{c.append(h("p","",`${gb(x.libre_mb||0)} para usar, de ${gb(x.mb)}`));
    if(x.todo_mb){const b=h("div","barra"),i=h("i");i.style.width=Math.min(100,x.libre_mb?100*x.todo_mb/x.libre_mb:100)+"%";if(pct<100)i.className="falta";b.append(i);c.append(b,h("p","",pct===100?`La descarga ocupa ${gb(x.todo_mb)}: entra toda.`:x.entra_mb?`La descarga ocupa ${gb(x.todo_mb)}: entran ${gb(x.entra_mb)}${x.esencial?", con lo esencial":""}.`:`La descarga ocupa ${gb(x.todo_mb)}: no entra nada más.`))}
    if(x.windows)c.append(h("p","","Uso una sola carpeta, OCTOPUS, y siempre dejo lugar libre para Windows."))}
  if(x.contenido&&x.estado!=="sacar"&&x.id!=="octodata")c.append(h("p","",x.contenido+"."));
  if(pide==="vaciar "+x.huella&&x.huella){c.append(h("p","aviso",`Se borra TODO lo que hay en «${x.nombre}», de ${gb(x.mb)}. ${x.contenido||"No pude ver qué tiene"}. No se puede deshacer. El disco de la computadora no se toca.`));f.append(boton("No, dejalo así",()=>{pide="";dibujar(E)},1),boton(`Sí, borrar «${x.nombre}»`,()=>{pide="";pedir({accion:"vaciar",disco:x.id,id:x.huella})}));c.append(f);return c}
  if(pide===x.id&&x.windows&&x.estado==="libre"){c.append(h("p","aviso","¿Creo la carpeta OCTOPUS en el disco con Windows? No toco ninguna otra cosa."));f.append(boton("No",()=>{pide="";dibujar(E)}),boton("Sí, crear la carpeta",()=>{pide="";pedir({accion:"windows",disco:x.id})},1))}
  else if(pide===x.id&&x.preparar){c.append(h("p","aviso",x.preparar===2?"Se borra esa partición, con lo que tenga adentro. El resto del pendrive y el disco de la computadora no se tocan.":"Uso el espacio libre de este pendrive. Si ahí había algo viejo, se pierde. El disco de la computadora no se toca."));f.append(boton("No",()=>{pide="";dibujar(E)}),boton(x.preparar===2?"Sí, borrarla y preparar":"Sí, preparar",()=>{pide="";pedir({accion:x.preparar===2?"preparar-terminar":"preparar",disco:x.id})},1))}
  else if(x.preparar)f.append(boton("Preparar este pendrive",()=>{pide=x.id;dibujar(E)},1));
  else if(x.elegido)f.append(h("span","usa","Lo estoy usando"));
  else if(x.estado==="libre"||x.estado==="brazo")f.append(boton("Usar este",()=>{if(x.windows&&x.estado==="libre"){pide=x.id;dibujar(E)}else{verLugares=false;pedir({accion:x.windows?"windows":"cargar",disco:x.id})}},!x.windows));
  if(x.huella&&x.estado!=="sacar"&&!pide)f.append(boton("Vaciarlo…",()=>{pide="vaciar "+x.huella;dibujar(E)}));
  else if(x.no_vacia&&x.estado==="no")c.append(h("p","",x.no_vacia));
  if((x.estado==="brazo"||x.ruta)&&x.id!=="octodata")f.append(boton(x.windows?"Dejar de usar":"Sacar",()=>pedir({accion:"sacar",disco:x.id})));
  c.append(f);return c}))}
/* ---------- todo lo demás ---------- */
/* ---------- con todos los brazos cargados abre los ojos: te mira a vos, al brazo que tocás, o piensa mirando para un costado. Sin nadie, a los 20 s queda quieto y solo pestañea ---------- */
let despierto=false,toque=Date.now(),tPest=0,tMira=0;const cara=document.body.classList;
function mira(x,y){const r=$("#agua").getBoundingClientRect(),a=x-(r.left+r.width*.52),b=y-(r.top+r.height*.31),d=Math.hypot(a,b)||1,k=Math.min(1,d/160);for(const [o,lx,ly] of [["#ojo1",.42,.2],["#ojo2",.4,.2]]){$(o).style.setProperty("--mx",(a/d*k*lx).toFixed(2));$(o).style.setProperty("--my",(b/d*k*ly).toFixed(2))}}
function miraBrazo(n){const p=V[n]&&V[n].punta.getBoundingClientRect();if(p)mira(p.left+p.width/2,p.top+p.height/2)}
const pestanea=()=>{cara.add("pestanea");setTimeout(()=>cara.remove("pestanea"),130)};
function parpadeo(){clearTimeout(tPest);tPest=setTimeout(()=>{if(!despierto)return;const solo=Date.now()-toque>20000;cara.toggle("descansa",solo);if(!document.hidden){pestanea();if(Math.random()<.25)setTimeout(pestanea,260)}parpadeo()},Date.now()-toque>60000?9000+Math.random()*9000:2600+Math.random()*3800)}
function paseo(){clearTimeout(tMira);tMira=setTimeout(()=>{if(!despierto)return;if(Date.now()-toque<20000&&Date.now()-toque>2500){const r=$("#agua").getBoundingClientRect();Math.random()<.5?miraBrazo(1+Math.floor(Math.random()*8)):mira(r.left+r.width*(.5+(Math.random()<.5?-.4:.5)),r.top+r.height*(Math.random()<.6?.05:.5))}paseo()},1800+Math.random()*2200)}
function despertar(si){if(si===despierto)return;despierto=si;clearTimeout(tPest);clearTimeout(tMira);if(!si){cara.remove("despierto","pestanea","descansa");return}toque=Date.now();
  setTimeout(()=>{if(!despierto)return;cara.add("despierto");if(QUIETO)return;setTimeout(pestanea,620);setTimeout(pestanea,900);let n=0;const orden=[1,5,7,3,4,8,6,2],ve=()=>{if(!despierto)return;if(n<8){miraBrazo(orden[n++]);setTimeout(ve,230)}else mira(innerWidth/2,innerHeight)};setTimeout(ve,1200);parpadeo();paseo()},900)}
let pm=0;addEventListener("pointermove",e=>{toque=Date.now();if(!despierto)return;cara.remove("descansa");if(!pm)pm=requestAnimationFrame(()=>{pm=0;mira(e.clientX,e.clientY)})},{passive:true});for(const e of ["keydown","pointerdown","focus"])addEventListener(e,()=>{toque=Date.now();cara.remove("descansa")},{passive:true});
function dibujar(s){const p=s.paso;E=s;document.body.classList.toggle("completo",p.tipo==="listo");despertar(p.tipo==="listo");$("#titulo").textContent=p.titulo;$("#texto").textContent=p.texto;$("#cabeza").textContent=s.cabeza;
  const va=s.brazos.filter(b=>b.estado!=="pronto"),tot=va.reduce((a,b)=>a+b.total_mb,0),van=va.reduce((a,b)=>a+b.hecho_mb,0),baja=s.falta_mb&&s.pendrives.some(x=>x.estado==="brazo");
  $("#total").hidden=!baja;$("#total i").style.width=(tot?100*van/tot:0)+"%";$("#falta").textContent=`${gb(van)} de ${gb(tot)}`;
  const bs=$("#botones");bs.replaceChildren();const ELIGE=/cargar|lugar|saco|enchufar|preparando|hecho|error/.test(p.tipo);if(p.tipo==="cargar")bs.append(boton("Ahora no",()=>pedir({accion:"no"})));else if(baja)bs.append(s.pausa?boton("Seguir",()=>pedir({accion:"seguir"}),1):boton("Pausar",()=>pedir({accion:"pausar"})));if(p.tipo==="saco")bs.append(boton("Entendido",()=>pedir({accion:"entendido"})));
  if(!ELIGE&&s.pendrives.length)bs.append(boton(verLugares?"Ocultar los lugares":"Cambiar el lugar",()=>{verLugares=!verLugares;dibujar(s)}));lugares(s,ELIGE||verLugares);
  let cambio=false;for(const b of s.brazos){const v=V[b.n];if(v.estado!==b.estado||v.usa!==b.usando)cambio=true;v.estado=b.estado;v.usa=b.usando;v.meta=b.estado==="listo"?1:b.pct?Math.max(.08,b.pct/100):0;v.g.setAttribute("class",`br ${b.estado}${b.usando?" usa":""}${b.n===s.proximo&&b.estado!=="bajando"?" falta":""}`);v.punta.setAttribute("fill",LUZ[b.estado]);v.num.textContent=b.estado==="listo"?"✓":b.estado==="pronto"?"·":b.pct>0||b.estado==="bajando"?b.pct+"%":"!";v.nom.textContent=b.nombre;
    v.g.setAttribute("aria-label",`${b.nombre}: ${b.estado==="listo"?"cargado":b.estado==="pronto"?"más adelante":b.pct?b.pct+" por ciento":"le falta energía"}`)}
  if(!elegido)elegido=s.proximo||1;marcar();ficha();if(cambio)pintar();if(!antes)requestAnimationFrame(mover);
  const m=s.memoria,f=s.cerebros.some(c=>c.fijo),cab=h("div","renglon"),t=h("div");t.append(document.createTextNode(`Esta máquina tiene ${gb(m.total_mb)} de memoria y ${gb(m.libre_mb)} libres`),h("small","",f?"Usa el cerebro que elegiste vos.":"Elijo solo el mejor que entra, y uso uno por vez."));cab.append(t);if(f)cab.append(boton("Elegir solo",()=>pedir({accion:"cerebro",id:"auto"})));
  $("#cerebros").replaceChildren(cab,...s.cerebros.map(c=>{const r=h("div","renglon"+(c.entra?"":" no")),t=h("div");t.append(h("b","",c.id[0].toUpperCase()+c.id.slice(1).replace("-"," ")),h("small","",c.para+" · "+gb(c.mb)+(c.entra?c.esta?"":" · no está guardado":` · no entra: pide ${gb(c.ram_mb)} de memoria`)));r.append(t);
    if(c.en_uso)r.append(h("span","usa",m.estado==="lista"?"En uso":"Cargando"));else if(c.esta&&c.entra)r.append(boton("Usar",()=>pedir({accion:"cerebro",id:c.id})));return r}))}
async function mirar(){clearTimeout(espera);try{const s=await api();if(s.error||!s.brazos){$("#titulo").textContent="Todavía estoy despertando los brazos";$("#texto").textContent="Tardan unos segundos después de prender."}else{const k=JSON.stringify({...s,memoria:{...s.memoria,libre_mb:s.memoria.libre_mb>>8}});if(k!==firma){firma=k;const i=[...document.querySelectorAll("button")].indexOf(document.activeElement);dibujar(s);if(i>=0){const n=document.querySelectorAll("button")[i];n&&n.focus({preventScroll:true})}}}}catch(e){}
  espera=setTimeout(mirar,document.hidden?6000:1500)}
/* cada pantalla tiene su ventana: si ya está abierta, viene al frente. Antes cambiaba esta y quedaban dos iguales */
document.addEventListener("click",async e=>{const a=e.target.closest&&e.target.closest("a[href]"),v=a&&{"ia.html":"ia","brazos.html":"brazos","index.html":"panel"}[a.getAttribute("href")];if(!v||e.defaultPrevented)return;e.preventDefault();const r=await fetch("/api/apps/launch",{method:"POST",headers:{"X-Octopus-Token":TOKEN||"","Content-Type":"application/json"},body:JSON.stringify({app:v})}).catch(()=>0);if(!r||!r.ok)location.href=a.href});
mirar();
