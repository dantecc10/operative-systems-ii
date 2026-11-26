# Pendientes de los programas

Documento de control interno para saber **qué falta, qué ya está cubierto y cómo atacarlo**. No se referencia desde el `README.md` ni desde los reportes de cada programa; se mantiene como archivo independiente.

## Leyenda de estados

- **Completo** — cumple el requisito con el código y documento actuales.
- **Parcial** — existe una base, pero falta cubrir parte del requisito.
- **Faltante** — no existe implementación.

## Resumen general

| Programa | Actividad | Estado |
|----------|-----------|--------|
| `program-1` | Lista ligada de procesos actualizada durante ejecución | Completo |
| `program-2` | Buffer máximo + binarios del disco + visualización ASCII | Completo (aprobado) |
| `program-3` | Simulador de paginación + carga real de binarios | Completo (modo 5 con bytes reales) |
| `program-4` | Análisis de `/proc/[pid]/maps` y `statm` | Completo |
| `program-5` | Lectura completa de ext4 | Completo (superbloque, GDT 64BIT, bitmaps, inodos y root) |
| `program-6` | Buffer máximo + páginas + bloques + `/proc/PID` | Completo |
| `program-7` | Estadísticos secuenciales con 130 millones de edades | Completo (secuencial) |
| `program-8` | Estadísticos paralelos con hilos y comparación | Completo (10.32x en 16 hilos) |

## PARCIAL #1 — Gestión de memoria

### Requisito 1: lista ligada que se actualice durante ejecución

- **Estado:** Completo.
- **Cubierto por:** `program-1.c`.
- **Qué hace:** recorre `/proc`, mantiene una lista ligada de PIDs vivos, marca los vistos en cada vuelta y elimina los nodos de procesos que desaparecieron.
- **Sin pendientes.**

### Requisito 2: buffer máximo, ejecutables y visualización del llenado

- **Estado:** Completo (aprobado).
- **Cubierto por:** `program-2.c`.
- **Qué hace:** reserva el bloque más grande que `malloc` permite, recorre directorios del sistema buscando binarios ejecutables y dibuja en ASCII cómo se llena el bloque.
- **Sin pendientes.**

### Requisito 3: dividir procesos en bloques, cargar por bloque, esperar, borrar y subir otro

- **Estado:** Completo (carga efectiva de binarios, sin simulación de ejecución).
- **Cubierto por:** `program-3.c`, opción `5` (modo de carga real).
- **Qué hace:**
  - Recibe rutas de ejecutables por línea de comandos (`./program-3 5 /bin/ls /bin/true`) y permite lanzar otros con `e <ruta> [args...]`.
  - Valida que la ruta sea un archivo regular ejecutable (`stat` + `access(X_OK)`).
  - Calcula los bloques de 4096 bytes a partir del tamaño real del binario.
  - Copia físicamente cada bloque con `pread()` desde su offset en el archivo a un buffer real de 256 marcos (1 MiB), guardando el offset y los bytes copiados por marco.
  - Crea un hijo con `fork` + `execv(ruta, args)`: el binario se ejecuta de verdad y se admiten argumentos.
  - Mide el tiempo real con `clock_gettime(CLOCK_MONOTONIC)` y muestra un tiempo simulado adicional `+t` (200–3000 ms) para la demostración; el proceso se descarga al cumplirse ese plazo.
  - `waitpid(WNOHANG)` recolecta los hijos mientras el bucle `select` sigue aceptando nuevos binarios; `liberar_proceso` limpia y reutiliza los marcos.
  - El comando `v <marco>` vuelca 64 bytes del marco para verificar la carga real.
- **Nota:** el buffer de marcos es memoria del propio programa (no páginas asignadas por el kernel); el tiempo `+t` es el único elemento simulado, y se identifica explícitamente como tal en la salida.
- **Criterio de aceptación:** se lanzan varios binarios desde rutas reales, se ven los bloques copiados con offsets y bytes, se ejecutan con `execv`, se muestra el tiempo real junto al simulado y los marcos se liberan para cargar otros.

