# Reporte de Programa 8 - Estadísticos paralelos con pthreads

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 8 (promedio, moda, varianza y mediana con hilos)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 26 de noviembre de 2026
- Lenguaje: C (gcc 13.3.0, Linux, pthreads)
- Archivo: `programs/program-8.c` (569 líneas)
- Estado del reporte: actualizado al código actual y a la ejecución real del equipo.

## 2. Objetivo

Implementar el mismo cálculo del programa 7, pero en paralelo, usando hilos POSIX para dividir el trabajo entre las CPU lógicas disponibles. El programa debe:

1. Generar 130 000 000 de edades aleatorias entre 1 y 100 (las mismas para las dos versiones).
2. Calcular promedio, moda, varianza y mediana de forma secuencial como referencia.
3. Repartir el arreglo entre las CPU lógicas disponibles (hasta 16 hilos) y repetir los cuatro cálculos en paralelo.
4. Reducir los resultados parciales, en particular los histogramas de moda y mediana.
5. Medir el tiempo de cada hilo en cada fase y el tiempo total de cada versión.
6. Mostrar la tabla de tiempos por hilo y una comparación explícita contra la versión secuencial.

La meta concreta de la actividad es evidenciar como el uso de múltiples hilos reduce el tiempo de cálculo sin cambiar los resultados.

Conviene distinguir desde el principio dos conceptos que se confunden con frecuencia: las **CPU lógicas** (los hilos de hardware que el sistema ve y que son los que cuenta `sysconf(_SC_NPROCESSORS_ONLN)`) y los **núcleos físicos** (las unidades de ejecución reales). En el equipo de prueba hay **16 CPU lógicas sobre 8 núcleos físicos**, con SMT (Simultaneous Multithreading, también llamado hyper-threading) activo: cada núcleo expone dos hilos de hardware. Por eso el programa lanza 16 hilos por fase y, además, informa por separado de ambos valores.

## 3. Instrucciones de la actividad

El requisito 7.1.2 de `PENDIENTES.md` pide lo siguiente:

> El mismo cálculo usando hilos, dividiendo el trabajo entre núcleos, mostrando el tiempo de cada núcleo/hilo y comparando contra la versión secuencial.

La estrategia seguida fue reutilizar la generación de datos del programa 7, dividir el arreglo por rangos contiguos (un hilo por CPU lógica, máximo 16), medir cada fase con `clock_gettime`, unir los hilos con `pthread_join` y comparar los resultados con los del programa secuencial calculado en la misma corrida. Se documenta que la division es **por rangos de datos**, no por estadístico: cada fase se ejecuta con todos los hilos sobre su propio rango y después se reduce.

## 4. Requisitos y entorno

- Sistema operativo: Linux.
- Compilador: `gcc` con las opciones `-O2 -Wall -Wextra -pthread`. La compilación termina sin errores ni advertencias.
- Biblioteca de hilos: POSIX pthreads (`pthread.h`), enlazada con `-pthread`.
- Cabeceras usadas: `stdio.h`, `stdlib.h`, `stdint.h`, `string.h`, `time.h`, `pthread.h`, `unistd.h` y `dirent.h`.
- Reloj: `clock_gettime(CLOCK_MONOTONIC)`, que no se ve afectado por cambios de hora del sistema.
- Topología: el programa consulta `sysconf(_SC_NPROCESSORS_ONLN)`, que devuelve las **CPU lógicas** disponibles, y las usa como número de hilos, limitadas por `MAX_HILOS = 16`. En el equipo de prueba hay **16 CPU lógicas** y **8 núcleos físicos** (SMT x2): cada núcleo físico ejecuta dos hilos de hardware, con los hermanos SMT emparejados como 0-8, 1-9, 2-10, 3-11, 4-12, 5-13, 6-14 y 7-15. Por eso se lanzaron 16 hilos por fase (uno por CPU lógica) y el número de hilos **no cambia** respecto de la versión anterior de este reporte: lo que se añadió es el dato de núcleos físicos, leído del sysfs.
- Núcleos físicos: se obtienen con la función propia `nucleos_fisicos()`, que recorre `/sys/devices/system/cpu` y cuenta los valores distintos de `topology/core_id`. Si el sysfs no está disponible devuelve `0` y el programa omite esa línea sin fallar.
- Memoria: 130 000 000 edades de un byte = **123.98 MiB**, mas los histogramas de `101 * 16` contadores por hilo.
- Los cuatro cálculos se hacen dos veces sobre el mismo arreglo: primero secuencial y después paralelo, dentro de una misma ejecución.
- El programa acepta hasta dos argumentos opcionales: `cantidad` e `hilos`; sin ellos usa 130 000 000 y todas las CPU lógicas disponibles.

