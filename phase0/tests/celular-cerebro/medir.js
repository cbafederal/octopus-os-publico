// Qué puede el cerebro chico con las bases, medido: node medir.js http://127.0.0.1:PUERTO [solo]   (un llama-server con el modelo definitivo). Los pedidos están dichos como los diría el dueño.
const B=require("../../bases/bases.js"),U=process.argv[2],solo=process.argv[3];
const l=B.llano,cols=f=>l((f.columnas||f.campos||[]).map(c=>c.nombre).join("|")),its=f=>l((f.items||[]).join("|")),tiene=(s,...x)=>x.every(y=>RegExp(y).test(s));
const val=(f,...v)=>B.evaluar(f.resultados[0].formula,Object.fromEntries(f.campos.map((c,i)=>[c.clave,v[i]]))),cerca=(a,b)=>Math.abs(a-b)<.01*Math.abs(b)+.001;
const CASOS=[
["creá una app que calcule el precio con IVA y ganancia","calculadora",f=>f.resultados.length===3],
["haceme una calculadora de descuento del 15%","calculadora",f=>f.campos[1].valor===15],
["necesito una calculadora de 6 cuotas con 40% de recargo","calculadora",f=>f.campos[1].valor===40&&f.campos[2].valor===6],
["quiero una lista de compras con yerba, azúcar, fideos y lavandina","lista",f=>tiene(its(f),"yerba","azucar","fideos","lavandina")&&f.items.length===4],
["armame una lista para el viaje a Carlos Paz: malla, protector solar, reposera, conservadora","lista",f=>tiene(its(f),"malla","protector","reposera","conservadora")],
["haceme una lista de tareas del local","lista",f=>f.items.length<=3],
["creá una lista del super con precios y que sume el total: leche, pan, queso","lista",f=>f.precio&&tiene(its(f),"leche","pan","queso")],
["haceme una planilla de clientes con nombre, teléfono, equipo que compró y saldo","planilla",f=>tiene(cols(f),"nombre","telefono","equipo","saldo")&&f.columnas.length===4],
["quiero un excel para registrar las ventas del día: vendedor, producto, forma de pago e importe","planilla",f=>tiene(cols(f),"vendedor","producto","pago","importe")&&f.columnas.find(c=>/mporte/.test(c.nombre)).tipo==="plata"],
["planilla de turnos con fecha, hora, cliente y motivo","planilla",f=>tiene(cols(f),"fecha","hora","cliente","motivo")&&f.columnas[0].tipo==="fecha"],
["una planilla para el gimnasio, con ejercicio, series, repeticiones y peso","planilla",f=>tiene(cols(f),"ejercicio","series","repeticiones","peso")],
["haceme un registro de entrada y salida de los empleados con nombre, hora de entrada y hora de salida","planilla",f=>tiene(cols(f),"nombre","entrada","salida")],
["planilla de alquileres: inquilino, mes, importe y si pagó","planilla",f=>tiene(cols(f),"inquilino","mes","importe","pag")],
["necesito controlar el stock de fundas","stock",f=>f.columnas.length===4],
["armame un control de stock de celulares con marca, modelo y color","stock",f=>tiene(cols(f),"marca","modelo","color","cantidad","precio")],
["haceme un inventario del depósito con ubicación y proveedor","stock",f=>tiene(cols(f),"ubicacion","proveedor")],
["quiero anotar los gastos de la casa: luz, gas, agua y comida","cuentas",f=>f.clase==="gastos"&&tiene(l(JSON.stringify(f.columnas)),"luz","gas","agua","comida")],
["haceme un excel con debe y haber para el kiosco","cuentas",f=>f.clase==="debe_y_haber"],
["creá una app para anotar quién me debe plata","cuentas",f=>f.clase==="deudas"],
["quiero llevar la caja del local, lo que entra y lo que sale","cuentas",f=>f.clase==="entradas_y_salidas"],
["haceme presupuestos para mis clientes con iva","presupuesto",f=>f.iva===21],
["armame una app de presupuestos de instalación de cámaras, sin iva","presupuesto",f=>f.iva===0],
["creá una calculadora de litros de pintura: ancho y alto de la pared y cuántos metros rinde el litro","calculadora",f=>f.campos.length===3&&cerca(val(f,4,3,10),1.2)],
["haceme una calculadora de consumo eléctrico: watts, horas por día y precio del kwh, que me diga el gasto por mes","calculadora",f=>f.campos.length===3&&cerca(val(f,1000,2,100),6000)],
["calculadora de área de un triángulo con base y altura","calculadora",f=>cerca(val(f,10,4),20)],
["necesito una calculadora de velocidad: kilómetros y horas","calculadora",f=>cerca(val(f,100,2),50)],
["calculadora de comisión: ventas del mes y porcentaje de comisión","calculadora",f=>cerca(val(f,100000,5),5000)],
["haceme una calculadora de pasar pulgadas a centímetros","calculadora",f=>cerca(val(f,10),25.4)],
["creá una calculadora de grados celsius a fahrenheit","calculadora",f=>cerca(val(f,100),212)],
["calculadora de cuántas cajas necesito: unidades y unidades por caja","calculadora",f=>cerca(val(f,100,20),5)],
];
const CAMBIOS=[
["planilla",{titulo:"Clientes",columnas:[{nombre:"Nombre",tipo:"texto"},{nombre:"Teléfono",tipo:"texto"},{nombre:"Saldo",tipo:"plata"}]},"agregale una columna de mail",f=>tiene(cols(f),"nombre","telefono","saldo","mail|correo|email")&&f.columnas.length===4],
["planilla",{titulo:"Clientes",columnas:[{nombre:"Nombre",tipo:"texto"},{nombre:"Teléfono",tipo:"texto"},{nombre:"Saldo",tipo:"plata"}]},"sacale el teléfono",f=>tiene(cols(f),"nombre","saldo")&&f.columnas.length===2],
["lista",{titulo:"Compras",items:["Yerba","Azúcar"],cantidad:false,precio:false},"sumale café y galletitas",f=>tiene(its(f),"yerba","azucar","cafe","galletitas")&&f.items.length===4],
["stock",{titulo:"Stock",otras_columnas:[{nombre:"Marca",tipo:"texto"}]},"agregale el proveedor",f=>tiene(cols(f),"marca","proveedor")],
["presupuesto",{titulo:"Presupuestos",iva:21},"ponele de título Trabajos de electricidad",f=>/electricidad/i.test(f.titulo)&&f.iva===21],
["cuentas",{titulo:"Gastos",clase:"gastos",categorias:["Luz","Gas"]},"agregá la categoría Internet",f=>tiene(l(JSON.stringify(f.columnas)),"luz","gas","internet")]];
/* pedidos nuevos: se escribieron después de ajustar. La primera vez dieron 13 de 18, y esa es la medida honesta; lo que falló se corrigió después */
const NUEVOS=[
["haceme una lista con lo que tengo que llevar a la reparación: cargador, funda, caja y factura","lista",f=>tiene(its(f),"cargador","funda","caja","factura")],
["necesito una planilla para las reparaciones con cliente, equipo, falla, fecha de ingreso y precio","planilla",f=>tiene(cols(f),"cliente","equipo","falla","ingreso","precio")&&f.columnas.length===5],
["armame un excel de proveedores: razón social, cuit, rubro, teléfono","planilla",f=>tiene(cols(f),"razon","cuit","rubro","telefono")],
["creá una planilla de temperatura de la heladera con fecha, hora y grados","planilla",f=>tiene(cols(f),"fecha","hora","grados")],
["quiero una tabla de socios del club con número de socio, nombre, categoría y cuota","planilla",f=>tiene(cols(f),"numero","nombre","categoria","cuota")],
["haceme un stock de repuestos con código y estante","stock",f=>tiene(cols(f),"codigo","estante")],
["necesito un inventario de herramientas","stock",f=>f.columnas.length===4],
["registrar los gastos del auto: nafta, seguro, patente y arreglos","cuentas",f=>tiene(l(JSON.stringify(f.columnas)),"nafta","seguro","patente","arreglos")],
["haceme una app para llevar lo que me deben los vecinos","cuentas",f=>f.clase==="deudas"],
["presupuestos de carpintería con iva del 10,5","presupuesto",f=>f.iva===10.5],
["calculadora de promedio de tres notas","calculadora",f=>cerca(val(f,6,8,10),8)],
["haceme una calculadora de volumen de una pileta: largo, ancho y profundidad","calculadora",f=>cerca(val(f,8,4,1.5),48)],
["calculadora de rendimiento: kilómetros recorridos y litros cargados","calculadora",f=>cerca(val(f,500,40),12.5)],
["necesito una calculadora de hectáreas a metros cuadrados","calculadora",f=>cerca(val(f,2),20000)],
["creá una calculadora de costo por unidad: costo total y cantidad de unidades","calculadora",f=>cerca(val(f,1000,20),50)],
["haceme una calculadora de interés simple con capital, tasa anual y años","calculadora",f=>cerca(val(f,1000,10,2),200)||cerca(val(f,1000,10,2),1200)],
["calculadora de cuántos ladrillos necesito: metros cuadrados de pared y ladrillos por metro","calculadora",f=>cerca(val(f,10,60),600)],
["haceme una calculadora de tiempo de descarga: gigas y megabits por segundo","calculadora",f=>cerca(val(f,1,100),80)||cerca(val(f,1,100),81.92)||cerca(val(f,1,100),80/60)]];
let lee=0,esc=0,nl=0,ne=0;
async function pedir(sis,msgs,esquema,max){const r=await fetch(U+"/v1/chat/completions",{method:"POST",body:JSON.stringify({temperature:0,max_tokens:max,cache_prompt:true,messages:[{role:"system",content:sis},...msgs],response_format:{type:"json_schema",json_schema:{name:"r",strict:true,schema:esquema}}})}),j=await r.json();const t=j.timings;lee+=t.prompt_ms;nl+=t.prompt_n;esc+=t.predicted_ms;ne+=t.predicted_n;return j.choices[0].message.content}
async function hacer(t,tipo,actual){let f,falla="",crudo="";if(!actual&&B.directo(tipo,t))return {f:B.completar(tipo,{},t),como:"al toque"};const m=[{role:"user",content:"Pedido: "+t}];
  for(let k=0;k<2;k++){try{crudo=await pedir(actual?B.sistemaCambio(actual):B.sistema(tipo),m,actual?B.esquemaCambio(actual):B.ESQUEMA[tipo],tipo==="planilla"||tipo==="lista"?420:300);const j=JSON.parse(crudo);return {f:actual?B.cambiar(actual,j,t):B.completar(tipo,j,t),como:k?"al segundo intento":"pensando",crudo}}catch(e){falla=e.message;m.push({role:"assistant",content:crudo},{role:"user",content:"Está mal: "+falla+". Mandala de nuevo, bien."})}}
  return {falla,crudo}}
