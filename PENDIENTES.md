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
| `program-3` | Simulador de paginación + carga real de binarios | Completo (buffer máximo, tabla de páginas, ELF, ticks, nombres desde $PATH y execv) |
| `program-4` | Análisis de `/proc/[pid]/maps` y `statm` | Completo |
| `program-5` | Lectura completa de ext4 | Completo (superbloque, GDT 64BIT, bitmaps, inodos y root) |
| `program-6` | Buffer máximo + páginas + bloques + `/proc/PID` | Completo |
| `program-7` | Estadísticos secuenciales con 130 millones de edades | Completo (secuencial) |
| `program-8` | Estadísticos paralelos con hilos y comparación | Completo (10.32x en 16 hilos) |
| `program-9` | Un hilo por núcleo, una métrica por hilo | Completo |
| `program-10` | Docker: empaquetado de dependencias de CUEP | Completo |
| `program-11` | RPC distribuido de cuatro métricas | Completo |
| `program-12` | Red de cuatro nodos con tolerancia a fallos | Completo |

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

- **Estado:** Completo (implementación híbrida: carga y ejecución reales + simulador de paginación).
- **Cubierto por:** `program-3.c`, opción `5`; comparado con la entrega de referencia `Actividad3-simuladorPaginacion.c`.
- **Qué hace:**
  - Buffer máximo dinámico: búsqueda binaria con `malloc` hasta la RAM física del equipo (14.91 GiB en este sistema, 3,908,345 marcos de 4096 B), con metadatos por marco reservados también de forma dinámica. Linux usa overcommit: el RSS real fue ~98 MB porque solo se tocan las páginas copiadas.
  - 26 ranuras etiquetadas `A`–`Z` con tabla de páginas enlazada (página virtual → marco físico) por proceso.
  - Valida la ruta (`stat`/`access`) **y** la cabecera ELF (`<elf.h>`, magia `ELFMAG` y tamaño mínimo); rechaza scripts y archivos demasiado pequeños.
  - Calcula las páginas y aplica **carga atómica**: si no caben todas, rechaza el proceso sin crear el hijo.
  - Copia cada página con `pread()` al marco correspondiente y registra su entrada en la tabla de páginas; `v <marco>` vuelca 64 bytes como prueba real.
  - Crea un hijo con `fork` + `execv(ruta, args)` (ejecución real) y admite argumentos y varias rutas por línea.
  - Reloj de ticks: `DURACION_TICK = 10 s` (reducible con `-DDURACION_TICK=1`), vida aleatoria de 10–24 ticks, cuenta regresiva con barras `[#---]` en un mapa 16×16; al llegar a 0 se libera la tabla de páginas y los marcos.
  - Catálogo automático de ELF ejecutables de `$PATH`: se pueden escribir solo nombres (`ls`, `cat`) y se resuelven a la primera ruta (p. ej. `/usr/bin/ls`), que se muestra en el mapa como `ls -> /usr/bin/ls`. Comando `bin <nombre>` lista todas las coincidencias; los builtins como `cd` avisan que no tienen ejecutable en disco.
  - Los hijos redirigen stdin/stdout/stderr a `/dev/null` antes de `execv`, para que binarios como `cat` no roben las teclas del simulador ni ensucien el mapa con su salida.
  - `waitpid(WNOHANG)` anota el tiempo real de ejecución; la descarga la decide el reloj de ticks (parte simulada, explicada en la salida).
  - `sigaction(SIGINT)` con bandera atómica y limpieza total también en EOF; sin fugas ni zombis.
- **Nota:** los modos 1–4 (simulador interactivo) se conservan y comparten la tabla de páginas y el mapa; el modo 5 añade la carga/ejecución real.
- **Criterio de aceptación:** se cargan ELF reales desde rutas, se muestran las páginas copiadas y la tabla de páginas, se ejecutan con `execv`, envejecen por ticks y liberan todos sus marcos al terminar.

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
  - Divide el arreglo en rangos contiguos entre los hilos (por defecto, una CPU lógica por hilo: 16 en este equipo, que son 8 núcleos físicos con SMT; se puede indicar `[cantidad] [hilos]`).
  - Cada hilo calcula sumas e histogramas parciales de 101 contadores para cada fase; el padre reduce los resultados (`pthread_join`).
  - Mide el tiempo de cada hilo por fase con `clock_gettime(CLOCK_MONOTONIC)` y muestra una tabla de tiempos por hilo.
  - Muestra resultados, tiempo secuencial, tiempo paralelo, aceleración y una verificación de que ambos resultados coinciden.
