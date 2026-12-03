# QNX educational codelab (borrador)

> **Estado: esqueleto.** Nada de esta página está verificado todavía. Cada sección
> marcada como `PENDIENTE` necesita una corrida real antes de publicarse.
> Los datos del prototipo son simulados y deben mostrarse como tales.

Parte del roadmap del QNX Global Hackathon 2026 (ver [roadmap.md](../roadmap.md)),
ítem "Bonus: QNX educational codelab".

## Objetivo del codelab

Al terminar, el lector habrá:

1. Preparado una Raspberry Pi 5 con QNX 8.0 y acceso SSH.
2. Compilado de forma nativa un servicio de recursos (resource manager) mínimo.
3. Visto a un supervisor detectar la caída de un adaptador y reiniciarlo.
4. Visto qué percibe un cliente cuando el adaptador muere.

## Requisitos

- Raspberry Pi 5 con 8 GB de RAM, microSD de 32 GB o más, fuente 5 V / 5 A USB-C PD.
- SDK de QNX 8.0 (ver [docs/research/qnx-rpi5-recursos.md](../research/qnx-rpi5-recursos.md)).
- Imagen QSTI para RPi 5 o BSP + compilación propia. `PENDIENTE`: confirmar cuál se usa en la corrida.

## Paso 1 — Preparar la imagen y la red

`PENDIENTE`: pasos de flasheo y primer arranque, con la salida real de cada comando.

**Problema común: `Corrupted MAC on input`.** `PENDIENTE` confirmar la salida exacta.
Arreglo verificado en la sesión de trabajo: `MACs=hmac-sha2-256` en la configuración del cliente SSH.
`PENDIENTE`: registrar la corrida que lo confirma.

**Regla de `wpa_supplicant.conf`.** El archivo de la partición de arranque debe ser más
nuevo que el del sistema para que se aplique. `PENDIENTE`: verificar con fechas reales.

**Acceso SSH sin contraseña.** `PENDIENTE`: pasos con una llave de prueba (sin datos personales).

## Paso 2 — Compilar el resource manager en la Pi

`PENDIENTE`: el código fuente (`adapter_rm.c`) **no está en el repositorio** al momento de
escribir esto. Antes de publicar, hay que agregarlo a `docs/codelab/` o a `services/`
y citarlo desde aquí.

```
PENDIENTE: comando de compilación nativa y salida real
```

## Paso 3 — Ejecutar supervisor, adaptador y cliente

`PENDIENTE`: el supervisor usa `waitpid` para detectar la caída del adaptador.
`PENDIENTE`: el cliente mide el tiempo entre la caída y el primer error que ve.

Resultados de una corrida (solo lo medido):

```
PENDIENTE: salida real
```

Los datos del adaptador son simulados. `PENDIENTE`: marcarlos así en la salida.

## Paso 4 — Qué pasa cuando un driver muere

Hallazgos de comportamiento que se van a verificar:

- Los drivers son procesos que **no se reinician solos**. `slm.cfg` no lo hace.
  `PENDIENTE`: confirmar con una corrida.
- Qué ve un cliente cuando el adaptador muere. `PENDIENTE`: documentar el error exacto.

## Limitaciones

- No hay benchmarks en este codelab. Solo resultados de una corrida.
- `PENDIENTE`: lista de issues de QNX que aplican (QNXE-2016, QNXE-421, QNXE-554, otros).

## Referencias

- [Codelabs oficiales de QNX](https://qnx.github.io/codelabs/)
- [docs/research/qnx-rpi5-recursos.md](../research/qnx-rpi5-recursos.md)
