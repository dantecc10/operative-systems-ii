# Guía de estudio — Programa 9

Preguntas y respuestas para defender `programs/program-9.c` ante el profesor.

### ¿Qué hace el programa y cuál requisito del profesor cumple?

Genera 130 000 000 edades (`uint8_t`) entre 1 y 100, calcula promedio, moda, varianza y mediana primero de forma secuencial (midiendo cada métrica y el total) y después con exactamente 4 hilos pthread, fijados a una CPU lógica distinta, uno por métrica. Reduce en `main`, imprime tabla de hilos (CPU lógica, CPU real, núcleo físico, resultado, tiempo), porcentajes, aceleración y verificación de resultados.

Cumple la consigna central: **un hilo por núcleo, una métrica por hilo, con afinidad real verificada y comparación de tiempos**.

### ¿Por qué exactamente 4 hilos y por qué uno por métrica?

Porque hay exactamente 4 métricas: `enum Metrica { MET_PROMEDIO, MET_MODA, MET_VARIANZA, MET_MEDIANA }` y `NUM_METRICAS = 4` (líneas 16, 18–23). El bucle de creación va `for (i = 0; i < NUM_METRICAS; i++)` con `pthread_create(..., hilo_metrica, &tareas[i])` (líneas 491–497) y `tareas[i].metrica = (Metrica)i`, así que el hilo `i` hace solo la métrica `i`. Cada hilo recorre **todos** los datos; no se divide el arreglo, se divide el tipo de trabajo.

### ¿Cómo se fija cada hilo a un core y cómo se verifica?

En `main` se asigna `tareas[i].nucleo = i % nucleos` (línea 477). Dentro del hilo, antes de trabajar (líneas 246–252):

```c
CPU_ZERO(&cpuset);
CPU_SET(t->nucleo, &cpuset);
if (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) != 0)
    fprintf(stderr, "Aviso: no se pudo fijar el hilo %d al nucleo %d\n", ...);
t->nucleo_real = sched_getcpu();
t->nucleo_fisico = nucleo_fisico_de(t->nucleo_real);
```

- `CPU_ZERO` vacía la máscara, `CPU_SET` pone la CPU lógica deseada.
- `pthread_setaffinity_np` restringe la ejecución del hilo a esa CPU; `pthread_self()` es el propio hilo.
- `sched_getcpu()` consulta dónde se está ejecutando **realmente** y llena la columna "CPU real" de la tabla. Devuelve el índice **lógico**, no el físico.
- `nucleo_fisico_de()` traduce esa CPU lógica al **núcleo físico** leyendo `core_id` y llena la columna "Nucleo fisico".

Verificación: comparar "CPU logica" contra "CPU real", y "CPU real" contra "Nucleo fisico". En la ejecución real las tres columnas dieron 0, 1, 2, 3: los cuatro hilos corrieron en cuatro **núcleos físicos distintos**. `_GNU_SOURCE` (línea 1) es necesario para las dos funciones GNU.

### ¿Cuántos núcleos tiene mi equipo? ¿Por qué el programa dice 16?

Porque el programa dice 16 **CPU lógicas**, no 16 núcleos. En este equipo hay **16 CPU lógicas y 8 núcleos físicos**, con **SMT x2** (dos hilos por núcleo). La cabecera lo muestra así:

```
CPU logicas        : 16
Nucleos fisicos    : 8
```

Las dos cifras salen de dos fuentes distintas:

- `sysconf(_SC_NPROCESSORS_ONLN)` (línea 417) cuenta las unidades de ejecución que el kernel expone: **16 CPU lógicas**.
- `nucleos_fisicos()` (líneas 197–234) cuenta los `core_id` distintos de `/sys/devices/system/cpu`: **8 núcleos físicos**.

Cómo se lee el `core_id`: cada CPU lógica tiene un archivo en el sysfs con su núcleo físico, por ejemplo `/sys/devices/system/cpu/cpu0/topology/core_id`. `nucleo_fisico_de()` (líneas 177–191) abre ese archivo con `fopen`, lee el entero con `fscanf("%d")` y lo cierra con `fclose`. `nucleos_fisicos()` recorre el directorio con `opendir`/`readdir`, se queda con las entradas que empiezan por "cpu", convierte el sufijo con `strtol` y llama a `nucleo_fisico_de()` para cada una; después cuenta los `core_id` distintos.

En esta máquina el reparto es:

| CPU lógica | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 8 | 9 | 10 | 11 | 12 | 13 | 14 | 15 |
| --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- | --- |
| Núcleo físico | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 | 0 | 1 | 2 | 3 | 4 | 5 | 6 | 7 |

O sea, los **hermanos SMT** de un mismo núcleo son los que se separan por 8: 0 y 8, 1 y 9, 2 y 10, …, 7 y 15.

Por qué importa en la defensa: `sched_getcpu()` devuelve la CPU **lógica**, así que decir "el hilo 0 y el hilo 8 están en el mismo core" sólo se puede afirmar si se mira el `core_id`. En nuestra ejecución los hilos quedaron en las CPU lógicas 0, 1, 2 y 3, que corresponden a los núcleos físicos 0, 1, 2 y 3: **cuatro núcleos reales distintos**, no dos pares de hermanos SMT sobre solo dos núcleos. Esa distinción es la que hace que la aceleración medida (5.23x) sea una ganancia por paralelismo real y no una pantalla de SMT.