- **Resultado real:** secuencial `1.4468 s`, paralelo `0.1402 s`, aceleración `10.32x`, resultados idénticos.
- **Criterio de aceptación:** se reportan tiempos por hilo y total, y una comparación explícita con la versión secuencial.

## PARCIAL #4 — Prácticas finales del audio (`de-la-rosa.ogg`)

### Requisito 8: un hilo por core, una métrica por hilo

- **Estado:** Completo (`program-9.c`). Cuatro hilos fijados a cores distintos con `pthread_setaffinity_np`, uno por métrica, con medición y comparación secuencial/paralela.

### Requisito 9: Docker como empaquetado de dependencias

- **Estado:** Completo (`programs/program-10/`). Dockerfile del backend instala Python 3.12 y todas las librerías de `requirements.txt`, aplica migraciones y semillas; el del frontend instala Node, `npm ci` y compila Next.js. `docker-compose.yml` empaqueta PostgreSQL 16, variables de entorno, healthcheck y puertos configurables. Énfasis: la aplicación funciona sin `.venv` ni `node_modules` locales.
- **Extensión:** `programs/program-10/scripts/importar-dev.sh` importa la base `cuep` y el `.env` reales del servidor de desarrollo por SSH, con override local gitignoreado y volcado SQL plano por incompatibilidad PG17→PG16. Copia SMTP/TextBee reales sin confirmación (queda advertido en la documentación).
- **Limitación del entorno:** el daemon Docker no es accesible para el usuario actual; se validó la sintaxis del compose.

### Requisito 10: red de cuatro nodos con tolerancia a fallos

- **Estado:** Completo (`programs/program-12/`). Cuatro contenedores con heartbeats, servidor = menor ID vivo y promoción automática al caer el principal.

### Requisito 11: RPC distribuido de cuatro métricas

- **Estado:** Completo (`programs/program-11/`). `estadisticos.x` con cuatro programas RPC; cada servidor regenera el dataset con la semilla enviada y devuelve una métrica; el cliente llama a los cuatro.

## Orden de ataque recomendado

1. `program-3`: carga efectiva de binarios con copia byte a byte en marcos reales. **Completado.**
2. `program-4`: análisis de `/proc/[pid]/maps` y `statm`. **Completado.**
3. `program-5`: requisitos 5 y 6 completos (superbloque, GDT 64BIT, direcciones, todos los extents y bloques del directorio). **Completado.**
4. `program-6`: integración buffer + páginas + `/proc/PID` (requisito 4). **Completado.**
5. `program-7`: estadísticos secuenciales (requisito 7). **Completado.**
6. `program-8`: estadísticos paralelos y comparación (requisito 7.1.2). **Completado.**
7. `program-9`: un hilo por core y una métrica por hilo. **Completado.**
8. `program-10`: Docker CUEP (empaquetado de dependencias). **Completado.**
9. `program-11`: RPC distribuido de cuatro métricas. **Completado.**
10. `program-12`: red de cuatro nodos con tolerancia a fallos. **Completado.**

## Checklist por programa nuevo

- [x] Código compila con `gcc -O2 -Wall -Wextra`.
- [x] Se ejecuta con datos reales del equipo (o imagen ext4 verificada con `dumpe2fs` en el programa 5).
- [x] Se documenta cada función propia y cada función/macros nativa en el reporte.
- [x] `CODE.md` con el código completo numerado, seguido de las funciones propias y de sistema.
- [x] Diagramas Mermaid sin `?`/`¿` en nodos de decisión.
- [x] Reporte con portada, objetivo, instrucciones, requisitos, implementación, diagramas, ejecución, cumplimiento, conclusión, anexo y bitácora.
- [x] Verificación de requisitos prohibidos cuando aplique (`opendir`/`readdir`).
