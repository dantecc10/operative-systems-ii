# Reporte de Programa 9 — un hilo por núcleo, una métrica por hilo

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 9 (hilos, afinidad por CPU y comparación de tiempos)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 30 de noviembre de 2026
- Lenguaje: C (`gcc` 13.3.0 sobre Linux)
- Código: `programs/program-9.c` (571 líneas)
- Binario: `programs/program-9`
- Estado: reporte elaborado con la ejecución real del equipo (**16 CPU lógicas y 8 núcleos físicos**, SMT x2).

## 2. Objetivo

Generar 130 000 000 edades almacenadas en `uint8_t` con valores entre 1 y 100, calcular cuatro métricas estadísticas (promedio, moda, varianza y mediana) primero de forma secuencial y después con **exactamente cuatro hilos de pthread**, uno por métrica. Cada hilo se fija a una CPU lógica distinta mediante afinidad, se verifica la CPU real con `sched_getcpu()` y se comprueba el **núcleo físico** donde terminó realmente, leyendo `core_id` del sysfs de topología; finalmente se comparan los tiempos secuenciales y paralelos, incluyendo aceleración, porcentaje de tiempo y verificación de que los resultados coinciden.

La consigna central es demostrar que un hilo por núcleo, con una métrica distinta asignada a cada uno, permite repartir el trabajo de cuatro recorridos completos del arreglo entre cuatro CPUs.

En este equipo las CPUs lógicas no son núcleos físicos: hay 16 CPU lógicas mapeadas sobre 8 núcleos físicos con SMT x2 (los hermanos de un mismo núcleo son 0-8, 1-9, …, 7-15). Por eso el reporte distingue explícitamente **CPU lógica** (lo que ve `sched_getcpu()` y lo que se fija con la afinidad) de **núcleo físico** (lo que se lee en `topology/core_id`), y comprueba que los cuatro hilos caen en cuatro núcleos físicos distintos y no en hermanos SMT de un mismo núcleo.

## 3. Instrucciones de la actividad

Transcripción parafraseada de la instrucción:

> Generar 130 millones de edades entre 1 y 100. Calcular promedio, moda, varianza y mediana primero de manera secuencial, midiendo cada métrica y el total. Después crear cuatro hilos, uno por núcleo, donde cada hilo calcule una métrica distinta. Fijar cada hilo a su núcleo con afinidad, mostrar el núcleo asignado y el núcleo real, reducir los resultados en el hilo principal e imprimir la comparación de tiempos secuenciales y paralelos con su aceleración.

La cantidad puede reducirse por argumento (`./program-9 100000`) para pruebas rápidas; sin argumentos se usa el valor de 130 000 000.

## 4. Requisitos y entorno