Si el sysfs no estuviera disponible (por ejemplo en un contenedor muy recortado), `nucleo_fisico_de()` devuelve `-1`, la columna "Nucleo fisico" muestra "n/d" y `nucleos_fisicos()` devuelve `0`; el programa sigue funcionando sin romperse.

### ¿Qué pasa si la máquina tiene menos de 4 CPUs lógicas?

`sysconf(_SC_NPROCESSORS_ONLN)` da las CPU lógicas activas (16 en el equipo); se limita con `CPU_SETSIZE`. Si `nucleos < NUM_METRICAS` se imprime:

```c
printf("AVISO: solo hay %d CPU logicas; se asignan round-robin a 4 hilos.\n", nucleos);
```

Los 4 hilos se crean igual porque uno corresponde a cada métrica; la asignación queda `i % nucleos` (round-robin), por lo que varios hilos comparten CPU lógica y la aceleración baja. Es aviso, no error.

### ¿Cómo se genera el dataset y por qué edades 1..100?

`srand((unsigned)time(NULL))` y `generar_edades()` (líneas 92–97):

```c
datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);  // rand()%100 + 1
```

`uint8_t` basta para 1..100 y el arreglo completo ocupa 123.98 MiB (130 M bytes). El rango 1..100 es el pedido y además permite un histograma indexado directamente por edad: `size_t histo[101]`, con el índice 0 sin uso. Cada ejecución usa muestra distinta por la semilla de `time(NULL)`. La generación se mide aparte (2.2904 s en la corrida completa) y **no** entra en `t_sec` ni en `t_par`.

### ¿Cómo calcula el promedio?

Acumula en `uint64_t` para evitar desbordamiento (suma máxima 13 000 000 000 < 2^64) y convierte al dividir (líneas 102–109):

```c
uint64_t suma = 0;
for (i = 0; i < n; i++) suma += datos[i];
return (long double)suma / (long double)n;
```

En paralelo el hilo solo acumula `t->suma += edad` y la división la hace `reducir_resultados()` en `main`: `par->promedio = (long double)tareas[MET_PROMEDIO].suma / (long double)n`. Resultado real: **50.496910** (mismo en secuencial y paralelo).

### ¿Cómo calcula la moda?

Histograma de 101 contadores, `memset` a cero, `histo[datos[i]]++`, y bucle de `EDAD_MIN` a `EDAD_MAX` con comparación estricta `>`; en empate gana la menor edad. El hilo paralelo construye su propio histograma, y `main` copia el del hilo de la moda con `memcpy(histo, tareas[MET_MODA].histo, sizeof(histo))` para calcular moda y frecuencia. Resultado real: **79 con frecuencia 1 302 399**.

### ¿Cómo calcula la mediana?

Del histograma acumulado, sin ordenar 130 M valores. Objetivos `objetivo1 = (n+1)/2` y `objetivo2 = (n+2)/2`; se recorre de 1 a 100 acumulando frecuencias, se guardan `v1` y `v2` al alcanzar cada objetivo y se devuelve `(v1 + v2) / 2.0L`. En paralelo `main` usa el mismo histograma de la moda, con bucle propio que se detiene al llegar a `objetivo2`. Resultado real: **50.000000**.

Detalle clave de defensa: moda y mediana usan **bucles separados** en `reducir_resultados()`; si la mediana cortara primero, truncaría la búsqueda de la moda. Y los dos histogramas (moda y mediana) **no se suman**: son copias redundantes del mismo recorrido, sumarlos duplicaría frecuencias.

### ¿Cómo calcula la varianza y por qué "dos pasadas"?

Es varianza poblacional con el promedio ya conocido (`promedio_base = sec.promedio`, línea 481). Primera pasada: el promedio. Segunda pasada: diferencias cuadradas (líneas 131–141 y 271–272):

```c
long double d = (long double)edad - t->promedio_base;
t->suma_cuad += d * d;
...
par->varianza = tareas[MET_VARIANZA].suma_cuad / (long double)n;
```

No usa la fórmula alternativa `E[x²] - (E[x])²` para evitar cancelación numérica. Resultado real: **833.262016**. Es la etapa dominante: 1.4514 s, 83.77 % del tiempo secuencial, y su hilo el más lento (0.3308 s).

### ¿Cómo se mide el tiempo y cómo se calcula la aceleración?

`ahora()` usa `clock_gettime(CLOCK_MONOTONIC, &ts)` y devuelve `ts.tv_sec + ts.tv_nsec / 1e9` (reloj monotónico: inmune a cambios de hora). Se cronometran generación, cada métrica secuencial, cada hilo y el lapso paralelo total (`pthread_create` + `pthread_join`). Cálculos (líneas 512–518):

```c
t_par / t_sec * 100.0            // porcentaje del secuencial
t_sec / t_par                    // aceleración, solo si t_par > 0
```

