# Reporte de Programa 3 — Simulador de administración de memoria y paginación

## 1. Portada

- **Fuente documentada:** `programs/program-3.c` — **1392 líneas** (compilado sin advertencias con `gcc -O2 -Wall -Wextra` y ejecutado para este reporte).
- **Tema:** administración de memoria y paginación con marcos reales, procesos simulados y carga de binarios ELF.
- **Modos:** 1 (crear), 2 (liberar), 3 (demo automática), 4 (menú interactivo) y 5 (carga real con `fork`/`execv` y reloj de ticks).
- **Verificación:** salida real de una corrida del modo 5 recogida en `/tmp/opencode/p3_io_out.txt` y reproducida (recortada) en la sección 7.
- **Estado del código:** versión final que combina la implementación propia con el código de referencia, conservando `execv` real y el catálogo automático de ejecutables de `$PATH`. La memoria simulada es ahora el **mayor bloque que `malloc` acepta** (14.91 GiB en la corrida), calculado en tiempo de ejecución como en los programas 2 y 6, con metadatos dinámicos y limpieza por marcos ocupados.

## 2. Objetivo

Implementar un simulador de paginación en C que haga tangible la relación entre páginas virtuales y marcos físicos: un **buffer máximo dinámico** (el mayor bloque aceptado por `malloc`, al igual que en los programas 2 y 6) dividido en marcos de 4096 bytes calculados en tiempo de ejecución, procesos simulados con asignación *first-fit*, visualización del estado de la memoria y ejecución real de binarios ELF mediante `fork` + `execv`.

La versión final se construye **comparando contra el código de referencia** y conservando lo ya desarrollado. De la referencia se integran, con verificaciones propias, cuatro ideas centrales:

1. **Tabla de páginas por proceso** (`EntradaPagina`, lista enlazada página virtual → marco) y metadatos por marco (PID, página virtual y etiqueta `A`–`Z`), que sustituyen el simple arreglo de PIDs como fuente de verdad.
2. **Validación ELF real** (`validar_elf`) antes de abrir o ejecutar cualquier archivo: magia `ELFMAG`, tamaño mínimo de `Elf64_Ehdr` y descriptor rebobinado para `pread`.
3. **Carga atómica:** si el binario necesita más páginas que marcos libres, o no hay ranura disponible, se rechaza la solicitud **antes de hacer `fork`**; nunca queda un hijo con memoria parcial.
4. **Resolución por nombre desde `$PATH`:** `inicializar_catalogo` indexa los ELF ejecutables de `$PATH` y `lanzar_token` convierte un nombre suelto en su ruta completa (primera coincidencia), con avisos para builtins y nombres no encontrados.
5. **Buffer máximo dinámico:** `physical_ram`, `se_puede` y `buscar_maximo` determinan por búsqueda binaria el mayor bloque que `malloc` otorga; `sistema_init` lo reserva con `calloc`, deriva `total_frames` y reserva los arreglos de metadatos, igual que hacen los programas 2 y 6 con su memoria simulada.
6. **Reloj de ticks y salida limpia:** cada `DURACION_TICK` segundos (10 por defecto, 1 con `-DDURACION_TICK=1`) se descuenta un tick de vida (10–24) de cada proceso; al llegar a cero se libera, y `SIGINT`/EOF terminan con `sigaction` + bandera `volatile sig_atomic_t`, liberando tablas, marcos y memoria.

Se conserva, además, la ejecución real del binario con `execv` y sus argumentos, tal como en la referencia y en la versión anterior. El mapa y el resumen de procesos muestran ahora `nombre -> /ruta/completa`, de modo que `ls -> /usr/bin/ls` hace visible qué archivo se cargó realmente.

## 3. Instrucciones de la actividad

1. Modelar la memoria física como un buffer dinámico del mayor tamaño que `malloc` acepta (como en los programas 2 y 6), dividido en marcos de 4096 bytes accesibles por índice mediante `total_frames`.
2. Crear y finalizar procesos por bloques, usando asignación *first-fit* y mostrando el estado de la memoria y de cada ranura.
3. Ofrecer una demostración automática y un menú interactivo para ejercitar el ciclo completo de vida de los procesos.
4. Cargar ejecutables reales desde rutas o desde nombres resueltos en `$PATH`, copiar sus páginas al buffer físico y ejecutarlos con `fork`/`execv`, manteniendo la interfaz disponible mientras se ejecutan.
5. Indexar los ejecutables ELF de `$PATH`, conservar la primera ruta por nombre y mostrar la ruta completa en el mapa y en el estado.
7. Dimensionar la memoria simulada al mayor bloque posible con `sysconf`/`malloc`, documentando el *overcommit* de Linux y el uso real de memoria (RSS ~98 MB).
8. Comparar la implementación propia con el código de referencia e incorporar la tabla de páginas, la validación ELF, la carga atómica, el reloj de ticks y el manejo limpio de señales, sin perder las funciones originales.
9. Documentar el código fuente completo, todas las funciones propias y todas las funciones/macros nativos, además de diagramas de flujo y una corrida real.

## 4. Requisitos y entorno

| Requisito | Valor usado |
|---|---|
| Lenguaje | C, compilado con `gcc -O2 -Wall -Wextra` |
| Estándar / características | `_POSIX_C_SOURCE 200809L`, `_DEFAULT_SOURCE 1` |
| Memoria física | mayor bloque aceptado por `malloc` — 16008581120 bytes (14.91 GiB) en la corrida — reservado con `calloc` |
| Marcos simulados | `total_frames = max / PAGINA_BYTES`, limitado a `INT_MAX` (3908345 en la corrida) |
| Metadatos de marcos | arreglos dinámicos `marcos`, `offset`, `bytes`, `pagina_virtual` y `etiqueta` |
| Procesos simultáneos | 26 ranuras con etiquetas `'A'`..`'Z'` (`MAX_PROCESOS 26`) |
| Tamaño de página | 4096 bytes (`PAGINA_BYTES`) |
| Duración de un tick | `DURACION_TICK 10` s por defecto; `-DDURACION_TICK=1` para pruebas |
| Vida de un proceso real | `TICK_MIN 10` a `TICK_MAX 24` ticks aleatorios |
| Argumentos por binario | hasta `MAX_ARGS 16` |
| Entrada interactiva | `fgets` + `atoi`; `select` no bloqueante en el modo 5 |
| Catálogo de `$PATH` | hasta `MAX_CATALOGO 4096` entradas, nombres de `MAX_NOMBRE_CMD 128` y rutas de `MAX_RUTA_CMD 512` |
| Señales | `sigaction(SIGINT, ...)`, bandera `volatile sig_atomic_t` |
| Cabeceras | `stdio.h`, `stdlib.h`, `string.h`, `dirent.h`, `unistd.h`, `errno.h`, `signal.h`, `fcntl.h`, `sys/select.h`, `sys/stat.h`, `sys/types.h`, `sys/wait.h`, `time.h`, `elf.h`, `limits.h` |

## 5. Implementación realizada

### 5.1 Cabeceras e includes (líneas 1–22)

Las líneas 1–6 definen `_POSIX_C_SOURCE 200809L` y `_DEFAULT_SOURCE 1` para disponer de `pread`, `select`, `sigaction`, `strtok_r` y `usleep`. Las líneas 8–22 incluyen E/S, asignación de memoria, cadenas, recorrido de directorios (`dirent.h`), llamadas al sistema, señales, descriptores, `select`, información de archivos, procesos hijos, reloj monotónico y `<elf.h>` para `EI_NIDENT`, `ELFMAG0..3` y `Elf64_Ehdr`.

### 5.2 Constantes (líneas 24–44)

| Constante | Línea | Significado |
|---|---|---|
| `MAX_PROCESOS` | 24 | 26 ranuras (`A`–`Z`) |
| `MAX_NOMBRE` | 25 | 30 bytes para el nombre |
| `MAX_RUTA` | 26 | 256 bytes para la ruta |
| `MAX_ARGS` | 27 | 16 argumentos |
| `MAX_NOMBRE_CMD` | 28 | 128 bytes para el nombre del catálogo |
| `MAX_RUTA_CMD` | 29 | 512 bytes para la ruta del catálogo |
| `MAX_CATALOGO` | 30 | hasta 4096 ejecutables indexados |
| `PAGINA_BYTES` | 31 | 4096 bytes por marco/página |
| `COLUMNAS_MAPA` | 32 | 16 columnas del mapa (máximo 16 filas visibles) |
| `DURACION_TICK` | 34–36 | 10 s por defecto, redefine con `-DDURACION_TICK=1` |
| `TICK_MIN`, `TICK_MAX` | 37–38 | vida aleatoria entre 10 y 24 ticks |
| `RESET`, `ROJO`, `VERDE`, `AMARILLO`, `GRIS` | 40–44 | códigos ANSI para la visualización |

Ya no existe `TOTAL_FRAMES`: el número de marcos lo fija la variable global `total_frames` (línea 98), calculada en `sistema_init` a partir del tamaño real del buffer.

### 5.3 Estado global y tipos de datos (líneas 46–102)

- **Líneas 47–48:** `terminar_simulacion` (`volatile sig_atomic_t`) y `tick_global`. La bandera es el único estado modificado desde el manejador de señales.
- **`EntradaPagina` (líneas 51–55):** nodo `{int num_pagina; int num_marco; struct EntradaPagina *siguiente;}`. Es la tabla de páginas enlazada de cada proceso: traduce una página virtual al marco físico donde fue copiada.
- **`Proceso` (líneas 57–72):** PID, nombre, bloques totales/cargados, ruta, etiqueta, tamaño en bytes, `tabla_paginas`, `inicio_seg`, `tiempo_real`, `terminado`, `ticks_iniciales`, `ticks_restantes` y `activo`. Los campos de ticks alimentan el reloj y la barra de progreso; `ruta` se imprime como `ls -> /usr/bin/ls`.
- **`Sistema` (líneas 74–83):** ahora guarda **punteros** `int *marcos`, `unsigned char *memoria`, `size_t *offset`, `size_t *bytes`, `int *pagina_virtual` y `char *etiqueta`, todos reservados dinámicamente por `sistema_init`; además, las 26 ranuras de `Proceso` y `num_procesos`.
- **`EntradaCatalogo` (líneas 86–89) y `Catalogo` (líneas 91–95):** pares `nombre -> ruta` y contadores `total`/`directorios`. La variable global `catalogo` (línea 97) se rellena una sola vez al entrar al modo 5.
- **Línea 98:** `static int total_frames`, calculado en tiempo de ejecución y usado por todas las funciones que recorren los marcos, en lugar de la constante fija.
- **Líneas 100–102:** declaraciones adelantadas de `cargar_pendientes` y `liberar_slot`, necesarias porque `sistema_limpiar` y `liberar_proceso` las invocan antes de su definición.

### 5.4 Funciones propias (50, en orden de aparición)

#### `manejador_sigint()`

**Líneas 108–111.** Propósito: atender `SIGINT` sin llamar a funciones inseguras desde el contexto de señal.
- **Parámetros:** `int sig`; se descarta con `(void)sig`.
- **Retorno:** `void`.
- **Papel concreto:** pone `terminar_simulacion = 1`. Como no se instala `SA_RESTART`, `select` se interrumpe y el bucle de `modo_fork` sale con limpieza.

#### `configurar_senales()`

**Líneas 113–125.** Propósito: instalar el manejador de `SIGINT` con `sigaction`.
- **Parámetros:** ninguno.
- **Retorno:** `void`; `exit(1)` si `sigaction` falla.
- **Papel concreto:** rellena `struct sigaction` con `memset`, asigna `sa_handler = manejador_sigint`, vacía la máscara con `sigemptyset` y deja `sa_flags = 0` para interrumpir `select` de inmediato.

#### `catalogo_tiene()`

**Líneas 128–136.** Propósito: comprobar si un nombre ya está indexado, conservando el primer `match` en orden de `$PATH`.
- **Parámetros:** `const Catalogo *cat`, `const char *nombre`.
- **Retorno:** `int`, `1` si ya existe, `0` si no.
- **Papel concreto:** recorre `cat->entradas[0..total)` con `strcmp`; `inicializar_catalogo` lo llama antes de aceptar cada `d_name`, de modo que la primera ruta encontrada en `$PATH` gana y las posteriores se descartan.

#### `archivo_es_elf()`