- Sistema operativo: Linux (Ubuntu 24.04), con **16 CPU lógicas** activas informadas por `sysconf(_SC_NPROCESSORS_ONLN)`.
- Topología real del equipo: **8 núcleos físicos** con SMT x2, obtenida leyendo `/sys/devices/system/cpu/cpuN/topology/core_id` (0–7 para las CPU 0–7 y 0–7 otra vez para las CPU 8–15).
- Compilador: `gcc` 13.3.0 con soporte POSIX (`-pthread`).
- Se define `_GNU_SOURCE` en la línea 1 para exponer `pthread_setaffinity_np` y `sched_getcpu`.
- Cabeceras: `stdio.h`, `stdlib.h`, `stdint.h`, `string.h`, `time.h`, `pthread.h`, `sched.h`, `unistd.h` y `dirent.h` (líneas 2–10). `dirent.h` aporta `DIR`, `struct dirent`, `opendir()`, `readdir()` y `closedir()`, necesarias para recorrer `/sys/devices/system/cpu`.
- Memoria del arreglo para el caso completo: 123.98 MiB.
- Si el equipo tiene menos de cuatro CPU lógicas, el programa imprime un aviso y asigna las CPU disponibles en forma round-robin (`nucleo = i % nucleos`, línea 524); los cuatro hilos siguen creándose porque cada uno corresponde a una métrica.
- Compilación verificada:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o programs/program-9
```

La compilación termina sin errores ni advertencias.

## 5. Implementación realizada

### 5.1 Cabeceras, constantes y tipos (líneas 1–48)

- `_GNU_SOURCE` (línea 1): habilita las extensiones GNU necesarias para afinidad y consulta de CPU.
- Cabeceras (líneas 2–10): `stdio.h`, `stdlib.h`, `stdint.h`, `string.h`, `time.h`, `pthread.h`, `sched.h`, `unistd.h` y `dirent.h`. La última se añadió para poder leer la topología física del procesador desde sysfs.
- Constantes (líneas 12–16): `N_DEFECTO` (130 000 000), `EDAD_MIN` (1), `EDAD_MAX` (100), `NUM_EDADES` (101 contadores, incluye el índice 0 sin uso) y `NUM_METRICAS` (4).
- `enum Metrica` (líneas 18–23): identifica `MET_PROMEDIO`, `MET_MODA`, `MET_VARIANZA` y `MET_MEDIANA`.
- `struct Resultados` (líneas 25–31): guarda promedio, moda, frecuencia de la moda, varianza y mediana de cada versión.
- `struct Tarea` (líneas 33–48): datos compartidos de cada hilo: id, métrica, CPU lógica asignada (`nucleo`), CPU lógica real (`nucleo_real`), núcleo físico donde terminó (`nucleo_fisico`), puntero al arreglo, cantidad, promedio base para la varianza, suma entera, histograma de 101 contadores, suma de diferencias cuadradas, resultado final, frecuencia del resultado y tiempo medido.

### 5.2 Funciones propias

#### `nombre_metrica()` — líneas 51–59

- **Propósito:** convertir el valor de `Metrica` en una cadena legible para la tabla.
- **Parámetros:** `Metrica m`, valor del enumerador.
- **Retorno:** `const char *`, una de las etiquetas "Promedio", "Moda", "Varianza" o "Mediana".
- **Papel concreto:** se usa en `imprimir_tabla()` (líneas 416 y 421) para rotular cada fila sin duplicar cadenas en la lógica de cálculo.

#### `ahora()` — líneas 62–68

- **Propósito:** obtener el tiempo actual en segundos con un reloj monotónico.
- **Parámetros:** ninguno.
- **Retorno:** `double` con `tv_sec + tv_nsec / 1e9`, o `0.0` si falla la lectura.
- **Papel concreto:** mide la generación, cada métrica secuencial, el lapso paralelo total y el tiempo propio de cada hilo.

#### `uso()` — líneas 71–76

- **Propósito:** mostrar la sintaxis del programa en `stderr`.
- **Parámetros:** `const char *prog`, nombre con el que se invocó el ejecutable.
- **Retorno:** `void`.
- **Papel concreto:** se llama cuando hay demasiados argumentos o la cantidad no es válida (líneas 451 y 456).

#### `leer_numero()` — líneas 79–89

- **Propósito:** convertir el texto del argumento a un número positivo y validarlo por completo.
- **Parámetros:** `const char *texto`, cadena de entrada; `size_t *valor`, destino del resultado.
- **Retorno:** `int`, `1` si la conversión es válida y `0` si sobra texto, es cero, negativa o excede `SIZE_MAX`.
- **Papel concreto:** permite `./program-9 [cantidad]` sin aceptar entradas parciales como `100abc`.

#### `generar_edades()` — líneas 92–97

- **Propósito:** llenar el arreglo con edades aleatorias uniformes de 1 a 100.
- **Parámetros:** `uint8_t *datos`, arreglo destino; `size_t n`, número de edades.
- **Retorno:** `void`.
- **Papel concreto:** produce el conjunto de datos sobre el que trabajan las cuatro métricas secuenciales y los cuatro hilos.

#### `promedio_secuencial()` — líneas 102–109

- **Propósito:** calcular la media aritmética acumulando en `uint64_t`.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad.
- **Retorno:** `long double`, la suma dividida entre `n`.
- **Papel concreto:** es la primera etapa secuencial y su resultado se reutiliza como `promedio_base` de la varianza (líneas 496 y 528).

#### `moda_secuencial()` — líneas 112–128

- **Propósito:** encontrar la edad más frecuente con un histograma local de 101 contadores.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad; `size_t *moda` y `size_t *frecuencia`, salidas.
- **Retorno:** `void`; escribe ambas salidas. En empate conserva la edad menor porque recorre de 1 a 100 con comparación estricta.
- **Papel concreto:** entrega el valor de referencia contra el cual se compara la moda paralela.

#### `varianza_secuencial()` — líneas 131–141

- **Propósito:** sumar las diferencias cuadradas respecto al promedio ya calculado y dividir entre `n`.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad; `long double promedio`, media de referencia.
- **Retorno:** `long double`, la varianza poblacional.
- **Papel concreto:** es la etapa secuencial más costosa (83.77 % del tiempo secuencial en la ejecución completa).

#### `mediana_secuencial()` — líneas 144–166

- **Propósito:** obtener los dos valores centrales a partir del histograma acumulado.
- **Parámetros:** `const uint8_t *datos`, edades; `size_t n`, cantidad.
- **Retorno:** `long double`, promedio de los valores en las posiciones `(n+1)/2` y `(n+2)/2`.
- **Papel concreto:** cuarta métrica secuencial; su versión paralela se calcula desde el histograma del hilo de la moda.

#### `nucleo_fisico_de()` — líneas 200–214

- **Propósito:** traducir una **CPU lógica** al **núcleo físico** que la contiene, leyendo `/sys/devices/system/cpu/cpuN/topology/core_id`.
- **Parámetros:** `int cpu_logica`, índice lógico de la CPU (0..15 en este equipo).
- **Retorno:** `int` con el índice del núcleo físico (0..7 en este equipo), o `-1` si el sysfs no está disponible o el archivo no contiene un entero legible.
- **Papel concreto:** se llama en dos sitios. (1) Dentro de `hilo_metrica()` (línea 299) para resolver el núcleo físico de la CPU donde el hilo realmente se está ejecutando, que es lo que se muestra en la columna "Nucleo fisico" de la tabla. (2) Dentro de `nucleos_fisicos()` (línea 269) para deduplicar los `core_id` de todas las CPU del equipo. Con SMT, las CPU lógicas 0 y 8 comparten el núcleo físico 0; 1 y 9 comparten el 1, y así hasta 7 y 15. Si el sistema no expone el sysfs, el programa no falla: devuelve `-1` y la tabla imprime "n/d" en esa columna.
- **Comentarios añadidos en el fuente (líneas 170-199):** el bloque de comentario previo a la función explica **qué es el sysfs** (el sistema de archivos virtual del kernel, montado en `/sys`, donde cada CPU lógica publica su `topology/core_id`), **por qué `sched_getcpu()` no sirve**: devuelve la CPU **lógica** donde corre el hilo, no el núcleo físico, de modo que con SMT dos CPU lógicas pueden pertenecer al mismo núcleo de hardware y afirmar "el hilo 0 y el hilo 8 están en un solo core" solo puede sostenerse mirando el `core_id`. Incluye el ejemplo concreto del equipo (`cpu0 -> core_id 0`, `cpu8 -> core_id 0`, `cpu15 -> core_id 7`) y explica qué se demuestra con ese dato: que los cuatro hilos fijados (CPU lógicas 0..3) quedaron en cuatro núcleos **físicos** distintos y no en hermanos SMT de un mismo núcleo. Termina con los **valores de retorno** (`>= 0` índice del núcleo físico, `= -1` sysfs ausente o CPU sin topología publicada).

#### `nucleos_fisicos()` — líneas 242–281

- **Propósito:** contar cuántos **núcleos físicos** distintos tiene el equipo.
- **Parámetros:** ninguno.
- **Retorno:** `int` con la cantidad de núcleos físicos (8 en este equipo), o `0` si `/sys/devices/system/cpu` no se puede abrir.
- **Papel concreto:** se invoca una vez en `main()` (línea 471) y su valor se imprime en la cabecera como "Nucleos fisicos : 8". El recorrido usa `opendir`/`readdir` sobre `/sys/devices/system/cpu`, filtra las entradas que empiezan por "cpu" (`strncmp`) y convierte el sufijo en número (`strtol`), y para cada CPU llama a `nucleo_fisico_de()` para leer su `core_id`. Los `core_id` leídos se guardan en un arreglo de `CPU_SETSIZE` elementos y se cuentan los distintos. Si una CPU no tiene `core_id` legible se usa su propio índice como valor sustituto, de modo que el conteo nunca underestimate los núcleos reales.
- **Comentarios añadidos en el fuente (líneas 216-241 y en línea):** el bloque de comentario previo a la función recuerda **por qué hace falta contar núcleos**: `sysconf(_SC_NPROCESSORS_ONLN)` devuelve las **CPU lógicas** disponibles (16 en este equipo), que no son los núcleos físicos (8), porque con SMT cada núcleo publica dos hilos de hardware. Explica el método (recorrer `/sys/devices/system/cpu`, leer el `core_id` de cada CPU lógica y **contar los valores distintos**), detalla los **seis pasos** del recorrido y aclara el caso conservador: si una CPU no expone `core_id` se usa su propio índice como valor único, de modo que el conteo nunca subestima los núcleos reales. Cierra explicando que **devuelve `0` si el sysfs no está disponible** y que en ese caso el programa no muestra el dato en lugar de suponer un número. En línea, los comentarios señalan el filtro de entradas (`/* Solo las entradas "cpu" + digitos. */`) y la lectura del núcleo físico (`/* Nucleo fisico de esta CPU logica (si el sysfs lo publica). */`).

#### `hilo_metrica()` — líneas 287–330

- **Propósito:** fijar la afinidad, comprobar la CPU real y el núcleo físico, calcular una sola métrica sobre todos los datos y medir el tiempo del hilo.
- **Parámetros:** `void *arg`, puntero a la `Tarea` correspondiente.
- **Retorno:** `void *`, siempre `NULL`; los resultados quedan en la estructura apuntada.
- **Papel concreto:** crea `cpu_set_t`, lo limpia con `CPU_ZERO`, añade `t->nucleo` con `CPU_SET`, llama a `pthread_setaffinity_np(pthread_self(), ...)`, guarda `sched_getcpu()` en `t->nucleo_real` (línea 298), resuelve el núcleo físico con `nucleo_fisico_de(t->nucleo_real)` (línea 299) y recorre el arreglo con un `switch` por métrica (suma entera, histograma o suma cuadrática). La varianza usa el promedio secuencial ya disponible.

#### `reducir_resultados()` — líneas 333–384

- **Propósito:** reunir en `main` los resultados de los cuatro hilos ya unidos y producir las cuatro métricas finales.
- **Parámetros:** `Tarea tareas[NUM_METRICAS]`, tareas terminadas; `size_t n`, cantidad; `Resultados *par`, salida.
- **Retorno:** `void`; además completa los campos `resultado` y `frecuencia_resultado` que muestra la tabla.
- **Papel concreto:** divide la suma del hilo de promedio entre `n`, divide la suma cuadrática del hilo de varianza entre `n`, copia el histograma completo del hilo de la moda y calcula de él moda y mediana. El histograma del hilo de mediana es una copia redundante del mismo recorrido, por lo que no se suma dos veces: sumarlo duplicaría las frecuencias. La moda se calcula en un bucle completo y la mediana en otro que se detiene al alcanzar la mitad de los datos, para que el corte de la mediana no trunco la búsqueda de la moda.

#### `coinciden()` — líneas 387–397

- **Propósito:** verificar que las cuatro métricas secuenciales y paralelas sean iguales.
- **Parámetros:** `const Resultados *a` y `const Resultados *b`, conjuntos a comparar.
- **Retorno:** `int`, `1` si coinciden y `0` si difieren.
- **Papel concreto:** compara promedio, varianza y mediana con tolerancia de `1e-6` y exige igualdad exacta en moda y frecuencia.

#### `imprimir_tabla()` — líneas 400–425

- **Propósito:** mostrar el detalle de los cuatro hilos.
- **Parámetros:** `const Tarea tareas[NUM_METRICAS]`, ya reducidas.
- **Retorno:** `void`.
- **Papel concreto:** imprime las columnas **Hilo, Metrica, CPU logica, CPU real, Nucleo fisico, Resultado y Tiempo(s)**; para la moda añade su frecuencia entre paréntesis. La columna "CPU logica" es la CPU fijada por la afinidad, "CPU real" es la que devuelve `sched_getcpu()` y "Nucleo fisico" es el `core_id` de esa CPU real; si el `core_id` no se pudo leer se imprime "n/d" en lugar de un número.

#### `imprimir_resultados()` — líneas 428–434

- **Propósito:** imprimir el conjunto de cuatro valores de un resumen.
- **Parámetros:** `const Resultados *r`, resultados a mostrar; `const char *titulo`, encabezado.
- **Retorno:** `void`.
- **Papel concreto:** produce los bloques "RESUMEN SECUENCIAL" y "RESUMEN PARALELO".

#### `main()` — líneas 436–571

- **Propósito:** coordinar todo el experimento.
- **Parámetros:** `int argc`, `char **argv`; el único argumento opcional es la cantidad.
- **Retorno:** `int`, `0` al terminar correctamente y `1` ante argumentos inválidos, falta de memoria o fallo de creación de hilos.
- **Papel concreto:** valida y prepara los datos (líneas 450–492), consulta las CPU lógicas con `sysconf` (línea 464) y los núcleos físicos con `nucleos_fisicos()` (línea 471) para imprimir ambas cifras en la cabecera (líneas 483–484), ejecuta y cronometra las cuatro funciones secuenciales (494–518), llena las cuatro `Tarea` con CPU lógica `i % nucleos` (520–535), crea y une los cuatro hilos (537–547), reduce y compara (554–567) y libera el arreglo (569–571).

### 5.3 Funciones del sistema y macros nativas

#### `_GNU_SOURCE` — línea 1

- **Propósito:** macro de feature-test que habilita extensiones GNU.
- **Parámetros:** no aplica; se define sin valor antes de cualquier include.
- **Retorno:** no aplica (macro).
- **Papel concreto:** hace visibles `pthread_setaffinity_np` y `sched_getcpu`, que no están en el perfil POSIX estricto.

#### `printf()` — líneas 404–567

- **Propósito:** escribir texto formateado en salida estándar.
- **Parámetros:** cadena de formato y argumentos variables.
- **Retorno:** `int` con el número de caracteres escritos; se ignora.
- **Papel concreto:** imprime la cabecera con "CPU logicas" y "Nucleos fisicos", la tabla de hilos con la nueva columna "Nucleo fisico", los resúmenes, los porcentajes por métrica, la aceleración y la verificación.

#### `fprintf()` — líneas 72–75, 296–297, 455, 460, 540

- **Propósito:** escribir formateado en un flujo arbitrario, aquí `stderr`.
- **Parámetros:** flujo, formato y argumentos.
- **Retorno:** `int` con caracteres escritos, o negativo en error.
- **Papel concreto:** avisos de uso, cantidad inválida, exceso de memoria, fallo de la afinidad y fallo de `pthread_create`.

#### `snprintf()` — líneas 205–206, 268, 410–411 y 413

- **Propósito:** formatear dentro de un búfer de tamaño limitado.
- **Parámetros:** búfer, tamaño, formato y argumentos.
- **Retorno:** `int` con los caracteres que se escribirían.
- **Papel concreto:** construye la ruta `.../cpuN/topology/core_id` dentro de `nucleo_fisico_de()` y `nucleos_fisicos()`, y prepara la celda "Resultado" de cada hilo para la tabla.

#### `perror()` — línea 475

- **Propósito:** imprimir un mensaje de error del sistema.
- **Parámetros:** `const char *s`, prefijo "malloc".
- **Retorno:** `void`.
- **Papel concreto:** informa si la reserva de 124 MiB falla.

#### `malloc()` — línea 473

- **Propósito:** reservar memoria dinámica.
- **Parámetros:** `n * sizeof(*datos)` bytes.
- **Retorno:** `void *` o `NULL`.
- **Papel concreto:** obtiene el arreglo de edades compartido por todas las métricas.

#### `free()` — líneas 550, 569

- **Propósito:** devolver la memoria reservada.
- **Parámetros:** puntero a `datos`.
- **Retorno:** `void`.
- **Papel concreto:** evita fugas al terminar y al abortar por hilos incompletos.

#### `rand()` — línea 96

- **Propósito:** producir un entero pseudoaleatorio.
- **Parámetros:** ninguno.
- **Retorno:** `int` entre 0 y `RAND_MAX`.
- **Papel concreto:** con `% 100 + 1` genera edades entre 1 y 100.

#### `srand()` — línea 479

- **Propósito:** inicializar la semilla de `rand`.
- **Parámetros:** `unsigned int`, aquí `(unsigned)time(NULL)`.
- **Retorno:** `void`.
- **Papel concreto:** hace que cada ejecución use una muestra distinta.

#### `time()` — línea 479

- **Propósito:** obtener la hora actual.
- **Parámetros:** `time_t *`, aquí `NULL`.
- **Retorno:** `time_t` con segundos desde el epoch.
- **Papel concreto:** entrega la semilla aleatoria.

#### `strtoull()` — línea 83

- **Propósito:** convertir cadena a `unsigned long long`.
- **Parámetros:** texto, puntero al primer carácter no consumido y base 10.
- **Retorno:** `unsigned long long`.
- **Papel concreto:** valida el argumento de cantidad junto con `fin` y `SIZE_MAX`.

#### `strtol()` — línea 263

- **Propósito:** convertir cadena a `long` en base 10, signaler el final de la conversión.
- **Parámetros:** el sufijo de la entrada de directorio (`cpuN`), puntero al final de la conversión y base 10.
- **Retorno:** `long` con el número leído.
- **Papel concreto:** extrae el índice de CPU de los nombres `cpu0`..`cpu15` que devuelve `readdir()`; si el sufijo no es numérico se descarta la entrada.

#### `strncmp()` — línea 261

- **Propósito:** comparar dos cadenas hasta un máximo de caracteres.
- **Parámetros:** nombre de la entrada de directorio, literal `"cpu"` y longitud 3.
- **Retorno:** `int`, `0` si coincide el prefijo.
- **Papel concreto:** filtra en `/sys/devices/system/cpu` las entradas que no son CPUs (`cpufreq`, `cpuidle`, `online`, `smt`, etc.).

#### `memset()` — líneas 117, 153, 304, 344–345, 534

- **Propósito:** llenar un bloque de bytes con un valor dado.
- **Parámetros:** destino, byte (0) y tamaño.
- **Retorno:** `void *`, ignorado.
- **Papel concreto:** pone a cero histogramas locales, histogramas de tareas y la estructura `Resultados`.

#### `memcpy()` — línea 355

- **Propósito:** copiar un bloque de memoria.
- **Parámetros:** destino, origen y tamaño (`sizeof(histo)`).
- **Retorno:** `void *`, ignorado.
- **Papel concreto:** toma en `main` el histograma completo construido por el hilo de la moda para reducir moda y mediana.

#### `clock_gettime()` — línea 65

- **Propósito:** leer un reloj del sistema con resolución de nanosegundos.
- **Parámetros:** identificador de reloj y puntero a `struct timespec`.
- **Retorno:** `int`, cero si tiene éxito.
- **Papel concreto:** base de `ahora()` para todas las mediciones del programa.

#### `CLOCK_MONOTONIC` — línea 65

- **Propósito:** macro que selecciona el reloj monotónico.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** evita que cambios de hora del sistema alteren los tiempos medidos.

#### `sysconf()` — línea 464

- **Propósito:** consultar parámetros de configuración del sistema.
- **Parámetros:** `_SC_NPROCESSORS_ONLN`.
- **Retorno:** `long` con el número de CPUs activas (16 en este equipo), o `-1` en error.
- **Papel concreto:** decide cuántas CPU lógicas se pueden asignar y si debe imprimirse el aviso de menos de cuatro CPU lógicas.

#### `_SC_NPROCESSORS_ONLN` — línea 464

- **Propósito:** macro que identifica la consulta de CPUs activas.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** argumento de `sysconf` en este programa; cuenta **CPU lógicas**, no núcleos físicos.

#### `opendir()` — línea 251

- **Propósito:** abrir un directorio para leerlo entrada por entrada.
- **Parámetros:** `const char *`, la ruta `/sys/devices/system/cpu`.
- **Retorno:** `DIR *` o `NULL` si no se pudo abrir.
- **Papel concreto:** abre el directorio de CPUs del sistema para que `nucleos_fisicos()` pueda enumerarlas.

#### `readdir()` — línea 255

- **Propósito:** obtener la siguiente entrada de un directorio abierto.
- **Parámetros:** `DIR *` abierto con `opendir`.
- **Retorno:** `struct dirent *` con la entrada actual, o `NULL` al terminar el recorrido.
- **Papel concreto:** entrega los nombres `cpu0`..`cpu15` (y las entradas que se descartan) que se filtran y convierten en índices de CPU.

#### `closedir()` — línea 279

- **Propósito:** cerrar un directorio abierto.
- **Parámetros:** `DIR *` abierto con `opendir`.
- **Retorno:** `int`, cero si tiene éxito.
- **Papel concreto:** libera el descriptor del directorio de CPUs al terminar el conteo de núcleos físicos.

#### `fopen()` — línea 207

- **Propósito:** abrir un archivo en modo lectura.
- **Parámetros:** la ruta del archivo `core_id` y el modo `"r"`.
- **Retorno:** `FILE *` o `NULL` si el archivo no existe.
- **Papel concreto:** abre `/sys/devices/system/cpu/cpuN/topology/core_id`; si devuelve `NULL` (sysfs no disponible) la función devuelve `-1` y la tabla muestra "n/d".

#### `fscanf()` — línea 210

- **Propósito:** leer datos formateados de un archivo.
- **Parámetros:** el `FILE *` abierto, el formato `"%d"` y la dirección de la variable destino.
- **Retorno:** `int` con el número de elementos leídos (1) o 0 si no hubo conversión.
- **Papel concreto:** lee el valor entero del `core_id`, que es el índice del núcleo físico que contiene a esa CPU lógica.

#### `fclose()` — línea 212

- **Propósito:** cerrar un archivo abierto.
- **Parámetros:** `FILE *` abierto con `fopen`.
- **Retorno:** `int`, cero si tiene éxito.
- **Papel concreto:** cierra el archivo `core_id` ya leído.

#### `pthread_create()` — línea 539

- **Propósito:** crear un hilo de ejecución.
- **Parámetros:** puntero a `pthread_t`, atributos (`NULL`), función `hilo_metrica` y argumento `&tareas[i]`.
- **Retorno:** `int`, cero si éxito.
- **Papel concreto:** lanza los cuatro hilos, uno por métrica.

#### `pthread_join()` — línea 546

- **Propósito:** esperar a que un hilo termine.
- **Parámetros:** identificador del hilo y `NULL` para ignorar el valor de retorno.
- **Retorno:** `int`, cero si éxito.
- **Papel concreto:** sincroniza a `main` con los cuatro hilos antes de la reducción y del cronómetro paralelo total.

#### `pthread_setaffinity_np()` — línea 295

- **Propósito:** fijar la afinidad de un hilo a un conjunto de CPUs.
- **Parámetros:** `pthread_self()`, `sizeof(cpu_set_t)` y puntero a la máscara construida con `CPU_SET`.
- **Retorno:** `int`, cero si éxito; distinto de cero produce un aviso en las líneas 296–297.
- **Papel concreto:** cumple la consigna de un hilo por núcleo; es la llamada central del experimento. Fija el hilo a una **CPU lógica**, no a un núcleo físico, porque la máscara del kernel trabaja con índices lógicos.

#### `pthread_self()` — línea 295

- **Propósito:** obtener el identificador del hilo que está ejecutando.
- **Parámetros:** ninguno.
- **Retorno:** `pthread_t`.
- **Papel concreto:** se pasa como primer argumento de `pthread_setaffinity_np` desde dentro de `hilo_metrica`.

#### `CPU_ZERO()` — línea 293

- **Propósito:** inicializar una máscara `cpu_set_t` vacía.
- **Parámetros:** puntero a la máscara.
- **Retorno:** no aplica (macro).
- **Papel concreto:** prepara `cpuset` antes de añadir la CPU asignada.

#### `CPU_SET()` — línea 294

- **Propósito:** añadir un CPU a una máscara de afinidad.
- **Parámetros:** número de CPU y puntero a la máscara.
- **Retorno:** no aplica (macro).
- **Papel concreto:** pone la CPU lógica de la `Tarea` en la máscara que consume `pthread_setaffinity_np`.

#### `CPU_SETSIZE` — líneas 245, 466–467

- **Propósito:** macro con el tamaño máximo de una máscara de CPUs.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** limita el número de CPU usado en `i % nucleos` para no exceder la representación de `cpu_set_t`, y dimensiona el arreglo de `core_id` únicos de `nucleos_fisicos()`.

#### `sched_getcpu()` — línea 298

- **Propósito:** consultar el número de CPU donde se ejecuta el hilo en ese instante.
- **Parámetros:** ninguno.
- **Retorno:** `int` con el índice de la CPU **lógica** real, o `-1` en error.
- **Papel concreto:** llena la columna "CPU real" de la tabla, que en esta ejecución coincide con la CPU lógica asignada. Devuelve el índice lógico, no el núcleo físico; por eso el hilo lo convierte con `nucleo_fisico_de()`.

#### `SIZE_MAX` — líneas 85, 459

- **Propósito:** macro con el valor máximo de `size_t`.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** valida que la cantidad parseada y el tamaño del arreglo no desborden.

#### `NULL` — líneas 80, 208, 252, 255, 329, 474, 479, 539, 546

- **Propósito:** macro de puntero nulo.
- **Parámetros:** no aplica (constante).
- **Retorno:** no aplica (macro).
- **Papel concreto:** se usa como fin de cadena, retorno de los hilos, comprobación de `malloc`, de `fopen` y de `opendir`, fin del recorrido de `readdir`, semilla de `time`, atributos por defecto y resultado ignorado de `pthread_join`.

### 5.4 Resumen de funciones propias

| Función | Líneas | Papel en el experimento |
| --- | --- | --- |
| `nombre_metrica()` | 51–59 | Etiqueta de cada métrica en la tabla |
| `ahora()` | 62–68 | Todas las mediciones de tiempo |
| `uso()` | 71–76 | Ayuda ante argumentos inválidos |
| `leer_numero()` | 79–89 | Validación de `[cantidad]` |
| `generar_edades()` | 92–97 | Generación de 130 M edades |
| `promedio_secuencial()` | 102–109 | Primera métrica secuencial |
| `moda_secuencial()` | 112–128 | Segunda métrica secuencial |
| `varianza_secuencial()` | 131–141 | Tercera métrica secuencial |
| `mediana_secuencial()` | 144–166 | Cuarta métrica secuencial |
| `nucleo_fisico_de()` | 200–214 | Traduce una CPU lógica a su núcleo físico (`core_id` de sysfs) |
| `nucleos_fisicos()` | 242–281 | Cuenta los núcleos físicos distintos del equipo |
| `hilo_metrica()` | 287–330 | Afinidad, CPU real, núcleo físico, cálculo de una métrica y cronómetro por hilo |
| `reducir_resultados()` | 333–384 | Reducción en `main` tras `pthread_join` |
| `coinciden()` | 387–397 | Verificación secuencial contra paralelo |
| `imprimir_tabla()` | 400–425 | Tabla de hilos con CPU lógica, CPU real y núcleo físico |
| `imprimir_resultados()` | 428–434 | Resúmenes de métricas |
| `main()` | 436–571 | Orquestación completa |

## 6. Diagramas de flujo

### 6.1 Flujo general del programa

```mermaid
flowchart TD
    A["main: inicio"] --> B["Validar argc y cantidad"]
    B --> C["sysconf: consultar CPU logicas activas"]
    C --> C2["nucleos_fisicos: leer core_id de cada CPU"]
    C2 --> D["malloc e inicializar semilla"]
    D --> E["generar_edades y medir generacion"]
    E --> F["promedio_secuencial cronometrado"]
    F --> G["moda_secuencial cronometrada"]
    G --> H["varianza_secuencial cronometrada"]
    H --> I["mediana_secuencial cronometrada"]
    I --> J["Resumen secuencial y porcentajes"]
    J --> K["Llenar 4 Tarea con CPU logica i mod nucleos"]
    K --> L["pthread_create para los 4 hilos"]
    L --> M["Cada hilo: setaffinity, sched_getcpu y nucleo_fisico_de"]
    M --> N["pthread_join de los 4 hilos"]
    N --> O["reducir_resultados"]
    O --> P["Tabla con CPU logica, CPU real y Nucleo fisico"]
    P --> Q["Resumen paralelo, comparacion y aceleracion"]
    Q --> R["free y fin"]
