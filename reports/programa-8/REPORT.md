# Reporte de Programa 8 - Estadísticos paralelos con pthreads

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 8 (promedio, moda, varianza y mediana con hilos)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 26 de noviembre de 2026
- Lenguaje: C (gcc 13.3.0, Linux, pthreads)
- Archivo: `programs/program-8.c` (454 líneas)
- Estado del reporte: actualizado al código actual y a la ejecución real del equipo.

## 2. Objetivo

Implementar el mismo cálculo del programa 7, pero en paralelo, usando hilos POSIX para dividir el trabajo entre los núcleos disponibles. El programa debe:

1. Generar 130 000 000 de edades aleatorias entre 1 y 100 (las mismas para las dos versiones).
2. Calcular promedio, moda, varianza y mediana de forma secuencial como referencia.
3. Repartir el arreglo entre los núcleos disponibles (hasta 16 hilos) y repetir los cuatro cálculos en paralelo.
4. Reducir los resultados parciales, en particular los histogramas de moda y mediana.
5. Medir el tiempo de cada hilo en cada fase y el tiempo total de cada versión.
6. Mostrar la tabla de tiempos por hilo y una comparación explícita contra la versión secuencial.

La meta concreta de la actividad es evidenciar como el uso de múltiples núcleos reduce el tiempo de cálculo sin cambiar los resultados.

## 3. Instrucciones de la actividad

El requisito 7.1.2 de `PENDIENTES.md` pide lo siguiente:

> El mismo cálculo usando hilos, dividiendo el trabajo entre núcleos, mostrando el tiempo de cada núcleo/hilo y comparando contra la versión secuencial.

La estrategia seguida fue reutilizar la generación de datos del programa 7, dividir el arreglo por rangos contiguos (un hilo por núcleo, máximo 16), medir cada fase con `clock_gettime`, unir los hilos con `pthread_join` y comparar los resultados con los del programa secuencial calculado en la misma corrida. Se documenta que la division es **por rangos de datos**, no por estadístico: cada fase se ejecuta con todos los hilos sobre su propio rango y después se reduce.

## 4. Requisitos y entorno

- Sistema operativo: Linux.
- Compilador: `gcc` con las opciones `-O2 -Wall -Wextra -pthread`. La compilación termina sin errores ni advertencias.
- Biblioteca de hilos: POSIX pthreads (`pthread.h`), enlazada con `-pthread`.
- Cabeceras usadas: `stdio.h`, `stdlib.h`, `stdint.h`, `string.h`, `time.h`, `pthread.h` y `unistd.h`.
- Reloj: `clock_gettime(CLOCK_MONOTONIC)`, que no se ve afectado por cambios de hora del sistema.
- Núcleos: el programa consulta `sysconf(_SC_NPROCESSORS_ONLN)` y usa todos los disponibles, limitados por `MAX_HILOS = 16`. En el equipo de prueba hay 16 núcleos, por lo que se lanzaron 16 hilos por fase.
- Memoria: 130 000 000 edades de un byte = **123.98 MiB**, mas los histogramas de `101 * 16` contadores por hilo.
- Los cuatro cálculos se hacen dos veces sobre el mismo arreglo: primero secuencial y después paralelo, dentro de una misma ejecución.
- El programa acepta hasta dos argumentos opcionales: `cantidad` e `hilos`; sin ellos usa 130 000 000 y todos los núcleos.

Compilación:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-8.c -o programs/program-8
```

## 5. Implementación realizada

El código vive en `programs/program-8.c` (454 líneas). A continuacion se explica **todo el código en el mismo orden en que aparece en el archivo**: cabeceras, constantes, tipos propios, las 20 funciones propias (una por una) y los detalles del reparto, las fases, las reducciones y las mediciones.

### 5.1 Cabeceras e includes (líneas 1-7)

```c
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
```

- **`<stdio.h>`** — `printf` y `fprintf`. Toda la salida de resultados, tablas y mensajes de error.
- **`<stdlib.h>`** — `malloc`, `free`, `rand`, `srand` y `strtoull`. Reserva del arreglo, generación de datos y conversion de argumentos.
- **`<stdint.h>`** — `uint8_t` para cada edad, `uint64_t` para la suma secuencial y `SIZE_MAX` para validar tamaños.
- **`<string.h>`** — `memset`, usado para limpiar histogramas y acumuladores antes de contar.
- **`<time.h>`** — `time`, `clock_gettime`, `struct timespec` y `CLOCK_MONOTONIC`. Semilla y medición de tiempos.
- **`<pthread.h>`** — `pthread_t`, `pthread_create` y `pthread_join`. Creación y espera de los hilos.
- **`<unistd.h>`** — `sysconf` con `_SC_NPROCESSORS_ONLN` para conocer los núcleos disponibles.

### 5.2 Constantes y colores (líneas 9-17)

```c
#define N_DEFECTO 130000000ULL
#define EDAD_MIN 1
#define EDAD_MAX 100
#define NUM_EDADES 101
#define MAX_HILOS 16

#define RESET  "\033[0m"
#define VERDE  "\033[32m"
#define AMARILLO "\033[33m"
```

- `N_DEFECTO` — cantidad pedida por el enunciado: 130 000 000.
- `EDAD_MIN` y `EDAD_MAX` — rango de edades: 1 a 100.
- `NUM_EDADES` — 101 posiciones para indexar directamente por edad; el indice 0 queda sin uso.
- `MAX_HILOS` — techo de 16 hilos por fase, tanto por el número de núcleos del equipo como por el límite del enunciado.
- `RESET`, `VERDE` y `AMARILLO` — secuencias ANSI para resaltar `mas rapido` / `coinciden` y `mas lento` / `difieren`.

### 5.3 Tipos propios (líneas 19-49)

```c
typedef enum {
    FASE_PROMEDIO = 0,
    FASE_MODA,
    FASE_VARIANZA,
    FASE_MEDIANA,
    NUM_FASES
} Fase;

typedef struct {
    size_t frecuencia[NUM_EDADES];
} Histograma;

typedef struct {
    int id;
    uint8_t *datos;
    size_t inicio;
    size_t fin;
    Fase fase;
    long double suma;
    long double suma_cuad;
    Histograma histo;
    double tiempo;
} Tarea;

