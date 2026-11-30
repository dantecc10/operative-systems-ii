# Guía de estudio — Programa 9

Preguntas y respuestas para defender `programs/program-9.c` ante el profesor.

### ¿Qué hace el programa y cuál requisito del profesor cumple?

Genera 130 000 000 edades (`uint8_t`) entre 1 y 100, calcula promedio, moda, varianza y mediana primero de forma secuencial (midiendo cada métrica y el total) y después con exactamente 4 hilos pthread, fijados a un núcleo distinto, uno por métrica. Reduce en `main`, imprime tabla de hilos (core asignado, core real, resultado, tiempo), porcentajes, aceleración y verificación de resultados.

Cumple la consigna central: **un hilo por núcleo, una métrica por hilo, con afinidad real verificada y comparación de tiempos**.

### ¿Por qué exactamente 4 hilos y por qué uno por métrica?

Porque hay exactamente 4 métricas: `enum Metrica { MET_PROMEDIO, MET_MODA, MET_VARIANZA, MET_MEDIANA }` y `NUM_METRICAS = 4` (líneas 15, 17–22). El bucle de creación va `for (i = 0; i < NUM_METRICAS; i++)` con `pthread_create(..., hilo_metrica, &tareas[i])` (líneas 412–418) y `tareas[i].metrica = (Metrica)i`, así que el hilo `i` hace solo la métrica `i`. Cada hilo recorre **todos** los datos; no se divide el arreglo, se divide el tipo de trabajo.

### ¿Cómo se fija cada hilo a un core y cómo se verifica?

En `main` se asigna `tareas[i].nucleo = i % nucleos` (línea 398). Dentro del hilo, antes de trabajar (líneas 178–183):

```c
CPU_ZERO(&cpuset);
CPU_SET(t->nucleo, &cpuset);
if (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) != 0)
    fprintf(stderr, "Aviso: no se pudo fijar el hilo %d al nucleo %d\n", ...);
t->nucleo_real = sched_getcpu();
```

- `CPU_ZERO` vacía la máscara, `CPU_SET` pone el núcleo deseado.
- `pthread_setaffinity_np` restringe la ejecución del hilo a esa CPU; `pthread_self()` es el propio hilo.
- `sched_getcpu()` consulta dónde se está ejecutando **realmente** y llena la columna "Core real" de la tabla.

Verificación: comparar "Core asignado" contra "Core real". En la ejecución real fueron 0,1,2,3 en ambas columnas. `_GNU_SOURCE` (línea 1) es necesario para estas dos funciones GNU.

### ¿Qué pasa si la máquina tiene menos de 4 núcleos?

`sysconf(_SC_NPROCESSORS_ONLN)` da los núcleos activos (16 en el equipo); se limita con `CPU_SETSIZE`. Si `nucleos < NUM_METRICAS` se imprime:

```c
printf("AVISO: solo hay %d nucleos; se asignan round-robin a 4 hilos.\n", nucleos);
```

Los 4 hilos se crean igual porque uno corresponde a cada métrica; la asignación queda `i % nucleos` (round-robin), por lo que varios hilos comparten core y la aceleración baja. Es aviso, no error.

### ¿Cómo se genera el dataset y por qué edades 1..100?

`srand((unsigned)time(NULL))` y `generar_edades()` (líneas 90–95):

```c
datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);  // rand()%100 + 1
```

`uint8_t` basta para 1..100 y el arreglo completo ocupa 123.98 MiB (130 M bytes). El rango 1..100 es el pedido y además permite un histograma indexado directamente por edad: `size_t histo[101]`, con el índice 0 sin uso. Cada ejecución usa muestra distinta por la semilla de `time(NULL)`. La generación se mide aparte (2.2331 s en la corrida completa) y **no** entra en `t_sec` ni en `t_par`.

### ¿Cómo calcula el promedio?

Acumula en `uint64_t` para evitar desbordamiento (suma máxima 13 000 000 000 < 2^64) y convierte al dividir (líneas 100–107):

```c
uint64_t suma = 0;
for (i = 0; i < n; i++) suma += datos[i];
return (long double)suma / (long double)n;
```

En paralelo el hilo solo acumula `t->suma += edad` y la división la hace `reducir_resultados()` en `main`: `par->promedio = (long double)tareas[MET_PROMEDIO].suma / (long double)n`. Resultado real: **50.499415** (mismo en secuencial y paralelo).

### ¿Cómo calcula la moda?

Histograma de 101 contadores, `memset` a cero, `histo[datos[i]]++`, y bucle de `EDAD_MIN` a `EDAD_MAX` con comparación estricta `>`; en empate gana la menor edad. El hilo paralelo construye su propio histograma, y `main` copia el del hilo de la moda con `memcpy(histo, tareas[MET_MODA].histo, sizeof(histo))` para calcular moda y frecuencia. Resultado real: **40 con frecuencia 1 303 211**.

### ¿Cómo calcula la mediana?

Del histograma acumulado, sin ordenar 130 M valores. Objetivos `objetivo1 = (n+1)/2` y `objetivo2 = (n+2)/2`; se recorre de 1 a 100 acumulando frecuencias, se guardan `v1` y `v2` al alcanzar cada objetivo y se devuelve `(v1 + v2) / 2.0L`. En paralelo `main` usa el mismo histograma de la moda, con bucle propio que se detiene al llegar a `objetivo2`. Resultado real: **50.000000**.

Detalle clave de defensa: moda y mediana usan **bucles separados** en `reducir_resultados()`; si la mediana cortara primero, truncaría la búsqueda de la moda. Y los dos histogramas (moda y mediana) **no se suman**: son copias redundantes del mismo recorrido, sumarlos duplicaría frecuencias.