```

### 6.2 Reparto de métricas entre CPU lógicas

```mermaid
flowchart LR
    DAT["Arreglo de 130000000 edades"] --> T0
    DAT --> T1
    DAT --> T2
    DAT --> T3
    PRO["Promedio secuencial ya calculado"] --> T2
    subgraph N0["CPU logica 0 - nucleo fisico 0"]
        T0["Hilo 0: Promedio"]
    end
    subgraph N1["CPU logica 1 - nucleo fisico 1"]
        T1["Hilo 1: Moda"]
    end
    subgraph N2["CPU logica 2 - nucleo fisico 2"]
        T2["Hilo 2: Varianza"]
    end
    subgraph N3["CPU logica 3 - nucleo fisico 3"]
        T3["Hilo 3: Mediana"]
    end
    T0 --> PAR["Resultados parciales en Tarea"]
    T1 --> PAR
    T2 --> PAR
    T3 --> PAR
```

### 6.3 Reducción en `main`

```mermaid
flowchart TD
    J["pthread_join de los cuatro hilos"] --> S["Suma entera del hilo Promedio"]
    J --> Q["Suma cuadratica del hilo Varianza"]
    J --> H["Histograma del hilo Moda"]
    J --> H2["Histograma del hilo Mediana, copia redundante"]
    S --> PA["promedio paralelo"]
    Q --> VA["varianza paralela"]
    H --> MO["moda y frecuencia"]
    H --> ME["mediana por acumulacion"]
    PA --> C["coinciden con resultados secuenciales"]
    VA --> C
    MO --> C
    ME --> C