typedef struct {
    long double promedio;
    long double varianza;
    long double mediana;
    size_t moda;
    size_t frecuencia_moda;
} Resultados;
```

- `Fase` — enumeracion de las cuatro fases paralelas (`FASE_PROMEDIO`, `FASE_MODA`, `FASE_VARIANZA`, `FASE_MEDIANA`) mas `NUM_FASES`, que dimensiona la tabla de tiempos.
- `Histograma` — 101 contadores de `size_t`. Cada hilo tiene el suyo, por lo que no hay escrituras compartidas durante el conteo.
- `Tarea` — paquete de trabajo de un hilo: identificador, puntero al arreglo, rango `[inicio, fin)`, fase, suma, suma de cuadrados, histograma propio y tiempo medido.
- `Resultados` — promedio, varianza, mediana, moda y frecuencia de la moda; se usa una instancia para la versión secuencial y otra para la paralela.

### 5.4 Utilidades y generación

#### `ahora()`

```c
static double ahora(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}
```

- **Línea de inicio:** 52
- **Propósito:** obtener el instante actual del reloj monotónico en segundos como número de punto flotante.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `double` — segundos desde un origen arbitrario y estable; devuelve `0.0` si `clock_gettime` falla.
- **Papel concreto en el programa:** es la base de todas las mediciones: generación, bloque secuencial, bloque paralelo y el tiempo interno de cada hilo en `trabajar` y `trabajar_varianza`.

#### `uso()`

```c
static void uso(const char *prog) {
    fprintf(stderr,
            "Uso: %s [cantidad] [hilos]\n"
            "  cantidad por defecto: %llu edades\n"
            "  hilos por defecto: los nucleos disponibles (maximo %d)\n",
            prog, (unsigned long long)N_DEFECTO, MAX_HILOS);
}
```

- **Línea de inicio:** 60
- **Propósito:** imprimir en `stderr` la ayuda de invocacion del programa.
- **Parámetros:** `const char *prog` — nombre del ejecutable, que se inserta en el mensaje.
- **Valor de retorno:** `void` — no devuelve valor.
- **Papel concreto en el programa:** se llama desde `main` cuando hay mas de tres argumentos o cuando la cantidad o el número de hilos no son validos.

#### `leer_numero()`

```c
static int leer_numero(const char *texto, size_t *valor) {
    char *fin = NULL;
    unsigned long long numero;

    numero = strtoull(texto, &fin, 10);
    if (fin == texto || *fin != '\0' || numero == 0 || texto[0] == '-' ||
        numero > (unsigned long long)SIZE_MAX)
        return 0;
    *valor = (size_t)numero;
    return 1;
}
```

- **Línea de inicio:** 69
- **Propósito:** convertir una cadena decimal en un `size_t` positivo con validación estricta.
- **Parámetros:** `const char *texto` — cadena a convertir; `size_t *valor` — destino del valor ya convertido.
- **Valor de retorno:** `int` — `1` si la cadena es valida y `0` si esta vacia, tiene caracteres sobrantes, es cero, negativa o excede `SIZE_MAX`.
- **Papel concreto en el programa:** valida los dos argumentos opcionales de `main` (`cantidad` y `hilos`) antes de usarlos.

#### `generar_edades()`

```c
static void generar_edades(uint8_t *datos, size_t n) {
    size_t i;

    for (i = 0; i < n; i++)
        datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
}
```

- **Línea de inicio:** 82
- **Propósito:** llenar el arreglo con edades aleatorias uniformes entre 1 y 100.
- **Parámetros:** `uint8_t *datos` — arreglo destino; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `void` — el resultado queda escrito en `datos`.
- **Papel concreto en el programa:** ejecuta la etapa de generación cronometrada en `main` (líneas 380-383), antes de que empiecen las comparaciones.

### 5.5 Estadísticos secuenciales (referencia)

#### `promedio_secuencial()`

```c
static long double promedio_secuencial(const uint8_t *datos, size_t n) {
    uint64_t suma = 0;
    size_t i;

    for (i = 0; i < n; i++)
        suma += datos[i];
    return (long double)suma / (long double)n;
}
```

- **Línea de inicio:** 91
- **Propósito:** calcular la media aritmetica de las edades en una sola pasada.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `long double` — promedio de los `n` valores.
- **Papel concreto en el programa:** produce la referencia secuencial del promedio en `main` (línea 387); acumula en `uint64_t` y divide ya en `long double`.

#### `moda_secuencial()`

```c
static void moda_secuencial(const uint8_t *datos, size_t n,
                            size_t *moda, size_t *frecuencia) {
    size_t histo[NUM_EDADES];
    size_t i;

    memset(histo, 0, sizeof(histo));
    for (i = 0; i < n; i++)
        histo[datos[i]]++;
    *moda = EDAD_MIN;
    *frecuencia = 0;
    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        if (histo[i] > *frecuencia) {
            *frecuencia = histo[i];
            *moda = i;
        }
    }
}
```

- **Línea de inicio:** 100
- **Propósito:** encontrar la edad mas frecuente mediante un histograma de 101 contadores.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad; `size_t *moda` y `size_t *frecuencia` — salidas.
- **Valor de retorno:** `void` — devuelve la moda y su frecuencia a traves de los punteros.
- **Papel concreto en el programa:** referencia secuencial de la moda (línea 388); no ordena los datos y recorre las edades de 1 a 100 en orden creciente.

#### `varianza_secuencial()`

```c
static long double varianza_secuencial(const uint8_t *datos, size_t n,
                                       long double promedio) {
    long double suma = 0.0L;
    size_t i;

    for (i = 0; i < n; i++) {
        long double d = (long double)datos[i] - promedio;
        suma += d * d;
    }
    return suma / (long double)n;
}
```

- **Línea de inicio:** 118
- **Propósito:** calcular la varianza poblacional como promedio de las diferencias al cuadrado respecto de la media.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad; `long double promedio` — media ya calculada.
- **Valor de retorno:** `long double` — varianza de los datos.
- **Papel concreto en el programa:** referencia secuencial de la varianza (línea 389); recibe el promedio secuencial para no recalcularlo.

#### `mediana_secuencial()`

```c
static long double mediana_secuencial(const uint8_t *datos, size_t n) {
    size_t histo[NUM_EDADES];
    size_t objetivo1 = (n + 1) / 2;
    size_t objetivo2 = (n + 2) / 2;
    size_t acumulado = 0;
    size_t i;
    long double v1 = -1.0L;
    long double v2 = -1.0L;

    memset(histo, 0, sizeof(histo));
    for (i = 0; i < n; i++)
        histo[datos[i]]++;
    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        acumulado += histo[i];
        if (v1 < 0.0L && acumulado >= objetivo1)
            v1 = (long double)i;
        if (acumulado >= objetivo2) {
            v2 = (long double)i;
            break;
        }
    }
    return (v1 + v2) / 2.0L;
}
```

- **Línea de inicio:** 130
- **Propósito:** obtener la mediana acumulando el histograma hasta las posiciones centrales.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** referencia secuencial de la mediana (línea 390); usa los objetivos `(n+1)/2` y `(n+2)/2` sin ordenar el arreglo.

Las cuatro funciones secuenciales son las mismas ideas del programa 7: un recorrido para la suma, histogramas para moda y mediana y una pasada de diferencias al cuadrado para la varianza. Se ejecutan antes de la fase paralela y sirven para verificar que los hilos no alteran el resultado.

### 5.6 Cuerpos de los hilos

#### `trabajar()`

```c
static void *trabajar(void *arg) {
    Tarea *t = (Tarea *)arg;
    size_t i;
    double inicio = ahora();

    t->suma = 0.0L;
    t->suma_cuad = 0.0L;
    memset(&t->histo, 0, sizeof(t->histo));

    for (i = t->inicio; i < t->fin; i++) {
        uint8_t edad = t->datos[i];
        switch (t->fase) {
            case FASE_PROMEDIO:
                t->suma += (long double)edad;
                break;
            case FASE_MODA:
            case FASE_MEDIANA:
                t->histo.frecuencia[edad]++;
                break;
            case FASE_VARIANZA:
                break;
            default:
                break;
        }
    }
    t->tiempo = ahora() - inicio;
    return NULL;
}
```

- **Línea de inicio:** 157
- **Propósito:** cuerpo generico de los hilos de las fases de promedio, moda y mediana.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; contiene el rango, la fase y los acumuladores del hilo.
- **Valor de retorno:** `void *` — siempre `NULL`; los resultados se dejan en la estructura `Tarea`.
- **Papel concreto en el programa:** pone a cero su suma y su histograma, recorre solo `[inicio, fin)` y segun la fase acumula la suma o incrementa el contador de la edad; cronometra su propia trabajo.

#### `trabajar_varianza()`

```c
static void *trabajar_varianza(void *arg) {
    Tarea *t = (Tarea *)arg;
    size_t i;
    double inicio = ahora();

    t->suma_cuad = 0.0L;
    /* El promedio global se guarda temporalmente en t->suma */
    for (i = t->inicio; i < t->fin; i++) {
        long double d = (long double)t->datos[i] - t->suma;
        t->suma_cuad += d * d;
    }
    t->tiempo = ahora() - inicio;
    return NULL;
}
```

- **Línea de inicio:** 187
- **Propósito:** cuerpo especifico de los hilos de la fase de varianza.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; `t->suma` contiene el promedio global calculado en la fase anterior.
- **Valor de retorno:** `void *` — siempre `NULL`; deja la suma de cuadrados en `t->suma_cuad`.
- **Papel concreto en el programa:** resuelve la dependencia de la varianza respecto del promedio global sin necesidad de sincronización durante la fase; también mide su propio tiempo.

La diferencia entre ambos cuerpos es importante: `trabajar` decide que acumular segun `t->fase`, mientras que `trabajar_varianza` ya sabe que debe acumular cuadrados y toma el promedio de `t->suma`. En los dos casos la medición empieza antes del bucle y termina justo después, de modo que `t->tiempo` mide solo el trabajo útil del hilo, no la creación ni la espera.

### 5.7 Lanzamiento de fases y reducciones

#### `ejecutar_fase()`

```c
static void ejecutar_fase(Tarea *tareas, int nhilos, Fase fase,
                          double tiempos[NUM_FASES][MAX_HILOS]) {
    pthread_t hilos[MAX_HILOS];
    int i;

    for (i = 0; i < nhilos; i++) {
        tareas[i].fase = fase;
        if (fase == FASE_VARIANZA)
            pthread_create(&hilos[i], NULL, trabajar_varianza, &tareas[i]);
        else
            pthread_create(&hilos[i], NULL, trabajar, &tareas[i]);
    }
    for (i = 0; i < nhilos; i++) {
        pthread_join(hilos[i], NULL);
        tiempos[fase][i] = tareas[i].tiempo;
    }
}
```

- **Línea de inicio:** 203
- **Propósito:** lanzar `nhilos` hilos para una fase, esperar a todos y guardar el tiempo de cada uno.
- **Parámetros:** `Tarea *tareas` — vector de tareas; `int nhilos` — número de hilos; `Fase fase` — fase a ejecutar; `double tiempos[NUM_FASES][MAX_HILOS]` — tabla de tiempos.
- **Valor de retorno:** `void` — no devuelve valor; actualiza `tiempos[fase][i]`.
- **Papel concreto en el programa:** centraliza `pthread_create` y `pthread_join`; elige `trabajar` o `trabajar_varianza` segun la fase y garantiza que las reducciones empiecen solo después de que todos los hilos terminaron.

#### `reducir_histograma()`

```c
static void reducir_histograma(const Tarea *tareas, int nhilos, Histograma *total) {
    int h, i;

    memset(total, 0, sizeof(*total));
    for (h = 0; h < nhilos; h++) {
        for (i = EDAD_MIN; i <= EDAD_MAX; i++)
            total->frecuencia[i] += tareas[h].histo.frecuencia[i];
    }
}
```

- **Línea de inicio:** 222
- **Propósito:** sumar los histogramas parciales de todos los hilos en un histograma global de 101 contadores.
- **Parámetros:** `const Tarea *tareas` — vector de tareas con sus histogramas; `int nhilos` — número de hilos; `Histograma *total` — histograma reducido de salida.
- **Valor de retorno:** `void` — el resultado queda en `total`.
- **Papel concreto en el programa:** se usa dos veces en `main`: antes de `reducir_moda` (línea 419) y antes de `reducir_mediana` (línea 429).

#### `reducir_suma()`

```c
static long double reducir_suma(const Tarea *tareas, int nhilos, size_t n) {
    long double total = 0.0L;
    int i;

    for (i = 0; i < nhilos; i++)
        total += tareas[i].suma;
    return total / (long double)n;
}
```

- **Línea de inicio:** 232
- **Propósito:** sumar las contribuciones parciales y dividir entre `n` para obtener el promedio global.
- **Parámetros:** `const Tarea *tareas` — sumas parciales; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio paralelo.
- **Papel concreto en el programa:** cierra la fase de promedio en `main` (línea 416) y entrega el valor que después se copiara a los hilos de la varianza.

#### `reducir_varianza()`

```c
static long double reducir_varianza(const Tarea *tareas, int nhilos, size_t n) {
    long double total = 0.0L;
    int i;

    for (i = 0; i < nhilos; i++)
        total += tareas[i].suma_cuad;
    return total / (long double)n;
}
```

- **Línea de inicio:** 241
- **Propósito:** sumar las sumas de cuadrados parciales y dividir entre `n`.
- **Parámetros:** `const Tarea *tareas` — valores `suma_cuad` de cada hilo; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — varianza paralela.
- **Papel concreto en el programa:** produce la varianza del bloque paralelo en la línea 426 de `main`.

#### `reducir_moda()`

```c
static size_t reducir_moda(const Histograma *histo) {
    size_t mejor = EDAD_MIN;
    size_t frecuencia = 0;
    size_t i;

    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        if (histo->frecuencia[i] > frecuencia) {
            frecuencia = histo->frecuencia[i];
            mejor = i;
        }
    }
    return mejor;
}
```

- **Línea de inicio:** 250
- **Propósito:** buscar la edad con la frecuencia maxima dentro del histograma ya reducido.
- **Parámetros:** `const Histograma *histo` — histograma global.
- **Valor de retorno:** `size_t` — edad que actua como moda.
- **Papel concreto en el programa:** determina la moda paralela en la línea 420; la comparación estricta hace que un empate se resuelva por la edad menor.

#### `reducir_mediana()`

```c
static long double reducir_mediana(const Histograma *histo, size_t n) {
    size_t objetivo1 = (n + 1) / 2;
    size_t objetivo2 = (n + 2) / 2;
    size_t acumulado = 0;
    size_t i;
    long double v1 = -1.0L;
    long double v2 = -1.0L;

    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        acumulado += histo->frecuencia[i];
        if (v1 < 0.0L && acumulado >= objetivo1)
            v1 = (long double)i;
        if (acumulado >= objetivo2) {
            v2 = (long double)i;
            break;
        }
    }
    return (v1 + v2) / 2.0L;
}
```

- **Línea de inicio:** 264
- **Propósito:** localizar los dos valores centrales recorriendo el histograma acumulado.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** determina la mediana paralela en la línea 430 sin ordenar los 130 millones de edades.

#### `frecuencia_de_moda()`

```c
static size_t frecuencia_de_moda(const Histograma *histo, size_t moda) {
    return histo->frecuencia[moda];
}
```

- **Línea de inicio:** 285
- **Propósito:** consultar cuantas veces aparece la moda en el histograma reducido.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t moda` — edad ya elegida.
- **Valor de retorno:** `size_t` — frecuencia de esa edad.
- **Papel concreto en el programa:** completa el resultado paralelo de la moda en la línea 421 para poder compararlo con el secuencial.