**Líneas 139–152.** Propósito: leer los 4 bytes mágicos para no indexar scripts como ejecutables ELF.
- **Parámetros:** `const char *ruta`, ruta completa al archivo candidato.
- **Retorno:** `int`, `1` si `ident[0..3]` coincide con `ELFMAG0..ELFMAG3`; `0` si falla `open`/`read` o la magia.
- **Papel concreto:** abre con `open(O_RDONLY)`, lee 4 bytes con `read`, cierra con `close` y es el tercer filtro del catálogo junto con `S_ISREG` y `access(X_OK)`.

#### `inicializar_catalogo()`

**Líneas 155–207.** Propósito: construir el catálogo automático de ejecutables ELF de los directorios de `$PATH`.
- **Parámetros:** `Catalogo *cat`, catálogo global a rellenar (`total` y `directorios` se ponen a cero).
- **Retorno:** `void`; imprime `[+] Catalogo: N ejecutables ELF en M directorios de $PATH`.
- **Papel concreto:** lee `getenv("PATH")` (respaldo `/bin:/usr/bin`), lo copia en `copia_path[4096]` y lo separa con `strtok_r(..., ":", &saveptr)`. Por cada directorio usa `opendir`/`readdir`, omite `.` y `..`, descarta duplicados con `catalogo_tiene`, exige `S_ISREG`, `access(ruta, X_OK)` y magia ELF, y guarda `nombre -> ruta` con `snprintf` hasta `MAX_CATALOGO`. Cierra con `closedir`. En la corrida real: 2563 ejecutables en 22 directorios.

#### `resolver_comando()`

**Líneas 210–218.** Propósito: resolver un nombre suelto a la primera ruta completa del catálogo.
- **Parámetros:** `const Catalogo *cat`, `const char *nombre`.
- **Retorno:** `const char *` con la ruta del primer `strcmp` igual, o `NULL`.
- **Papel concreto:** convierte `ls` en `/usr/bin/ls`; `lanzar_token` la usa antes de `ejecutar_binario`.

#### `listar_coincidencias()`

**Líneas 221–234.** Propósito: mostrar todas las rutas del catálogo para un nombre y su conteo.
- **Parámetros:** `const Catalogo *cat`, `const char *nombre`.
- **Retorno:** `void`; imprime `[!] No encontrado en $PATH: ...` o `  N ruta(s) encontrada(s).`
- **Papel concreto:** implementa `bin <nombre>` en `modo_fork`. Como el catálogo conserva solo el primer `match`, `bin ls` muestra una sola ruta: `/usr/bin/ls`.

#### `es_builtin()`

**Líneas 237–250.** Propósito: reconocer comandos internos del shell sin archivo ejecutable en disco.
- **Parámetros:** `const char *nombre`, token tecleado.
- **Retorno:** `int`, `1` si está en la lista, `0` en caso contrario.
- **Papel concreto:** compara contra `cd`, `alias`, `export`, `source`, `history`, `jobs`, `fg`, `bg`, `wait`, `read`, `set`, `shift`, `trap`, `umask`, `unset`, `times`, `exit` y `salir`; evita buscar `cd` en el catálogo y produce el aviso `[!] 'cd' es un comando interno del shell, no tiene ejecutable en disco.`

#### `physical_ram()`

**Líneas 253–260.** Propósito: consultar la RAM física del equipo para fijar el tope de la búsqueda del buffer máximo.
- **Parámetros:** ninguno.
- **Retorno:** `size_t`: `paginas * tam_pagina`, o `0` si `sysconf` falla.
- **Papel concreto:** llama a `sysconf(_SC_PHYS_PAGES)` y `sysconf(_SC_PAGE_SIZE)`; si alguno devuelve menos de 1 retorna `0` y `sistema_init` usa un respaldo de 64 MiB.

#### `se_puede()`

**Líneas 263–273.** Propósito: probar experimentalmente si `malloc` otorga un bloque de un tamaño dado.
- **Parámetros:** `size_t tamano`, bytes que se intenta reservar.
- **Retorno:** `int`: `1` si `malloc` devuelve un puntero no nulo, `0` si es `NULL` o el tamaño es cero.
- **Papel concreto:** reserva con `malloc(tamano)` y libera de inmediato con `free(p)`; es el predicado de la búsqueda binaria y no retiene memoria.

#### `buscar_maximo()`

**Líneas 276–287.** Propósito: encontrar por búsqueda binaria el mayor bloque que `malloc` acepta dentro de un tope.
- **Parámetros:** `size_t tope`, normalmente `physical_ram()`.
- **Retorno:** `size_t`: el mayor tamaño aceptado (`lo` al terminar el bucle).
- **Papel concreto:** prueba `mid = lo + (hi - lo + 1) / 2` con `se_puede`; si funciona sube `lo`, si no baja `hi = mid - 1`. `sistema_init` usa el resultado para el `calloc` del buffer.

#### `sistema_init()`

**Líneas 289–351.** Propósito: inicializar el simulador, calcular el mayor bloque que `malloc` acepta y reservar dinámicamente el buffer físico y los metadatos de marcos.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`; `exit(1)` si falla la reserva del buffer o de los arreglos de metadatos.
- **Papel concreto:** `tope = physical_ram()` (con respaldo de 64 MiB), `max = buscar_maximo(tope)` (mínimo `PAGINA_BYTES`), `calloc(max, 1)` con reducción por mitades si falla; `total_frames = max / 4096` limitado a `INT_MAX`; `calloc` de `marcos`, `offset`, `bytes`, `pagina_virtual` y `etiqueta`; imprime `[+] Buffer maximo reservado: 16008581120 bytes (14.91 GiB)` y `[+] Marcos fisicos disponibles: 3908345 de 4096 bytes`; inicializa marcos a `-1`/`0`/`-1`/`'.'`, 26 ranuras y contadores.

#### `sistema_limpiar()`

**Líneas 353–367.** Propósito: reiniciar marcos y procesos conservando el buffer físico ya reservado.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** invoca `liberar_slot` para las 26 ranuras; `liberar_tabla_paginas` pone a cero **solo los marcos ocupados**, uno por uno, y libera los nodos. Después restaura los `total_frames` metadatos; **no** hace `memset` de todo el buffer para no tocar gigabytes.

#### `sistema_destruir()`

**Líneas 369–382.** Propósito: liberar el buffer físico y todos los arreglos de metadatos al terminar.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** `free` de `marcos`, `offset`, `bytes`, `pagina_virtual`, `etiqueta` y `memoria`, con todos los punteros a `NULL`; lo llama `main` en la salida normal y en la opción inválida.

#### `contar_marcos_libres()`

**Líneas 385–394.** Propósito: contar marcos disponibles antes de aceptar un binario.
- **Parámetros:** `const Sistema *s`.
- **Retorno:** `int`, cantidad de marcos con valor `-1`.
- **Papel concreto:** es la condición de la carga atómica en `ejecutar_binario`: si `paginas > contar_marcos_libres(s)` se rechaza sin `fork`.

#### `buscar_marco_libre()`

**Líneas 400–407.** Propósito: localizar el primer marco libre (*first-fit*).
- **Parámetros:** `const Sistema *s`.
- **Retorno:** `int`, índice del marco libre o `-1`.
- **Papel concreto:** utilizado por procesos simulados, recarga de pendientes y carga del ELF real.

#### `insertar_entrada_pagina()`

**Líneas 409–431.** Propósito: añadir una entrada página virtual → marco a la tabla de páginas del proceso.
- **Parámetros:** `Sistema *s`, `int idx`, `int pagina`, `int marco`.
- **Retorno:** `int`, `0` al insertar, `-1` si falla `malloc`.
- **Papel concreto:** recorre la lista hasta el final, reserva el nodo, y al aceptar el marco escribe `marcos[marco] = p->pid`, `pagina_virtual[marco] = pagina` y `etiqueta[marco] = p->etiqueta`, además de incrementar `bloques_cargados`.

#### `liberar_tabla_paginas()`

**Líneas 433–454.** Propósito: destruir la tabla de páginas de un proceso y devolver sus marcos.
- **Parámetros:** `Sistema *s`, `int idx`.
- **Retorno:** `void`.
- **Papel concreto:** por cada entrada, pone a cero los 4096 bytes del marco, restaura `-1`/`0`/`'.'` en los metadatos, hace `free` del nodo y al final deja `tabla_paginas = NULL` y `bloques_cargados = 0`. Es la pieza clave de la limpieza sin fugas.

#### `asignar_marco_simulado()`

**Líneas 457–465.** Propósito: asignar un marco a un proceso simulado sin archivo que copiar.
- **Parámetros:** `Sistema *s`, `int idx`.
- **Retorno:** `int`, `0` si se asignó, `-1` si no hay marco o falla la inserción.
- **Papel concreto:** toma el primer marco libre, lo pone a cero e inserta la entrada de página con número igual a `bloques_cargados`.

#### `asignar_memoria()`

**Líneas 468–480.** Propósito: aplicar *first-fit* a los procesos simulados de los modos 1–4.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`; modifica `marcos` y `bloques_cargados`.
- **Papel concreto:** recorre las 26 ranuras, omite las que tienen ruta real (`ruta[0] != '\0'`) y completa sus bloques llamando a `asignar_marco_simulado` hasta agotar la memoria.

#### `buscar_proceso()`

**Líneas 483–490.** Propósito: buscar la ranura de un PID activo.
- **Parámetros:** `const Sistema *s`, `int pid`.
- **Retorno:** `int`, índice de la ranura o `-1`.
- **Papel concreto:** valida PID duplicado, localiza el proceso a liberar, identifica al hijo al registrar y permite anotar su tiempo al reapearlo.

#### `buscar_slot_libre()`

**Líneas 493–500.** Propósito: buscar una ranura libre entre las 26.
- **Parámetros:** `const Sistema *s`.
- **Retorno:** `int`, índice de la primera ranura inactiva o `-1`.
- **Papel concreto:** complementa la carga atómica: aunque haya marcos, sin ranura libre no se lanza el hijo.

#### `barra_progreso()`

**Líneas 506–516.** Propósito: construir la barra visual de ticks restantes.
- **Parámetros:** `int restantes`, `int iniciales`, `char *buf`, `size_t tam`.
- **Retorno:** `void`, escribe una cadena terminada en NUL.
- **Papel concreto:** genera 20 caracteres, `'#'` en proporción a `restantes / iniciales` y `'-'` para el resto, por ejemplo `[##################--]`.

#### `imprimir_mapa_memoria()`

**Líneas 519–562.** Propósito: dibujar el mapa en cuadrícula de 16 columnas (máximo 16 filas / 256 marcos) y la vida restante de los procesos.
- **Parámetros:** `const Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** imprime `TICK #`, marcos ocupados sobre `total_frames` y porcentaje; como máximo 256 marcos con la nota `... (N marcos mas; M en total)` y, para cada proceso activo, PID, páginas, barra, ticks, tiempo real, nombre y ruta (`ls -> /usr/bin/ls`).

#### `mostrar_estado()`