`t_sec` es la suma de los cuatro tiempos secuenciales; `t_par` es el tiempo hasta que terminan los cuatro hilos, no la suma de los tiempos de los hilos.

### ¿Qué resultados reales se obtuvieron?

Corrida completa (130 000 000 edades, 16 CPU lógicas sobre 8 núcleos físicos):

| Métrica | Secuencial | % | Hilo paralelo |
| --- | --- | --- | --- |
| Promedio | 0.1148 s | 6.63 % | 0.0522 s |
| Moda | 0.1139 s | 6.58 % | 0.0951 s |
| Varianza | 1.4514 s | 83.77 % | 0.3308 s |
| Mediana | 0.0524 s | 3.02 % | 0.0781 s |

Total secuencial **1.7325 s**, paralelo **0.3316 s** (19.14 % del secuencial), aceleración **5.23x**, `Resultados: coinciden`. Generación: 2.2904 s. Prueba reducida con `100000`: 0.0020 s vs 0.0012 s, 59.70 %, **1.68x**, también coinciden.

Tabla de afinidad de la corrida completa (las tres columnas de topología coinciden y los cuatro núcleos son distintos):

| Hilo | Métrica | CPU logica | CPU real | Nucleo fisico |
| --- | --- | --- | --- | --- |
| 0 | Promedio | 0 | 0 | 0 |
| 1 | Moda | 1 | 1 | 1 |
| 2 | Varianza | 2 | 2 | 2 |
| 3 | Mediana | 3 | 3 | 3 |

### ¿Por qué la versión paralela es más rápida y qué parte domina?

Porque cuatro recorridos largos del arreglo ocurren simultáneamente en núcleos físicos distintos: el tiempo paralelo está marcado por el hilo más lento (varianza, ~0.3308 s), no por la suma de los cuatro. Por eso la aceleración (5.23x) supera 4: compara 4 pasadas secuenciales contra 1 pasada concurrente más sincronización. El límite es el ancho de banda de memoria y la contención de caché, ya que los 4 hilos leen el **mismo** arreglo; no se espera escalado lineal perfecto. La varianza domina porque hace `long double` por elemento (diferencia y cuadrado), mientras promedio suma enteros y moda/mediana solo incrementan contadores.

### ¿Cómo se compila y se ejecuta?

Desde la raíz del repositorio:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o programs/program-9
./programs/program-9 100000     # prueba rápida
./programs/program-9            # 130 000 000 por defecto
```

`[cantidad]` es opcional y se valida con `leer_numero()`: entero positivo, sin texto sobrante, sin signo menos y `<= SIZE_MAX`; con 2 o más argumentos se muestra `uso()` y termina con código 1. `-pthread` es obligatorio por pthread; `-O2` para optimizar; compila sin advertencias. La cabecera `dirent.h` es la que habilita el recorrido del sysfs para leer los `core_id`.

### Fallo típico: "Resultados: coinciden" vs "difieren"

`coinciden()` (líneas 340–350) exige diferencia < 1e-6 en promedio, varianza y mediana, e **igualdad exacta** en moda y su frecuencia. "Coinciden" es el resultado esperado y observado. "Difieren" aparece si se rompe alguna de esas condiciones: por ejemplo sumar los dos histogramas completos (la frecuencia de la moda se duplica), usar una mediana que corta antes de completar la búsqueda de la moda, o calcular la varianza con un promedio base distinto. La tolerancia 1e-6 existe por diferencias de redondeo en `long double`; la moda/frecuencia no admiten tolerancia porque son conteos enteros.

### Fallo típico: hilos sin afinidad

Si `pthread_setaffinity_np` falla, el hilo imprime `Aviso: no se pudo fijar el hilo ...` y sigue trabajando; la pista está en la tabla: "CPU real" distinta de "CPU logica" (o `-1` si `sched_getcpu()` falla). Causas habituales: CPUs fuera de la máscara permitida por el contenedor/cgroup, o índice inválido. El código ya limita `nucleos` a `CPU_SETSIZE` y usa `i % nucleos`. Sin afinidad, el kernel puede migrar hilos y la tabla ya no demuestra "un hilo por núcleo".

Otro síntoma relacionado: afinidad correcta pero **núcleos físicos compartidos**. La tabla lo delata cuando la columna "Nucleo fisico" repite valores (por ejemplo 0, 0, 0, 0) aunque las CPU lógicas sean distintas: eso significaría que dos hilos comparten las unidades de ejecución de un mismo núcleo, y la ganancia se reduce a SMT en vez de a paralelismo real. La lectura del `core_id` es la que permite distinguir un caso del otro.

### Fallo típico: memoria insuficiente

Antes de `malloc(n)` se comprueba `n > SIZE_MAX / sizeof(*datos)` → error "La cantidad solicitada no cabe en memoria." Si `malloc` devuelve `NULL`, `perror("malloc")` y `return 1`. Con 130 M edades se piden ~124 MiB; una cantidad ridículamente grande activa estas guardas. También termina con 1 si falla `pthread_create` (se liberan los hilos creados con `pthread_join` y se hace `free(datos)`).