```

### 6.4 Lectura de la topología física desde sysfs

```mermaid
flowchart TD
    A["nucleos_fisicos"] --> B["opendir de /sys/devices/system/cpu"]
    B --> C["readdir: entradas cpu0 a cpu15"]
    C --> D["strncmp filtra lo que no es cpu"]
    D --> E["strtol obtiene el indice de CPU"]
    E --> F["nucleo_fisico_de: fopen y fscanf de topology/core_id"]
    F --> G["Se deduplican los core_id 0 a 7"]
    G --> H["Cabecera: 16 CPU logicas y 8 nucleos fisicos"]
    H --> I["Cada hilo: sched_getcpu y nucleo_fisico_de"]
    I --> J["Columna Nucleo fisico de la tabla de hilos"]
```

## 7. Ejecución real

Prueba reducida con 100 000 edades:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o /tmp/opencode/p9doc
/tmp/opencode/p9doc 100000
```

```text
=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===

Cantidad de edades : 100000
Rango de edades    : 1 a 100
CPU logicas        : 16
Nucleos fisicos    : 8
Hilos creados      : 4
Memoria del arreglo: 0.10 MiB

Generacion         : 0.0018 s

--- RESUMEN SECUENCIAL ---
Promedio           : 50.560610
Moda               : 30 (frecuencia 1076)
Varianza           : 825.684446
Mediana            : 51.000000

Metrica       Tiempo(s)   Porcentaje
--------------------------------------
Promedio         0.0001        4.65%
Moda             0.0001        4.14%
Varianza         0.0017       87.10%
Mediana          0.0001        4.11%
Total secuencial   : 0.0020 s

--- RESUMEN PARALELO ---
Promedio           : 50.560610
Moda               : 30 (frecuencia 1076)
Varianza           : 825.684446
Mediana            : 51.000000
Tiempo paralelo    : 0.0012 s

Hilo   Metrica    CPU logica     CPU real    Nucleo fisico Resultado       Tiempo(s)
--------------------------------------------------------------------------
0      Promedio   0              0           0             50.560610          0.0001
1      Moda       1              1           1             30 (f=1076)        0.0002
2      Varianza   2              2           2             825.684446         0.0005
3      Mediana    3              3           3             51.000000          0.0002

--- COMPARACION Y VERIFICACION ---
Tiempo secuencial  : 0.0020 s
Tiempo paralelo    : 0.0012 s
Tiempo paralelo    : 59.70% del secuencial
Aceleracion        : 1.68x
Resultados         : coinciden
```