Las siete funciones anteriores forman el corazon paralelo: `ejecutar_fase` sincroniza, las cinco funciones `reducir_*` combinan las contribuciones y `frecuencia_de_moda` extrae un dato del histograma ya reducido.

### 5.8 Presentación y comparación

#### `imprimir_tiempos()`

```c
static void imprimir_tiempos(const double tiempos[NUM_FASES][MAX_HILOS], int nhilos) {
    const char *nombres[NUM_FASES] = { "Promedio", "Moda", "Varianza", "Mediana" };
    int f, i;

    printf("\n%-8s", "Hilo");
    for (f = 0; f < NUM_FASES; f++)
        printf(" %10s", nombres[f]);
    printf("\n------------------------------------------------------------\n");

    for (i = 0; i < nhilos; i++) {
        printf("%-8d", i);
        for (f = 0; f < NUM_FASES; f++)
            printf(" %10.4f", tiempos[f][i]);
        printf("\n");
    }
}
```

- **Línea de inicio:** 290
- **Propósito:** mostrar la tabla de tiempos de cada hilo en cada una de las cuatro fases.
- **Parámetros:** `const double tiempos[NUM_FASES][MAX_HILOS]` — tabla llenada por `ejecutar_fase`; `int nhilos` — número de filas.
- **Valor de retorno:** `void` — no devuelve valor; imprime por salida estandar.
- **Papel concreto en el programa:** cumple la exigencia de mostrar el tiempo por hilo o núcleo; se invoca en la línea 441 de `main`.