### ¿Cómo calcula la varianza y por qué "dos pasadas"?

Es varianza poblacional con el promedio ya conocido (`promedio_base = sec.promedio`, línea 402). Primera pasada: el promedio. Segunda pasada: diferencias cuadradas (líneas 129–139 y 201–204):

```c
long double d = (long double)edad - t->promedio_base;
t->suma_cuad += d * d;
...
par->varianza = tareas[MET_VARIANZA].suma_cuad / (long double)n;
```

No usa la fórmula alternativa `E[x²] - (E[x])²` para evitar cancelación numérica. Resultado real: **833.201591**. Es la etapa dominante: 1.1523 s, 77.90 % del tiempo secuencial, y su hilo el más lento (0.2898 s).

### ¿Cómo se mide el tiempo y cómo se calcula la aceleración?

`ahora()` usa `clock_gettime(CLOCK_MONOTONIC, &ts)` y devuelve `ts.tv_sec + ts.tv_nsec / 1e9` (reloj monotónico: inmune a cambios de hora). Se cronometran generación, cada métrica secuencial, cada hilo y el lapso paralelo total (`pthread_create` + `pthread_join`). Cálculos (líneas 434–439):

```c
t_par / t_sec * 100.0            // porcentaje del secuencial
t_sec / t_par                    // aceleración, solo si t_par > 0
```

`t_sec` es la suma de los cuatro tiempos secuenciales; `t_par` es el tiempo hasta que terminan los cuatro hilos, no la suma de los tiempos de los hilos.

### ¿Qué resultados reales se obtuvieron?

Corrida completa (130 000 000 edades, 16 núcleos):

| Métrica | Secuencial | % | Hilo paralelo |
| --- | --- | --- | --- |
| Promedio | 0.0931 s | 6.30 % | 0.0481 s |
| Moda | 0.1538 s | 10.40 % | 0.0628 s |
| Varianza | 1.1523 s | 77.90 % | 0.2898 s |
| Mediana | 0.0800 s | 5.41 % | 0.0626 s |

Total secuencial **1.4792 s**, paralelo **0.2901 s** (19.61 % del secuencial), aceleración **5.10x**, `Resultados: coinciden`. Generación: 2.2331 s. Prueba reducida con `100000`: 0.0015 s vs 0.0010 s, 67.12 %, **1.49x**, también coinciden.

### ¿Por qué la versión paralela es más rápida y qué parte domina?

Porque cuatro recorridos largos del arreglo ocurren simultáneamente en núcleos distintos: el tiempo paralelo está marcado por el hilo más lento (varianza, ~0.2898 s), no por la suma de los cuatro. Por eso la aceleración (5.10x) supera 4: compara 4 pasadas secuenciales contra 1 pasada concurrente más sincronización. El límite es el ancho de banda de memoria y la contención de caché, ya que los 4 hilos leen el **mismo** arreglo; no se espera escalado lineal perfecto. La varianza domina porque hace `long double` por elemento (diferencia y cuadrado), mientras promedio suma enteros y moda/mediana solo incrementan contadores.

### ¿Cómo se compila y se ejecuta?

Desde la raíz del repositorio:

```bash
cd /media/darkseid/DATA/Repos/operative-systems-ii
gcc -O2 -Wall -Wextra -pthread programs/program-9.c -o programs/program-9
./programs/program-9 100000     # prueba rápida
./programs/program-9            # 130 000 000 por defecto
```

`[cantidad]` es opcional y se valida con `leer_numero()`: entero positivo, sin texto sobrante, sin signo menos y `<= SIZE_MAX`; con 2 o más argumentos se muestra `uso()` y termina con código 1. `-pthread` es obligatorio por pthread; `-O2` para optimizar; compila sin advertencias.

### Fallo típico: "Resultados: coinciden" vs "difieren"

`coinciden()` (líneas 271–281) exige diferencia < 1e-6 en promedio, varianza y mediana, e **igualdad exacta** en moda y su frecuencia. "Coinciden" es el resultado esperado y observado. "Difieren" aparece si se rompe alguna de esas condiciones: por ejemplo sumar los dos histogramas completos (la frecuencia de la moda se duplica), usar una mediana que corta antes de completar la búsqueda de la moda, o calcular la varianza con un promedio base distinto. La tolerancia 1e-6 existe por diferencias de redondeo en `long double`; la moda/frecuencia no admiten tolerancia porque son conteos enteros.

### Fallo típico: hilos sin afinidad

Si `pthread_setaffinity_np` falla, el hilo imprime `Aviso: no se pudo fijar el hilo ...` y sigue trabajando; la pista está en la tabla: "Core real" distinto del asignado (o `-1` si `sched_getcpu()` falla). Causas habituales: núcleos fuera de la máscara permitida por el contenedor/cgroup, o índice inválido. El código ya limita `nucleos` a `CPU_SETSIZE` y usa `i % nucleos`. Sin afinidad, el kernel puede migrar hilos y la tabla ya no demuestra "un hilo por núcleo".

### Fallo típico: memoria insuficiente

Antes de `malloc(n)` se comprueba `n > SIZE_MAX / sizeof(*datos)` → error "La cantidad solicitada no cabe en memoria." Si `malloc` devuelve `NULL`, `perror("malloc")` y `return 1`. Con 130 M edades se piden ~124 MiB; una cantidad ridículamente grande activa estas guardas. También termina con 1 si falla `pthread_create` (se liberan los hilos creados con `pthread_join` y se hace `free(datos)`).
