# Ideas para el escritorio vivo

Hoy, cuando OCTOPUS atiende algo, un tentáculo de luz sale de su ícono y llega hasta ese lugar del escritorio. Queremos más de eso. **Hecho en la 0.25.2:** Abriendo, No pudo y Guarda. Lo demás son ideas.

![El tentáculo en una notebook real](presentacion/pc-real/tentaculo.jpg)

## Reglas
1. **Cada movimiento cuenta algo que pasó de verdad.** Si no hay un hecho, no hay tentáculo. Nunca es adorno.
2. **Solo festeja lo que comprobó.** Celeste o violeta mientras trabaja, ámbar si no pudo.
3. **No molesta.** Los clics pasan a través, no tapa botones ni texto, y con algo en pantalla completa no aparece.
4. **Quieto, no gasta nada.** Tiene que andar en un Celeron con 4 GB: el efecto se abre, termina y se va de la memoria.
5. **El dibujo del pulpo no se cambia.** Se puede mover e iluminar.
6. **Se elige:** completo, discreto o apagado. Si la persona pidió menos movimiento en el sistema, solo luz.

## Para empezar
Son las que más ayudan y aprovechan lo que ya existe.

| Idea | Qué se ve | Qué lo dispara |
|---|---|---|
| **El tentáculo te lleva al permiso** | Sale del ícono y rodea la tarjeta «Necesito tu permiso» hasta que contestás | Un pedido de permiso esperando |
| **Varios a la vez** | Un tentáculo por cada cosa que revisa: Wi-Fi, sonido, pendrive. Se retira el que terminó | «Arreglá la computadora» |
| **Abriendo** (hecho) | Un toque de luz del pulpo al ícono que tocaste, y se queda latiendo hasta que abre la ventana | Tocar un ícono |
| **Pendrive nuevo** | Un tentáculo va al costado de la pantalla, lo «toca» y aparece qué es y qué podés hacer | Enchufar un pendrive |
| **No pudo** (hecho) | Llega, tantea dos veces, se pone ámbar y vuelve despacio, dejando una marca donde quedó la falla | Una reparación sin resultado |

## Una instalación que dé gusto
Hoy el instalador es una lista simple y, mientras copia, OCTO se come los paquetes. Lo queremos entero así, sin perder claridad:

| Paso | Qué se ve |
|---|---|
| **Elegir el disco** | Cada disco dibujado con lo que tiene adentro. Un tentáculo señala el que tocás |
| **Elegir la partición** | Una barra de colores. Arrastrás el borde y ves cuánto queda para Windows y cuánto para OCTOPUS |
| **Formatear** | El tentáculo barre esa parte y la deja limpia, al ritmo del avance real |
| **Resumen** | El disco antes y después, con lo que se borra en rojo. Hasta acá no se tocó nada |
| **Confirmar** | Mantenés apretado mientras el tentáculo rodea el botón. Enter nunca borra |
| **Copiar** | OCTO se come los paquetes y la panza muestra el total |
| **Listo** | Festeja solo si la comprobación dio bien |

Instalar al lado de Windows y elegir la partición **todavía no existen**: hoy instalar borra el disco entero.

## Después
| Idea | Qué se ve | Qué lo dispara |
|---|---|---|
| **Trae lo que encontró** | El tentáculo arrima el archivo hasta el centro | Un resultado del buscador |
| **Baja un brazo** | El tentáculo se va llenando de luz con el avance real de la descarga | Los datos que ya bajaron |
| **Pasa datos** | Dos tentáculos se tocan: uno desde OCTOPUS y otro desde el borde | Otra PC o una IA conectada |
| **Guarda** (hecho) | La punta se cierra sobre el ícono del pendrive y lo suelta | Un guardado comprobado |
| **Sube el volumen** | Un tentáculo acompaña la barra mientras cambia | Volumen o brillo cambiado por la IA |
| **Programa terminado** | El tentáculo deja el ícono nuevo en su lugar del escritorio | Un programa probado y guardado |

## Más adelante
- **El fondo responde:** el agua se ondula donde tocó el tentáculo.
- **Despertar y dormir:** al prender, los ocho brazos se abren desde el ícono; al apagar, se recogen.
- **Modo privado:** los tentáculos rodean el borde solo si la protección dio bien en la prueba.
- **Contar la reparación:** repetir en cámara lenta qué tocó y en qué orden, para entenderla.
- **Que sigan a los íconos:** hoy el tentáculo va a lugares fijos; tiene que encontrar el ícono aunque lo hayas movido.

## Cómo sumar una
El efecto está en `phase0/alpine/escritorio/luces/octo-luces.c`. Recibe dos datos: si salió bien y a qué lugar va. Contá tu idea con estas cuatro respuestas: **qué hecho la dispara, qué se ve, cuánto dura y cómo se ve en una PC lenta.** Mirá [cómo aportar](../CONTRIBUTING.md).