#### `coinciden()`

```c
static int coinciden(const Resultados *a, const Resultados *b) {
    long double d1 = a->promedio - b->promedio;
    long double d2 = a->varianza - b->varianza;
    long double d3 = a->mediana - b->mediana;

    if (d1 < 0.0L) d1 = -d1;
    if (d2 < 0.0L) d2 = -d2;
    if (d3 < 0.0L) d3 = -d3;
    return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
           a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
}
```

- **Línea de inicio:** 308
- **Propósito:** comparar los resultados secuencial y paralelo con una tolerancia numerica.
- **Parámetros:** `const Resultados *a` — resultados secuenciales; `const Resultados *b` — resultados paralelos.
- **Valor de retorno:** `int` — `1` si coinciden y `0` si difieren.
- **Papel concreto en el programa:** decide la última línea de la salida (líneas 449-450); promedio, varianza y mediana se comparan con tolerancia `1e-6`, moda y frecuencia de forma exacta.

### 5.9 Función `main` — recorrido completo (líneas 320-454)

#### `main()`

```c
int main(int argc, char **argv) {
    size_t n = (size_t)N_DEFECTO;
    size_t nhilos_tmp;
    int nhilos;
    uint8_t *datos;
    Tarea tareas[MAX_HILOS];
    double tiempos[NUM_FASES][MAX_HILOS];
    double inicio, generacion, t_sec, t_par;
    long double tamanio;
    Resultados sec, par;
    Histograma histo;
    int i;

    nhilos = (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (nhilos < 1)
        nhilos = 1;
    if (nhilos > MAX_HILOS)
        nhilos = MAX_HILOS;

    if (argc > 3) {
        uso(argv[0]);
        return 1;
    }
    if (argc >= 2 && !leer_numero(argv[1], &n)) {
        fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
        uso(argv[0]);
        return 1;
    }
    if (argc == 3 && !leer_numero(argv[2], &nhilos_tmp)) {
        fprintf(stderr, "Numero de hilos invalido: %s\n", argv[2]);
        uso(argv[0]);
        return 1;
    }
    if (argc == 3) {
        if (nhilos_tmp < 1 || nhilos_tmp > MAX_HILOS) {
            fprintf(stderr, "Los hilos deben estar entre 1 y %d\n", MAX_HILOS);
            return 1;
        }
        nhilos = (int)nhilos_tmp;
    }

    if (n > SIZE_MAX / sizeof(*datos)) {
        fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
        return 1;
    }

    datos = (uint8_t *)malloc(n * sizeof(*datos));
    if (datos == NULL) {
        perror("malloc");
        return 1;
    }

    srand((unsigned)time(NULL));
    printf("=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===\n\n");
    printf("Cantidad de edades : %zu\n", n);
    printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
    printf("Hilos              : %d\n", nhilos);
    tamanio = (long double)(n * sizeof(*datos)) / (1024.0L * 1024.0L);
    printf("Memoria del arreglo: %.2Lf MiB\n\n", tamanio);

    inicio = ahora();
    generar_edades(datos, n);
    generacion = ahora() - inicio;
    printf("Generacion         : %.4f s\n", generacion);

    /* ------------------------ secuencial ------------------------ */
    inicio = ahora();
    sec.promedio = promedio_secuencial(datos, n);
    moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
    sec.varianza = varianza_secuencial(datos, n, sec.promedio);
    sec.mediana = mediana_secuencial(datos, n);
    t_sec = ahora() - inicio;

    printf("\n--- RESULTADOS SECUENCIALES ---\n");
    printf("Promedio           : %.6Lf\n", sec.promedio);
    printf("Moda               : %zu (frecuencia %zu)\n", sec.moda, sec.frecuencia_moda);
    printf("Varianza           : %.6Lf\n", sec.varianza);
    printf("Mediana            : %.6Lf\n", sec.mediana);
    printf("Tiempo secuencial  : %.4f s\n", t_sec);

    /* ------------------------- paralelo ------------------------- */
    for (i = 0; i < nhilos; i++) {
        size_t inicio_rango = (n / (size_t)nhilos) * (size_t)i +
                              (size_t)i * (n % (size_t)nhilos) / (size_t)nhilos;
        size_t fin_rango = (n / (size_t)nhilos) * (size_t)(i + 1) +
                           (size_t)(i + 1) * (n % (size_t)nhilos) / (size_t)nhilos;
        tareas[i].id = i;
        tareas[i].datos = datos;
        tareas[i].inicio = inicio_rango;
        tareas[i].fin = fin_rango;
        tareas[i].tiempo = 0.0;
    }

    inicio = ahora();

    ejecutar_fase(tareas, nhilos, FASE_PROMEDIO, tiempos);
    par.promedio = reducir_suma(tareas, nhilos, n);

    ejecutar_fase(tareas, nhilos, FASE_MODA, tiempos);
    reducir_histograma(tareas, nhilos, &histo);
    par.moda = reducir_moda(&histo);
    par.frecuencia_moda = frecuencia_de_moda(&histo, par.moda);

    for (i = 0; i < nhilos; i++)
        tareas[i].suma = par.promedio; /* el promedio global para la varianza */
    ejecutar_fase(tareas, nhilos, FASE_VARIANZA, tiempos);
    par.varianza = reducir_varianza(tareas, nhilos, n);

    ejecutar_fase(tareas, nhilos, FASE_MEDIANA, tiempos);
    reducir_histograma(tareas, nhilos, &histo);
    par.mediana = reducir_mediana(&histo, n);

    t_par = ahora() - inicio;

    printf("\n--- RESULTADOS PARALELOS ---\n");
    printf("Promedio           : %.6Lf\n", par.promedio);
    printf("Moda               : %zu (frecuencia %zu)\n", par.moda, par.frecuencia_moda);
    printf("Varianza           : %.6Lf\n", par.varianza);
    printf("Mediana            : %.6Lf\n", par.mediana);
    printf("Tiempo paralelo    : %.4f s\n", t_par);

    imprimir_tiempos(tiempos, nhilos);

    printf("\n--- COMPARACION ---\n");
    printf("Secuencial         : %.4f s\n", t_sec);
    printf("Paralelo           : %.4f s\n", t_par);
    if (t_par > 0.0)
        printf("Aceleracion        : %.2fx %s\n", t_sec / t_par,
               t_sec / t_par > 1.0 ? VERDE "(mas rapido)" RESET : AMARILLO "(mas lento)" RESET);
    printf("Resultados         : %s\n",
           coinciden(&sec, &par) ? VERDE "coinciden" RESET : AMARILLO "difieren" RESET);

    free(datos);
    return 0;
}
```