### Requisito 4: buffer máximo, tamaño de página, bloques y verificación en `/proc/PID`

- **Estado:** Completo.
- **Cubierto por:** `program-6.c`.
- **Qué hace:**
  - Obtiene el tamaño de página con `sysconf(_SC_PAGESIZE)` (4096 bytes en el equipo).
  - Reserva el buffer máximo con la misma búsqueda binaria de `program-2` (`se_puede` + `buscar_maximo`).
  - Analiza el proceso actual por defecto o un PID recibido por argumento; no ejecuta binarios arbitrarios.
  - Lee `/proc/PID/maps` y selecciona el primer mapeo ejecutable con ruta absoluta.
  - Muestra rango de direcciones, permisos, offset, archivo, tamaño y número de bloques.
  - Divide el ejecutable en bloques de tamaño de página y los copia al buffer con `fread`.
  - Muestra cuántos bloques se cargaron y un volcado hexadecimal/ASCII de los primeros 256 bytes.
- **Limitación:** el buffer máximo es virtual por el *overcommit* de Linux; solo se tocan las páginas del archivo copiado. Se muestra una muestra del contenido, no el binario completo en pantalla.
- **Criterio de aceptación:** se muestran tamaño de página, bloques cargados, rango de direcciones y nombre/contenido del archivo mapeado en `/proc/PID`.
- **Sin pendientes.**

## PARCIAL #2 — Sistema de archivos Linux

### Requisito 5: leer estructuras del sistema de archivos y devolver la dirección de cada sección

- **Estado:** Completo.
- **Cubierto por:** `program-5.c` (509 líneas, 22 funciones propias).
- **Qué hace:**
  - Valida que el argumento sea una unidad de bloque real (`stat` + `S_ISBLK`); rechaza imágenes y archivos regulares.
  - Lee y muestra el superbloque completo desde el byte `1024`: magic, totales y libres, `s_first_data_block`, tamaño de bloque, bloques/inodos por grupo, tiempos, montajes, revisión, UUID, volumen, journal, características y flags.
  - Calcula y muestra las direcciones de **boot block**, **superbloque**, **GDT**, **block bitmap**, **inode bitmap**, **inode table** y **data blocks** de cada grupo.
  - Lee la GDT completa respetando `s_desc_size` (32 o 64 bytes) y los campos altos de ext4 con `64BIT`.
  - Localiza el inodo raíz (`EXT2_ROOT_INO = 2`) con `bg_inode_table` y `s_inode_size`.
  - Descodifica todo con helpers `le16`/`le32` little-endian explícitos.
- **Verificación:** contrastado con `dumpe2fs` sobre imágenes ext4 reales de 1 KiB y 4 KiB por bloque (el equipo no tiene acceso al dispositivo real sin sudo). UUID, contadores, tamaño de bloque, características `64BIT`/`extents`, direcciones de bitmaps y tabla de inodos coinciden.
- **Riesgos documentados:** se asume little-endian (x86_64); la zona de data blocks se calcula a partir del final de la tabla de inodos de cada grupo.

### Requisito 6: mostrar el contenido del directorio raíz sin `opendir` ni `readdir`

- **Estado:** Completo.
- **Cubierto por:** `program-5.c`.
- **Qué hace:**
  - Resuelve **todos** los bloques del inodo raíz recorriendo el árbol de extents completo (nodos internos, `ee_start_hi`, longitudes de extent) o los punteros directos/indirectos clásicos.
  - Lee cada bloque del directorio y recorre todas las entradas con `rec_len`, validando sus límites dentro del bloque.
  - Usa `name_len` de 1 byte y `file_type` en el byte +7; imprime inodo, `rec_len`, `name_len`, tipo (`dir`, `file`, etc.) y nombre.
  - No usa `opendir()` ni `readdir()`.