(async()=>{let bien=0,n=0,toque=0,rechazo=0;const todos=process.env.NUEVOS?NUEVOS.map(c=>[c[0],c[1],null,c[2]]):[...CASOS.map(c=>[c[0],c[1],null,c[2]]),...CAMBIOS.map(c=>[c[2],c[0],B.completar(c[0],{...c[1],_cambio:true},""),c[3]])];
  for(const [t,tipo,act,ver] of todos){if(solo&&!t.includes(solo))continue;n++;const h=Date.now(),e=act?"":B.quierePrograma(t)?B.tipoDe(t):"(no lo tomó como pedido)";if(!act&&e!==tipo){console.log("MAL  "+t+"\n     entendió: "+e);continue}
    const r=await hacer(t,tipo,act);let ok=false;try{ok=!!r.f&&!!ver(r.f)}catch(x){}if(ok)bien++;else if(!r.f)rechazo++;if(r.como==="al toque")toque++;console.log((ok?"OK   ":r.f?"MAL  ":"NO   ")+t+"  ["+(r.como||"no la da: "+r.falla)+", "+((Date.now()-h)/1000).toFixed(1)+" s]"+(ok?"":"\n     "+(r.crudo||JSON.stringify(r.f)).slice(0,400)))}
  console.log(`\n${bien} de ${n} bien (${toque} sin usar el modelo); ${rechazo} que no salieron y lo dijo; ${n-bien-rechazo} mal entendidas`);if(nl)console.log(`Leyó ${(nl/lee*1000).toFixed(1)} y escribió ${(ne/esc*1000).toFixed(1)} por segundo`)})();