**Líneas 565–602.** Propósito: mostrar la vista clásica de los modos 1–4.
- **Parámetros:** `const Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** lista como máximo 256 marcos de `total_frames` con colores ANSI y una tabla `Slot | Etq | Nombre | Bloques | Cargados | Estado` con los estados EN MEMORIA, PARCIALMENTE CARGADO y EN ESPERA (SWAP).

#### `mostrar_marco()`

**Líneas 605–630.** Propósito: volcar hexadecimalmente los primeros 64 bytes de un marco ocupado.
- **Parámetros:** `const Sistema *s`, `int marco`.
- **Retorno:** `void`.
- **Papel concreto:** valida `0 <= marco < total_frames` y que esté ocupado; muestra PID, etiqueta, página virtual, offset y bytes, y cuatro filas de 16 bytes con ASCII (`putchar`), permitiendo verificar la cabecera `.ELF`.

#### `agregar_proceso()`

**Líneas 636–666.** Propósito: registrar un proceso simulado en una ranura libre.
- **Parámetros:** `Sistema *s`, `int pid`, `const char *nombre`, `int bloques`.
- **Retorno:** `int`, `0` correcto, `-1` cola llena, `-2` PID duplicado, `-3` bloques inválidos.
- **Papel concreto:** inicializa campos, fija la vida en `TICK_MIN`, incrementa `num_procesos` y llama a `asignar_memoria`.

#### `liberar_slot()`

**Líneas 668–686.** Propósito: liberar una ranura junto con sus páginas y marcos.
- **Parámetros:** `Sistema *s`, `int idx`.
- **Retorno:** `void`.
- **Papel concreto:** llama a `liberar_tabla_paginas`, imprime `termino: N marcos liberados`, restaura `pid = -1`, etiqueta `'A' + idx`, `ticks_restantes = 0` y decrementa `num_procesos`.

#### `liberar_proceso()`

**Líneas 688–702.** Propósito: finalizar un proceso por PID y reasignar la memoria.
- **Parámetros:** `Sistema *s`, `int pid`.
- **Retorno:** `int`, `0` si se liberó, `-1` si el PID no existe.
- **Papel concreto:** invoca `liberar_slot`, vuelve a `asignar_memoria` y recarga con `cargar_pendientes` las páginas que aún faltan a los procesos reales activos.

#### `modo_crear()`

**Líneas 704–760.** Propósito: modo 1, creación interactiva de procesos simulados.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** pide PID, nombre y bloques con `fgets`/`atoi`, valida duplicados y límites, llama a `agregar_proceso`, muestra el estado y repite mientras la respuesta sea `s`/`S`.

#### `modo_liberar()`

**Líneas 762–778.** Propósito: modo 2, finalización interactiva.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** verifica que existan procesos, solicita el PID y delega en `liberar_proceso`.

#### `menu_mostrar_opciones()`

**Líneas 780–786.** Propósito: imprimir las cuatro opciones del menú.
- **Parámetros:** ninguno.
- **Retorno:** `void`.
- **Papel concreto:** escribe en `stdout` las opciones 1–4 y el prompt `Seleccione: `; lo usa `modo_menu` en cada vuelta.

#### `modo_menu()`

**Líneas 788–853.** Propósito: modo 4, menú interactivo de las operaciones clásicas.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** bucle con `mostrar_estado` y `menu_mostrar_opciones`; opción 1 crea, 2 libera, 3 solo muestra y 4 termina; todas las lecturas van por `fgets` + `atoi`.

#### `modo_auto()`

**Líneas 855–903.** Propósito: modo 3, demostración automática del ciclo de vida.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** crea seis procesos, libera `editor` y `terminal`, intenta un proceso `gigante` de 15 bloques, muestra el estado entre pausas de `usleep` y libera todos al final.

#### `ahora_segundos()`

**Líneas 909–915.** Propósito: obtener el instante del reloj monotónico en segundos.
- **Parámetros:** ninguno.
- **Retorno:** `double`, segundos o `0.0` si falla `clock_gettime`.
- **Papel concreto:** sella `inicio_seg` al registrar el hijo y calcula `tiempo_real` al reapearlo.

#### `duracion_aleatoria()`

**Líneas 917–919.** Propósito: elegir la vida del proceso real entre 10 y 24 ticks.
- **Parámetros:** ninguno.
- **Retorno:** `unsigned int`, valor en `[TICK_MIN, TICK_MAX]`.
- **Papel concreto:** calcula `TICK_MIN + rand() % (TICK_MAX - TICK_MIN + 1)` y alimenta `ticks_iniciales`/`ticks_restantes`.

#### `es_ejecutable()`

**Líneas 921–929.** Propósito: comprobar que la ruta sea un archivo regular ejecutable.
- **Parámetros:** `const char *ruta`.
- **Retorno:** `int`, `1` si es ejecutable, `0` en caso contrario.
- **Papel concreto:** combina `stat`, `S_ISREG` y `access(X_OK)` antes de abrir o ejecutar.

#### `validar_elf()`

**Líneas 932–970.** Propósito: validar la cabecera ELF y devolver el descriptor abierto.
- **Parámetros:** `const char *ruta`, `size_t *tamano` (salida).
- **Retorno:** `int`, fd en lectura o `-1` cerrando el descriptor ante cualquier fallo.
- **Papel concreto:** `open(O_RDONLY)`, `fstat`, exige `st_size >= sizeof(Elf64_Ehdr)`, lee `EI_NIDENT` bytes con `read`, compara `ELFMAG0..3`, rebobina con `lseek(0, SEEK_SET)` y escribe `*tamano = st.st_size`. Es la primera barrera de la carga atómica.

#### `cargar_pagina()`

**Líneas 973–990.** Propósito: copiar una página del ELF al marco y registrar su entrada.
- **Parámetros:** `Sistema *s`, `int idx`, `int fd`, `int pagina`, `int marco`.
- **Retorno:** `int`, `0` si copia, `-1` si falla `pread` o la inserción.
- **Papel concreto:** `pread` de 4096 bytes en `pagina * PAGINA_BYTES`, relleno a cero del resto, guarda `offset`/`bytes`, llama a `insertar_entrada_pagina` e imprime `[+] marco ... <- nombre pagina ... offset ... bytes`.

#### `cargar_pendientes()`

**Líneas 993–1012.** Propósito: cargar las páginas que aún faltan de un proceso real.
- **Parámetros:** `Sistema *s`, `int idx`.
- **Retorno:** `int`, páginas cargadas o `-1` si no se puede abrir la ruta.
- **Papel concreto:** vuelve a abrir `p->ruta` y, mientras falten bloques, busca un marco libre y delega en `cargar_pagina`; cierra el fd al terminar. Se usa al liberar otro proceso.

#### `agregar_proceso_real()`

**Líneas 1015–1052.** Propósito: registrar al hijo real y copiar todas sus páginas desde el fd validado.
- **Parámetros:** `Sistema *s`, `const char *ruta`, `int pid`, `int paginas`, `size_t tamano`, `int fd`, `int ticks`.
- **Retorno:** `int`, `0` al registrar, `-1` si no hay ranura.
- **Papel concreto:** extrae el nombre base con `strrchr`, guarda ruta y tamaño, activa la ranura con los ticks aleatorios y copia cada página en un marco con `cargar_pagina`.

#### `dividir_comandos()`

**Líneas 1055–1072.** Propósito: dividir una línea en tokens por espacios o tabuladores.
- **Parámetros:** `char *linea` (modificable), `char **argv`, `int max`.
- **Retorno:** `int`, número de tokens.
- **Papel concreto:** sustituye separadores por NUL, respeta `max - 1` y termina `argv` con `NULL`; permite introducir varios nombres o rutas, o `e <ruta|nombre> [argumentos...]`, en una sola línea.

#### `ejecutar_binario()`

**Líneas 1075–1158.** Propósito: validar, reservar memoria y lanzar un binario ELF real con `fork` + `execv`, con la E/S del hijo aislada del simulador.
- **Parámetros:** `Sistema *s`, `int argc`, `char **argv`, `int start`.
- **Retorno:** `int`, `0` si se lanzó y registró, `-1` ante cualquier error.
- **Papel concreto:** llama a `es_ejecutable` y `validar_elf`, calcula `paginas = ceil(tamano / 4096)`, comprueba marcos libres y ranura (**carga atómica: sin recursos no hay `fork`**), prepara `args`, obtiene `ticks`, hace `fork`; el hijo aísla su E/S y ejecuta `execv` (o `perror` + `_exit(127)` si falla), y el padre registra con `agregar_proceso_real` antes de imprimir `[+] Proceso [A] (PID ...) cargado`.

**Rama del hijo (fragmento real del código, líneas 1126–1143):**

```c
    if (hijo == 0) {
        int devnull;

        close(fd);
        /* El binario no debe robar las teclas del simulador ni ensuciar
         * el mapa con su propia salida: se aísla su E/S antes de execv. */
        devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO)
                close(devnull);
        }
        execv(ruta, args);
        perror("execv");
        _exit(127);
    }
```

**Bug corregido y solución.** Antes de este bloque los hijos heredaban `stdin`/`stdout`/`stderr` del simulador: `execv("cat")` dejaba a `cat` leyendo del mismo terminal que `modo_fork` vigila con `select`, de modo que `cat` se comía las teclas posteriores (`dir`, `pwd`, ...) y su propia salida se mezclaba con el mapa de marcos. Por eso una secuencia `ls`, `cat`, `dir`, `pwd`, `q` no llegaba a cargar los cuatro procesos. Ahora el hijo cierra el `fd` del ELF que solo necesita el padre, abre `/dev/null` con `open(..., O_RDWR)` y redirige sus tres descriptores estándar con `dup2` antes de `execv`; el descriptor sobrante se cierra si es mayor que `STDERR_FILENO`. Así el binario **sigue siendo el ELF real ejecutado por `execv`**, pero ya no roba entradas ni contamina la salida: el padre conserva el `stdin` para sus comandos y el mapa queda limpio. La descarga de páginas no depende del hijo: el padre sigue copiándolas con `pread` y la vida de cada proceso continúa contándose por ticks en `procesar_tick`.

#### `reapear_hijos()`

**Líneas 1161–1174.** Propósito: recolectar hijos terminados sin bloquear y anotar su tiempo real.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `int`, `1` si hubo cambios, `0` si no.
- **Papel concreto:** bucle `waitpid(-1, &estado, WNOHANG)`; para PIDs conocidos marca `terminado = 1` y calcula `tiempo_real = ahora_segundos() - inicio_seg`.

#### `procesar_tick()`

**Líneas 1177–1197.** Propósito: avanzar el reloj global un tick y descontar la vida de los procesos.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** incrementa `tick_global`, imprime `[RELOJ] Tick #N completado (DURACION_TICK segundos transcurridos)`, decrementa `ticks_restantes` de cada ranura activa y, al llegar a cero, envía `SIGTERM`, hace `waitpid` si el hijo sigue vivo y llama a `liberar_slot`.

#### `terminar_todos()`

**Líneas 1200–1211.** Propósito: terminar todos los hijos reales y limpiar tablas y marcos.
- **Parámetros:** `Sistema *s`.
- **Retorno:** `void`.
- **Papel concreto:** para cada ranura activa con `pid > 0` envía `SIGTERM` y espera con `waitpid`; después invoca `sistema_limpiar` e imprime `[OK] Procesos terminados, tablas de paginas y marcos liberados.`

#### `lanzar_token()`

**Líneas 1214–1233.** Propósito: resolver y lanzar un token del modo 5, por nombre desde `$PATH` o por ruta directa.
- **Parámetros:** `Sistema *s`, `const char *token` (nombre o ruta).
- **Retorno:** `void`; no lanza nada si es builtin o si el nombre no se resuelve.
- **Papel concreto:** si `strchr(token, '/') == NULL` descarta builtins con `es_builtin` y usa `resolver_comando` (avisando `[!] No encontrado en $PATH: ...` si falta); si contiene `/` lo usa directamente. Prepara `args[0] = ruta`, `args[1] = NULL` y llama a `ejecutar_binario(s, 1, args, 0)`. Por aquí pasan `ls`, `cd`, `noexiste`, `e /bin/sleep 5` y las rutas absolutas.

#### `modo_fork()`

**Líneas 1235–1337.** Propósito: modo 5, carga real con interfaz no bloqueante y reloj de ticks.
- **Parámetros:** `Sistema *s`, `int argc`, `char **argv` (rutas iniciales).
- **Retorno:** `void`.
- **Papel concreto:** instala señales con `configurar_senales`, siembra `srand(time(NULL) ^ getpid())`, carga las rutas iniciales, dibuja el mapa y entra en `select(STDIN_FILENO + 1, ..., DURACION_TICK)`: timeout → `procesar_tick` + `imprimir_mapa_memoria`; entrada → comandos `e`, `v`, `l`/`mapa`, `t`, `q`/`salir`/`exit` o rutas directas; al salir, `terminar_todos` y el mensaje final `Saliendo del modo fork...`.

#### `uso()`

**Líneas 1339–1352.** Propósito: imprimir la ayuda en `stderr`.
- **Parámetros:** `const char *prog`.
- **Retorno:** `void`.
- **Papel concreto:** documenta las opciones 1–5, el ejemplo con dos binarios y los comandos internos del modo 5, indicando el valor actual de `DURACION_TICK`.

#### `main()`

**Líneas 1354–1392.** Propósito: punto de entrada y despacho de modos.
- **Parámetros:** `int argc`, `char **argv` (`argv[1]` es la opción).
- **Retorno:** `int`, `0` en salida normal, `1` si faltan argumentos o la opción no existe.
- **Papel concreto:** sin argumentos imprime `uso` y devuelve `1`; con argumentos llama a `sistema_init`, conmuta sobre `atoi(argv[1])` (1 crear, 2 liberar, 3 auto, 4 menú, 5 fork), muestra `uso` en el caso por defecto y siempre finaliza con `sistema_destruir`.