Ejecución completa, sin argumentos, guardada en `/tmp/opencode/p9_out.txt`:

```bash
/tmp/opencode/p9doc
```

```text
=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===

Cantidad de edades : 130000000
Rango de edades    : 1 a 100
CPU logicas        : 16
Nucleos fisicos    : 8
Hilos creados      : 4
Memoria del arreglo: 123.98 MiB

Generacion         : 2.2904 s

--- RESUMEN SECUENCIAL ---
Promedio           : 50.496910
Moda               : 79 (frecuencia 1302399)
Varianza           : 833.262016
Mediana            : 50.000000

Metrica       Tiempo(s)   Porcentaje
--------------------------------------
Promedio         0.1148        6.63%
Moda             0.1139        6.58%
Varianza         1.4514       83.77%
Mediana          0.0524        3.02%
Total secuencial   : 1.7325 s

--- RESUMEN PARALELO ---
Promedio           : 50.496910
Moda               : 79 (frecuencia 1302399)
Varianza           : 833.262016
Mediana            : 50.000000
Tiempo paralelo    : 0.3316 s

Hilo   Metrica    CPU logica     CPU real    Nucleo fisico Resultado       Tiempo(s)
--------------------------------------------------------------------------
0      Promedio   0              0           0             50.496910          0.0522
1      Moda       1              1           1             79 (f=1302399)     0.0951
2      Varianza   2              2           2             833.262016         0.3308
3      Mediana    3              3           3             50.000000          0.0781

--- COMPARACION Y VERIFICACION ---
Tiempo secuencial  : 1.7325 s
Tiempo paralelo    : 0.3316 s
Tiempo paralelo    : 19.14% del secuencial
Aceleracion        : 5.23x
Resultados         : coinciden
```