Compilación:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-8.c -o programs/program-8
```

## 5. Implementación realizada

El código vive en `programs/program-8.c` (569 líneas). A continuacion se explica **todo el código en el mismo orden en que aparece en el archivo**: cabeceras, constantes, tipos propios, las 21 funciones propias (una por una) y los detalles del reparto, las fases, las reducciones y las mediciones.

### 5.1 Cabeceras e includes (líneas 1-8)

```c
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <dirent.h>
```

- **`<stdio.h>`** — `printf`, `fprintf`, `snprintf`, `fopen`, `fclose` y `fscanf`. Toda la salida de resultados, tablas y mensajes de error, mas la lectura de `topology/core_id`.
- **`<stdlib.h>`** — `malloc`, `free`, `rand`, `srand`, `strtoull` y `strtol`. Reserva del arreglo, generación de datos y conversión de argumentos y del número de CPU extraído del sysfs.
- **`<stdint.h>`** — `uint8_t` para cada edad, `uint64_t` para la suma secuencial y `SIZE_MAX` para validar tamaños.
- **`<string.h>`** — `memset` y `strncmp`, usados para limpiar histogramas y acumuladores antes de contar y para filtrar las entradas del sysfs.
- **`<time.h>`** — `time`, `clock_gettime`, `struct timespec` y `CLOCK_MONOTONIC`. Semilla y medición de tiempos.
- **`<pthread.h>`** — `pthread_t`, `pthread_create` y `pthread_join`. Creación y espera de los hilos.
- **`<unistd.h>`** — `sysconf` con `_SC_NPROCESSORS_ONLN` para conocer las CPU lógicas disponibles.
- **`<dirent.h>`** — `DIR`, `struct dirent`, `opendir`, `readdir` y `closedir`, para recorrer `/sys/devices/system/cpu` y contar los núcleos físicos.

### 5.2 Constantes y colores (líneas 10-18)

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
- `MAX_HILOS` — techo de 16 hilos por fase, tanto por el número de CPU lógicas del equipo como por el límite del enunciado.
- `RESET`, `VERDE` y `AMARILLO` — secuencias ANSI para resaltar `mas rapido` / `coinciden` y `mas lento` / `difieren`.

### 5.3 Tipos propios (líneas 20-50)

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

#### `nucleos_fisicos()`

```c
static int nucleos_fisicos(void) {
    static const char *raiz = "/sys/devices/system/cpu"; /* raiz del sysfs */
    char ruta[256];                       /* ruta completa al archivo core_id */
    int ids[MAX_HILOS * 4];               /* nucleos fisicos ya vistos */
    int total = 0;                        /* CPUs examinate (diagnostico) */
    int unicos = 0;                       /* nucleos fisicos distintos */
    int j;
    DIR *dir;
    struct dirent *entrada;

    dir = opendir(raiz);
    if (dir == NULL)
        return 0;                          /* sin sysfs: no hay dato */

    while ((entrada = readdir(dir)) != NULL && total < (int)(sizeof(ids) / sizeof(ids[0]))) {
        char *fin;                         /* puntero al final del numero leido */
        long valor;                        /* valor de core_id */
        int cpu;                           /* indice de la CPU logica */

        /* Solo interesan las entradas "cpu" + digitos (cpu0, cpu1, ...). */
        if (strncmp(entrada->d_name, "cpu", 3) != 0)
            continue;
        cpu = (int)strtol(entrada->d_name + 3, &fin, 10);
        if (fin == entrada->d_name + 3 || *fin != '\0')
            continue;                      /* "cpufreq", "cpuidle", ... no valen */

        /* Lee el indice del nucleo fisico de esta CPU logica. */
        snprintf(ruta, sizeof(ruta), "%s/cpu%d/topology/core_id", raiz, cpu);
        FILE *f = fopen(ruta, "r");
        if (f == NULL)
            continue;                      /* esa CPU no expone topologia */
        if (fscanf(f, "%ld", &valor) != 1)
            valor = cpu; /* sin core_id: cada CPU se cuenta aparte */
        fclose(f);

        /* cuenta el valor solo si es un nucleo fisico nuevo. */
        for (j = 0; j < unicos; j++) {
            if (ids[j] == (int)valor)
                break;
        }
        if (j == unicos)
            ids[unicos++] = (int)valor;
        total++;
    }
    closedir(dir);
    return unicos;
}
```

- **Línea de inicio:** 109
- **Propósito:** contar los **núcleos físicos** del equipo, que no coinciden con el número de CPU lógicas cuando hay SMT (hyper-threading) activo.
- **Parámetros:** `void` — no recibe parámetros; la raíz del sysfs es una constante interna (`"/sys/devices/system/cpu"`).
- **Valor de retorno:** `int` — cantidad de núcleos físicos distintos detectados. Devuelve `0` si el sysfs no existe o no se puede abrir (por ejemplo, en un sistema operativo sin `/sys`), y en ese caso el programa no imprime la línea de núcleos físicos.
- **Papel concreto en el programa:** se invoca en `main` en la línea 485 y alimenta la línea `Nucleos fisicos : 8 (SMT x2)`. No cambia el número de hilos: los 16 hilos por fase siguen siendo uno por CPU lógica. El detalle importante para la defensa es que `sysconf(_SC_NPROCESSORS_ONLN)` devuelve **CPU lógicas**, no núcleos físicos, así que sin esta función el reporte afirmaría erróneamente que el equipo tiene 16 núcleos.

**Qué es el sysfs y por qué hace falta esta función:**

- **Qué es el sysfs.** *sysfs* es el sistema de archivos virtual que el kernel de Linux monta en `/sys`. Publica el estado del hardware en texto plano, sin llamadas al sistema: cada CPU aparece como el subdirectorio `/sys/devices/system/cpu/cpuN`, y dentro de `cpuN/topology/` vive el archivo `core_id`, cuyo contenido es el **índice del núcleo físico** al que pertenece esa CPU lógica. En este equipo `cpu0/topology/core_id` y `cpu8/topology/core_id` valen ambos `0`, porque las dos son las dos mitades de hardware del mismo núcleo 0.
- **Por qué `_SC_NPROCESSORS_ONLN` no sirve para esto.** La llamada `sysconf(_SC_NPROCESSORS_ONLN)` devuelve el número de **CPU lógicas**, es decir, los *hilos de hardware* que el planificador puede usar. No cuenta núcleos. Con SMT activo cada núcleo físico publica dos hilos, así que el equipo de prueba aparece como 16 CPU lógicas aunque solo tenga 8 núcleos reales. Afirmar "16 núcleos" sería inexacto, y la aceleración medida no se podría atribuir a 16 unidades de ejecución.
- **Cómo se cuenta el `core_id`.** La función recorre `/sys/devices/system/cpu` con `opendir`/`readdir`, filtra las entradas que son una CPU (nombre `cpu` seguido de dígitos, validado con `strtol`) y lee el `core_id` de cada una. Como las CPU lógicas de un mismo núcleo comparten `core_id`, **contar los valores distintos** de `core_id` da directamente el número de núcleos físicos: 8 valores distintos (0 a 7) entre 16 CPU lógicas. La deduplicación es una comparación lineal sobre un arreglo pequeño (`ids`), porque son pocas entradas y no compensa ordenar.
- **Qué se devuelve si no hay sysfs.** Si `opendir` falla —porque el sistema no monta `/sys`, como ocurriría en otro sistema operativo o en un contenedor muy recortado— la función devuelve `0` y el programa **omite la línea de núcleos físicos** en lugar de suponer un número. Es una degradación elegantemente tolerante, no un error: es mejor callar que inventar un dato.

**Cómo funciona, paso a paso:**

1. `opendir` abre `/sys/devices/system/cpu`; si devuelve `NULL` la función retorna `0` y el programa sigue normalmente (portabilidad: no es un error).
2. `readdir` recorre las entradas del directorio. El sysfs contiene muchas entradas que no son CPUs (`cpufreq`, `cpuidle`, `cpuset`, `cpuidle`...), así que `strncmp` filtra las que empiezan por `cpu`.
3. `strtol` extrae el número de la CPU y se descarta la entrada si el sufijo no es puramente numérico (`cpufreq` → se descarta).
4. `snprintf` arma la ruta `<raiz>/cpu<N>/topology/core_id` sin desbordar el buffer `ruta` de 256 bytes.
5. `fopen` + `fscanf` leen el `core_id` de esa CPU lógica. Si el archivo no existe o no se puede leer, la CPU se descarta; si `fscanf` no devuelve `1`, se usa el índice de la CPU como valor alternativo.
6. El `core_id` se busca en el arreglo `ids`; si no estaba, se agrega. Al final se devuelve el tamaño de ese conjunto, es decir, **el número de valores distintos de `core_id`**, que es el número de núcleos físicos.
7. `closedir` cierra el directorio y se devuelve el conteo.

El bloque de comentario que precede a la función (líneas 52-108) documenta en el propio código los cuatro puntos anteriores: qué es el sysfs, por qué `_SC_NPROCESSORS_ONLN` devuelve CPU lógicas y no núcleos, los seis pasos del recorrido y los valores de retorno (`> 0` núcleos detectados, `= 0` sysfs ausente). Los comentarios en línea de cada variable (`raiz`, `ruta`, `ids`, `total`, `unicos`, `fin`, `valor`, `cpu`) y de cada rama (`return 0`, `continue`) explican en el punto exacto qué representa cada dato.

En el equipo de prueba el resultado es `8`: las 16 CPU lógicas se reparen en pares que comparten `core_id` (hermanos SMT 0-8, 1-9, 2-10, 3-11, 4-12, 5-13, 6-14 y 7-15), de modo que el factor es `16 / 8 = 2` y el programa lo muestra como `SMT x2`.

#### `ahora()`

```c
static double ahora(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}
```

- **Línea de inicio:** 158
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
            "  hilos por defecto: las CPU logicas disponibles (maximo %d)\n",
            prog, (unsigned long long)N_DEFECTO, MAX_HILOS);
}
```

- **Línea de inicio:** 166
- **Propósito:** imprimir en `stderr` la ayuda de invocacion del programa.
- **Parámetros:** `const char *prog` — nombre del ejecutable, que se inserta en el mensaje.
- **Valor de retorno:** `void` — no devuelve valor.
- **Papel concreto en el programa:** se llama desde `main` cuando hay mas de tres argumentos o cuando la cantidad o el número de hilos no son validos. El texto de ayuda dice "las CPU logicas disponibles" y no "los nucleos", porque los hilos se asignan uno por CPU lógica.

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