- **Línea de inicio:** 320
- **Propósito:** punto de entrada: configurar, validar, generar, calcular en las dos versiones, medir, comparar y liberar.
- **Parámetros:** `int argc` — número de argumentos; `char **argv` — vector de argumentos.
- **Valor de retorno:** `int` — `0` si termina correctamente y `1` ante argumentos, cantidad o memoria invalidos.
- **Papel concreto en el programa:** detecta los núcleos con `sysconf`, reparte los rangos continuos entre los hilos (líneas 401-411), ejecuta las cuatro fases con sus reducciones (415-430), imprime la comparación y libera el arreglo.

### 5.10 Reparto de rangos entre hilos

El reparto se calcula en las líneas 401-411. Para el hilo `i` (con `i` desde 0 hasta `nhilos - 1`):

```c
size_t inicio_rango = (n / (size_t)nhilos) * (size_t)i +
                      (size_t)i * (n % (size_t)nhilos) / (size_t)nhilos;
size_t fin_rango = (n / (size_t)nhilos) * (size_t)(i + 1) +
                   (size_t)(i + 1) * (n % (size_t)nhilos) / (size_t)nhilos;
```

Cada hilo procesa el intervalo semiabierto `[inicio_rango, fin_rango)`. El cociente `n / nhilos` reparte la parte uniforme y el residuo `n % nhilos` se distribuye de forma progresiva entre los primeros hilos mediante `i * residuo / nhilos`. Propiedades concretas:

- Los rangos son contiguos y no se solapan: `fin_rango` del hilo `i` es `inicio_rango` del hilo `i + 1`.
- La union de todos los rangos cubre exactamente `[0, n)`, por lo que cada edad se cuenta una sola vez.
- La formula es valida aunque `n` sea menor que `nhilos`: algunos hilos reciben un rango vacio y simplemente no hacen trabajo.
- Con `n = 130 000 000` y `nhilos = 16`, cada hilo procesa 8 125 000 edades porque el residuo es cero.

Cada `Tarea` recibe además el puntero al mismo arreglo `datos`, pero sus acumuladores y su histograma son propios: no se necesitan cerrojos ni variables atomicas dentro de los bucles.

### 5.11 Las cuatro fases

La enum `Fase` define el orden de trabajo: `FASE_PROMEDIO`, `FASE_MODA`, `FASE_VARIANZA` y `FASE_MEDIANA`. En `main`, cada fase se lanza con `ejecutar_fase`, que crea los `nhilos` hilos, los une con `pthread_join` y solo entonces permite continuar con la reducción. Es decir, hay **cuatro oleadas de hilos**, con 16 hilos por oleada en el equipo de prueba:

1. **Promedio:** cada hilo suma su rango en `t->suma`; `reducir_suma` divide el total entre `n`.
2. **Moda:** cada hilo llena su histograma; `reducir_histograma` lo fusiona y `reducir_moda` elige la edad mas frecuente.
3. **Varianza:** cada hilo calcula cuadrados usando el promedio global; `reducir_varianza` divide entre `n`.
4. **Mediana:** cada hilo vuelve a llenar su histograma; `reducir_histograma` lo fusiona y `reducir_mediana` localiza los valores centrales.

Las fases son secuenciales entre si porque la varianza depende del promedio; dentro de una fase, los hilos son independientes.

### 5.12 Reducción de histogramas

`reducir_histograma` (líneas 222-230) recorre los 16 histogramas parciales y suma los 101 contadores de cada edad en un único `Histograma`. Es una reducción `O(nhilos * 101)` sobre 101 contadores, insignificante frente a los 130 millones de lecturas. Este mecanismo permite que moda y mediana se calculen paralelamente sin ordenar: la moda es el máximo del histograma global y la mediana se obtiene acumulando frecuencias hasta las posiciones `(n+1)/2` y `(n+2)/2`.

### 5.13 Uso del promedio global para la varianza

La varianza necesita la media de **todo** el arreglo, no la de un rango. `main` calcula `par.promedio` con `reducir_suma` (línea 416) y, antes de lanzar la fase de varianza, copia ese valor en `tareas[i].suma` para todos los hilos (líneas 423-424). `trabajar_varianza` interpreta `t->suma` como el promedio global y guarda los cuadrados en `t->suma_cuad`; después `reducir_varianza` suma esos cuadrados y divide entre `n`. El truco evita pasar un segundo argumento y, sobre todo, evita que los hilos lean una variable compartida mientras otros la escriben.

### 5.14 Medición de tiempos

`ahora()` usa `clock_gettime(CLOCK_MONOTONIC)` y convierte `tv_sec` y `tv_nsec` a segundos. Se llama en tres niveles:

- **Por hilo:** `trabajar` y `trabajar_varianza` cronometran su propio rango y escriben `t->tiempo`.
- **Por fase:** `ejecutar_fase` copia esos valores a `tiempos[fase][i]`, una tabla de `NUM_FASES x MAX_HILOS`.
- **Por bloque:** `main` mide `generacion`, `t_sec` (los cuatro cálculos secuenciales) y `t_par` (las cuatro fases paralelas mas sus reducciones).

El tiempo paralelo mostrado incluye creación de hilos, `pthread_join` y reducciones; por eso suele ser mayor que el máximo de las columnas de la tabla. La tabla de `imprimir_tiempos` permite ver que ningun hilo se quedo sin trabajo y detectar desequilibrios.

### 5.15 Complejidad y memoria

| Etapa | Trabajo total | Trabajo por hilo | Memoria extra |
|-------|---------------|------------------|---------------|
| Generación | O(n) | secuencial | O(1) |
| Promedio secuencial | O(n) | no aplica | O(1) |
| Moda secuencial | O(n + 100) | no aplica | O(100) |
| Varianza secuencial | O(n) | no aplica | O(1) |
| Mediana secuencial | O(n + 100) | no aplica | O(100) |
| Cada fase paralela | O(n) | O(n/p) | O(100) por hilo |
| Reducción | O(p * 100) | secuencial | O(100) |

Con `p = 16`, el trabajo útil por hilo baja a 8 125 000 elementos por fase. El arreglo de 130 MB se comparte solo para lectura; los histogramas son la única memoria adicional apreciable (16 x 101 x 8 bytes por fase).

### 5.16 Sincronización y ausencia de condiciones de carrera