### 7.1 Lectura de la tabla de afinidad

La tabla tiene ahora tres columnas de_TOPología_ y cada una responde a una pregunta distinta:

| Columna | Qué representa | Origen | Ejemplo en esta ejecución |
| --- | --- | --- | --- |
| `CPU logica` | La CPU lógica que el hilo **quiso** ocupar (la que se fijó con la afinidad). | `tareas[i].nucleo = i % nucleos` (línea 524) | 0, 1, 2, 3 |
| `CPU real` | La CPU lógica donde el hilo **realmente** se está ejecutando. | `sched_getcpu()` (línea 298) | 0, 1, 2, 3 |
| `Nucleo fisico` | El **núcleo físico** que contiene a esa CPU real. | `core_id` de `/sys/devices/system/cpu/cpuN/topology/core_id` (línea 299) | 0, 1, 2, 3 |

Qué demuestra esta tabla:

- La afinidad funcionó: para los cuatro hilos "CPU logica" coincide con "CPU real" (0, 1, 2, 3). Ningún hilo migró.
- Los cuatro hilos ocupan **cuatro núcleos físicos distintos** (0, 1, 2 y 3), no hermanos SMT de un mismo núcleo. En este equipo los hermanos de cada núcleo están separados por 8 (0-8, 1-9, 2-10, 3-11), así que los núcleos físicos 0, 1, 2 y 3 son cuatro núcleos reales diferentes, con sus propias unidades de ejecución y sus propias cachés L1/L2.
- Si la afinidad hubiera fallado o el planificador hubiera apretado, la columna "Nucleo fisico" habría mostrado valores repetidos (por ejemplo 0, 0, 0, 0 o 0, 8, 1, 9) y eso indicaría que dos hilos compartían las unidades de un mismo núcleo físico.
- Si el sysfs no estuviera disponible, la columna muestra "n/d" en lugar de un número, y el resto de la tabla sigue siendo válida.