### 5.5 Tabla de páginas, marcos y asignación (líneas 385–500)

Cada proceso posee su propia `tabla_paginas`, una lista enlazada de `EntradaPagina` (líneas 51–55). `insertar_entrada_pagina` (409–431) agrega la tupla `(página virtual, marco)` y actualiza los metadatos globales del marco: `marcos[marco]` con el PID, `pagina_virtual[marco]` y `etiqueta[marco]` con la letra del dueño. `liberar_tabla_paginas` (433–454) recorre la lista: pone a cero los 4096 bytes de **cada marco ocupado**, restaura `-1`/`0`/`'.'`, libera el nodo y deja `bloques_cargados = 0`. Esa limpieza por marcos evita un `memset` de gigabytes en `sistema_limpiar`.

La asignación es *first-fit*: `buscar_marco_libre` (400–407) devuelve el primer índice con `-1` recorriendo `total_frames`, y `asignar_memoria` (468–480) lo usa para completar los bloques de los procesos simulados, omitiendo los procesos reales (que se cargan con `pread`). `contar_marcos_libres` (385–394) es la vista agregada que hace posible la carga atómica, y `buscar_slot_libre` (493–500) limita el número de procesos a 26, con etiquetas `'A'`..`'Z'`.

### 5.6 Validación ELF y carga atómica (líneas 921–970 y 1075–1158)

`es_ejecutable` (921–929) exige archivo regular y permiso `X_OK`. `validar_elf` (932–970) abre con `O_RDONLY`, comprueba el tamaño mínimo de `Elf64_Ehdr`, lee `EI_NIDENT` bytes, verifica la magia `ELFMAG` (`7f 45 4c 46`) y rebobina el descriptor para que `pread` pueda leer desde el offset cero.

La carga es **atómica** en `ejecutar_binario` (1075–1158): se calculan las páginas necesarias y se comparan con `contar_marcos_libres` (ahora sobre millones de marcos); además se exige una ranura libre. Solo después de ambas comprobaciones se llama a `fork()`. El hijo cierra el descriptor del ELF, abre `/dev/null` y redirige `stdin`, `stdout` y `stderr` con `dup2` antes de ejecutar `execv(ruta, args)`; si falla, imprime `perror` y `_exit(127)`. Ese aislamiento evita que el binario robe las teclas del simulador o ensucie el mapa con su salida. El padre registra el proceso con `agregar_proceso_real` (1015–1052) y copia **todas** las páginas con `cargar_pagina` (973–990) antes de imprimir `[+] Proceso [A] ...`. Si el registro falla, el hijo se termina con `SIGTERM` y se espera con `waitpid`; nunca queda memoria a medias.

### 5.7 Reloj de ticks, señales y limpieza (líneas 113–125 y 1177–1211)

`configurar_senales` (113–125) instala `manejador_sigint` (108–111) con `sigaction` y sin `SA_RESTART`. El manejador solo escribe la bandera `volatile sig_atomic_t terminar_simulacion` (línea 47); `select` devuelve `EINTR`, y `modo_fork` (1235–1337) rompe el bucle y llama a `terminar_todos` (1200–1211). El EOF de `fgets` marca la misma bandera, por lo que `Ctrl+D` y `Ctrl+C` siguen el mismo camino de salida.

Cada vencimiento de `select` (`tv_sec = DURACION_TICK`) ejecuta `procesar_tick` (1177–1197): incrementa `tick_global`, imprime `[RELOJ] Tick #N completado ...`, decrementa `ticks_restantes` de cada ranura activa y libera las que llegan a cero. Las vidas se eligen en `duracion_aleatoria` (917–919) entre 10 y 24 ticks. `barra_progreso` (506–516) e `imprimir_mapa_memoria` (519–562) traducen esos contadores a la barra `[#---]` y al porcentaje sobre `total_frames`.

La inicialización incorpora ahora `physical_ram` (253–260), `se_puede` (263–273) y `buscar_maximo` (276–287), que fijan el tamaño del buffer antes de cualquier proceso. Al salir, `terminar_todos` mata y espera a los hijos reales; `sistema_limpiar` (353–367) devuelve marcos y tablas a su estado inicial limpiando solo los marcos ocupados desde `liberar_tabla_paginas`, y `sistema_destruir` (369–382) libera el buffer y los cinco arreglos de metadatos antes del `return` de `main`.

### 5.8 Funciones del sistema (57 entre funciones, macros y tipos)

#### `DIR`


- **Cabecera:** `<dirent.h>`.
- **Propósito:** tipo opaco que representa un flujo de directorio abierto.
- **Parámetros:** tipo, sin parametros propios.
- **Retorno:** no aplica; `opendir` devuelve `DIR *`.
- **Uso:** `DIR *dir = opendir(directorio)` en `inicializar_catalogo`, comprobado contra `NULL` y cerrado con `closedir`.

#### `ELFMAG`


- **Cabecera:** `<elf.h>` (macros `ELFMAG0`, `ELFMAG1`, `ELFMAG2`, `ELFMAG3` y `EI_NIDENT`).
- **Propósito:** constantes de la magia ELF (`7f 45 4c 46`) para identificar binarios.
- **Parámetros:** macros sin parametros; se comparan con `ident[0..3]` y `ident[EI_MAG0..EI_MAG3]`.
- **Retorno:** no aplica.
- **Uso:** `archivo_es_elf` compara los 4 bytes leidos y `validar_elf` comprueba la cabecera completa antes de `pread`.

#### `FD_SET()`

- **Cabecera:** `<sys/select.h>`.
- **Propósito:** añadir un descriptor al conjunto vigilado por `select`.
- **Parámetros:** `STDIN_FILENO`, `&rfds`.
- **Retorno:** macro sin valor.
- **Uso:** en cada iteración del bucle de `modo_fork`, antes de `select`.

#### `FD_ZERO()`

- **Cabecera:** `<sys/select.h>`.
- **Propósito:** vaciar un conjunto de descriptores.
- **Parámetros:** `&rfds`.
- **Retorno:** macro sin valor.
- **Uso:** al inicio de cada iteración de `modo_fork`.

#### `S_ISREG()`

- **Cabecera:** `<sys/stat.h>`.
- **Propósito:** comprobar si el modo corresponde a un archivo regular.
- **Parámetros:** `st.st_mode`.
- **Retorno:** distinto de cero si es regular.
- **Uso:** en `es_ejecutable`, para descartar directorios y otros tipos.

#### `_exit()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** terminar el hijo inmediatamente sin vaciar buffers de stdio.
- **Parámetros:** `127`.
- **Retorno:** `void`, no retorna.
- **Uso:** en la rama hija de `ejecutar_binario` cuando `execv` falla.

#### `access()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** comprobar permisos de acceso a una ruta.
- **Parámetros:** `ruta`, `X_OK`.
- **Retorno:** `0` si está permitido, `-1` si no.
- **Uso:** en `es_ejecutable`, tras `stat` y `S_ISREG`.

#### `atoi()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** convertir una cadena decimal a entero.
- **Parámetros:** `linea`, `argv[1]`, argumentos numéricos.
- **Retorno:** `int`.
- **Uso:** PIDs, bloques, opciones de menú, número de marco y opción de `main`.

#### `calloc()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** reservar memoria inicializada a cero.
- **Parámetros:** `max` bytes para el buffer y `marcos_n` elementos para cada arreglo de metadatos.
- **Retorno:** `void *` o `NULL`.
- **Uso:** en `sistema_init` para el buffer máximo y los arreglos `marcos`, `offset`, `bytes`, `pagina_virtual` y `etiqueta`.

#### `clock_gettime()`

- **Cabecera:** `<time.h>`.
- **Propósito:** leer un reloj con resolución de nanosegundos.
- **Parámetros:** `CLOCK_MONOTONIC`, `&ts`.
- **Retorno:** `0` o `-1`.
- **Uso:** en `ahora_segundos` para medir `tiempo_real`.

#### `close()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** cerrar un descriptor.
- **Parámetros:** `fd`.
- **Retorno:** `0` o `-1`.
- **Uso:** en las rutas de error de `validar_elf`, al terminar `cargar_pendientes`, en el hijo de `ejecutar_binario` (el `fd` del ELF y el descriptor sobrante de `/dev/null`) y en el padre tras la carga.

#### `closedir()`


- **Cabecera:** `<dirent.h>`.
- **Propósito:** cerrar un flujo de directorio y liberar su descriptor.
- **Parámetros:** `dir`.
- **Retorno:** `0` o `-1`.
- **Uso:** al terminar el recorrido de cada directorio dentro de `inicializar_catalogo`.

#### `dirent`


- **Cabecera:** `<dirent.h>`.
- **Propósito:** `struct dirent`, entrada de directorio con el campo `d_name` usado como nombre del ejecutable.
- **Parámetros:** tipo, sin parametros propios.
- **Retorno:** no aplica; `readdir` devuelve `struct dirent *`.
- **Uso:** `struct dirent *entrada` en `inicializar_catalogo`; cada `entrada->d_name` se filtra y se guarda en el catalogo.

#### `dup2()`

- **Cabecera:** `<unistd.h>` (requerimiento POSIX; ya disponible con `_POSIX_C_SOURCE 200809L`).
- **Propósito:** duplicar un descriptor de archivo en otro descriptor concreto, cerrando el destino si ya estaba abierto; es la llamada estándar para redirigir la entrada o la salida.
- **Parámetros:** `oldfd`: descriptor de origen (el de `/dev/null` en el hijo); `newfd`: descriptor de destino (`STDIN_FILENO`, `STDOUT_FILENO` o `STDERR_FILENO`).
- **Retorno:** `int`: el propio `newfd` si tiene éxito, `-1` si falla (con `errno` indicando el error).
- **Uso:** concreto en la rama del hijo de `ejecutar_binario` (líneas 1134–1136): `dup2(devnull, STDIN_FILENO)`, `dup2(devnull, STDOUT_FILENO)` y `dup2(devnull, STDERR_FILENO)` antes de `execv`. Así `cat` no consume las teclas posteriores que el padre leerá con `select`/`fgets` y su salida no se mezcla con el mapa de marcos.

#### `execv()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** reemplazar la imagen del proceso por el binario indicado.
- **Parámetros:** `ruta`, `args`.
- **Retorno:** `-1` si falla; en éxito no retorna.
- **Uso:** en el hijo de `ejecutar_binario`, después de aislar su E/S con `/dev/null` y `dup2`; es la ejecución real conservada.

#### `exit()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** terminar el proceso con vaciado de buffers.
- **Parámetros:** `1`.
- **Retorno:** `void`, no retorna.
- **Uso:** si fallan `sigaction` o `calloc`.

#### `fflush()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** forzar la escritura de `stdout`.
- **Parámetros:** `stdout`.
- **Retorno:** `0` o `EOF`.
- **Uso:** tras cada prompt `Carga en caliente activa > ` en `modo_fork`.

#### `fgets()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** leer una línea limitada desde un flujo.
- **Parámetros:** buffer, tamaño, `stdin`.
- **Retorno:** `char *` o `NULL` en EOF.
- **Uso:** en todos los modos interactivos; el `NULL` provoca salida limpia.

#### `fork()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** crear un proceso hijo.
- **Parámetros:** ninguno.
- **Retorno:** `pid_t`: `0` hijo, positivo padre, `-1` error.
- **Uso:** en `ejecutar_binario`, después de verificar marcos y ranura.

#### `fprintf()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir formateado en un flujo.
- **Parámetros:** `stderr`, formato, argumentos.
- **Retorno:** número de caracteres o negativo.
- **Uso:** en `uso()`.

#### `free()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** liberar memoria dinámica.
- **Parámetros:** `s->memoria`, nodos de `EntradaPagina`.
- **Retorno:** `void`.
- **Uso:** en `sistema_destruir` y `liberar_tabla_paginas`.

#### `fstat()`

- **Cabecera:** `<sys/stat.h>`.
- **Propósito:** obtener información del archivo de un descriptor.
- **Parámetros:** `fd`, `&st`.
- **Retorno:** `0` o `-1`.
- **Uso:** en `validar_elf` para el tamaño mínimo y `st.st_size`.

#### `getenv()`


- **Cabecera:** `<stdlib.h>`.
- **Propósito:** leer el valor de una variable de entorno.
- **Parámetros:** `"PATH"`.
- **Retorno:** `char *` o `NULL` si no existe.
- **Uso:** en `inicializar_catalogo`; si es `NULL` o vacia se usa `/bin:/usr/bin` como respaldo.