- **Línea de inicio:** 175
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

- **Línea de inicio:** 188
- **Propósito:** llenar el arreglo con edades aleatorias uniformes entre 1 y 100.
- **Parámetros:** `uint8_t *datos` — arreglo destino; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `void` — el resultado queda escrito en `datos`.
- **Papel concreto en el programa:** ejecuta la etapa de generación cronometrada en `main` (líneas 495-497), antes de que empiecen las comparaciones.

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

- **Línea de inicio:** 197
- **Propósito:** calcular la media aritmetica de las edades en una sola pasada.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `long double` — promedio de los `n` valores.
- **Papel concreto en el programa:** produce la referencia secuencial del promedio en `main` (línea 502); acumula en `uint64_t` y divide ya en `long double`.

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

- **Línea de inicio:** 206
- **Propósito:** encontrar la edad mas frecuente mediante un histograma de 101 contadores.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad; `size_t *moda` y `size_t *frecuencia` — salidas.
- **Valor de retorno:** `void` — devuelve la moda y su frecuencia a traves de los punteros.
- **Papel concreto en el programa:** referencia secuencial de la moda (línea 503); no ordena los datos y recorre las edades de 1 a 100 en orden creciente.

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

- **Línea de inicio:** 224
- **Propósito:** calcular la varianza poblacional como promedio de las diferencias al cuadrado respecto de la media.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad; `long double promedio` — media ya calculada.
- **Valor de retorno:** `long double` — varianza de los datos.
- **Papel concreto en el programa:** referencia secuencial de la varianza (línea 504); recibe el promedio secuencial para no recalcularlo.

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

- **Línea de inicio:** 236
- **Propósito:** obtener la mediana acumulando el histograma hasta las posiciones centrales.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** referencia secuencial de la mediana (línea 505); usa los objetivos `(n+1)/2` y `(n+2)/2` sin ordenar el arreglo.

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

- **Línea de inicio:** 263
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

- **Línea de inicio:** 293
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

- **Línea de inicio:** 309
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

- **Línea de inicio:** 328
- **Propósito:** sumar los histogramas parciales de todos los hilos en un histograma global de 101 contadores.
- **Parámetros:** `const Tarea *tareas` — vector de tareas con sus histogramas; `int nhilos` — número de hilos; `Histograma *total` — histograma reducido de salida.
- **Valor de retorno:** `void` — el resultado queda en `total`.
- **Papel concreto en el programa:** se usa dos veces en `main`: antes de `reducir_moda` (línea 534) y antes de `reducir_mediana` (línea 544).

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

- **Línea de inicio:** 338
- **Propósito:** sumar las contribuciones parciales y dividir entre `n` para obtener el promedio global.
- **Parámetros:** `const Tarea *tareas` — sumas parciales; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio paralelo.
- **Papel concreto en el programa:** cierra la fase de promedio en `main` (línea 531) y entrega el valor que después se copiara a los hilos de la varianza.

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

- **Línea de inicio:** 347
- **Propósito:** sumar las sumas de cuadrados parciales y dividir entre `n`.
- **Parámetros:** `const Tarea *tareas` — valores `suma_cuad` de cada hilo; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — varianza paralela.
- **Papel concreto en el programa:** produce la varianza del bloque paralelo en la línea 541 de `main`.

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

- **Línea de inicio:** 356
- **Propósito:** buscar la edad con la frecuencia maxima dentro del histograma ya reducido.
- **Parámetros:** `const Histograma *histo` — histograma global.
- **Valor de retorno:** `size_t` — edad que actua como moda.
- **Papel concreto en el programa:** determina la moda paralela en la línea 535; la comparación estricta hace que un empate se resuelva por la edad menor.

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

- **Línea de inicio:** 370
- **Propósito:** localizar los dos valores centrales recorriendo el histograma acumulado.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** determina la mediana paralela en la línea 545 sin ordenar los 130 millones de edades.

#### `frecuencia_de_moda()`

```c
static size_t frecuencia_de_moda(const Histograma *histo, size_t moda) {
    return histo->frecuencia[moda];
}
```

