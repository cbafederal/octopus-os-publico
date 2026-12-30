# ADR 0027 — Panel lateral de vidrio, tablas y tres versiones con nombre (0.17.0)

Estado: aceptado (2026-12-24). Autor: Nicolás Bergese.

## Decisiones

1. **El menú Inicio es un panel lateral de vidrio** (`alpine/escritorio/lateral/octo-lado.c`, GTK3 + gtk-layer-shell, que ya venían con la barra). Reúne programas, buscador, Wi-Fi, volumen,
   brillo, batería, modo noche y apagar. El vidrio es una foto chica de la pantalla (`grim`) desenfocada una sola vez al abrir: con el panel quieto no gasta procesador. Si no puede abrir, queda `fuzzel`.
2. **Wi-Fi propio por D-Bus con iwd.** La clave viaja por un agente en memoria: no aparece en la lista de procesos, en archivos nuestros ni en el registro. Se saca `iwgtk` (traía gtk4, 26 MB).
3. **La interfaz se adapta a la máquina.** `octo-escritorio` mide RAM, núcleos y placa de video y escribe `alta`, `media` o `liviana` en `/run/octopus/potencia`. En `alta` hay animaciones,
   sombras y desenfoque; en `liviana`, nada de eso. El dueño lo fuerza con `efectos auto|altos|livianos`.
4. **Casillero `tabla`**: hasta 6 columnas simples y 100 filas. Viaja como texto (`Cable | 1.500 | 10 // Ficha | 800 | 4`) para no cambiar el contrato con la IA ni las pruebas; `octo_ar` lo convierte.
5. **Clave de Groq, tres caminos:** archivo de texto en un pendrive, pegarla o QR. El pendrive se monta solo para leer, y solo cuando el dueño lo pide. Siempre se prueba contra Groq y se dice el resultado.
6. **Tres versiones con nombre:** `OCTOPUS-PC` (ISO), `OCTOPUS-WINDOWS` (el banco) y `OCTOPUS-CELULAR` (APK). Los archivos terminados van a la rama `iso`, sin historia: cada versión reemplaza a la anterior.
7. **OCTOPUS CELULAR** (`celular/app`): una actividad con WebView y sin Gradle. La página no tiene internet; solo el puente nativo sale, y solo a Groq. La clave va cifrada con el almacén de Android.
   La IA escribe apps HTML que corren en un marco aislado; se prueban solas antes de ofrecerlas y no se guarda nada sin permiso. El puente es visible desde los marcos, por eso cada llamada
   lleva una contraseña al azar que el marco no conoce. El escritorio Linux (Termux + Debian) se prepara desde la app.

## Límites

- El vidrio muestra lo que había al abrir el panel; si algo cambia atrás, no se actualiza.
- Wi-Fi: no conecta redes ocultas ni de empresa (usuario y clave).
- Brillo y batería no se pudieron probar en QEMU: no tiene.
- El APK no se probó en un celular: la parte Java está compilada y firmada; la pantalla se probó en Chrome con un puente de mentira. En el celular los programas son HTML, no Python.
- OCTODATA sigue sin cifrar: la clave de Groq se puede leer desde el pendrive.