#### `getpid()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** devolver el PID del proceso actual.
- **Parámetros:** ninguno.
- **Retorno:** `pid_t`.
- **Uso:** en la semilla de `srand` dentro de `modo_fork`.

#### `kill()`

- **Cabecera:** `<signal.h>`.
- **Propósito:** enviar una señal a un proceso.
- **Parámetros:** `pid`, `SIGTERM`.
- **Retorno:** `0` o `-1`.
- **Uso:** al agotarse el tick, en `terminar_todos` y si falla el registro del hijo.

#### `lseek()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** reposicionar el puntero de un descriptor.
- **Parámetros:** `fd`, `0`, `SEEK_SET`.
- **Retorno:** `off_t` o `-1`.
- **Uso:** en `validar_elf`, después de leer la identificación ELF.

#### `malloc()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** reservar memoria dinámica.
- **Parámetros:** `sizeof(EntradaPagina)`.
- **Retorno:** `void *` o `NULL`.
- **Uso:** en `insertar_entrada_pagina`.

#### `memset()`

- **Cabecera:** `<string.h>`.
- **Propósito:** rellenar un bloque con un byte.
- **Parámetros:** destino, `0`, longitud.
- **Retorno:** `void *`.
- **Uso:** limpieza de `sigaction`, marcos, buffer completo y colchón de página.

#### `open()`

- **Cabecera:** `<fcntl.h>`.
- **Propósito:** abrir un archivo y devolver su descriptor.
- **Parámetros:** `ruta`, `O_RDONLY` para el ELF; `/dev/null` con `O_RDWR` en el hijo.
- **Retorno:** fd o `-1`.
- **Uso:** en `validar_elf` y `cargar_pendientes`, y en la rama del hijo de `ejecutar_binario` para abrir `/dev/null` y redirigir su E/S con `dup2` antes de `execv`.

#### `opendir()`


- **Cabecera:** `<dirent.h>`.
- **Propósito:** abrir un directorio para recorrerlo.
- **Parámetros:** `directorio`, obtenido de `strtok_r` sobre `$PATH`.
- **Retorno:** `DIR *` o `NULL` si no se puede abrir.
- **Uso:** en `inicializar_catalogo`; un directorio que no abre se omite y no cuenta en `cat->directorios`.

#### `perror()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` el error actual con una etiqueta.
- **Parámetros:** texto (`sigaction`, `calloc`, `open`, `pread`, `fork`, ...).
- **Retorno:** `void`.
- **Uso:** en todas las llamadas del sistema que pueden fallar.

#### `pread()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** leer desde un offset explícito sin mover el puntero.
- **Parámetros:** `fd`, destino, `PAGINA_BYTES`, `pagina * PAGINA_BYTES`.
- **Retorno:** `ssize_t`.
- **Uso:** en `cargar_pagina`, copia cada página al marco físico.

#### `printf()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir salida formateada en `stdout`.
- **Parámetros:** formato y argumentos.
- **Retorno:** caracteres escritos.
- **Uso:** menús, estados, mapa, barras, volcados y mensajes `[+]`, `[-]`, `[RELOJ]`, `[OK]`.

#### `putchar()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir un carácter en `stdout`.
- **Parámetros:** carácter ASCII o `'.'`.
- **Retorno:** carácter o `EOF`.
- **Uso:** columna ASCII de `mostrar_marco`.

#### `rand()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** generar un entero pseudoaleatorio.
- **Parámetros:** ninguno.
- **Retorno:** `int`.
- **Uso:** en `duracion_aleatoria` (10–24 ticks).

#### `read()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** leer bytes desde la posición actual del descriptor.
- **Parámetros:** `fd`, `ident`, `EI_NIDENT`.
- **Retorno:** `ssize_t`.
- **Uso:** en `validar_elf` para comprobar `ELFMAG`.

#### `readdir()`


- **Cabecera:** `<dirent.h>`.
- **Propósito:** Leer sucesivamente las entradas de un directorio abierto.
- **Parámetros:** `dir`, puntero `DIR *` devuelto por `opendir`.
- **Retorno:** `struct dirent *` con cada entrada, o `NULL` al terminar o si hay error.
- **Uso:** en el bucle `while ((entrada = readdir(dir)) != NULL ...)` de `inicializar_catalogo`, donde `entrada->d_name` se filtra y se indexa.

#### `select()`

- **Cabecera:** `<sys/select.h>`.
- **Propósito:** esperar eventos con tiempo de espera.
- **Parámetros:** `STDIN_FILENO + 1`, `&rfds`, `NULL`, `NULL`, `&tv`.
- **Retorno:** descriptores listos, `0` por timeout o `-1`.
- **Uso:** bucle principal de `modo_fork`; el timeout dispara el tick.

#### `sigaction()`

- **Cabecera:** `<signal.h>`.
- **Propósito:** instalar la acción asociada a una señal.
- **Parámetros:** `SIGINT`, `&sa`, `NULL`.
- **Retorno:** `0` o `-1`.
- **Uso:** en `configurar_senales`.

#### `sigemptyset()`

- **Cabecera:** `<signal.h>`.
- **Propósito:** inicializar una máscara de señales vacía.
- **Parámetros:** `&sa.sa_mask`.
- **Retorno:** `0` o `-1`.
- **Uso:** en `configurar_senales`, antes de `sigaction`.

#### `sizeof()`

- **Cabecera:** operador del lenguaje C, sin cabecera.
- **Propósito:** obtener el tamaño en bytes de un tipo u objeto.
- **Parámetros:** tipo o expresión.
- **Retorno:** `size_t`.
- **Uso:** en `malloc`, `calloc`, `memset` y límites de `fgets`.

#### `snprintf()`


- **Cabecera:** `<stdio.h>`.
- **Propósito:** formatear una cadena con un limite de longitud.
- **Parámetros:** buffer destino, tamano, formato y argumentos.
- **Retorno:** `int` con la longitud que se habria escrito.
- **Uso:** en `inicializar_catalogo` para construir `ruta = directorio + "/" + d_name` y copiar nombre/ruta sin desbordar `MAX_NOMBRE_CMD`/`MAX_RUTA_CMD`.

#### `srand()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** sembrar el generador pseudoaleatorio.
- **Parámetros:** `time(NULL) ^ getpid()`.
- **Retorno:** `void`.
- **Uso:** al entrar en `modo_fork`.

#### `stat()`

- **Cabecera:** `<sys/stat.h>`.
- **Propósito:** obtener información de un archivo por ruta.
- **Parámetros:** `ruta`, `&st`.
- **Retorno:** `0` o `-1`.
- **Uso:** en `es_ejecutable`.

#### `strchr()`


- **Cabecera:** `<string.h>`.
- **Propósito:** buscar la primera aparicion de un caracter en una cadena.
- **Parámetros:** `token`, `'/'`.
- **Retorno:** `char *` o `NULL`.
- **Uso:** en `lanzar_token` decide si el token es una ruta directa o un nombre que debe resolverse en el catalogo.

#### `strcmp()`

- **Cabecera:** `<string.h>`.
- **Propósito:** comparar dos cadenas terminadas en NUL.
- **Parámetros:** línea leída y literales (`q`, `salir`, `exit`, `t`, `l`, `mapa`).
- **Retorno:** `0` si son iguales.
- **Uso:** clasificación de comandos en `modo_fork`.

#### `strcspn()`

- **Cabecera:** `<string.h>`.
- **Propósito:** medir el prefijo sin caracteres de un conjunto.
- **Parámetros:** `linea`, `"\n"` o `"\r\n"`.
- **Retorno:** `size_t`.
- **Uso:** quitar el salto de línea de `fgets`.

#### `strncmp()`


- **Cabecera:** `<string.h>`.
- **Propósito:** comparar los primeros `n` caracteres de dos cadenas.
- **Parámetros:** `linea`, `"bin"`, `3`.
- **Retorno:** `0` si los prefijos coinciden.
- **Uso:** en `modo_fork` reconoce el comando `bin <nombre>` sin confundirlo con otros tokens.

#### `strncpy()`

- **Cabecera:** `<string.h>`.
- **Propósito:** copiar hasta `n` bytes entre cadenas.
- **Parámetros:** destino, origen, `MAX_NOMBRE - 1` o `MAX_RUTA - 1`.
- **Retorno:** `char *`.
- **Uso:** copiar nombres y rutas con límite, forzando el NUL.

#### `strrchr()`

- **Cabecera:** `<string.h>`.
- **Propósito:** buscar la última aparición de un carácter.
- **Parámetros:** `ruta`, `'/'`.
- **Retorno:** `char *` o `NULL`.
- **Uso:** en `agregar_proceso_real` para mostrar solo el nombre base.

#### `strtok_r()`


- **Cabecera:** `<string.h>` (extension POSIX).
- **Propósito:** dividir una cadena en tokens de forma reentrante.
- **Parámetros:** `copia_path`, `":"`, `&saveptr`.
- **Retorno:** `char *` al siguiente token o `NULL` cuando se acaba `$PATH`.
- **Uso:** recorre los directorios de `$PATH` en orden dentro de `inicializar_catalogo`.

#### `sysconf()`

- **Cabecera:** `<unistd.h>` (extensión POSIX).
- **Propósito:** consultar parámetros de configuración del sistema en tiempo de ejecución.
- **Parámetros:** `_SC_PHYS_PAGES` y `_SC_PAGE_SIZE` en `physical_ram`.
- **Retorno:** `long` con el valor solicitado, o `-1` si falla.
- **Uso:** `physical_ram` multiplica ambos valores para obtener el tope de RAM física de la búsqueda del buffer máximo.

#### `_SC_PHYS_PAGES` / `_SC_PAGE_SIZE`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** constantes para el número de páginas físicas y el tamaño de página.
- **Parámetros:** macros sin parámetros, pasados a `sysconf`.
- **Retorno:** no aplica.
- **Uso:** en `physical_ram` como argumentos de `sysconf`.

#### `INT_MAX`

- **Cabecera:** `<limits.h>`.
- **Propósito:** máximo valor representable por `int`.
- **Parámetros:** macro sin parámetros.
- **Retorno:** no aplica.
- **Uso:** en `sistema_init` limita `total_frames` antes de convertir `marcos_n` (`size_t`) en `int`.

#### `time()`

- **Cabecera:** `<time.h>`.
- **Propósito:** devolver el tiempo actual en segundos.
- **Parámetros:** `NULL`.
- **Retorno:** `time_t`.
- **Uso:** en la semilla de `srand`.

#### `usleep()`

- **Cabecera:** `<unistd.h>`.
- **Propósito:** suspender durante microsegundos.
- **Parámetros:** `800000`, `1200000`.
- **Retorno:** `0` o `-1`.
- **Uso:** pausas entre pasos de `modo_auto`.

#### `waitpid()`

- **Cabecera:** `<sys/wait.h>`.
- **Propósito:** esperar un cambio de estado de un hijo.
- **Parámetros:** `pid` o `-1`, `&estado`/`NULL`, `0` o `WNOHANG`.
- **Retorno:** `pid_t`.
- **Uso:** `reapear_hijos`, `procesar_tick`, `terminar_todos` y fallo de registro.

### 5.9 Resumen de las 50 funciones propias