La sincronización se apoya en dos hechos: cada hilo escribe solo en su `Tarea` y `pthread_join` garantiza que todas las escrituras terminaron antes de la reducción. No se usa `mutex` porque no hay acumuladores compartidos. La lectura de `tareas[i].suma` como promedio global se hace antes de crear los hilos de varianza, y cada hilo lee solo su propia copia. Los hilos comparten las líneas de cache del arreglo (falso uso compartido), pero el efecto es pequeno frente al volumen de datos.

### 5.17 Validación de argumentos y errores

`main` rechaza mas de tres argumentos, números no positivos o con caracteres sobrantes, hilos fuera de `[1, 16]` y una cantidad cuyo producto por `sizeof(uint8_t)` desborde `size_t`. También comprueba el resultado de `malloc` y usa `perror` para informar del fallo. `ahora` devuelve `0.0` si `clock_gettime` falla, de modo que una medición no aborta el programa.

### 5.18 Determinismo de la comparación

La semilla de `rand` se fija una sola vez con `time(NULL)` y todos los cálculos, secuenciales y paralelos, leen el mismo arreglo generado. Por eso las diferencias entrecorridas cambian los valores, pero dentro de una corrida las dos versiones siempre trabajan sobre datos idénticos. `coinciden` usa una tolerancia de `1e-6` para promedio, varianza y mediana, y exige igualdad exacta en la moda y su frecuencia.

### 5.19 Criterio de coincidencia

`coinciden` calcula las diferencias absolutas de promedio, varianza y mediana y exige que las tres sean menores que `0.000001L`. Ademas compara `moda` y `frecuencia_moda` con `==`. Si se cumple todo, imprime `coinciden` en verde; si no, imprime `difieren` en amarillo.

### 5.20 Resumen del recorrido de ejecución

Secuencia completa: configurar -> validar -> reservar -> sembrar -> generar (cronometrado) -> cuatro estadísticos secuenciales (cronometrados) -> repartir rangos -> fase promedio con reducción -> fase moda con reducción -> copiar promedio -> fase varianza con reducción -> fase mediana con reducción -> tiempos totales -> tabla por hilo -> comparación -> liberar memoria.

### 5.21 Funciones del sistema utilizadas

La lista se obtuvo del código fuente eliminando comentarios y cadenas. Hay catorce funciones nativas; no se incluyen el operador `sizeof` ni los identificadores `NULL`, `SIZE_MAX` y `CLOCK_MONOTONIC`, que son constructos o macros del lenguaje y no llamadas.

#### `clock_gettime()`

- **Requerimiento:** `<time.h>` (interfaz POSIX; requiere `CLOCK_MONOTONIC`).
- **Propósito:** leer el instante actual de un reloj del sistema con resolución de nanosegundos.
- **Parámetros:** `clockid_t id` — identificador del reloj, aquí `CLOCK_MONOTONIC`; `struct timespec *tp` — destino con los campos `tv_sec` y `tv_nsec`.
- **Valor de retorno:** `int` — `0` si tiene exito y `-1` en caso de error.
- **Uso concreto:** línea 55, dentro de `ahora()`; se comprueba el retorno y se convierten segundos y nanosegundos a `double`.

#### `fprintf()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un flujo arbitrario, aquí la salida de error estandar.
- **Parámetros:** `FILE *flujo` (`stderr`), `const char *formato` y los argumentos que consume el formato.
- **Valor de retorno:** `int` — número de caracteres escritos, o negativo si falla; se ignora.
- **Uso concreto:** líneas 61-65 en `uso()` y líneas 344, 349, 355 y 362 de `main` para los mensajes de error.

#### `free()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** devolver al asignador la memoria reservada dinamicamente.
- **Parámetros:** `void *puntero` — bloque a liberar, aquí `datos`.
- **Valor de retorno:** `void`.
- **Uso concreto:** línea 452, al final de `main`, después de haber impreso todos los resultados.

#### `malloc()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** reservar un bloque contiguo de memoria de `n` bytes para el arreglo de edades.
- **Parámetros:** `size_t tamano` — número de bytes, aquí `n * sizeof(*datos)`.
- **Valor de retorno:** `void *` — puntero al bloque, convertible a `uint8_t *`, o `NULL` si falla.
- **Uso concreto:** línea 366 de `main`; el resultado se comprueba en la línea 367 antes de seguir.

#### `memset()`

- **Requerimiento:** `<string.h>`.
- **Propósito:** rellenar un bloque de memoria con un byte constante, usado aquí para poner contadores a cero.
- **Parámetros:** `void *destino` — histograma; `int valor` — `0`; `size_t longitud` — `sizeof` del histograma.
- **Valor de retorno:** `void *` — el mismo `destino`; se ignora.
- **Uso concreto:** líneas 105 y 139 (histogramas secuenciales), 164 (histograma de cada hilo) y 225 (histograma reducido).

#### `perror()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` un mensaje seguido de la descripción del error actual de `errno`.
- **Parámetros:** `const char *mensaje` — texto previo, aquí `"malloc"`.
- **Valor de retorno:** `void`.
- **Uso concreto:** línea 368: informa de que la reserva del arreglo fallo y después `main` devuelve `1`.

#### `printf()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en la salida estandar.
- **Parámetros:** `const char *formato` y los argumentos de cada especificador (`%d`, `%zu`, `%llu`, `%s`, `%f`, `%Lf`).
- **Valor de retorno:** `int` — número de caracteres escritos; se ignora.
- **Uso concreto:** líneas 294-304 de `imprimir_tiempos` y líneas 373-383, 393-398, 434-439 y 443-450 de `main`.

#### `pthread_create()`

- **Requerimiento:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** crear un nuevo hilo que empieza ejecutando una función.
- **Parámetros:** `pthread_t *hilo` — identificador de salida; `const pthread_attr_t *attr` — atributos, aquí `NULL`; `void *(*start)(void *)` — rutina; `void *arg` — argumento, aquí `&tareas[i]`.
- **Valor de retorno:** `int` — `0` si se crea, o un código de error.
- **Uso concreto:** líneas 211 y 213 de `ejecutar_fase`: segun la fase lanza `trabajar_varianza` o `trabajar`.

#### `pthread_join()`

- **Requerimiento:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** esperar a que un hilo termine antes de continuar.
- **Parámetros:** `pthread_t hilo` — hilo a esperar; `void **retval` — valor de retorno, aquí `NULL` porque no interesa.
- **Valor de retorno:** `int` — `0` si tiene exito, o un código de error.
- **Uso concreto:** línea 216 de `ejecutar_fase`; después de unir cada hilo se copia `tareas[i].tiempo` a la tabla.

#### `rand()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** devolver el siguiente número pseudoaleatorio de la secuencia.
- **Parámetros:** ninguno.
- **Valor de retorno:** `int` no negativo entre `0` y `RAND_MAX`.
- **Uso concreto:** línea 86: `rand() % (EDAD_MAX - EDAD_MIN + 1) + EDAD_MIN` genera edades de 1 a 100.

#### `srand()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** inicializar la semilla de la secuencia pseudoaleatoria.
- **Parámetros:** `unsigned int semilla` — aquí `(unsigned)time(NULL)`.
- **Valor de retorno:** `void`.
- **Uso concreto:** línea 372 de `main`, una sola vez y antes de `generar_edades`, para que secuencial y paralelo usen el mismo arreglo.