## 8. Cumplimiento del requisito

| Requisito | Estado | Evidencia |
| --- | --- | --- |
| N = 130 000 000 edades `uint8_t` entre 1 y 100 | Cumplido | Constantes 12–14; cabecera de la ejecución completa |
| Argumento opcional `[cantidad]` | Cumplido | `leer_numero()` y prueba con 100 000 |
| Medición de la generación | Cumplido | Líneas 489–492; 2.2904 s en la prueba completa |
| Cuatro funciones secuenciales medidas individualmente y en total | Cumplido | Líneas 494–518; tabla de tiempos y porcentajes |
| Exactamente cuatro `pthread` | Cumplido | `NUM_METRICAS = 4`, líneas 538–544 |
| Un hilo por CPU lógica y una métrica por hilo | Cumplido | `tareas[i].nucleo = i % nucleos` (línea 524); tabla con CPUs lógicas 0, 1, 2 y 3 |
| Afinidad dentro del hilo | Cumplido | `pthread_setaffinity_np(pthread_self(), ...)` en la línea 295 |
| CPU real con `sched_getcpu()` | Cumplido | Línea 298 y columna "CPU real" |
| Núcleo físico real con `core_id` de sysfs | Cumplido | `nucleo_fisico_de()`, líneas 200–214; columna "Nucleo fisico" |
| Conteo de núcleos físicos del equipo | Cumplido | `nucleos_fisicos()`, líneas 242–281; cabecera "Nucleos fisicos : 8" |
| Los cuatro hilos en cuatro núcleos físicos distintos | Cumplido | Columna "Nucleo fisico" = 0, 1, 2, 3 (los hermanos SMT son 0-8, 1-9, …, 7-15) |
| Histogramas de 101 contadores | Cumplido | `size_t histo[101]` en `Tarea` y funciones de moda y mediana |
| Suma `uint64_t` para promedio y suma cuadrática para varianza | Cumplido | Líneas 103, 311 y 319 |
| Varianza usa el promedio ya calculado | Cumplido | `promedio_base = sec.promedio` en la línea 528 |
| Reducción en `main` con `pthread_join` | Cumplido | Líneas 545–554 |
| Tabla Hilo, Métrica, CPU lógica, CPU real, Núcleo físico, Resultado, Tiempo | Cumplido | `imprimir_tabla()`, líneas 400–425 |
| Resúmenes, porcentaje, aceleración y verificación | Cumplido | Líneas 555–567; "Resultados: coinciden" |
| Aviso y round-robin con menos de cuatro CPU lógicas | Cumplido | Líneas 468–470 y 524 |
| Compilación sin advertencias | Cumplido | `gcc -O2 -Wall -Wextra -pthread` |