| # | Función | Líneas | Papel en una línea |
|:-:|---|:--:|---|
| 1 | `manejador_sigint` | 108–111 | Marca la bandera de salida al recibir `SIGINT` |
| 2 | `configurar_senales` | 113–125 | Instala el manejador con `sigaction` sin `SA_RESTART` |
| 3 | `catalogo_tiene` | 128–136 | Conserva el primer nombre del PATH |
| 4 | `archivo_es_elf` | 139–152 | Filtra la magia ELF de 4 bytes |
| 5 | `inicializar_catalogo` | 155–207 | Indexa los ELF de $PATH e imprime el conteo |
| 6 | `resolver_comando` | 210–218 | Nombre suelto a la primera ruta completa |
| 7 | `listar_coincidencias` | 221–234 | Implementa `bin <nombre>` |
| 8 | `es_builtin` | 237–250 | Reconoce 18 comandos internos del shell |
| 9 | `physical_ram` | 253–260 | RAM física con `sysconf` para fijar el tope |
| 10 | `se_puede` | 263–273 | Prueba si `malloc` otorga un bloque |
| 11 | `buscar_maximo` | 276–287 | Búsqueda binaria del mayor bloque aceptado |
| 12 | `sistema_init` | 289–351 | Reserva buffer máximo y metadatos dinámicos |
| 13 | `sistema_limpiar` | 353–367 | Reinicia marcos sin `memset` del buffer |
| 14 | `sistema_destruir` | 369–382 | Libera buffer y cinco arreglos de metadatos |
| 15 | `contar_marcos_libres` | 385–394 | Cuenta marcos libres para la carga atómica |
| 16 | `buscar_marco_libre` | 400–407 | Primer marco libre, *first-fit* |
| 17 | `insertar_entrada_pagina` | 409–431 | Agrega página virtual → marco y metadatos |
| 18 | `liberar_tabla_paginas` | 433–454 | Limpia solo marcos ocupados y libera la tabla |
| 19 | `asignar_marco_simulado` | 457–465 | Asigna un marco a un proceso simulado |
| 20 | `asignar_memoria` | 468–480 | Completa bloques de los modos 1–4 |
| 21 | `buscar_proceso` | 483–490 | Busca una ranura por PID |
| 22 | `buscar_slot_libre` | 493–500 | Busca ranura libre entre 26 |
| 23 | `barra_progreso` | 506–516 | Genera la barra `[#---]` de ticks |
| 24 | `imprimir_mapa_memoria` | 519–562 | Mapa 16 columnas, hasta 256 marcos y vidas |
| 25 | `mostrar_estado` | 565–602 | Vista clásica con colores ANSI |
| 26 | `mostrar_marco` | 605–630 | Volcado hexadecimal de 64 bytes |
| 27 | `agregar_proceso` | 636–666 | Crea un proceso simulado |
| 28 | `liberar_slot` | 668–686 | Libera ranura, páginas y marcos |
| 29 | `liberar_proceso` | 688–702 | Finaliza por PID y reasigna |
| 30 | `modo_crear` | 704–760 | Modo 1: alta interactiva |
| 31 | `modo_liberar` | 762–778 | Modo 2: baja interactiva |
| 32 | `menu_mostrar_opciones` | 780–786 | Imprime el menú 1–4 |
| 33 | `modo_menu` | 788–853 | Modo 4: menú interactivo |
| 34 | `modo_auto` | 855–903 | Modo 3: demostración automática |
| 35 | `ahora_segundos` | 909–915 | Reloj monotónico en segundos |
| 36 | `duracion_aleatoria` | 917–919 | Vida aleatoria de 10 a 24 ticks |
| 37 | `es_ejecutable` | 921–929 | Valida ruta regular y ejecutable |
| 38 | `validar_elf` | 932–970 | Valida magia ELF y devuelve el fd |
| 39 | `cargar_pagina` | 973–990 | Copia una página al marco con `pread` |
| 40 | `cargar_pendientes` | 993–1012 | Carga páginas pendientes del proceso real |
| 41 | `agregar_proceso_real` | 1015–1052 | Registra el hijo y copia sus páginas |
| 42 | `dividir_comandos` | 1055–1072 | Tokeniza la línea de comandos |
| 43 | `ejecutar_binario` | 1075–1158 | Carga atómica, `fork` + `execv` y E/S del hijo aislada con `/dev/null` y `dup2` |
| 44 | `reapear_hijos` | 1161–1174 | `waitpid(WNOHANG)` y tiempo real |
| 45 | `procesar_tick` | 1177–1197 | Descuenta ticks y libera al llegar a cero |
| 46 | `terminar_todos` | 1200–1211 | Mata hijos y limpia todo |
| 47 | `lanzar_token` | 1214–1233 | Resuelve por nombre o ruta y delega en `ejecutar_binario` |
| 48 | `modo_fork` | 1235–1337 | Modo 5: `select`, comandos y reloj |
| 49 | `uso` | 1339–1352 | Ayuda en `stderr` |
| 50 | `main` | 1354–1392 | Despacha modos y libera al salir |

### 5.10 Catálogo, resolución por nombre y ruta completa

Al entrar en el modo 5, `modo_fork` llama una sola vez a `inicializar_catalogo` (155–207). El catálogo es una tabla de pares `nombre -> ruta` (`EntradaCatalogo`, líneas 86–89) con un máximo de `MAX_CATALOGO 4096` entradas. Se recorre `$PATH` con `strtok_r` en el orden original; para cada directorio se aceptan solo archivos regulares (`S_ISREG`), ejecutables (`access(X_OK)`) con magia ELF (`archivo_es_elf`). `catalogo_tiene` (128–136) descarta cualquier nombre ya visto, por lo que **se conserva el primer `match` en orden de `$PATH`**: si `/usr/bin` aparece antes que `/bin`, `ls` se resuelve a `/usr/bin/ls`, tal como muestra la corrida real.

Cuando el usuario teclea un nombre suelto, `lanzar_token` (1214–1233) mira si contiene `/`. Si no lo contiene, comprueba primero `es_builtin` (237–250): `cd`, `alias`, `export`, `source`, `history`, `jobs`, `fg`, `bg`, `wait`, `read`, `set`, `shift`, `trap`, `umask`, `unset`, `times`, `exit` y `salir` son internos del shell y no tienen archivo en disco, así que se avisa `[!] 'cd' es un comando interno del shell, no tiene ejecutable en disco.` En segundo lugar llama a `resolver_comando` (210–218); si no hay ruta, imprime `[!] No encontrado en $PATH: noexiste`. Si hay ruta, o si el token ya incluye `/` (por ejemplo `e /bin/sleep 5`), se usa directamente como argumento de `ejecutar_binario`.

El comando `bin <nombre>` invoca `listar_coincidencias` (221–234) y muestra todas las rutas guardadas para ese nombre junto con `  N ruta(s) encontrada(s).` En la corrida, `bin ls` devuelve `/usr/bin/ls` y `1 ruta(s) encontrada(s).`, coherente con la regla de primer `match`.

La ruta resuelta no solo se usa para `execv`: `agregar_proceso_real` (1015–1052) la guarda en `p->ruta`, e `imprimir_mapa_memoria` (519–562) la añade al final de la línea de cada proceso activo. Por eso el mapa muestra textualmente:

```text
  [A] PID:221979 | Pags: 35 | [####################] 10/10 ticks | real 0.006 s | ls -> /usr/bin/ls
```

Esa línea `ls -> /usr/bin/ls` es la prueba visible de que el nombre tecleado se resolvió desde `$PATH` y de que los 35 marcos del proceso `A` provienen de `/usr/bin/ls`.

### 5.11 Overcommit de Linux y uso real de memoria

`sistema_init` reserva unos **15 GiB de espacio de direcciones virtual** (`calloc(16008581120, 1)`) y unos 3908345 marcos de metadatos (~125 MB de punteros y contadores si se tocan todos). Linux acepta esa reserva gracias al *overcommit*: `malloc`/`calloc` devuelven un puntero válido sin respaldar físicamente todas las páginas; las páginas se asignan solo cuando se escriben (*demand paging*).

Por eso la corrida arranca con `[+] Buffer maximo reservado: 16008581120 bytes (14.91 GiB)` y, sin embargo, el **RSS real observado fue de unos 98 MB**: se tocan únicamente las páginas de los cuatro binarios copiados en la corrida (`ls`, 35 páginas; `cat`, 10; `dir`, 35; `pwd`, 9; 89 en total) y los arreglos de metadatos que se inicializan. El bucle que marca los marcos como libres escribe en `marcos`, `offset`, `bytes`, `pagina_virtual` y `etiqueta`, pero **no** recorre el buffer de 15 GiB. De hecho, `sistema_limpiar` eliminó el `memset` de todo el buffer: solo `liberar_tabla_paginas` pone a cero los 4096 bytes de los marcos efectivamente ocupados. Así el simulador dispone de millones de marcos sin consumir gigabytes de RAM real.

## 6. Diagramas de flujo

### 6.1 Diagrama de bloques: cómo `main()` llama a las funciones

Este diagrama muestra las **llamadas entre funciones** del programa (quién invoca a quién), desde `main()` hasta las utilidades de cada modo. No es un flujo de datos, sino el grafo de apelados: cada flecha es una llamada real presente en el código. Incluye las funciones incorporadas en la comparación con la referencia (tabla de páginas, validación ELF, mapa de marcos, reloj de ticks y señales), el dimensionamiento dinámico del buffer (`physical_ram` → `buscar_maximo` → `se_puede`) y el catálogo de `$PATH`: `inicializar_catalogo` se llama al entrar en el modo 5; `lanzar_token` resuelve nombres con `resolver_comando` y `bin` usa `listar_coincidencias`.

```mermaid
flowchart TD
    MAIN["main()"] --> INIT["sistema_init()"]
    INIT --> PR["physical_ram()"]
    PR --> SP["se_puede()"]
    PR --> BMX["buscar_maximo()"]
    BMX --> SP
    INIT --> DEC{"opcion = atoi(argv[1])"}

    DEC -->|"1"| M1["modo_crear()"]
    DEC -->|"2"| M2["modo_liberar()"]
    DEC -->|"3"| M3["modo_auto()"]
    DEC -->|"4"| M4["modo_menu()"]
    DEC -->|"5"| M5["modo_fork()"]
    DEC -->|"otra"| USO["uso()"]

    M1 --> AG["agregar_proceso()"]
    M1 --> ME["mostrar_estado()"]
    M2 --> LP["liberar_proceso()"]
    M2 --> ME
    M3 --> AG
    M3 --> LP
    M3 --> ME
    M4 --> MMO["menu_mostrar_opciones()"]
    M4 --> ME
    M4 --> AG
    M4 --> LP

    AG --> BP["buscar_proceso()"]
    AG --> BS["buscar_slot_libre()"]
    AG --> AM["asignar_memoria()"]
    AM --> AMS["asignar_marco_simulado()"]
    AMS --> BML["buscar_marco_libre()"]
    AMS --> IP["insertar_entrada_pagina()"]

    LP --> BP
    LP --> LS["liberar_slot()"]
    LS --> LTP["liberar_tabla_paginas()"]
    LP --> AM
    LP --> CP["cargar_pendientes()"]
    CP --> BML
    CP --> CG["cargar_pagina()"]
    CG --> IP

    M5 --> CS["configurar_senales()"]
    CS --> MSIG["manejador_sigint()"]
    M5 --> IC["inicializar_catalogo()"]
    IC --> CT["catalogo_tiene()"]
    IC --> AE["archivo_es_elf()"]
    M5 --> DC["dividir_comandos()"]
    M5 --> LT["lanzar_token()"]
    LT --> IB["es_builtin()"]
    LT --> RC["resolver_comando()"]
    M5 --> LC["listar_coincidencias()"]
    M5 --> EB["ejecutar_binario()"]
    LT --> EB
    M5 --> PT["procesar_tick()"]
    M5 --> IMM["imprimir_mapa_memoria()"]
    M5 --> MV["mostrar_marco()"]
    M5 --> RH["reapear_hijos()"]
    M5 --> TT["terminar_todos()"]

    EB --> EE["es_ejecutable()"]
    EB --> VE["validar_elf()"]
    EB --> DA["duracion_aleatoria()"]
    EB --> CFR["contar_marcos_libres()"]
    EB --> BML
    EB --> BS
    EB --> APR["agregar_proceso_real()"]
    APR --> AS["ahora_segundos()"]
    APR --> CG
    RH --> AS
    RH --> BP

    PT --> LS
    PT --> AHK["ahora_segundos()"]
    TT --> SL["sistema_limpiar()"]
    SL --> LS
    IMM --> BPGB["barra_progreso()"]
    IMM --> CFR

    MAIN --> SD["sistema_destruir()"]
    USO --> SD
    SD --> RET["return 0"]
```

Lectura rápida: `sistema_init` consulta la RAM con `physical_ram`, decide el tamaño del buffer con `buscar_maximo` apoyado en `se_puede`, y solo entonces entra en el despacho de modos; los modos 1–4 comparten el núcleo simulado (`agregar_proceso`, `liberar_proceso`, `mostrar_estado`) y toda página pasa por `insertar_entrada_pagina`. El modo 5 usa la rama real (`ejecutar_binario` → `validar_elf` → `agregar_proceso_real` → `cargar_pagina` → `insertar_entrada_pagina`), comprueba `contar_marcos_libres` antes de `fork`, y alimenta el mapa con `imprimir_mapa_memoria` y el reloj con `procesar_tick`. Antes de ese bucle, `inicializar_catalogo` indexa los ELF de `$PATH`, `lanzar_token` convierte nombres en rutas completas y `listar_coincidencias` atiende `bin`. Todas las ramas convergen en `sistema_destruir()` antes de `return 0`.