#### `strtoull()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** convertir una cadena a `unsigned long long` indicando donde termino la conversion.
- **Parámetros:** `const char *texto`, `char **fin` (`&fin`) e `int base` (`10`).
- **Valor de retorno:** `unsigned long long` — valor convertido; `fin` permite detectar caracteres sobrantes.
- **Uso concreto:** línea 73 de `leer_numero`, que valida consumo completo, positividad y que quepa en `size_t`.

#### `sysconf()`

- **Requerimiento:** `<unistd.h>`.
- **Propósito:** consultar valores de configuración del sistema en tiempo de ejecución.
- **Parámetros:** `int name` — propiedad solicitada, aquí `_SC_NPROCESSORS_ONLN`.
- **Valor de retorno:** `long` — valor de la propiedad, o `-1` si falla.
- **Uso concreto:** línea 333 de `main`: fija el número de hilos a los núcleos disponibles, con límite inferior 1 y superior `MAX_HILOS` (16).

#### `time()`

- **Requerimiento:** `<time.h>`.
- **Propósito:** devolver la hora actual del sistema en segundos desde el epoch.
- **Parámetros:** `time_t *tip` — destino opcional; aquí `NULL` porque solo interesa el retorno.
- **Valor de retorno:** `time_t` — segundos transcurridos, o `-1` en caso de error.
- **Uso concreto:** línea 372: `(unsigned)time(NULL)` entrega la semilla de `srand`; no se usa para medir duraciones.

Ademas aparecen `sizeof` y los tipos `size_t`, `uint8_t`, `uint64_t`, `struct timespec`, `pthread_t` y `Histograma`; son operadores, tipos o estructuras propias, detallados en las secciones 5.1 a 5.3.

### 5.22 Funciones auxiliares (propias) — resumen

- `ahora()` (líneas 52-58) — obtener el instante actual del reloj monotónico en segundos como número de punto flotante.
- `uso()` (líneas 60-66) — imprimir en `stderr` la ayuda de invocacion del programa.
- `leer_numero()` (líneas 69-79) — convertir una cadena decimal en un `size_t` positivo con validación estricta.
- `generar_edades()` (líneas 82-87) — llenar el arreglo con edades aleatorias uniformes entre 1 y 100.
- `promedio_secuencial()` (líneas 91-98) — calcular la media aritmetica de las edades en una sola pasada.
- `moda_secuencial()` (líneas 100-116) — encontrar la edad mas frecuente mediante un histograma de 101 contadores.
- `varianza_secuencial()` (líneas 118-128) — calcular la varianza poblacional como promedio de las diferencias al cuadrado respecto de la media.
- `mediana_secuencial()` (líneas 130-152) — obtener la mediana acumulando el histograma hasta las posiciones centrales.
- `trabajar()` (líneas 157-184) — cuerpo generico de los hilos de las fases de promedio, moda y mediana.
- `trabajar_varianza()` (líneas 187-200) — cuerpo especifico de los hilos de la fase de varianza.
- `ejecutar_fase()` (líneas 203-219) — lanzar `nhilos` hilos para una fase, esperar a todos y guardar el tiempo de cada uno.
- `reducir_histograma()` (líneas 222-230) — sumar los histogramas parciales de todos los hilos en un histograma global de 101 contadores.
- `reducir_suma()` (líneas 232-239) — sumar las contribuciones parciales y dividir entre `n` para obtener el promedio global.
- `reducir_varianza()` (líneas 241-248) — sumar las sumas de cuadrados parciales y dividir entre `n`.
- `reducir_moda()` (líneas 250-262) — buscar la edad con la frecuencia maxima dentro del histograma ya reducido.
- `reducir_mediana()` (líneas 264-282) — localizar los dos valores centrales recorriendo el histograma acumulado.
- `frecuencia_de_moda()` (líneas 285-287) — consultar cuantas veces aparece la moda en el histograma reducido.
- `imprimir_tiempos()` (líneas 290-305) — mostrar la tabla de tiempos de cada hilo en cada una de las cuatro fases.
- `coinciden()` (líneas 308-318) — comparar los resultados secuencial y paralelo con una tolerancia numerica.
- `main()` (líneas 320-454) — punto de entrada: configurar, validar, generar, calcular en las dos versiones, medir, comparar y liberar.

## 6. Diagramas de flujo

### 6.1 Flujo completo

```mermaid
flowchart TD
    A[Inicio] --> B[Detectar núcleos con sysconf]
    B --> C[Validar argumentos opcionales]
    C --> D[Reservar arreglo de uint8_t]
    D --> E[Sembrar rand con time]
    E --> F[Generar edades y cronometrar]
    F --> G[Calcular cuatro estadísticos secuenciales]
    G --> H[Repartir rangos entre hilos]
    H --> I[Fase promedio y reducción de suma]
    I --> J[Fase moda y reducción de histograma]
    J --> K[Copiar promedio global a cada tarea]
    K --> L[Fase varianza y reducción de cuadrados]
    L --> M[Fase mediana y reducción de histograma]
    M --> N[Calcular tiempos secuencial y paralelo]
    N --> O[Imprimir tabla por hilo]
    O --> P[Comparar resultados]
    P --> Q[Liberar arreglo y terminar]
```

### 6.2 Reparto de rangos entre hilos

```mermaid
flowchart TD
    A[Leer n y nhilos] --> B[Calcular cociente n entre nhilos]
    B --> C[Calcular residuo n modulo nhilos]
    C --> D[Tomar hilo i desde cero hasta nhilos menos uno]
    D --> E{inicio_rango y fin_rango ya calculados}
    E -->|No| F[Aplicar fórmulas de inicio y fin]
    F --> G[Guardar rango en tareas i]
    E -->|Si| G
    G --> H{Quedan hilos por asignar}
    H -->|Si| D
    H -->|No| I[Lanzar una fase con todos los hilos]
    I --> J[Esperar pthread_join de cada hilo]
    J --> K{Quedan fases}
    K -->|Si| I
    K -->|No| L[Reducir resultados finales]
```

### 6.3 Reducción de histogramas

```mermaid
flowchart TD
    A[Recibir vector de tareas] --> B[Limpiar histograma total de 101 contadores]
    B --> C[Tomar hilo h desde cero hasta nhilos menos uno]
    C --> D[Tomar edad i desde uno hasta cien]
    D --> E[total.frecuencia i mas tareas h.histo.frecuencia i]
    E --> F{Quedan edades}
    F -->|Si| D
    F -->|No| G{Quedan hilos}
    G -->|Si| C
    G -->|No| H{Histograma global listo}
    H -->|Moda| I[Buscar frecuencia máxima]
    H -->|Mediana| J[Acumular hasta posiciones centrales]
    I --> K[Leer frecuencia de la moda]
    J --> L[Promediar los dos valores centrales]
```

## 7. Ejecución

Compilación:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-8.c -o programs/program-8
```

Ejecución por defecto (130 000 000 de edades y los 16 núcleos):

```bash
./program-8
```

Salida real obtenida en el equipo, tomada de la corrida completa. Se conservan las 16 filas de la tabla y todas las cifras; únicamente se quitaron los códigos de color ANSI para que el texto sea legible:

```text
=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===

Cantidad de edades : 130000000
Rango de edades    : 1 a 100
Hilos              : 16
Memoria del arreglo: 123.98 MiB

Generacion         : 2.3106 s

