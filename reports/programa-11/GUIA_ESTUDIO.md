# Guía de estudio — Programa 11 (estadísticos distribuidos con RPC)

Preguntas y respuestas breves basadas en el código real de `programs/program-11/`.

---

### ¿Qué es RPC y qué diferencia tiene respecto a una llamada local?

RPC (Remote Procedure Call) es una llamada a una función que **no está en el mismo proceso**: el cliente invoca `promedio_1(&peticion, cliente)` como si fuera local, pero la ejecución ocurre en otro proceso, quizá en otra máquina.

Diferencias clave:

| Llamada local | Llamada RPC |
|---|---|
| Los argumentos están ya en memoria del proceso | Hay que **serializar** los argumentos (XDR) y enviarlos por la red |
| El control pasa directamente a la función | Intervienen `clnt_call`, rpcbind, el transporte UDP/TCP y el despachador del servidor |
| Errores por `errno` o excepción | Errores de red: `clnt_perror`, `clnt_perror` devuelve `NULL` en el stub |
| Resultado inmediato | Latencia, tiempo de espera (25 s en los stubs) y posible fallo del servidor |
| Comparte espacio de direcciones | Cada proceso tiene su propia memoria; la respuesta se copia de vuelta |

Aquí el cliente llama a los stubs generados; estos empaquetan `datos_req`, hacen `clnt_call` y devuelven un puntero al resultado.

---

### ¿Qué hace `rpcgen` y qué archivos genera?

`rpcgen estadisticos.x` lee la especificación de la interfaz y genera automáticamente:

| Archivo generado | Contenido |
|---|---|
| `estadisticos.h` | Constantes (`PROMEDIO_PROG 0x20000011`, `PROMEDIO_VER 1`, etc.), macros de procedimiento (`#define promedio 1`, etc.) y prototipos de las funciones `*_1`, `*_1_svc` y `xdr_datos_req`. |
| `estadisticos_clnt.c` | Los stubs de cliente `promedio_1`, `moda_1`, `varianza_1`, `mediana_1`: serializan con `xdr_datos_req`, llaman a `clnt_call` con `TIMEOUT = {25, 0}` y reciben con `xdr_double`/`xdr_int`. Devuelven `NULL` si falla la llamada. |
| `estadisticos_svc.c` | Despachadores de referencia y un `main()` que registra los cuatro programas **en un solo proceso**. No se usa directamente: cada servicio escribió su propio despachador para tener cuatro nodos separados. Se conserva como patrón. |
| `estadisticos_xdr.c` | `xdr_datos_req(XDR *, datos_req *)`, que codifica los dos campos con `xdr_int`. |

Lo escrito a mano (`cliente.c`, los cuatro `servicio_*.c`, `estadisticos.x`, `Makefile`) **no** lo genera `rpcgen`.

---

### ¿Qué define `estadisticos.x`: estructura `datos_req`, programas, versiones y procedimientos?

```c
struct datos_req {
    int cantidad;
    int semilla;
};
```

- Un único argumento XDR con dos enteros (8 bytes en la red).

| Programa | Número | Versión | Procedimiento | Retorno |
|---|---|---|---|---|
| `PROMEDIO_PROG` | `0x20000011` | 1 | `promedio` = 1 | `double` |
| `MODA_PROG` | `0x20000012` | 1 | `moda` = 1 | `int` |
| `VARIANZA_PROG` | `0x20000013` | 1 | `varianza` = 1 | `double` |
| `MEDIANA_PROG` | `0x20000014` | 1 | `mediana` = 1 | `double` |

Todos los procedimientos son el número 1 y están en **minúsculas**, así `rpcgen` produce exactamente `promedio_1`, `moda_1`, `varianza_1`, `mediana_1` y las implementaciones esperadas `*_1_svc`.

**¿Por qué 4 programas y no uno con 4 procedimientos?** Porque el objetivo es un sistema distribuido con **cuatro nodos/procesos independientes**, uno por métrica. En rpcbind la unidad de registro es (programa, versión), no el procedimiento: con números de programa distintos cada servicio se registra por separado, el cliente puede crear un `CLIENT` distinto para cada uno, resolver un puerto efímero distinto y ejecutar las cuatro métricas en paralelo en cuatro procesos. Con un solo programa, rpcbind enviaría las cuatro llamadas al mismo proceso.

---

### ¿Por qué el cliente envía `(cantidad, semilla)` en vez de enviar millones de edades? ¿Cómo reconstruye cada servidor el mismo dataset?

Por eficiencia. Enviar 130 millones de edades (`int` de 4 bytes) serían ~520 MB por petición; enviar dos enteros son **8 bytes**. Además evita sincronizar estado entre servidores y hace el resultado reproducible.

Cada servidor reconstruye la misma secuencia de forma determinista:

```c
srand((unsigned int)argp->semilla);
for (int i = 0; i < argp->cantidad; i++)
    edad = rand() % MAX_EDAD + 1;   /* MAX_EDAD = 100 → edades 1..100 */
```

