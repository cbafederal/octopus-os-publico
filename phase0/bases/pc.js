/* Los programas base en la PC: el mismo bases.js del celular, corrido con QuickJS (qjs), sin navegador. Lo llama common/octo_saber.py: un pedido JSON por la entrada, una respuesta JSON por la salida.
 *   entender {texto}  ·  pedido {tipo, ficha}  ·  armar {tipo, texto, modelo, ficha}
 * 'armar' prueba la app antes de darla: la corre acá mismo contra una página de mentira, carga datos y compara el resultado. Autor: Nicolás Bergese. */
/* ---- lo que la app usa de OCTOPUS. Adentro de OCTOPUS se lo pide a la pantalla que la contiene; suelta (un .html que abre cualquier navegador con doble clic), se arregla sola ---- */
const NUM=`numero:t=>{let s=String(t).replace(/[$\\s]|ars|pesos/gi,"");if(!/^-?[\\d.,]+$/.test(s))return NaN;if(s.includes(",")){if(s.split(",").length>2||/\\..*,.*\\./.test(s))return NaN;s=s.replace(/\\./g,"").replace(",",".")}else if(/^-?\\d{1,3}(\\.\\d{3})+$/.test(s))s=s.replace(/\\./g,"");return s===""||s.split(".").length>2?NaN:Number(s)},
plata:n=>(n<0?"- ":"")+"$ "+Math.abs(Math.round(n*100)/100).toFixed(2).replace(".",",").replace(/\\B(?=(\\d{3})+(?!\\d))/g,".")`;
const ADENTRO=`<script>(()=>{const m=(q,d)=>new Promise(r=>{const id=Math.random().toString(36).slice(2),f=e=>{if(e.source===parent&&e.data&&e.data.id===id){removeEventListener("message",f);r(e.data)}};addEventListener("message",f);parent.postMessage({octopus:q,id,datos:d},"*")});
window.octopus={guardar:async d=>(await m("guardar",JSON.stringify(d))).ok,leer:async()=>{const r=await m("leer");return r.ok&&r.salida?JSON.parse(r.salida):null},excel:async(nombre,filas)=>(await m("excel",JSON.stringify({nombre:String(nombre),filas}))).ok,${NUM}}})()<\/script>`;
const SUELTA=k=>`<script>${EXCEL_JS}
(()=>{const K=${JSON.stringify("octopus:"+k)};window.octopus={guardar:async d=>{try{localStorage.setItem(K,JSON.stringify(d));return true}catch(e){alert("Este navegador no me deja guardar los datos.");return false}},leer:async()=>{try{return JSON.parse(localStorage.getItem(K))}catch(e){return null}},
excel:async(n,f)=>{const a=document.createElement("a");a.href=URL.createObjectURL(planilla(f));a.download=(String(n).replace(/[^\\p{L}\\p{N} _-]/gu,"").trim()||"planilla")+".xlsx";a.click();setTimeout(()=>URL.revokeObjectURL(a.href),5000);return true},${NUM}}})()<\/script>`;
const con=(h,p)=>h.replace("</title>","</title>").replace(/<head>/,()=>"<head>"+p);

/* ---- una página de mentira, lo justo para que las apps base corran y se prueben solas ---- */
function pagina(){
  const visto=(n,f,o)=>{for(const h of n.hijos){if(f(h))o.push(h);visto(h,f,o)}return o};
  class Nodo{constructor(t){this.tagName=t.toUpperCase();this.hijos=[];this.className="";this.style={};this.atr={};this._t="";this._v="";this.hidden=false;this.padre=null;this.classList={contains:c=>this.className.split(" ").includes(c),add(){},remove(){}}}
    append(...x){for(let h of x){if(!(h instanceof Nodo)){const n=new Nodo("#t");n._t=String(h);h=n}h.padre=this;this.hijos.push(h)}}setAttribute(k,v){this.atr[k]=v}
    get value(){return this.tagName==="SELECT"?this._v||(this.hijos[0]?this.hijos[0].textContent:""):this._v}set value(v){this._v=String(v)}
    get textContent(){return this._t+this.hijos.map(h=>h.textContent).join("")}set textContent(v){this.hijos=[];this._t=String(v)}get firstChild(){return this.hijos[0]||null}
    querySelectorAll(s){return visto(this,n=>s[0]==="."?n.className.split(" ").includes(s.slice(1)):n.tagName===s.toUpperCase(),[])}remove(){if(this.padre)this.padre.hijos=this.padre.hijos.filter(x=>x!==this)}}
  const a=new Nodo("div");return {document:{createElement:t=>new Nodo(t),getElementById:()=>a},a}}
async function ensayar(html){
  const js=html.match(/<script>([\s\S]*)<\/script><\/body>/)[1],{document}=pagina(),w={},o=(0,eval)("({"+NUM.replace(/\\\\/g,"\\")+"})");let g=null;Object.assign(o,{guardar:async d=>{g=JSON.stringify(d);return true},leer:async()=>g?JSON.parse(g):null,excel:async(n,f)=>{if(!Array.isArray(f)||!f.every(Array.isArray))throw Error("excel mal armado");return true}});
  new Function("document","window","octopus","setTimeout","scrollTo",js)(document,w,o,()=>0,()=>0);await null;await null;await null;await null;
  if(!w.__probar)throw Error("no trae su prueba");w.__probar();return o}

async function atender(q){
  if(q.op==="entender"){const t=q.texto,k=Bases.tipoDe(t);return {pide:Bases.quierePrograma(t),tipo:k,directo:!!k&&Bases.directo(k,t),nopuede:Bases.noPuede(t),toque:Bases.alToque(t)}}
  if(q.op==="pedido")return q.ficha?{sistema:Bases.sistemaCambio(q.ficha),esquema:Bases.esquemaCambio(q.ficha),max:q.ficha.tipo==="planilla"||q.ficha.tipo==="lista"?420:300}:{sistema:Bases.sistema(q.tipo),esquema:Bases.ESQUEMA[q.tipo],max:q.tipo==="planilla"||q.tipo==="lista"?420:300};
  if(q.op==="armar"){let f;try{f=q.ficha?Bases.cambiar(q.ficha,q.modelo||{},q.texto):Bases.completar(q.tipo,q.modelo||{},q.texto)}catch(e){return {error:e.message}}
    const h=Bases.html(f);try{await ensayar(h)}catch(e){return {error:"al probarla falló: "+e.message}}
    const n=x=>(x.columnas||x.campos||[]).map(c=>c.nombre).concat(x.items||[]);let cambio="";if(q.ficha){const a=n(q.ficha),b=n(f),mas=b.filter(x=>!a.includes(x)),men=a.filter(x=>!b.includes(x));cambio=(mas.length?"Agregué: "+mas.join(", ")+". ":"")+(men.length?"Saqué: "+men.join(", ")+". ":"");if(!cambio&&h===Bases.html(q.ficha))return {error:"no entendí qué cambiarle"}}
    return {ficha:f,titulo:f.titulo,icono:Bases.ICONO[f.tipo],descripcion:f.descripcion,explicacion:cambio+Bases.dice(f),adentro:con(h,ADENTRO),suelta:con(h,SUELTA(q.clave||f.titulo)),mismas_columnas:!q.ficha||JSON.stringify(f.columnas)===JSON.stringify(q.ficha.columnas)}}
  return {error:"pedido raro"}}
atender(JSON.parse(std.in.readAsString())).then(r=>{std.out.puts(JSON.stringify(r)+"\n");std.out.flush()},e=>{std.out.puts(JSON.stringify({error:String(e&&e.message||e)})+"\n");std.out.flush()});