--- RESULTADOS SECUENCIALES ---
Promedio           : 50.504025
Moda               : 84 (frecuencia 1302979)
Varianza           : 833.229633
Mediana            : 51.000000
Tiempo secuencial  : 1.4468 s

--- RESULTADOS PARALELOS ---
Promedio           : 50.504025
Moda               : 84 (frecuencia 1302979)
Varianza           : 833.229633
Mediana            : 51.000000
Tiempo paralelo    : 0.1402 s

Hilo       Promedio       Moda   Varianza    Mediana
------------------------------------------------------------
0            0.0626     0.0103     0.0322     0.0100
1            0.0607     0.0129     0.0327     0.0088
2            0.0603     0.0097     0.0312     0.0095
3            0.0652     0.0084     0.0320     0.0099
4            0.0699     0.0100     0.0342     0.0096
5            0.0641     0.0089     0.0329     0.0099
6            0.0656     0.0106     0.0239     0.0095
7            0.0603     0.0071     0.0321     0.0099
8            0.0623     0.0101     0.0321     0.0116
9            0.0608     0.0099     0.0324     0.0093
10           0.0630     0.0118     0.0294     0.0098
11           0.0670     0.0106     0.0318     0.0104
12           0.0632     0.0085     0.0332     0.0104
13           0.0628     0.0122     0.0361     0.0098
14           0.0601     0.0106     0.0406     0.0118
15           0.0669     0.0100     0.0399     0.0105

--- COMPARACION ---
Secuencial         : 1.4468 s
Paralelo           : 0.1402 s
Aceleracion        : 10.32x (mas rapido)
Resultados         : coinciden
```

Prueba rápida con muestra pequeña y cuatro hilos:

```bash
./program-8 100000 4
```

Otras pruebas útiles:

```bash
./program-8 1000 1
./program-8 1000000 8
./program-8 100000 20
```

La última invocacion debe ser rechazada porque `MAX_HILOS` es 16. Con muestras pequenas se puede comprobar que los cuatro estadísticos coinciden entre las versiones secuencial y paralela sin esperar los dos segundos de generación de la corrida completa. Como la semilla depende de `time(NULL)`, los valores exactos varían entre ejecuciones, pero la relación de tiempos y la coincidencia de resultados se mantienen.

## 8. Cumplimiento del enunciado

| Requisito | Cumplimiento |
|-----------|--------------|
| Generar 130 millones de edades | `N_DEFECTO = 130000000ULL` y `generar_edades()` (líneas 82-87). |
| Calcular promedio, moda, varianza y mediana | Cuatro funciones secuenciales y sus equivalentes paralelos con reducciones. |
| Usar hilos para el mismo cálculo | `pthread_create` en `ejecutar_fase`; 16 hilos por fase en el equipo de prueba. |
| Dividir el trabajo entre núcleos | Rangos contiguos calculados en las líneas 401-411; `sysconf(_SC_NPROCESSORS_ONLN)` fija el número de hilos. |
| Reducir histogramas parciales | `reducir_histograma()` para moda y mediana; `reducir_suma()` y `reducir_varianza()` para el resto. |
| Mostrar el tiempo de cada hilo o núcleo | `imprimir_tiempos()` imprime cuatro columnas por cada uno de los 16 hilos. |
| Mostrar tiempo total y comparación | `t_sec`, `t_par` y la aceleración `t_sec / t_par` se imprimen al final. |
| Verificar que los resultados coinciden | `coinciden()` compara las cinco magnitudes y el programa imprime `coinciden` o `difieren`. |
| Compilar con pthreads | `gcc -O2 -Wall -Wextra -pthread` sin errores ni advertencias. |

## 9. Conceptos clave para la defensa

### 9.1 Por qué dividir por rangos y no por estadístico

Dividir por estadístico habría lanzado cuatro hilos, cada uno con un cálculo distinto sobre los 130 millones de datos, y no habría aprovechado los 16 núcleos. Al dividir por rangos dentro de cada fase se usan los 16 núcleos en los cuatro cálculos; el coste es que las fases tienen que ejecutarse en orden por la dependencia de la varianza.

### 9.2 Por qué hace falta reducir histogramas

Cada hilo cuenta solo su rango, así que la moda y la mediana globales no pueden decidirse mirando un histograma individual. La suma de los 101 contadores de todos los hilos reconstruye el histograma completo sin ordenar ni copiar los datos.

### 9.3 Por qué la varianza usa el promedio global

La varianza mide diferencias respecto de la media de toda la muestra. Usar la media de un rango daría un resultado distinto; por eso se calcula primero el promedio paralelo global y se copia a cada tarea antes de lanzar la fase de varianza.

### 9.4 Por qué CLOCK_MONOTONIC

Es un reloj que solo avanza y no se ajusta por cambios de hora del sistema, adecuado para medir duraciones. `time(NULL)` se usa únicamente para la semilla aleatoria.

### 9.5 Qué significa una aceleración de 10.32x

El bloque paralelo completo tardó 0.1402 s frente a 1.4468 s del bloque secuencial. La relación es `1.4468 / 0.1402 = 10.32`. No se llega a 16x porque hay creación y espera de hilos, reducciones secuenciales, efecto de cache y límites de ancho de banda de memoria.

## 10. Conclusión

El programa calcula los cuatro estadísticos dos veces sobre el mismo arreglo de 130 millones de edades. La versión secuencial tardó 1.4468 s y la paralela 0.1402 s con 16 hilos, una aceleración de 10.32x, con resultados idénticos: promedio 50.504025, moda 84 con frecuencia 1302979, varianza 833.229633 y mediana 51.000000. La clave fue repartir rangos contiguos entre los núcleos en cada fase, mantener acumuladores y histogramas por hilo para evitar carreras, y reducir las contribuciones después de `pthread_join`. El requisito 7.1.2 queda cubierto con tiempo por hilo, tiempo total y comparación explícita.

## 11. Anexo A - Comandos usados

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-8.c -o programs/program-8
cd programs
./program-8
./program-8 100000 4
./program-8 1000 1
./program-8 1000000 8
./program-8 100000 20
```

La compilación se hizo desde la raiz del repositorio con la ruta completa al fuente; las ejecuciones posteriores se hicieron ya dentro de `programs`.

## 12. Bitácora de prompts

- Se solicitó continuar con el programa 8 después de cerrar el programa 7 y cubrir el requisito 7.1.2.
- Se decidió reutilizar la generación y los estadísticos del programa 7 como referencia secuencial dentro de la misma corrida.
- Se implementé el reparto por rangos contiguos con un hilo por núcleo, limitado a 16, en lugar de un hilo por estadístico.
- Se añadieron histogramas por hilo y reducción de los 101 contadores para moda y mediana.
- Se resolvió la dependencia de la varianza copiando el promedio global a cada tarea antes de lanzar su fase.
- Se midieron tiempos por hilo y fase con `clock_gettime(CLOCK_MONOTONIC)` y se imprimió la tabla de 16 hilos.
- Se compiló con `gcc -O2 -Wall -Wextra -pthread` sin errores ni advertencias.
- Se ejecutó la corrida completa de 130 000 000 de edades: secuencial 1.4468 s, paralelo 0.1402 s, aceleración 10.32x y resultados coincidentes.
- Se documenté cada una de las 20 funciones propias y las 14 funciones nativas, y se generaron los diagramas de flujo sin signos de interrogación en los nodos de decisión.
