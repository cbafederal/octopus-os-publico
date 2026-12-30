# ADR 0024 — Python en criollo y jaula con Bubblewrap

Fecha: 2026-12-16 · Estado: aceptada · Versión: 0.15.0 · Autor: Nicolás Bergese
Base: prioridad del proyecto (que la IA cree de verdad) y aporte 20 de ChatGPT (Bubblewrap). Reemplaza la jaula del ADR 0018.

## Decisión

1. **La jaula la arma `bwrap`** (paquete `bubblewrap` de Alpine). `octo-py` queda de portero: cgroup (RAM y procesos), rlimits, tiempo,
   tope de salida, filtro seccomp (se lo pasa a bwrap) y registro. Deja de ser root **antes** de ejecutar bwrap. Si falta una protección, no corre.
   Se sabe si el programa llegó a correr por el informe `--json-status-fd`, no por el texto que imprime.
2. **`octo-agent crear`**: pedido → la IA escribe el programa (JSON con `codigo`) → se prueba en la jaula con un ejemplo → otra consulta revisa
   el resultado → si algo está mal se corrige (hasta 5 intentos) → se muestra y se pide permiso. Se guarda solo el código cuya huella
   SHA-256 es la del que se mostró. Si no sale, no se ofrece guardar.
3. Antes de decidir, el dueño puede **leer el código** o **pedir un cambio** en vez de contestar sí o no.
4. **`usar NOMBRE DATO`** corre sin IA ni internet. Los archivos que cree el programa se copian a `/home/persona/Programas`
   (solo archivos comunes, sin pisar nada, sin permiso de ejecución). Por MCP no se entregan archivos.
5. El plan general del agente sigue sin aceptar código: solo puede pedir `crear_programa`, que pasa por este mismo camino.

## Límites

- El programa no ve internet, el equipo ni los archivos del dueño. Falta: pasarle archivos elegidos con permiso.
- Con IA externa gratis hay límite por minuto: el agente espera 30 s y reintenta. Sin ninguna IA se usan los programas ya guardados, no se crean.
- Que el revisor diga que está bien no es garantía: lo hace el mismo modelo. Por eso se muestra la prueba real.
- Las imágenes viejas (no Alpine) no traen `bwrap`: ahí `octo-py` no corre nada.