### 6.2 Ciclo del reloj de ticks y salida por señal

```mermaid
flowchart TD
    INI["modo_fork(): select con DURACION_TICK"] --> DEC{"select devolvio un descriptor"}
    DEC -->|"timeout cero"| TICK["procesar_tick()"]
    DEC -->|"entrada lista"| CMD["leer y ejecutar comando"]
    DEC -->|"EINTR por SIGINT"| EXIT["terminar_todos()"]

    TICK --> INC["tick_global mas uno"]
    INC --> LOOP["recorrer las 26 ranuras activas"]
    LOOP --> DEC2{"ticks_restantes llegaron a cero"}
    DEC2 -->|"no"| MAPA["imprimir_mapa_memoria()"]
    DEC2 -->|"si"| DEC3{"hijo aun no terminado"}
    DEC3 -->|"si"| KILL["kill SIGTERM y waitpid"]
    DEC3 -->|"no"| SLOT["liberar_slot()"]
    KILL --> SLOT
    SLOT --> LTP["liberar_tabla_paginas(): marcos a menos uno"]
    LTP --> MAPA
    MAPA --> PROMPT["prompt Carga en caliente activa"]
    CMD --> REAP["reapear_hijos(): tiempo real"]
    REAP --> PROMPT
    PROMPT --> INI
    EXIT --> CLEAN["sistema_limpiar() y sistema_destruir()"]
    CLEAN --> END["return 0"]
```

El timeout de `select` es el único disparador del reloj: `procesar_tick` decrementa la vida de todos los procesos activos y libera los que agotan sus 10–24 ticks, devolviendo sus marcos mediante `liberar_tabla_paginas`. Un `SIGINT` interrumpe `select` (`EINTR`), la bandera `terminar_simulacion` rompe el bucle y `terminar_todos` cierra hijos, tablas y marcos antes de retornar.


### 6.3 Flujo de resolución de nombres desde `$PATH`

Este diagrama muestra el camino que sigue un token tecleado en el modo 5 hasta convertirse en la ruta completa que recibe `execv`. Los nodos de decisión se escriben sin signos de interrogación para conservar la sintaxis Mermaid.

```mermaid
flowchart TD
    IN["token tecleado en el modo 5"] --> LT["lanzar_token()"]
    LT --> BARRA{"el token contiene barra"}
    BARRA -->|"si"| DIRECTO["usar el token como ruta directa"]
    BARRA -->|"no"| BUILTIN{"es_builtin"}
    BUILTIN -->|"si"| AVISO["aviso de comando interno del shell"]
    BUILTIN -->|"no"| RES["resolver_comando() en el catalogo"]
    RES --> ENCONTRADA{"ruta encontrada"}
    ENCONTRADA -->|"si"| RUTA["primera ruta de PATH, por ejemplo /usr/bin/ls"]
    ENCONTRADA -->|"no"| FALLO["aviso No encontrado en PATH"]
    CAT["inicializar_catalogo(): opendir, readdir, S_ISREG, X_OK, magia ELF"] --> RES
    DIRECTO --> EXEC["ejecutar_binario()"]
    RUTA --> EXEC
    EXEC --> MAPA["imprimir_mapa_memoria(): nombre seguido de la ruta completa"]
```

`catalogo_tiene` garantiza que `resolver_comando` encuentre una sola ruta por nombre: la primera en orden de `$PATH`. De ahí que la línea del mapa sea `ls -> /usr/bin/ls` y que `bin ls` devuelva `/usr/bin/ls` con `1 ruta(s) encontrada(s).`

## 7. Ejecución

Compilación normal y compilación acelerada para pruebas (el reloj pasa de 10 s a 1 s por tick) y corrida real de la secuencia `ls`, `cat`, `dir`, `pwd`, `q`:

```bash
gcc -O2 -Wall -Wextra programs/program-3.c -o /tmp/opencode/p3-doc
gcc -O2 -Wall -Wextra -DDURACION_TICK=1 programs/program-3.c -o /tmp/opencode/p3-doc-fast
printf 'ls\ncat\ndir\npwd\nq\n' | /tmp/opencode/p3-doc 5 > /tmp/opencode/p3_io_out.txt
```

Salida real de `/tmp/opencode/p3_io_out.txt` (recortada: se omiten filas repetidas de la cuadrícula y la mayor parte de la carga de páginas; PID, bytes y tiempos son los de la corrida documentada):

```text
[+] Buffer maximo reservado: 16008581120 bytes (14.91 GiB)
[+] Marcos fisicos disponibles: 3908345 de 4096 bytes
[+] Catalogo: 2563 ejecutables ELF en 22 directorios de $PATH

=== MODO 5: CARGA REAL DE BINARIOS (tick cada 10 s) ===
Comandos:
  ls, cat, ...     cargar por nombre (se resuelve en $PATH)
  e <ruta|nombre>  cargar y ejecutar un ELF
  bin <nombre>     mostrar todas las rutas del catalogo
  v <marco>        volcar 64 bytes de un marco
  l / mapa         mostrar el estado
  t               terminar todos los procesos
  q / salir       salir
   ... (salida recortada) ...
Carga en caliente activa >   [+] marco   0  <- ls  pagina 0  offset        0  4096 bytes
  [+] marco   1  <- ls  pagina 1  offset     4096  4096 bytes
[+] Proceso [A] (PID 221979) cargado: '/usr/bin/ls' (142312 bytes -> 35 paginas, vida 10 ticks)
   ... (salida recortada) ...
  [A] PID:221979 | Pags: 35 | [####################] 10/10 ticks | real 0.000 s | ls -> /usr/bin/ls
   ... (salida recortada) ...
Carga en caliente activa >   [+] marco  35  <- cat  pagina 0  offset        0  4096 bytes
  [+] marco  36  <- cat  pagina 1  offset     4096  4096 bytes
[+] Proceso [B] (PID 221980) cargado: '/usr/bin/cat' (39384 bytes -> 10 paginas, vida 13 ticks)
   ... (salida recortada) ...
  [A] PID:221979 | Pags: 35 | [####################] 10/10 ticks | real 0.000 s | ls -> /usr/bin/ls
  [B] PID:221980 | Pags: 10 | [####################] 13/13 ticks | real 0.000 s | cat -> /usr/bin/cat
   ... (salida recortada) ...
Carga en caliente activa >   [+] marco  45  <- dir  pagina 0  offset        0  4096 bytes
  [+] marco  46  <- dir  pagina 1  offset     4096  4096 bytes
[+] Proceso [C] (PID 221981) cargado: '/usr/bin/dir' (142312 bytes -> 35 paginas, vida 16 ticks)
   ... (salida recortada) ...
  [A] PID:221979 | Pags: 35 | [####################] 10/10 ticks | real 0.006 s | ls -> /usr/bin/ls
  [B] PID:221980 | Pags: 10 | [####################] 13/13 ticks | real 0.000 s | cat -> /usr/bin/cat
  [C] PID:221981 | Pags: 35 | [####################] 16/16 ticks | real 0.000 s | dir -> /usr/bin/dir
   ... (salida recortada) ...
Carga en caliente activa >   [+] marco  80  <- pwd  pagina 0  offset        0  4096 bytes
  [+] marco  81  <- pwd  pagina 1  offset     4096  4096 bytes
[+] Proceso [D] (PID 221982) cargado: '/usr/bin/pwd' (35336 bytes -> 9 paginas, vida 22 ticks)
   ... (salida recortada) ...
  [A] PID:221979 | Pags: 35 | [####################] 10/10 ticks | real 0.006 s | ls -> /usr/bin/ls
  [B] PID:221980 | Pags: 10 | [####################] 13/13 ticks | real 0.006 s | cat -> /usr/bin/cat
  [C] PID:221981 | Pags: 35 | [####################] 16/16 ticks | real 0.000 s | dir -> /usr/bin/dir
  [D] PID:221982 | Pags:  9 | [####################] 22/22 ticks | real 0.000 s | pwd -> /usr/bin/pwd
   ... (salida recortada) ...
Carga en caliente activa > 
[-] Proceso [A] (PID 221979 - 'ls') termino: 35 marcos liberados.

[-] Proceso [B] (PID 221980 - 'cat') termino: 10 marcos liberados.

[-] Proceso [C] (PID 221981 - 'dir') termino: 35 marcos liberados.

[-] Proceso [D] (PID 221982 - 'pwd') termino: 9 marcos liberados.
[OK] Procesos terminados, tablas de paginas y marcos liberados.
Saliendo del modo fork. Simulacion finalizada sin fugas de memoria.
```

Lectura de la corrida: las tres primeras líneas confirman el dimensionamiento dinámico (14.91 GiB y 3908345 marcos de 4096 bytes) y el catálogo de 2563 ELF en 22 directorios de `$PATH`. Teclear `ls`, `cat`, `dir` y `pwd` sin escribir rutas hace que `lanzar_token` consulte `resolver_comando` y obtenga `/usr/bin/ls`, `/usr/bin/cat`, `/usr/bin/dir` y `/usr/bin/pwd`; los cuatro se cargan como procesos `[A]`…`[D]` (PIDs 221979–221982) y el mapa lo hace visible con `ls -> /usr/bin/ls`, `cat -> /usr/bin/cat`, `dir -> /usr/bin/dir` y `pwd -> /usr/bin/pwd`. Las vidas asignadas fueron 10, 13, 16 y 22 ticks, y la cuadrícula muestra 35 + 10 + 35 + 9 = 89 marcos ocupados antes de la salida; como la corrida termina antes de que venza `DURACION_TICK`, todos los mapas siguen en `TICK #0`.

**Por qué antes no se cargaban los cuatro:** los hijos creados con `fork()` heredaban `stdin`/`stdout` del simulador. Al teclear `cat` justo después de `ls`, el `cat` real se quedó leyendo el mismo terminal que `modo_fork` vigila con `select`, se comía las teclas posteriores (`dir`, `pwd`, ...) y su salida se mezclaba con el mapa. Con el aislamiento de E/S del bloque hijo (`open("/dev/null", O_RDWR)` + `dup2` a los tres descriptores estándar), el `execv` sigue ejecutando el ELF de verdad, pero ya no roba entradas ni ensucia el mapa, y la descarga de páginas y la cuenta de ticks del padre continúan igual. La salida con `q` termina los cuatro hijos, libera sus 89 marcos (`[-] Proceso ... termino: N marcos liberados.`) y cierra con `[OK] Procesos terminados, tablas de paginas y marcos liberados.` y `Saliendo del modo fork. Simulacion finalizada sin fugas de memoria.`

Comandos y ejemplos disponibles en el modo 5:

```text
ls                  nombre suelto: se resuelve desde $PATH a /usr/bin/ls
cat                 nombre suelto: se resuelve desde $PATH a /usr/bin/cat
dir                 nombre suelto: se resuelve desde $PATH a /usr/bin/dir
pwd                 nombre suelto: se resuelve desde $PATH a /usr/bin/pwd
cd                  builtin del shell: avisa que no tiene ejecutable en disco
bin ls              muestra todas las rutas del catalogo para ese nombre
e /bin/sleep 5      carga y ejecuta un ELF por ruta con argumentos
e ls -l             nombre resuelto desde $PATH con argumentos opcionales
l / mapa            mostrar el mapa y el estado
v 0                 volcar 64 bytes del marco 0
t                   terminar todos los procesos
q / salir / exit    salir con limpieza
```

También se pueden pasar binarios iniciales desde la línea de comandos: `./program-3 5 /usr/bin/ls /bin/true`, o combinar rutas con argumentos: `./program-3 5 /bin/sleep 5`. Para acelerar el reloj de ticks durante las pruebas se compila con `-DDURACION_TICK=1` y se ejecuta con `/tmp/opencode/p3-doc-fast 5`; en la corrida documentada se usó el valor por defecto de 10 s, por lo que todos los mapas muestran `TICK #0`.

## 8. Cumplimiento del enunciado

