# Programa 11 — Estadísticos distribuidos con RPC

Cuatro servicios RPC independientes calculan, cada uno, una métrica distinta
sobre el **mismo dataset**. El cliente sólo envía `cantidad` y `semilla` en una
estructura `datos_req`; cada servidor regenera el dataset con `srand(semilla)`
y responde su estadístico. No se transmite el arreglo por la red.

## Arquitectura

```mermaid
flowchart LR
    C["cliente: cantidad y semilla"] -->|"promedio_1"| S1["servicio_promedio"]
    C -->|"moda_1"| S2["servicio_moda"]
    C -->|"varianza_1"| S3["servicio_varianza"]
    C -->|"mediana_1"| S4["servicio_mediana"]
    R["rpcbind en 127.0.0.1:111"] --- S1
    R --- S2
    R --- S3
    R --- S4
    C -->|"consulta de programas"| R
```

El dataset es `rand() % 100 + 1` repetido `cantidad` veces, es decir, edades de
1 a 100, el mismo rango de los programas 7, 8 y 9. Cada servidor usa la misma
semilla, por lo que los cuatro trabajan sobre exactamente la misma secuencia sin
compartir memoria. Los histogramas conservan 101 entradas y dejan sin uso la
entrada 0.

## Programas RPC y puertos

Los cuatro servicios se registran en el **mismo rpcbind** (`127.0.0.1:111`) con
números de programa distintos. No hay puertos fijos para los servicios: cada
proceso pide un puerto efímero con `RPC_ANYSOCK` y lo registra para UDP y TCP;
el cliente resuelve el puerto a través de rpcbind usando el número de programa.

| Servicio | Programa (hex) | Programa (dec) | Versión | Procedimiento | Retorno |
|---|---|---|---|---|---|
| `servicio_promedio` | `0x20000011` | 536870929 | 1 | `promedio` (1) | `double` |
| `servicio_moda` | `0x20000012` | 536870930 | 1 | `moda` (1) | `int` |
| `servicio_varianza` | `0x20000013` | 536870931 | 1 | `varianza` (1) | `double` |
| `servicio_mediana` | `0x20000014` | 536870932 | 1 | `mediana` (1) | `double` |

Verificación de los registros:

```bash
rpcinfo -p 127.0.0.1 | grep 5368709
```

## Compilación

Se requiere `rpcgen` (rpcsvc-proto), `gcc`/`cc`, `make` y la biblioteca TIRPC
(`-ltirpc`).

```bash
cd programs/program-11
make CFLAGS='-O2 -Wall -Wextra'
```

`make` ejecuta `rpcgen estadisticos.x` y genera `estadisticos.h`,
`estadisticos_clnt.c`, `estadisticos_svc.c` y `estadisticos_xdr.c`. El binario
`cliente` enlaza los stubs de cliente y el XDR; cada servicio enlaza su propio
despachador y el XDR. `make clean` borra los generados, objetos y ejecutables,
pero conserva `estadisticos.x`, `cliente.c`, `servicio_*.c` y el `Makefile`.

> El `estadisticos_svc.c` generado contiene un único `main()` que registra los
> cuatro programas en un solo proceso. Como el objetivo son cuatro nodos, cada
> servicio implementa su propio despachador y registra únicamente su programa.
> El archivo generado se conserva como referencia del patrón rpcgen.

## Ejecución en cuatro terminales

En cada terminal (se usa `sudo` si rpcbind exige privilegios para registrar):

```bash
cd programs/program-11
sudo ./servicio_promedio
```

```bash
cd programs/program-11
sudo ./servicio_moda
```

```bash
cd programs/program-11
sudo ./servicio_varianza
```

```bash
cd programs/program-11
sudo ./servicio_mediana
```

En una quinta terminal:

```bash
cd programs/program-11
./cliente 100000 42
```

Salida real obtenida en este entorno:

```text
Dataset compartido: cantidad=100000 semilla=42 (edades 1 a 100)

Promedio :      50.493520   0.002065 s
Moda     :             90   0.001949 s
Varianza :     834.870078   0.004190 s
Mediana  :      50.000000   0.002015 s

Verificacion: los cuatro servidores respondieron
```

Para detener los servicios se envía `Ctrl+C` en cada terminal. Si algún
registro queda obsoleto, los propios servicios ejecutan `pmap_unset()` al
iniciar.

## Escalabilidad

- El cliente envía dos enteros (8 bytes en XDR) en lugar de `cantidad` edades
  (por ejemplo, 400000 bytes para `cantidad = 100000`). El ahorro crece con el
  tamaño del dataset.
- Los cuatro servidores son procesos independientes: las llamadas se pueden
  distribuir entre cuatro máquinas reales sin cambiar el código, siempre que
  `HOST` apunte a cada nodo y las libc generen la misma secuencia `rand()`.
- Cada servicio es stateless: no guarda el dataset entre peticiones, por lo que
  no hay coherencia que mantener ni estado que sincronizar.
- Agregar una quinta métrica requiere sólo un nuevo número de programa, un
  procedimiento en `estadisticos.x` y su fichero `servicio_*.c`.
- La semilla compartida garantiza reproducibilidad; la misma tupla
  `(cantidad, semilla)` produce siempre los mismos cuatro resultados.

## Archivos

```text
estadisticos.x          especificacion de los 4 programas
estadisticos.h          generado por rpcgen
estadisticos_clnt.c     generado por rpcgen (stubs de cliente)
estadisticos_svc.c      generado por rpcgen (despachador unificado de referencia)
estadisticos_xdr.c      generado por rpcgen (xdr_datos_req)
cliente.c               cliente escrito a mano
servicio_promedio.c     nodo 1
servicio_moda.c         nodo 2
servicio_varianza.c     nodo 3
servicio_mediana.c      nodo 4
Makefile                compilacion y limpieza
README.md               esta guia
```

Nota: el repositorio tiene todos los reportes en `reports/`; la documentación
detallada de este programa está en `reports/programa-11/`.