## 9. Conceptos clave para la defensa

- **CPU lógica frente a núcleo físico:** `sysconf(_SC_NPROCESSORS_ONLN)` cuenta unidades de ejecución (16), mientras que `core_id` de `/sys/devices/system/cpu/cpuN/topology/core_id` dice a qué núcleo físico (8) pertenece cada una. Con SMT x2 cada núcleo expone dos CPU lógicas, separadas por 8 en la numeración (0-8, 1-9, …, 7-15).
- **Afinidad:** `pthread_setaffinity_np` restringe dónde puede ejecutarse un hilo; `sched_getcpu` comprueba el efecto real. La máscara del kernel trabaja con índices de CPU lógica, nunca con núcleos físicos.
- **Reducción:** reunir en el hilo principal los resultados producidos por los hilos después de `pthread_join`.
- **Histograma:** arreglo de contadores indexado por edad; permite moda y mediana sin ordenar 130 millones de valores.
- **Aceleración:** `tiempo secuencial / tiempo paralelo`; aquí 1.7325 / 0.3316 = 5.23x.
- **Límites:** los cuatro hilos leen el mismo arreglo, así que la ganancia está limitada por el ancho de banda de memoria y por el solapamiento de cachés.

## 10. Conclusión

El programa cumple la consigna del profesor: cuatro hilos, cada uno fijado a una CPU lógica distinta y especializado en una métrica. En la ejecución completa, el trabajo secuencial tomó 1.7325 s y el paralelo 0.3316 s, es decir 19.14 % del tiempo secuencial y una aceleración de 5.23x. La varianza fue la etapa dominante (83.77 % del tiempo secuencial) y el hilo que la calculó fue también el más lento (0.3308 s), lo que explica que el tiempo paralelo total esté marcado por ese hilo. Los cuatro resultados coincidieron exactamente con la versión secuencial.

La diferencia entre CPU lógica y núcleo físico quedó explícita en la salida: el equipo tiene 16 CPU lógicas repartidas en 8 núcleos físicos con SMT x2, y los cuatro hilos quedaron en las CPU lógicas 0, 1, 2 y 3, que pertenecen a los núcleos físicos 0, 1, 2 y 3 respectivamente. Es decir, los cuatro hilos corrieron en **cuatro núcleos físicos distintos**, y no como dos pares de hermanos SMT sobre solo dos núcleos. Esa es la diferencia entre "usar cuatro CPUs" y "usar cuatro cores", y es lo que hace que la aceleración de 5.23x sea real y no una illusion de SMT.

## 11. Anexo A — comandos usados

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o programs/program-9
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o /tmp/opencode/p9doc
/tmp/opencode/p9doc 100000 > /tmp/opencode/p9_out_reducido.txt 2>&1
/tmp/opencode/p9doc > /tmp/opencode/p9_out.txt 2>&1
nproc
cat /sys/devices/system/cpu/cpu*/topology/core_id
```

## 12. Bitácora

1. Se pidió un programa nuevo y más simple que el Programa 8, con un hilo por núcleo y una métrica por hilo.
2. Se pidió medir generación, cuatro métricas secuenciales, el total secuencial y el paralelo, con afinidad y núcleo real en la tabla.
3. Se pidió documentar cada función propia y nativa, generar el código numerado por script y verificar que la numeración sea reversible byte a byte.
4. Durante la prueba reducida se detectó que sumar dos histogramas completos duplicaba las frecuencias; se corrigió reduciendo desde un solo histograma.
5. Se detectó además que el corte de la mediana truncaba la búsqueda de la moda; se separaron ambos bucles en `reducir_resultados()`.
6. Se ejecutó la prueba reducida y la completa, se guardó la salida completa en `/tmp/opencode/p9_out.txt` y se pegó en este reporte.
7. En la revisión final se detectó que el léxico de la tabla era impreciso: "Core asignado" y "Core real" son en realidad **CPU lógicas**, no núcleos físicos. Con SMT x2 (16 CPU lógicas sobre 8 núcleos físicos) eso podía dar a entender que los cuatro hilos usaban cuatro núcleos cuando sólo se comprobaba el índice lógico.
8. Se añadieron `nucleo_fisico_de()` (líneas 200–214) y `nucleos_fisicos()` (líneas 242–281), que leen `topology/core_id` del sysfs; la tabla pasó a mostrar "CPU logica", "CPU real" y "Nucleo fisico", y la cabecera a distinguir "CPU logicas : 16" de "Nucleos fisicos : 8". La verificación real muestra los cuatro hilos en los núcleos físicos 0, 1, 2 y 3.