- **Verificación:** imagen ext4 con más de 1100 entradas: el directorio raíz ocupó 10 bloques y se recorrieron los 10, incluyendo un árbol de extents con nodo interno. Aparecen `.`, `..`, `lost+found` y los archivos creados.

## PARCIAL #3 — Multiprocesadores, hilos y estadísticos

### Requisito 7: estadísticos secuenciales con 130 millones de datos

- **Estado:** Completo (versión secuencial).
- **Cubierto por:** `program-7.c`.
- **Qué hace:**
  - Reserva 130 000 000 edades en un arreglo de `uint8_t` (123.98 MiB).
  - Genera edades aleatorias entre 1 y 100 con `rand()`.
  - Calcula promedio, moda, varianza y mediana uno tras otro.
  - Usa histogramas de 101 contadores para moda y mediana, sin ordenar los datos.
  - Mide generación, cada estadístico y total con `clock_gettime(CLOCK_MONOTONIC)`.
- **Resultado real:** promedio `50.502166`, moda `9` con frecuencia `1303327`, varianza `833.315321`, mediana `51.000000`; tiempo total `0.953232 s`.
- **Criterio de aceptación:** los cuatro estadísticos son correctos (verificables con una muestra menor) y se muestra el tiempo total.
- **Sin pendientes.** La comparación contra hilos queda en el requisito 7.1.2 (`program-8`).

### Requisito 7.1.2: versión paralela y comparación de tiempos

- **Estado:** Completo.
- **Cubierto por:** `program-8.c` (454 líneas, 20 funciones propias).
- **Qué hace:**
  - Genera las mismas 130 000 000 edades y calcula promedio, moda, varianza y mediana dos veces: secuencial y paralela.
  - Divide el arreglo en rangos contiguos entre los hilos (por defecto los 16 núcleos disponibles; se puede indicar `[cantidad] [hilos]`).
  - Cada hilo calcula sumas e histogramas parciales de 101 contadores para cada fase; el padre reduce los resultados (`pthread_join`).
  - Mide el tiempo de cada hilo por fase con `clock_gettime(CLOCK_MONOTONIC)` y muestra una tabla de tiempos por hilo.
  - Muestra resultados, tiempo secuencial, tiempo paralelo, aceleración y una verificación de que ambos resultados coinciden.
- **Resultado real:** secuencial `1.4468 s`, paralelo `0.1402 s`, aceleración `10.32x`, resultados idénticos.
- **Criterio de aceptación:** se reportan tiempos por hilo y total, y una comparación explícita con la versión secuencial.

## Orden de ataque recomendado

1. `program-3`: carga efectiva de binarios con copia byte a byte en marcos reales. **Completado.**
2. `program-4`: análisis de `/proc/[pid]/maps` y `statm`. **Completado.**
3. `program-5`: requisitos 5 y 6 completos (superbloque, GDT 64BIT, direcciones, todos los extents y bloques del directorio). **Completado.**
4. `program-6`: integración buffer + páginas + `/proc/PID` (requisito 4). **Completado.**
5. `program-7`: estadísticos secuenciales (requisito 7). **Completado.**
6. `program-8`: estadísticos paralelos y comparación (requisito 7.1.2). **Completado.**

## Checklist por programa nuevo

- [x] Código compila con `gcc -O2 -Wall -Wextra`.
- [x] Se ejecuta con datos reales del equipo (o imagen ext4 verificada con `dumpe2fs` en el programa 5).
- [x] Se documenta cada función propia y cada función/macros nativa en el reporte.
- [x] `CODE.md` con el código completo numerado, seguido de las funciones propias y de sistema.
- [x] Diagramas Mermaid sin `?`/`¿` en nodos de decisión.
- [x] Reporte con portada, objetivo, instrucciones, requisitos, implementación, diagramas, ejecución, cumplimiento, conclusión, anexo y bitácora.
- [x] Verificación de requisitos prohibidos cuando aplique (`opendir`/`readdir`).