| Requisito | Estado | Evidencia en el código |
|---|---|---|
| Buffer máximo dinámico y overcommit | Cumplido | `physical_ram` (253–260), `se_puede` (263–273), `buscar_maximo` (276–287); RSS ~98 MB con 14.91 GiB virtuales |
| Metadatos por marco dinámicos | Cumplido | `calloc` de cinco arreglos en `sistema_init` (289–351); `total_frames` (línea 98) |
| Memoria física con marcos de página | Cumplido | buffer máximo dinámico: `physical_ram`/`se_puede`/`buscar_maximo` (253–287) y `calloc(max, 1)` en `sistema_init` (289–351) |
| Procesos simulados y *first-fit* | Cumplido | `agregar_proceso` (636–666), `asignar_memoria` (468–480) |
| Tabla de páginas por proceso | Cumplido | `EntradaPagina` (51–55), `insertar_entrada_pagina` (409–431), `liberar_tabla_paginas` (433–454) |
| Metadatos por marco y mapa 16×16 | Cumplido | `pagina_virtual`, `etiqueta` (74–83), `imprimir_mapa_memoria` (519–562) |
| Visualización del estado | Cumplido | `mostrar_estado` (565–602) y `mostrar_marco` (605–630) |
| Liberación y reasignación | Cumplido | `liberar_slot` (668–686), `liberar_proceso` (688–702), `cargar_pendientes` (993–1012) |
| Demo automática y menú | Cumplido | `modo_auto` (855–903), `modo_menu` (788–853) |
| Ejecución real con `execv` | Cumplido | `fork` + `execv(ruta, args)` en `ejecutar_binario` (1075–1158) |
| Aislamiento de E/S del hijo | Cumplido | `open("/dev/null", O_RDWR)` y `dup2` a `STDIN_FILENO`/`STDOUT_FILENO`/`STDERR_FILENO` en el hijo (1126–1143), antes de `execv`; la interfaz conserva `stdin` y el mapa queda limpio |
| Catálogo de ejecutables de `$PATH` | Cumplido | `inicializar_catalogo` (155–207), `catalogo_tiene` (128–136), `archivo_es_elf` (139–152) |
| Resolución por nombre y ruta completa | Cumplido | `resolver_comando` (210–218), `lanzar_token` (1214–1233), mapa en `imprimir_mapa_memoria` (519–562) |
| Builtins y consulta `bin <nombre>` | Cumplido | `es_builtin` (237–250) y `listar_coincidencias` (221–234) |
| Validación ELF | Cumplido | `validar_elf` (932–970): magia `ELFMAG` y tamaño mínimo |
| Carga atómica | Cumplido | comprobación de marcos y ranura antes de `fork` (1097–1111) |
| Copia real de páginas | Cumplido | `pread` en `cargar_pagina` (973–990), con `offset`/`bytes` y volcado `.ELF` |
| Reloj de ticks y vidas aleatorias | Cumplido | `DURACION_TICK`, `duracion_aleatoria` (917–919), `procesar_tick` (1177–1197) |
| Interfaz no bloqueante | Cumplido | `select` en `modo_fork` (1263–1269) y `waitpid(WNOHANG)` en `reapear_hijos` (1161–1174) |
| Salida limpia por `SIGINT`/EOF | Cumplido | `manejador_sigint` (108–111), `configurar_senales` (113–125), `terminar_todos` (1200–1211) |
| Sin fugas de memoria | Cumplido | `liberar_tabla_paginas`, `sistema_limpiar` (353–367) y `sistema_destruir` (369–382) |

## 9. Conclusión

La versión final conserva la esencia del programa original —los modos 1–4, la asignación *first-fit*, la visualización con ANSI y la ejecución real con `execv`— y la enriquece con la comparación frente al código de referencia. La tabla de páginas convierte cada marco en una tupla verificable (proceso, página virtual, etiqueta), el mapa 16×16 hace visible la fragmentación y el porcentaje de ocupación, y el volcado del marco 0 demuestra que los bytes copiados son los del ELF original.

El dimensionamiento dinámico (physical_ram, se_puede, buscar_maximo) sustituye el buffer fijo de 1 MiB por el mayor bloque que `malloc` acepta: 14.91 GiB de espacio virtual con solo ~98 MB de RSS real gracias al *overcommit* de Linux, porque se tocan únicamente las páginas de los binarios copiados y los arreglos de metadatos. La limpieza por marcos evita barreras de gigabytes.

La validación ELF y la carga atómica evitan un modo de fallo sutil del diseño anterior: un binario grande ya no se lanza a medias, porque se comprueban marcos y ranuras antes de `fork`. El reloj de ticks sustituye la espera por un plazo aleatorio en milisegundos por un modelo discreto y legible (10–24 ticks, visibles en la barra `[#---]`), sin perder la medición del tiempo real con `clock_gettime`. Finalmente, `sigaction` con una bandera `volatile sig_atomic_t` garantiza que `Ctrl+C`, EOF y el comando `q` terminen con el mismo camino de limpieza: hijos esperados, tablas liberadas, marcos a `-1`, arreglos liberados y buffer devuelto al sistema.

La incorporación del catálogo cierra el círculo entre el nombre tecleado y el archivo realmente cargado: `inicializar_catalogo` recorre `$PATH` una sola vez, conserva la primera coincidencia por nombre y `lanzar_token` la reutiliza en cada comando. Los builtins se reconocen antes de buscar en disco, `bin <nombre>` permite inspeccionar el catálogo y la línea `ls -> /usr/bin/ls` del mapa convierte la resolución en algo verificable a simple vista.

La última corrección cierra otro fallo de interacción real: los hijos ya no heredan los descriptores del simulador. Al abrir `/dev/null` y redirigir con `dup2` su entrada y sus dos salidas antes de `execv`, un `cat` lanzado desde el modo 5 deja de consumir las teclas siguientes y de mezclar su salida con el mapa; la secuencia `ls`, `cat`, `dir`, `pwd`, `q` carga ahora los cuatro ELF con sus rutas y libera los 89 marcos al salir. El binario ejecutado sigue siendo el original: el aislamiento afecta solo a sus descriptores, no a la validación ELF, la copia de páginas ni el reloj de ticks.

## 10. Anexo A — Comandos usados

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-3 program-3.c             # compilación normal
gcc -O2 -Wall -Wextra -DDURACION_TICK=1 -o program-3-fast program-3.c  # pruebas rápidas
./program-3 1                         # crear proceso (PID, nombre, bloques)
./program-3 2                         # liberar proceso (PID)
./program-3 3                         # demostración automática
./program-3 4                         # menú interactivo
./program-3 5 /usr/bin/ls /bin/true   # carga real con binarios iniciales
./program-3 5 /bin/sleep 5            # ruta absoluta con argumentos
./program-3 5                         # modo 5: ls, cat, dir, pwd, cd, bin ls, e, v, l/mapa, t, q/salir/exit

# dentro del modo 5
ls                                    # nombre resuelto desde $PATH a /usr/bin/ls
cat                                   # nombre resuelto desde $PATH a /usr/bin/cat
dir                                   # nombre resuelto desde $PATH a /usr/bin/dir
pwd                                   # nombre resuelto desde $PATH a /usr/bin/pwd
cd                                    # builtin: avisa que no tiene ejecutable en disco
bin ls                                # todas las rutas del catalogo para ls
e /bin/sleep 5                        # ELF por ruta con argumentos
/usr/bin/ls                           # ruta absoluta tecleada directamente
mapa                                  # estado con nombre -> /ruta/completa
v 0                                   # volcado hexadecimal del marco 0
t                                     # terminar todos los procesos
q                                     # salir con limpieza

# prueba documentada en la sección 7 (salida en /tmp/opencode/p3_io_out.txt)
printf 'ls\ncat\ndir\npwd\nq\n' | ./program-3 5
# reloj acelerado a 1 s por tick
gcc -O2 -Wall -Wextra -DDURACION_TICK=1 programs/program-3.c -o /tmp/opencode/p3-doc-fast
printf 'ls\n' | ./program-3-fast 5
test -x /usr/bin/ls && echo ejecutable
readelf -h /usr/bin/ls | head          # comprobar la magia ELF del volcado
```

## 11. Bitácora de prompts

| # | Prompt textual | ¿Sirve? | LLM / Agente |
|:-:|---|:-:|---|
| 1 | Cómo representar la memoria física en C para simular paginación. Conduce al arreglo dinámico `int *marcos` de `total_frames` elementos, donde `-1` es libre y cualquier otro valor es el PID. | Sí | Gemini |
| 2 | Cómo implementar la asignación *first-fit* en C. Conduce a `asignar_memoria`, que recorre los marcos y omite los procesos con ruta real. | Sí | Gemini |
| 3 | Cómo liberar un proceso y reasignar sus marcos a otros. Conduce a `liberar_proceso` y `liberar_slot`, con recarga de páginas pendientes. | Sí | Gemini |
| 4 | Cómo mostrar el estado de la memoria con colores en terminal. Conduce a las secuencias ANSI (`\033[32m`, `\033[31m`, ...). | Sí | Gemini |
| 5 | Cómo recibir la opción por argumento en vez de un menú. Conduce a `atoi(argv[1])` y un `switch` en `main`. | Sí | Gemini |
| 6 | Cómo crear una demostración automática del ciclo de vida. Conduce a `modo_auto`, con pausas de `usleep` y `mostrar_estado` entre pasos. | Sí | Gemini |
| 7 | Cómo evitar problemas con `scanf` y el buffer de entrada. Conduce a `fgets` + `atoi`. | Sí | Gemini |
| 8 | Cómo validar PIDs duplicados y bloques inválidos. Conduce a los códigos de error de `agregar_proceso`. | Sí | Gemini |
| 9 | El programa 3 con fork debe mantener la simulación durante un tiempo aleatorio y ofrecer la interfaz mientras ejecuta otros binarios. Conduce al modo 5 con `fork` + `execv`, carga con `pread` y menú con `select`. | Sí | opencode |
| 10 | Comparar con el código de referencia entregado e integrar la tabla de páginas, la validación ELF y el mapa 16×16 sin perder `execv`. Conduce a `EntradaPagina`, `validar_elf`, `imprimir_mapa_memoria` y metadatos por marco. | Sí | opencode |
| 11 | Evitar lanzamientos parciales cuando no alcanzan los marcos. Conduce a `contar_marcos_libres` y al rechazo previo al `fork` en `ejecutar_binario`. | Sí | opencode |
| 12 | Reemplazar el plazo aleatorio en milisegundos por un reloj de ticks visible y terminar limpio con `Ctrl+C`. Conduce a `DURACION_TICK`, `procesar_tick`, `barra_progreso`, `sigaction` y `terminar_todos`. | Sí | opencode |
| 13 | Cómo cargar por nombre sin escribir la ruta, como hace un shell. Conduce al catálogo de `$PATH` con `getenv`, `strtok_r`, `opendir`/`readdir` y al filtro `archivo_es_elf`. | Sí | opencode |
| 14 | Cómo evitar ambigüedad cuando un nombre aparece en varios directorios de `$PATH`. Conduce a `catalogo_tiene`, que conserva el primer `match`, y a `resolver_comando`. | Sí | opencode |
| 15 | Cómo tratar `cd` y otros comandos internos que no tienen archivo en disco, y cómo mostrar la ruta completa resuelta. Conduce a `es_builtin`, `lanzar_token` y a la línea `ls -> /usr/bin/ls` del mapa. | Sí | opencode |
| 16 | Cómo reservar la mayor memoria simulada posible sin fijar 1 MiB, como en los programas 2 y 6. Conduce a `physical_ram` con `sysconf(_SC_PHYS_PAGES)` y `sysconf(_SC_PAGE_SIZE)`. | Sí | opencode |
| 17 | Cómo averiguar empíricamente el mayor bloque que `malloc` acepta. Conduce a `se_puede` (malloc/free de prueba) y `buscar_maximo` (búsqueda binaria hasta la RAM física). | Sí | opencode |
| 18 | Cómo evitar que la limpieza toque gigabytes y por qué el RSS real es bajo. Conduce a la limpieza marco por marco en `liberar_tabla_paginas` y a la explicación del *overcommit* de Linux. | Sí | opencode |
| 19 | Corregir que los hijos de `fork`/`execv` heredan `stdin`/`stdout`: `cat` se comía las teclas (`dir`, `pwd`) y ensuciaba el mapa. Conduce a abrir `/dev/null` con `O_RDWR` y redirigir los tres descriptores con `dup2` en la rama del hijo de `ejecutar_binario`, conservando `execv` real y la descarga por ticks. | Sí | opencode |
