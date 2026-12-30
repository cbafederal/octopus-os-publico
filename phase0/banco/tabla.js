/* Casillero «tabla»: varias filas con columnas (producto, precio, cantidad…). La usan la ventana de cada programa, Mis programas y la IA.
   Viaja como texto: celdas con | y filas con //  →  Cable | 1.500 | 10 // Ficha | 800 | 4   (octo_ar.py lo convierte a una lista).
   Se puede pegar directo desde Excel o LibreOffice. Enter baja de fila y, en la última, agrega otra. */
"use strict";
window.octoTabla=c=>{
  const cols=c.columnas||[],MAX=100,el=(t,k)=>{const e=document.createElement(t);if(k)e.className=k;return e};
  const caja=el("div","tabla"),marco=el("div","tabla-marco"),t=el("table"),cab=el("tr"),cuerpo=el("tbody"),mas=el("button","tabla-mas");
  for(const k of cols){const h=el("th",/^(plata|numero|porcentaje)$/.test(k.tipo)?"num":"");h.scope="col";h.textContent=k.etiqueta||k.id;cab.append(h)}cab.append(el("th"));
  const th=el("thead");th.append(cab);t.append(th,cuerpo);marco.append(t);mas.type="button";mas.textContent="+ Agregar fila";caja.append(marco,mas);
  const ejemplo=String(c.ejemplo||"").split("//").map(f=>f.split("|").map(x=>x.trim()));
  const fila=()=>{if(cuerpo.rows.length>=MAX)return null;const n=cuerpo.rows.length,r=el("tr");
    cols.forEach((k,i)=>{const d=el("td"),x=el("input",/^(plata|numero|porcentaje)$/.test(k.tipo)?"num":"");x.autocomplete="off";x.maxLength=120;x.inputMode=x.className?"decimal":"text";
      x.setAttribute("aria-label",(k.etiqueta||k.id)+", fila "+(n+1));if(ejemplo[n]&&ejemplo[n][i])x.placeholder=ejemplo[n][i];d.append(x);r.append(d)});
    const d=el("td","quitar"),b=el("button");b.type="button";b.textContent="×";b.setAttribute("aria-label","Quitar esta fila");b.tabIndex=-1;
    b.onclick=()=>{r.remove();if(!cuerpo.rows.length)fila()};d.append(b);r.append(d);cuerpo.append(r);mas.disabled=cuerpo.rows.length>=MAX;return r};
  for(let i=0;i<3;i++)fila();
  const celda=(f,k)=>cuerpo.rows[f]&&cuerpo.rows[f].cells[k]&&cuerpo.rows[f].cells[k].querySelector("input");
  mas.onclick=()=>{const r=fila();if(r)r.querySelector("input").focus()};
  t.addEventListener("keydown",e=>{if(e.key!=="Enter"||e.target.tagName!=="INPUT")return;e.preventDefault();
    const f=e.target.closest("tr").sectionRowIndex,k=e.target.closest("td").cellIndex;if(!cuerpo.rows[f+1])fila();const x=celda(f+1,k===cols.length-1?0:k);if(x)x.focus()});
  t.addEventListener("paste",e=>{const s=(e.clipboardData||window.clipboardData).getData("text");if(!/[\t\n]/.test(s.trim())||e.target.tagName!=="INPUT")return;e.preventDefault();
    const f0=e.target.closest("tr").sectionRowIndex,k0=e.target.closest("td").cellIndex;
    s.replace(/\r/g,"").replace(/\n+$/,"").split("\n").forEach((l,i)=>{if(!cuerpo.rows[f0+i]&&!fila())return;l.split("\t").forEach((v,j)=>{const x=celda(f0+i,k0+j);if(x)x.value=v.trim().slice(0,120)})})});
  caja.valor=()=>[...cuerpo.rows].map(r=>[...r.querySelectorAll("input")].map(x=>x.value.trim().replace(/[|;]/g,",").replace(/\/\/+/g,"/"))).filter(f=>f.some(Boolean)).map(f=>f.join(" | ")).join(" // ");
  return caja};