`rand()` es un generador pseudoaleatorio: con la misma semilla produce la misma secuencia. Por eso los cuatro procesos, aunque hayan arrancado en momentos distintos, generan exactamente el mismo dataset. La varianza llama a `srand` dos veces (una por pasada) para regenerar la secuencia.

---

### ¿Cómo calcula cada servicio su métrica? (rango de edades 1..100)

En los cuatro servicios `MAX_EDAD = 100` y `TAM_HISTOGRAMA = MAX_EDAD + 1 = 101`; la entrada 0 del histograma queda sin uso.

**Promedio** (`servicio_promedio.c`): acumula en `uint64_t suma` para evitar desbordar `int` con 100000 valores; devuelve `(double)suma / cantidad`. Si `cantidad <= 0`, devuelve `0.0`.

**Moda** (`servicio_moda.c`): llena `uint64_t histograma[101]` con `histograma[rand() % 100 + 1]++`. Recorre de 1 a 100 y cambia el mejor **solo si la cuenta es estrictamente mayor** (`histograma[valor] > mejor_cuenta`), por lo que en empate gana la edad menor. Devuelve un `int`.

**Varianza** (`servicio_varianza.c`): dos pasadas con la misma semilla:
1. `srand(semilla)`, suma en `uint64_t`, `media = suma / cantidad` en `long double`.
2. `srand(semilla)` otra vez, acumula `x * x` en `suma_cuadrados`.

`var = E[X²] - E[X]² = suma_cuadrados/cantidad - media*media` (varianza poblacional, división entre `n`). Si queda negativa por redondeo pero mayor que `-1e-9`, se recorta a 0. La local se llama `var_calculada` porque `estadisticos.h` define la macro `varianza` como 1.

**Mediana** (`servicio_mediana.c`): histograma de 101 entradas y objetivos 1-indexados `objetivo1 = (n+1)/2`, `objetivo2 = (n+2)/2` (para `n` par son `n/2` y `n/2+1`). Barre de 1 a 100 acumulando frecuencias y guarda el primer valor que alcanza cada objetivo; devuelve `(valor1 + valor2) / 2.0`.

---

### ¿Cómo crea el cliente los 4 `CLIENT`, cómo llama a los procedimientos y cómo reporta errores?

Crea cuatro manejadores sobre el mismo rpcbind (`127.0.0.1`) con distinto número de programa y transporte UDP:

```c
clientes[0] = clnt_create(HOST, PROMEDIO_PROG, PROMEDIO_VER, "udp");
clientes[1] = clnt_create(HOST, MODA_PROG,     MODA_VER,     "udp");
clientes[2] = clnt_create(HOST, VARIANZA_PROG, VARIANZA_VER, "udp");
clientes[3] = clnt_create(HOST, MEDIANA_PROG,  MEDIANA_VER,  "udp");
```

- Si alguno es `NULL`, `clnt_pcreateerror(nombres[i])` escribe el error en `stderr`, destruye los ya creados con `clnt_destroy` y termina con `EXIT_FAILURE`.
- Rellena **una sola** `datos_req` y la reutiliza en las cuatro llamadas: `promedio_1(&peticion, clientes[0])`, `moda_1(...)`, `varianza_1(...)`, `mediana_1(...)`. Cada una se cronometra con `clock_gettime(CLOCK_MONOTONIC)` antes y después.
- Si el stub devuelve `NULL`, `clnt_perror(clientes[i], "nombre_1")` reporta el fallo sin desreferenciar el puntero.
- Cuenta las respuestas correctas en `respondieron`; al final cierra los cuatro con `clnt_destroy`.
- Argumentos de línea de comandos: `parsear_entero` valida `argc == 3` y que ambos sean enteros positivos; si no, imprime el uso y devuelve `EXIT_FAILURE`.

---

### ¿Qué hace XDR y por qué hace falta un archivo `.x`?

XDR (eXternal Data Representation) es el formato de serialización de RPC: convierte los datos a una representación independiente de la arquitectura (orden de bytes, tamaños, alineación), para que el servidor interprete correctamente lo que envió el cliente. Las rutinas `xdr_datos_req`, `xdr_int`, `xdr_double`, `xdr_void` hacen la codificación/decodificación.

El archivo `.x` hace falta porque es la **fuente de la interfaz**: rpcbind y rpcgen no pueden adivinar los tipos, los números de programa/versión ni los procedimientos. Se escribe una sola vez y de ahí se generan la cabecera, los stubs, el esqueleto de servidor y el XDR; así cliente y servidor comparten exactamente la misma definición.

---

### ¿Qué hace el `Makefile` y por qué `clean` no debe borrar los `.c` escritos a mano?

- `rpcgen estadisticos.x` genera los cuatro `TARGETS` (`estadisticos.h`, `_clnt.c`, `_svc.c`, `_xdr.c`) con una sola regla agrupada (`&:`).
- Compila cinco ejecutables: `cliente` (con `cliente.o + _clnt.o + _xdr.o`) y los cuatro `servicio_*` (cada uno con su `.o + _xdr.o`).
- Enlaza con `-ltirpc` (`LDLIBS += -ltirpc`).
- `estadisticos_xdr.o` se compila con `-Wno-unused-variable` porque el XDR generado deja `buf` sin usar; el resto usa `-O2 -Wall -Wextra` sin ese parche.
- `clean` borra solo `core`, `TARGETS`, `OBJECTS` y `BINARIOS`.