- **Línea de inicio:** 391
- **Propósito:** consultar cuantas veces aparece la moda en el histograma reducido.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t moda` — edad ya elegida.
- **Valor de retorno:** `size_t` — frecuencia de esa edad.
- **Papel concreto en el programa:** completa el resultado paralelo de la moda en la línea 536 para poder compararlo con el secuencial.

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

- **Línea de inicio:** 396
- **Propósito:** mostrar la tabla de tiempos de cada hilo en cada una de las cuatro fases.
- **Parámetros:** `const double tiempos[NUM_FASES][MAX_HILOS]` — tabla llenada por `ejecutar_fase`; `int nhilos` — número de filas.
- **Valor de retorno:** `void` — no devuelve valor; imprime por salida estandar.
- **Papel concreto en el programa:** cumple la exigencia de mostrar el tiempo por hilo o núcleo; se invoca en la línea 556 de `main`. Cada fila es un hilo, es decir, una CPU lógica; los pares de hermanos SMT compiten por el mismo núcleo físico.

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

- **Línea de inicio:** 414
- **Propósito:** comparar los resultados secuencial y paralelo con una tolerancia numerica.
- **Parámetros:** `const Resultados *a` — resultados secuenciales; `const Resultados *b` — resultados paralelos.
- **Valor de retorno:** `int` — `1` si coinciden y `0` si difieren.
- **Papel concreto en el programa:** decide la última línea de la salida (líneas 564-565); promedio, varianza y mediana se comparan con tolerancia `1e-6`, moda y frecuencia de forma exacta.

### 5.9 Función `main` — recorrido completo (líneas 426-569)

#### `main()`

```c
int main(int argc, char **argv) {
    size_t n = (size_t)N_DEFECTO;
    size_t nhilos_tmp;
    int nhilos;
    int nucleos;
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
    printf("CPU logicas        : %d\n", (int)sysconf(_SC_NPROCESSORS_ONLN));
    nucleos = nucleos_fisicos();
    if (nucleos > 0) {
        printf("Nucleos fisicos    : %d", nucleos);
        if (nucleos < nhilos)
            printf(" (SMT x%d)", nhilos / nucleos);
        printf("\n");
    }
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

- **Línea de inicio:** 426
- **Propósito:** punto de entrada: configurar, validar, generar, calcular en las dos versiones, medir, comparar y liberar.
- **Parámetros:** `int argc` — número de argumentos; `char **argv` — vector de argumentos.
- **Valor de retorno:** `int` — `0` si termina correctamente y `1` ante argumentos, cantidad o memoria invalidos.
- **Papel concreto en el programa:** detecta las CPU lógicas con `sysconf` (línea 440) y los núcleos físicos con `nucleos_fisicos()` (línea 485), reparte los rangos continuos entre los hilos (líneas 516-526), ejecuta las cuatro fases con sus reducciones (530-545), imprime la comparación y libera el arreglo.

El bloque de identificación del equipo (líneas 480-493) imprime tres datos distintos que conviene no confundir:

```c
    printf("Hilos              : %d\n", nhilos);
    printf("CPU logicas        : %d\n", (int)sysconf(_SC_NPROCESSORS_ONLN));
    nucleos = nucleos_fisicos();
    if (nucleos > 0) {
        printf("Nucleos fisicos    : %d", nucleos);
        if (nucleos < nhilos)
            printf(" (SMT x%d)", nhilos / nucleos);
        printf("\n");
    }
```

`nhilos` es el número de hilos con el que se trabaja (16, uno por CPU lógica). `sysconf(_SC_NPROCESSORS_ONLN)` devuelve las CPU lógicas en línea (16). `nucleos_fisicos()` devuelve los núcleos físicos (8) y el factor `nhilos / nucleos` (2) se muestra como `SMT x2` únicamente cuando hay más CPU lógicas que núcleos. La línea de núcleos físicos **no se imprime** si la función devuelve `0`, es decir, si el sysfs no está disponible.

### 5.10 Reparto de rangos entre hilos

El reparto se calcula en las líneas 516-526. Para el hilo `i` (con `i` desde 0 hasta `nhilos - 1`):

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

El reparto es de **16 rangos**, uno por CPU lógica, aunque solo haya 8 núcleos físicos: los dos hilos que comparten un núcleo (por ejemplo 0 y 8, o 7 y 15) compiten por las mismas unidades de ejecución y por tanto no pueden duplicar el paralelismo real. Esa es precisamente la razón de distinguir ambos números en la salida.

### 5.11 Las cuatro fases

La enum `Fase` define el orden de trabajo: `FASE_PROMEDIO`, `FASE_MODA`, `FASE_VARIANZA` y `FASE_MEDIANA`. En `main`, cada fase se lanza con `ejecutar_fase`, que crea los `nhilos` hilos, los une con `pthread_join` y solo entonces permite continuar con la reducción. Es decir, hay **cuatro oleadas de hilos**, con 16 hilos por oleada en el equipo de prueba (16 CPU lógicas sobre 8 núcleos físicos con SMT x2):

1. **Promedio:** cada hilo suma su rango en `t->suma`; `reducir_suma` divide el total entre `n`.
2. **Moda:** cada hilo llena su histograma; `reducir_histograma` lo fusiona y `reducir_moda` elige la edad mas frecuente.
3. **Varianza:** cada hilo calcula cuadrados usando el promedio global; `reducir_varianza` divide entre `n`.
4. **Mediana:** cada hilo vuelve a llenar su histograma; `reducir_histograma` lo fusiona y `reducir_mediana` localiza los valores centrales.

Las fases son secuenciales entre si porque la varianza depende del promedio; dentro de una fase, los hilos son independientes.

### 5.12 Reducción de histogramas

`reducir_histograma` (líneas 328-336) recorre los 16 histogramas parciales y suma los 101 contadores de cada edad en un único `Histograma`. Es una reducción `O(nhilos * 101)` sobre 101 contadores, insignificante frente a los 130 millones de lecturas. Este mecanismo permite que moda y mediana se calculen paralelamente sin ordenar: la moda es el máximo del histograma global y la mediana se obtiene acumulando frecuencias hasta las posiciones `(n+1)/2` y `(n+2)/2`.

### 5.13 Uso del promedio global para la varianza

La varianza necesita la media de **todo** el arreglo, no la de un rango. `main` calcula `par.promedio` con `reducir_suma` (línea 531) y, antes de lanzar la fase de varianza, copia ese valor en `tareas[i].suma` para todos los hilos (líneas 538-539). `trabajar_varianza` interpreta `t->suma` como el promedio global y guarda los cuadrados en `t->suma_cuad`; después `reducir_varianza` suma esos cuadrados y divide entre `n`. El truco evita pasar un segundo argumento y, sobre todo, evita que los hilos lean una variable compartida mientras otros la escriben.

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

Conviene matizar este detalle: `p = 16` cuenta **CPU lógicas**, no núcleos físicos. Con 8 núcleos físicos y SMT x2 hay como máximo 8 hebras de ejecución real, así que cada pareja de hilos hermanos (0-8, 1-9, …, 7-15) se ejecuta en el mismo núcleo y el limite real de rendimiento es el ancho de banda de memoria y de las unidades de ejecución compartidas, no el número de hilos.

### 5.16 Sincronización y ausencia de condiciones de carrera

La sincronización se apoya en dos hechos: cada hilo escribe solo en su `Tarea` y `pthread_join` garantiza que todas las escrituras terminaron antes de la reducción. No se usa `mutex` porque no hay acumuladores compartidos. La lectura de `tareas[i].suma` como promedio global se hace antes de crear los hilos de varianza, y cada hilo lee solo su propia copia. Los hilos comparten las líneas de cache del arreglo (falso uso compartido), pero el efecto es pequeno frente al volumen de datos.

### 5.17 Validación de argumentos y errores

`main` rechaza mas de tres argumentos, números no positivos o con caracteres sobrantes, hilos fuera de `[1, 16]` y una cantidad cuyo producto por `sizeof(uint8_t)` desborde `size_t`. También comprueba el resultado de `malloc` y usa `perror` para informar del fallo. `ahora` devuelve `0.0` si `clock_gettime` falla, de modo que una medición no aborta el programa. De la misma forma, `nucleos_fisicos()` devuelve `0` si el sysfs no está disponible y `main` omite la línea de núcleos físicos en ese caso, sin abortar la ejecución.

### 5.18 Determinismo de la comparación

La semilla de `rand` se fija una sola vez con `time(NULL)` y todos los cálculos, secuenciales y paralelos, leen el mismo arreglo generado. Por eso las diferencias entrecorridas cambian los valores, pero dentro de una corrida las dos versiones siempre trabajan sobre datos idénticos. `coinciden` usa una tolerancia de `1e-6` para promedio, varianza y mediana, y exige igualdad exacta en la moda y su frecuencia.

### 5.19 Criterio de coincidencia

`coinciden` calcula las diferencias absolutas de promedio, varianza y mediana y exige que las tres sean menores que `0.000001L`. Ademas compara `moda` y `frecuencia_moda` con `==`. Si se cumple todo, imprime `coinciden` en verde; si no, imprime `difieren` en amarillo.

### 5.20 Resumen del recorrido de ejecución

Secuencia completa: configurar -> validar -> reservar -> sembrar -> detectar CPU lógicas y núcleos físicos -> generar (cronometrado) -> cuatro estadísticos secuenciales (cronometrados) -> repartir rangos -> fase promedio con reducción -> fase moda con reducción -> copiar promedio -> fase varianza con reducción -> fase mediana con reducción -> tiempos totales -> tabla por hilo -> comparación -> liberar memoria.

### 5.21 Funciones del sistema utilizadas

La lista se obtuvo del código fuente eliminando comentarios y cadenas. Hay **23 funciones nativas**; no se incluyen el operador `sizeof` ni los identificadores `NULL`, `SIZE_MAX` y `CLOCK_MONOTONIC`, que son constructos o macros del lenguaje y no llamadas. A partir de la detección de núcleos físicos se añadieron nueve: `closedir`, `fclose`, `fopen`, `fscanf`, `opendir`, `readdir`, `snprintf`, `strncmp` y `strtol`.

#### `clock_gettime()`

- **Requerimiento:** `<time.h>` (interfaz POSIX; requiere `CLOCK_MONOTONIC`).
- **Propósito:** leer el instante actual de un reloj del sistema con resolución de nanosegundos.
- **Parámetros:** `clockid_t id` — identificador del reloj, aquí `CLOCK_MONOTONIC`; `struct timespec *tp` — destino con los campos `tv_sec` y `tv_nsec`.
- **Valor de retorno:** `int` — `0` si tiene exito y `-1` en caso de error.
- **Uso concreto:** línea 161, dentro de `ahora()`; se comprueba el retorno y se convierten segundos y nanosegundos a `double`.

#### `closedir()`

- **Requerimiento:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** cerrar el directorio abierto con `opendir` y liberar su descriptor.
- **Parámetros:** `DIR *dirp` — directorio abierto.
- **Valor de retorno:** `int` — `0` si se cierra correctamente, `-1` si falla; se ignora.
- **Uso concreto:** línea 153, al final de `nucleos_fisicos()`, cuando ya se recorrió todo `/sys/devices/system/cpu`.

#### `fclose()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** cerrar un flujo de archivo abierto con `fopen`.
- **Parámetros:** `FILE *stream` — flujo a cerrar.
- **Valor de retorno:** `int` — `0` si se cierra correctamente, `EOF` si falla; se ignora.
- **Uso concreto:** línea 142 de `nucleos_fisicos()`, después de leer con `fscanf` el `core_id` de una CPU lógica.

#### `fopen()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** abrir un archivo en modo lectura y devolver un descriptor de flujo.
- **Parámetros:** `const char *pathname` — ruta a abrir, aquí `<raiz>/cpu<N>/topology/core_id`; `const char *mode` — modo, aquí `"r"`.
- **Valor de retorno:** `FILE *` — flujo de lectura, o `NULL` si no se pudo abrir.
- **Uso concreto:** línea 137 de `nucleos_fisicos()`: si `fopen` devuelve `NULL` (por ejemplo, si esa CPU no expone `topology`), el bucle hace `continue` y esa CPU se descarta.

#### `fprintf()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un flujo arbitrario, aquí la salida de error estandar.
- **Parámetros:** `FILE *flujo` (`stderr`), `const char *formato` y los argumentos que consume el formato.
- **Valor de retorno:** `int` — número de caracteres escritos, o negativo si falla; se ignora.
- **Uso concreto:** líneas 167-171 en `uso()` y líneas 451, 456, 462 y 469 de `main` para los mensajes de error.

#### `free()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** devolver al asignador la memoria reservada dinamicamente.
- **Parámetros:** `void *puntero` — bloque a liberar, aquí `datos`.
- **Valor de retorno:** `void`.
- **Uso concreto:** línea 567, al final de `main`, después de haber impreso todos los resultados.

#### `fscanf()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** leer datos de un flujo y convertirlos segun un formato, indicando cuantos elementos se leyeron.
- **Parámetros:** `FILE *stream` — flujo abierto con `fopen`; `const char *format` — aquí `"%ld"`; `long *valor` — destino del `core_id`.
- **Valor de retorno:** `int` — número de elementos convertidos (`1` si se leyo uno), o `EOF`/cero si falla.
- **Uso concreto:** línea 140 de `nucleos_fisicos()`: si `fscanf` no devuelve `1`, se usa el índice de la CPU como `core_id` alternativo para no perderla.

#### `malloc()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** reservar un bloque contiguo de memoria de `n` bytes para el arreglo de edades.
- **Parámetros:** `size_t tamano` — número de bytes, aquí `n * sizeof(*datos)`.
- **Valor de retorno:** `void *` — puntero al bloque, convertible a `uint8_t *`, o `NULL` si falla.
- **Uso concreto:** línea 473 de `main`; el resultado se comprueba en la línea 474 antes de seguir.

#### `memset()`

- **Requerimiento:** `<string.h>`.
- **Propósito:** rellenar un bloque de memoria con un byte constante, usado aquí para poner contadores a cero.
- **Parámetros:** `void *destino` — histograma; `int valor` — `0`; `size_t longitud` — `sizeof` del histograma.
- **Valor de retorno:** `void *` — el mismo `destino`; se ignora.
- **Uso concreto:** líneas 211 y 245 (histogramas secuenciales), 270 (histograma de cada hilo) y 331 (histograma reducido).

#### `opendir()`

- **Requerimiento:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** abrir un directorio y devolver un descriptor para recorrer sus entradas.
- **Parámetros:** `const char *name` — ruta del directorio, aquí `"/sys/devices/system/cpu"`.
- **Valor de retorno:** `DIR *` — descriptor del directorio, o `NULL` si no se pudo abrir.
- **Uso concreto:** línea 119 de `nucleos_fisicos()`: si el sysfs no está disponible (por ejemplo, en otro sistema operativo) devuelve `NULL` y la función retorna `0`, de modo que el programa omite la línea de núcleos físicos sin fallar.

#### `perror()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` un mensaje seguido de la descripción del error actual de `errno`.
- **Parámetros:** `const char *mensaje` — texto previo, aquí `"malloc"`.
- **Valor de retorno:** `void`.
- **Uso concreto:** línea 475: informa de que la reserva del arreglo fallo y después `main` devuelve `1`.

#### `printf()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en la salida estandar.
- **Parámetros:** `const char *formato` y los argumentos de cada especificador (`%d`, `%zu`, `%llu`, `%s`, `%f`, `%Lf`).
- **Valor de retorno:** `int` — número de caracteres escritos; se ignora.
- **Uso concreto:** líneas 400-409 de `imprimir_tiempos`; líneas 480-493, 498, 508-513, 549-554, 556 y 558-565 de `main`.

#### `pthread_create()`

- **Requerimiento:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** crear un nuevo hilo que empieza ejecutando una función.
- **Parámetros:** `pthread_t *hilo` — identificador de salida; `const pthread_attr_t *attr` — atributos, aquí `NULL`; `void *(*start)(void *)` — rutina; `void *arg` — argumento, aquí `&tareas[i]`.
- **Valor de retorno:** `int` — `0` si se crea, o un código de error.
- **Uso concreto:** líneas 317 y 319 de `ejecutar_fase`: segun la fase lanza `trabajar_varianza` o `trabajar`.

#### `pthread_join()`

- **Requerimiento:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** esperar a que un hilo termine antes de continuar.
- **Parámetros:** `pthread_t hilo` — hilo a esperar; `void **retval` — valor de retorno, aquí `NULL` porque no interesa.
- **Valor de retorno:** `int` — `0` si tiene exito, o un código de error.
- **Uso concreto:** línea 322 de `ejecutar_fase`; después de unir cada hilo se copia `tareas[i].tiempo` a la tabla.

#### `rand()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** devolver el siguiente número pseudoaleatorio de la secuencia.
- **Parámetros:** ninguno.
- **Valor de retorno:** `int` no negativo entre `0` y `RAND_MAX`.
- **Uso concreto:** línea 192: `rand() % (EDAD_MAX - EDAD_MIN + 1) + EDAD_MIN` genera edades de 1 a 100.

#### `readdir()`

- **Requerimiento:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** devolver la siguiente entrada de un directorio abierto con `opendir`.
- **Parámetros:** `DIR *dirp` — directorio abierto.
- **Valor de retorno:** `struct dirent *` — entrada leída (`d_name` con el nombre), o `NULL` al final del directorio.
- **Uso concreto:** línea 123 de `nucleos_fisicos()`: recorre `/sys/devices/system/cpu` y se queda solo con las entradas cuyo nombre empieza por `cpu` y termina en dígitos.

#### `srand()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** inicializar la semilla de la secuencia pseudoaleatoria.
- **Parámetros:** `unsigned int semilla` — aquí `(unsigned)time(NULL)`.
- **Valor de retorno:** `void`.
- **Uso concreto:** línea 479 de `main`, una sola vez y antes de `generar_edades`, para que secuencial y paralelo usen el mismo arreglo.

#### `snprintf()`

- **Requerimiento:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un buffer de tamaño limitado, sin desbordarlo.
- **Parámetros:** `char *str` — buffer destino (`ruta`, de 256 bytes); `size_t size` — tamaño del buffer; `const char *format` — aquí `"%s/cpu%d/topology/core_id"`; los argumentos `raiz` y `cpu`.
- **Valor de retorno:** `int` — número de caracteres que se habrian escrito, sin contar el terminador; se ignora.
- **Uso concreto:** linea 136 de `nucleos_fisicos()`: construye la ruta del archivo `core_id` de cada CPU lógica.

#### `strncmp()`

- **Requerimiento:** `<string.h>`.
- **Propósito:** comparar los primeros `n` caracteres de dos cadenas.
- **Parámetros:** `const char *s1` — `entrada->d_name`; `const char *s2` — `"cpu"`; `size_t n` — `3`.
- **Valor de retorno:** `int` — `0` si los tres primeros caracteres coinciden, distinto de `0` si no.
- **Uso concreto:** linea 129 de `nucleos_fisicos()`: descarta las entradas que no empiezan por `cpu` (`cpuidle`, `cpufreq`, `cpuset`...).

#### `strtol()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** convertir el inicio de una cadena decimal en `long` e indicar donde termino la conversion.
- **Parámetros:** `const char *nptr` — `entrada->d_name + 3`; `char **endptr` — `&fin`; `int base` — `10`.
- **Valor de retorno:** `long` — valor convertido (el índice de la CPU).
- **Uso concreto:** linea 131 de `nucleos_fisicos()`: extrae el número de CPU del nombre de la entrada; la línea 132 descarta las entradas cuyo sufijo no es puramente numérico (`cpufreq`).

#### `strtoull()`

- **Requerimiento:** `<stdlib.h>`.
- **Propósito:** convertir una cadena a `unsigned long long` indicando donde termino la conversion.
- **Parámetros:** `const char *texto`, `char **fin` (`&fin`) e `int base` (`10`).
- **Valor de retorno:** `unsigned long long` — valor convertido; `fin` permite detectar caracteres sobrantes.
- **Uso concreto:** línea 179 de `leer_numero`, que valida consumo completo, positividad y que quepa en `size_t`.

#### `sysconf()`

- **Requerimiento:** `<unistd.h>`.
- **Propósito:** consultar valores de configuración del sistema en tiempo de ejecución.
- **Parámetros:** `int name` — propiedad solicitada, aquí `_SC_NPROCESSORS_ONLN`.
- **Valor de retorno:** `long` — valor de la propiedad, o `-1` si falla.
- **Uso concreto:** líneas 440 y 484 de `main`: fija el número de hilos a las CPU lógicas disponibles (con límite inferior 1 y superior `MAX_HILOS` = 16) e imprime el total de CPU lógicas. Importante: devuelve **CPU lógicas**, no núcleos físicos; por eso el programa llama además a `nucleos_fisicos()`.

#### `time()`

- **Requerimiento:** `<time.h>`.
- **Propósito:** devolver la hora actual del sistema en segundos desde el epoch.
- **Parámetros:** `time_t *tip` — destino opcional; aquí `NULL` porque solo interesa el retorno.
- **Valor de retorno:** `time_t` — segundos transcurridos, o `-1` en caso de error.
- **Uso concreto:** línea 479: `(unsigned)time(NULL)` entrega la semilla de `srand`; no se usa para medir duraciones.

Ademas aparecen `sizeof` y los tipos `size_t`, `uint8_t`, `uint64_t`, `struct timespec`, `pthread_t`, `DIR`, `struct dirent` y `Histograma`; son operadores, tipos o estructuras propias, detallados en las secciones 5.1 a 5.3.

### 5.22 Funciones auxiliares (propias) — resumen

- `nucleos_fisicos()` (líneas 109-155) — contar los núcleos físicos del equipo leyendo `topology/core_id` de cada CPU lógica del sysfs.
- `ahora()` (líneas 158-164) — obtener el instante actual del reloj monotónico en segundos como número de punto flotante.
- `uso()` (líneas 166-172) — imprimir en `stderr` la ayuda de invocacion del programa.
- `leer_numero()` (líneas 175-185) — convertir una cadena decimal en un `size_t` positivo con validación estricta.
- `generar_edades()` (líneas 188-193) — llenar el arreglo con edades aleatorias uniformes entre 1 y 100.
- `promedio_secuencial()` (líneas 197-204) — calcular la media aritmetica de las edades en una sola pasada.
- `moda_secuencial()` (líneas 206-222) — encontrar la edad mas frecuente mediante un histograma de 101 contadores.
- `varianza_secuencial()` (líneas 224-234) — calcular la varianza poblacional como promedio de las diferencias al cuadrado respecto de la media.
- `mediana_secuencial()` (líneas 236-258) — obtener la mediana acumulando el histograma hasta las posiciones centrales.
- `trabajar()` (líneas 263-290) — cuerpo generico de los hilos de las fases de promedio, moda y mediana.
- `trabajar_varianza()` (líneas 293-306) — cuerpo especifico de los hilos de la fase de varianza.
- `ejecutar_fase()` (líneas 309-325) — lanzar `nhilos` hilos para una fase, esperar a todos y guardar el tiempo de cada uno.
- `reducir_histograma()` (líneas 328-336) — sumar los histogramas parciales de todos los hilos en un histograma global de 101 contadores.
- `reducir_suma()` (líneas 338-345) — sumar las contribuciones parciales y dividir entre `n` para obtener el promedio global.
- `reducir_varianza()` (líneas 347-354) — sumar las sumas de cuadrados parciales y dividir entre `n`.
- `reducir_moda()` (líneas 356-368) — buscar la edad con la frecuencia maxima dentro del histograma ya reducido.
- `reducir_mediana()` (líneas 370-388) — localizar los dos valores centrales recorriendo el histograma acumulado.
- `frecuencia_de_moda()` (líneas 391-393) — consultar cuantas veces aparece la moda en el histograma reducido.
- `imprimir_tiempos()` (líneas 396-411) — mostrar la tabla de tiempos de cada hilo en cada una de las cuatro fases.
- `coinciden()` (líneas 414-424) — comparar los resultados secuencial y paralelo con una tolerancia numerica.
- `main()` (líneas 426-569) — punto de entrada: configurar, validar, generar, calcular en las dos versiones, medir, comparar y liberar.

## 6. Diagramas de flujo

### 6.1 Flujo completo

```mermaid
flowchart TD
    A[Inicio] --> B[Detectar CPU logicas con sysconf]
    B --> C[Contar nucleos fisicos en el sysfs]
    C --> D[Validar argumentos opcionales]
    D --> E[Reservar arreglo de uint8_t]
    E --> F[Sembrar rand con time]
    F --> G[Generar edades y cronometrar]
    G --> H[Calcular cuatro estadisticos secuenciales]
    H --> I[Repartir rangos entre hilos]
    I --> J[Fase promedio y reduccion de suma]
    J --> K[Fase moda y reduccion de histograma]
    K --> L[Copiar promedio global a cada tarea]
    L --> M[Fase varianza y reduccion de cuadrados]
    M --> N[Fase mediana y reduccion de histograma]
    N --> O[Calcular tiempos secuencial y paralelo]
    O --> P[Imprimir tabla por hilo]
    P --> Q[Comparar resultados]
    Q --> R[Liberar arreglo y terminar]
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

### 6.4 Conteo de núcleos físicos

```mermaid
flowchart TD
    A[nucleos_fisicos] --> B[opendir de /sys/devices/system/cpu]
    B --> C{El directorio se pudo abrir}
    C -->|No| R[Devolver 0 y omitir la linea]
    C -->|Si| D[readdir entrada por entrada]
    D --> E{El nombre empieza por cpu}
    E -->|No| D
    E -->|Si| F[strtol del sufijo]
    F --> G{El sufijo es todo digitos}
    G -->|No| D
    G -->|Si| H[snprintf de la ruta topology core_id]
    H --> I[fopen y fscanf del core_id]
    I --> J[Contar valores distintos en ids]
    J --> D
    D --> K[closedir]
    K --> L[Devolver el numero de nucleos]
```

## 7. Ejecución

Compilación:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-8.c -o programs/program-8
```

La compilación no produce ninguna advertencia. El binario de verificación usado para este reporte se generó aparte, sin tocar el repositorio:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-8.c -o /tmp/opencode/p8doc
```

Ejecución por defecto (130 000 000 de edades y las 16 CPU lógicas disponibles):

```bash
./program-8
```

Salida real obtenida en el equipo, tomada de la corrida completa. Se conservan las 16 filas de la tabla y todas las cifras; únicamente se quitaron los códigos de color ANSI para que el texto sea legible:

```text
=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===

Cantidad de edades : 130000000
Rango de edades    : 1 a 100
Hilos              : 16
CPU logicas        : 16
Nucleos fisicos    : 8 (SMT x2)
Memoria del arreglo: 123.98 MiB

Generacion         : 2.2923 s

--- RESULTADOS SECUENCIALES ---
Promedio           : 50.501958
Moda               : 35 (frecuencia 1302428)
Varianza           : 833.232293
Mediana            : 51.000000
Tiempo secuencial  : 2.0056 s

--- RESULTADOS PARALELOS ---
Promedio           : 50.501958
Moda               : 35 (frecuencia 1302428)
Varianza           : 833.232293
Mediana            : 51.000000
Tiempo paralelo    : 0.2311 s

Hilo       Promedio       Moda   Varianza    Mediana
------------------------------------------------------------
0            0.1178     0.0128     0.0416     0.0111
1            0.1181     0.0136     0.0423     0.0128
2            0.0846     0.0133     0.0423     0.0123
3            0.0806     0.0119     0.0429     0.0117
4            0.0855     0.0119     0.0453     0.0121
5            0.0794     0.0131     0.0270     0.0117
6            0.0824     0.0123     0.0424     0.0122
7            0.0799     0.0123     0.0420     0.0128
8            0.0803     0.0132     0.0423     0.0123
9            0.0803     0.0128     0.0426     0.0118
10           0.0805     0.0094     0.0468     0.0207
11           0.0799     0.0113     0.0435     0.0130
12           0.0801     0.0126     0.0630     0.0179
13           0.0780     0.0166     0.0675     0.0178
14           0.1200     0.0155     0.0574     0.0098
15           0.1195     0.0142     0.0555     0.0168

--- COMPARACION ---
Secuencial         : 2.0056 s
Paralelo           : 0.2311 s
Aceleracion        : 8.68x (mas rapido)
Resultados         : coinciden
```

Las tres primeras líneas de identificación del equipo se leen así:

- `Hilos : 16` — los 16 hilos que se lanzan en cada fase, uno por CPU lógica.
- `CPU logicas : 16` — lo que devuelve `sysconf(_SC_NPROCESSORS_ONLN)`: **CPU lógicas**, no núcleos.
- `Nucleos fisicos : 8 (SMT x2)` — los **núcleos físicos** detectados en `/sys/devices/system/cpu` y el factor SMT (`16 / 8 = 2`).

El equipo tiene 8 núcleos físicos con SMT (hyper-threading) activo, es decir, 8 unidades de ejecución reales que exponen 16 hilos de hardware. Los hermanos SMT se emparejan así: 0-8, 1-9, 2-10, 3-11, 4-12, 5-13, 6-14 y 7-15. Por eso el número de hilos por fase es 16 y no 8: el reparto de rangos es de 16 tramos, y dos de esos tramos compiten por el mismo núcleo físico.

Prueba rápida con muestra pequeña (100 000 edades) usando el binario de verificación:

```bash
/tmp/opencode/p8doc 100000
```

Salida real:

```text
=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===

Cantidad de edades : 100000
Rango de edades    : 1 a 100
Hilos              : 16
CPU logicas        : 16
Nucleos fisicos    : 8 (SMT x2)
Memoria del arreglo: 0.10 MiB

Generacion         : 0.0018 s

--- RESULTADOS SECUENCIALES ---
Promedio           : 50.617680
Moda               : 36 (frecuencia 1101)
Varianza           : 828.937691
Mediana            : 51.000000
Tiempo secuencial  : 0.0019 s

--- RESULTADOS PARALELOS ---
Promedio           : 50.617680
Moda               : 36 (frecuencia 1101)
Varianza           : 828.937691
Mediana            : 51.000000
Tiempo paralelo    : 0.0049 s

Hilo       Promedio       Moda   Varianza    Mediana
------------------------------------------------------------
0            0.0001     0.0000     0.0000     0.0000
1            0.0001     0.0000     0.0000     0.0000
2            0.0001     0.0000     0.0000     0.0000
3            0.0001     0.0000     0.0000     0.0000
4            0.0001     0.0000     0.0000     0.0000
5            0.0001     0.0000     0.0000     0.0000
6            0.0001     0.0000     0.0000     0.0000
7            0.0001     0.0000     0.0000     0.0000
8            0.0001     0.0000     0.0000     0.0000
9            0.0001     0.0000     0.0000     0.0000
10           0.0001     0.0000     0.0000     0.0000
11           0.0001     0.0000     0.0000     0.0000
12           0.0001     0.0000     0.0000     0.0000
13           0.0001     0.0000     0.0000     0.0000
14           0.0001     0.0000     0.0000     0.0000
15           0.0001     0.0000     0.0000     0.0000

--- COMPARACION ---
Secuencial         : 0.0019 s
Paralelo           : 0.0049 s
Aceleracion        : 0.39x (mas lento)
Resultados         : coinciden
```

Otras pruebas útiles:

```bash
./program-8 1000 1
./program-8 1000000 8
./program-8 100000 20
```

La última invocacion debe ser rechazada porque `MAX_HILOS` es 16. Con muestras pequeñas se puede comprobar que los cuatro estadísticos coinciden entre las versiones secuencial y paralela sin esperar los dos segundos de generación de la corrida completa. El tiempo paralelo llega a ser mayor que el secuencial en muestras diminutas porque el costo de crear y unir 16 hilos dominates el trabajo real; el beneficio aparece cuando la muestra es grande. Como la semilla depende de `time(NULL)`, los valores exactos varían entre ejecuciones, pero la relación de tiempos y la coincidencia de resultados se mantienen.

## 8. Cumplimiento del enunciado

| Requisito | Cumplimiento |
|-----------|--------------|
| Generar 130 millones de edades | `N_DEFECTO = 130000000ULL` y `generar_edades()` (líneas 188-193). |
| Calcular promedio, moda, varianza y mediana | Cuatro funciones secuenciales y sus equivalentes paralelos con reducciones. |
| Usar hilos para el mismo cálculo | `pthread_create` en `ejecutar_fase`; 16 hilos por fase en el equipo de prueba. |
| Dividir el trabajo entre núcleos | Rangos contiguos calculados en las líneas 516-526; `sysconf(_SC_NPROCESSORS_ONLN)` fija el número de hilos (CPU lógicas) y `nucleos_fisicos()` informa de los 8 núcleos físicos. |
| Reducir histogramas parciales | `reducir_histograma()` para moda y mediana; `reducir_suma()` y `reducir_varianza()` para el resto. |
| Mostrar el tiempo de cada hilo o núcleo | `imprimir_tiempos()` imprime cuatro columnas por cada uno de los 16 hilos. |
| Mostrar tiempo total y comparación | `t_sec`, `t_par` y la aceleración `t_sec / t_par` se imprimen al final. |
| Verificar que los resultados coinciden | `coinciden()` compara las cinco magnitudes y el programa imprime `coinciden` o `difieren`. |
| Compilar con pthreads | `gcc -O2 -Wall -Wextra -pthread` sin errores ni advertencias. |
| Reportar la topología real del equipo | `nucleos_fisicos()` (líneas 109-155) lee `topology/core_id` del sysfs e imprime `Nucleos fisicos : 8 (SMT x2)` junto a `CPU logicas : 16`. |

## 9. Conceptos clave para la defensa

### 9.1 Por qué dividir por rangos y no por estadístico

Dividir por estadístico habría lanzado cuatro hilos, cada uno con un cálculo distinto sobre los 130 millones de datos, y no habría aprovechado las 16 CPU lógicas del equipo. Al dividir por rangos dentro de cada fase se usan las 16 CPU lógicas (8 núcleos físicos con SMT x2) en los cuatro cálculos; el coste es que las fases tienen que ejecutarse en orden por la dependencia de la varianza.

### 9.2 Por qué hace falta reducir histogramas

Cada hilo cuenta solo su rango, así que la moda y la mediana globales no pueden decidirse mirando un histograma individual. La suma de los 101 contadores de todos los hilos reconstruye el histograma completo sin ordenar ni copiar los datos.

### 9.3 Por qué la varianza usa el promedio global

La varianza mide diferencias respecto de la media de toda la muestra. Usar la media de un rango daría un resultado distinto; por eso se calcula primero el promedio paralelo global y se copia a cada tarea antes de lanzar la fase de varianza.

### 9.4 Por qué CLOCK_MONOTONIC

Es un reloj que solo avanza y no se ajusta por cambios de hora del sistema, adecuado para medir duraciones. `time(NULL)` se usa únicamente para la semilla aleatoria.

### 9.5 CPU lógicas no son núcleos físicos

Es el concepto que más se confunde al defender este programa. `sysconf(_SC_NPROCESSORS_ONLN)` devuelve el número de **CPU lógicas** que el sistema operativo puede despachar, no el número de **núcleos físicos**. Con SMT (hyper-threading) activo, cada núcleo físico expone dos hilos de hardware, de modo que un equipo de 8 núcleos aparece como 16 CPU lógicas. El programa imprime ambos números por separado: `CPU logicas : 16` y `Nucleos fisicos : 8 (SMT x2)`. La detección de núcleos físicos se hace leyendo `topology/core_id` de cada CPU en `/sys/devices/system/cpu` y contando los valores distintos; si el sysfs no existe, la función devuelve `0` y la línea simplemente no se imprime, sin romper el programa.

Consecuencia práctica: los 16 hilos por fase no equivalen a 16 unidades de ejecución. Los pares de hermanos SMT (0-8, 1-9, …, 7-15) comparten el mismo núcleo físico y compiten por sus recursos, así que la aceleración real queda acotada por los 8 núcleos, por el ancho de banda de memoria y por el costo de crear y unir hilos, no por el número de hilos.

### 9.6 Qué significa una aceleración de 8.68x

El bloque paralelo completo tardó 0.2311 s frente a 2.0056 s del bloque secuencial. La relación es `2.0056 / 0.2311 = 8.68`. No se llega a 16x (ni a 8x, el número de núcleos físicos) porque hay creación y espera de hilos, reducciones secuenciales, efecto de cache, competencia entre hermanos SMT y límites de ancho de banda de memoria. El valor fluctúa entre corridas según la carga de la máquina: en una corrida anterior se midió 10.32x (`1.4468 / 0.1402`) con el mismo código y los mismos 16 hilos.

## 10. Conclusión

El programa calcula los cuatro estadísticos dos veces sobre el mismo arreglo de 130 millones de edades. La versión secuencial tardó 2.0056 s y la paralela 0.2311 s con 16 hilos, una aceleración de 8.68x, con resultados idénticos: promedio 50.501958, moda 35 con frecuencia 1302428, varianza 833.232293 y mediana 51.000000. La clave fue repartir rangos contiguos entre las CPU lógicas en cada fase, mantener acumuladores y histogramas por hilo para evitar carreras, y reducir las contribuciones después de `pthread_join`. El requisito 7.1.2 queda cubierto con tiempo por hilo, tiempo total y comparación explícita.

Como precisión final del entorno: el equipo tiene **16 CPU lógicas y 8 núcleos físicos** (SMT x2, con hermanos 0-8, 1-9, …, 7-15). Afirmar "16 núcleos" sería inexacto, porque `sysconf(_SC_NPROCESSORS_ONLN)` cuenta hilos de hardware; por eso el programa añade la función `nucleos_fisicos()`, que lee `topology/core_id` del sysfs y reporta ambos números por separado.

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

Para verificar la documentación sin tocar el repositorio se compiló además un binario temporal:

```bash
gcc -O2 -Wall -Wextra -pthread programs/program-8.c -o /tmp/opencode/p8doc
/tmp/opencode/p8doc 100000
```

## 12. Bitácora de prompts

- Se solicitó continuar con el programa 8 después de cerrar el programa 7 y cubrir el requisito 7.1.2.
- Se decidió reutilizar la generación y los estadísticos del programa 7 como referencia secuencial dentro de la misma corrida.
- Se implementé el reparto por rangos contiguos con un hilo por CPU lógica, limitado a 16, en lugar de un hilo por estadístico.
- Se añadieron histogramas por hilo y reducción de los 101 contadores para moda y mediana.
- Se resolvió la dependencia de la varianza copiando el promedio global a cada tarea antes de lanzar su fase.
- Se midieron tiempos por hilo y fase con `clock_gettime(CLOCK_MONOTONIC)` y se imprimió la tabla de 16 hilos.
- Se compiló con `gcc -O2 -Wall -Wextra -pthread` sin errores ni advertencias.
- Se detectó que la frase "en el equipo de prueba hay 16 núcleos" era inexacta: `sysconf(_SC_NPROCESSORS_ONLN)` devuelve CPU lógicas, no núcleos.
- Se añadió la función `nucleos_fisicos()`, que recorre `/sys/devices/system/cpu` con `opendir`/`readdir` y cuenta los valores distintos de `topology/core_id`, e imprime `Nucleos fisicos : 8 (SMT x2)` junto a `CPU logicas : 16`.
- Se confirmó en el sysfs que el equipo tiene 16 CPU lógicas y 8 núcleos físicos, con hermanos SMT 0-8, 1-9, 2-10, 3-11, 4-12, 5-13, 6-14 y 7-15; el número de hilos por fase se mantuvo en 16.
- Se actualizó el texto de `uso()` a "las CPU logicas disponibles" y se añadió `#include <dirent.h>`.
- Se regeneró el bloque de código de `CODE.md` desde el `.c` y se recalcularon todas las cotas de línea del reporte.
- Se ejecutó la corrida completa de 130 000 000 de edades: secuencial 2.0056 s, paralelo 0.2311 s, aceleración 8.68x y resultados coincidentes (en una corrida anterior, 1.4468 s / 0.1402 s / 10.32x).
- Se documenté cada una de las 21 funciones propias y las 23 funciones nativas, y se generaron los diagramas de flujo sin signos de interrogación en los nodos de decisión.