`TARGETS` contiene **solo archivos generados**. Si `clean` borrara `cliente.c` o los `servicio_*.c`, se perdería la lógica escrita a mano (imposible de regenerar con rpcgen) y `make` ya no podría compilar. Por eso las fuentes manuales quedan intactas.

---

### ¿Qué resultados reales se obtuvieron y cómo se verifica que los 4 servidores respondieron?

Con `./cliente 100000 42`:

```text
Dataset compartido: cantidad=100000 semilla=42 (edades 1 a 100)

Promedio :      50.493520   0.002065 s
Moda     :             90   0.001949 s
Varianza :     834.870078   0.004190 s
Mediana  :      50.000000   0.002015 s

Verificacion: los cuatro servidores respondieron
```

Con `./cliente 1000 7`:

```text
Dataset compartido: cantidad=1000 semilla=7 (edades 1 a 100)

Promedio :      50.101000   0.000273 s
Moda     :             83   0.000267 s
Varianza :     889.310799   0.000322 s
Mediana  :      50.000000   0.000257 s

Verificacion: los cuatro servidores respondieron
```

Repetir `100000 42` dio los mismos cuatro valores (solo cambiaron los tiempos): confirma el determinismo de `srand`. Los valores son coherentes con edades 1..100: promedio ≈ 50.5, varianza ≈ 833, mediana = 50.

**Verificación**: el cliente incrementa `respondieron` solo cuando un stub devuelve un puntero no `NULL`. Si `respondieron == NUM_SERVICIOS` (4), imprime `Verificacion: los cuatro servidores respondieron`; si no, avisa cuántos respondieron y termina con `EXIT_FAILURE`. Además cada servidor imprime `Servicio X: cantidad=... semilla=...`, prueba de que los cuatro recibieron la petición. `rpcinfo -p 127.0.0.1` muestra los cuatro programas registrados (536870929 a 536870932 = `0x20000011`..`0x20000014`) en UDP y TCP.

---

### Comandos exactos de compilación y ejecución

```bash
cd programs/program-11
make clean
make CFLAGS='-O2 -Wall -Wextra'

# Comprobar rpcbind (puerto 111)
rpcinfo -p 127.0.0.1

# Cuatro terminales, una por servicio (mismo directorio)
sudo ./servicio_promedio
sudo ./servicio_moda
sudo ./servicio_varianza
sudo ./servicio_mediana

# Otra terminal: cliente
./cliente 100000 42
./cliente 1000 7
```

Nota sobre permisos: en este entorno rpcbind aceptó los cuatro números altos y los servicios arrancaron sin privilegios; en sistemas con rpcbind restringido hace falta `sudo ./servicio_X` para registrar el programa en el portmapper. Los puertos son efímeros (`RPC_ANYSOCK`) y se consultan con `rpcinfo`; el cliente los localiza automáticamente vía rpcbind.

---

### Fallos típicos y cómo evitarlos

- **"Program not registered"**: el servicio correspondiente no está corriendo, se cayó o no logró `svc_register`. Arrancar los cuatro servicios, verificar con `rpcinfo -p 127.0.0.1` y revisar los mensajes de arranque. Si rpcbind exige root, usar `sudo`.
- **Números de programa duplicados**: dos servicios con el mismo número hacen que rpcbind devuelva el puerto de uno para las llamadas del otro (resultados mezclados). Usar `0x20000011`–`0x20000014`, distintos entre sí y del portmapper. Cada `main` hace `pmap_unset(PROG, VER)` para limpiar registros viejos.
- **Semillas distintas**: cada servidor debe hacer `srand((unsigned int)argp->semilla)` con la semilla **recibida**, nunca `srand(time(NULL))`. Si no, cada nodo generaría un dataset diferente y las métricas no serían comparables ni repetibles. La varianza debe llamar a `srand` de nuevo en la segunda pasada.
- **Procedimientos con mayúsculas**: en RPC los nombres de procedimiento son sensibles a mayúsculas. `Promedio` generaría `Promedio_1` y no coincidiría con `promedio_1_svc` / el `case promedio:` del despachador. Escribirlos en minúsculas en el `.x`.
- **Falta de `-ltirpc`**: errores de enlazado con `clnt_create`, `svc_register`, `xdr_int`, etc. (símbolos RPC no resueltos). El `Makefile` ya tiene `LDLIBS += -ltirpc`; si se compila a mano, añadir `-ltirpc` al final de la línea de enlace. También hace falta `-I/usr/include/tirpc` en sistemas donde las cabeceras no están en la ruta por defecto.
- **macro `varianza`**: `estadisticos.h` define `#define varianza 1`; por eso la variable local se llama `var_calculada`, no `varianza`.
