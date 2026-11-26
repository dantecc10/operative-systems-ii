# Reporte de Programa 7 - Estadísticos secuenciales con 130 millones de edades

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 7 (promedio, moda, varianza y mediana)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 9 de noviembre de 2026
- Lenguaje: C (gcc 13.3.0, Linux)
- Archivo: `programs/program-7.c` (266 líneas)
- Estado del reporte: **actualizado al código actual** y a la ejecución real del equipo.

## 2. Objetivo

Desarrollar un programa en C que genere **130 millones de edades aleatorias** entre 1 y 100 y calcule, de forma secuencial:

1. El promedio.
2. La moda.
3. La varianza.
4. La mediana.

Además, el programa debe medir y mostrar el tiempo que tarda cada cálculo y el tiempo total. Esta versión es la base secuencial que después se comparará con la versión paralela con hilos (`program-8`).

## 3. Instrucciones de la actividad

> Generar 130 millones de edades aleatorias entre 1 y 100, calcular promedio, moda, varianza y mediana, y reportar los tiempos. El enunciado menciona dividir cada estadístico en un hilo; conviene separar la versión secuencial de la paralela.

## 4. Requisitos y entorno

- Sistema operativo: Linux.
- Compilador: `gcc` con biblioteca estándar de C.
- Cabeceras usadas: `stdio.h`, `stdlib.h`, `stdint.h`, `string.h` y `time.h`.
- No se usan hilos en este programa; la versión paralela corresponde a `program-8`.
- Memoria para los datos: 130 000 000 edades de 1 byte = **123.98 MiB**.
- Reloj usado: `clock_gettime(CLOCK_MONOTONIC)`, que no se ve afectado por cambios de hora del sistema.
- El programa acepta una cantidad opcional para probar con muestras pequeñas; sin argumento usa 130 000 000.
- Compilación: `gcc -O2 -Wall -Wextra -o program-7 program-7.c`.

La compilación termina sin errores ni advertencias.

## 5. Implementación realizada

El código vive en `programs/program-7.c` (266 líneas). A continuación se explica **en el mismo orden en que aparece en el archivo**.

### 5.1 Cabeceras e includes (líneas 1–5)

```c
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
```

- **`<stdio.h>`** — `printf` y `fprintf`. Toda la salida de resultados, tiempos y mensajes de error.
- **`<stdlib.h>`** — `malloc`, `free`, `rand`, `srand` y `strtoull`. Reserva el arreglo, genera datos y convierte la cantidad opcional.
- **`<stdint.h>`** — `uint8_t` para almacenar cada edad en un byte y `SIZE_MAX` para validar tamaños.
- **`<string.h>`** — `memset`, usado para limpiar los histogramas antes de contarlos.
- **`<time.h>`** — `time`, `clock_gettime`, `struct timespec` y `CLOCK_MONOTONIC`. Semilla y medición de tiempos.

### 5.2 Constantes (líneas 7–10)

```c
#define N_DEFECTO 130000000ULL
#define EDAD_MIN 1
#define EDAD_MAX 100
#define NUM_EDADES 101
```

- `N_DEFECTO` — cantidad pedida por el enunciado: 130 000 000.
- `EDAD_MIN` y `EDAD_MAX` — rango válido de edades: 1 a 100.
- `NUM_EDADES` — tamaño del histograma. Se necesitan 101 posiciones para usar los índices 0 a 100; el índice 0 no se usa, pero permite acceder directamente con la edad.

### 5.3 Estructura `Moda` (líneas 12–17)

```c
typedef struct
{
    size_t frecuencia;
    size_t cantidad;
    int valores[NUM_EDADES];
} Moda;
```

Guarda el resultado de la moda:

- `frecuencia` — cuántas veces aparece el valor más repetido.
- `cantidad` — cuántos valores empataron con esa frecuencia.
- `valores` — lista de los valores que son moda. Para edades de 1 a 100 nunca hay más de 100 valores distintos.

### 5.4 Función `ahora` (líneas 19–27)

```c
static double ahora(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;

    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}
```

Devuelve el tiempo actual en segundos como número de punto flotante. `ts.tv_sec` aporta los segundos y `ts.tv_nsec` los nanosegundos; se dividen entre `1e9` para convertirlos a segundos. Se usa para medir cada etapa.

### 5.5 Funciones `uso` y `leer_cantidad` (líneas 29–50)

```c
static void uso(const char *prog)
{
    fprintf(stderr,
            "Uso: %s [cantidad]\n"
            "  cantidad por defecto: %llu edades\n"
            "  rango de edades: %d a %d\n",
            prog, (unsigned long long)N_DEFECTO, EDAD_MIN, EDAD_MAX);
}

static int leer_cantidad(const char *texto, size_t *cantidad)
{
    char *fin = NULL;
    unsigned long long valor;

    valor = strtoull(texto, &fin, 10);
    if (fin == texto || *fin != '\0' || valor == 0 || texto[0] == '-' ||
        valor > (unsigned long long)SIZE_MAX)
        return 0;

    *cantidad = (size_t)valor;
    return 1;
}
```

`uso` muestra la ayuda. `leer_cantidad` convierte el argumento opcional con `strtoull`, exige que todo el texto sea numérico (`fin == texto` o `*fin != '\0'` se rechazan), que sea mayor que cero, que no empiece con `-` y que quepa en `size_t` (`SIZE_MAX`). La cantidad opcional sirve para verificar el programa con muestras pequeñas sin esperar los 130 millones.

### 5.6 Función `generar_edades` (líneas 52–58)

```c
static void generar_edades(uint8_t *datos, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
}
```

Llena el arreglo con edades aleatorias entre 1 y 100. `rand()` devuelve un entero no negativo; el módulo 100 lo reduce al rango 0–99 y se suma 1 para obtener 1–100. Cada edad se guarda en un `uint8_t`, suficiente porque el valor máximo es 100.

### 5.7 Función `calcular_promedio` (líneas 60–69)

```c
static long double calcular_promedio(const uint8_t *datos, size_t n)
{
    uint64_t suma = 0;
    size_t i;

    for (i = 0; i < n; i++)
        suma += datos[i];

    return (long double)suma / (long double)n;
}
```

Recorre una vez el arreglo y acumula la suma en un `uint64_t`. La suma máxima posible es `130 000 000 * 100 = 13 000 000 000`, que cabe holgadamente en 64 bits. Al final divide entre `n` usando `long double` para conservar precisión decimal.

Complejidad: **O(n)** en tiempo y **O(1)** en memoria adicional.

### 5.8 Función `calcular_moda` (líneas 71–100)

```c
static void calcular_moda(const uint8_t *datos, size_t n, Moda *moda)
{
    size_t histograma[NUM_EDADES];
    size_t i;
    size_t maximo = 0;

    memset(histograma, 0, sizeof(histograma));

    for (i = 0; i < n; i++)
        histograma[datos[i]]++;

    for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
    {
        if (histograma[i] > maximo)
            maximo = histograma[i];
    }

    moda->frecuencia = maximo;
    moda->cantidad = 0;

    for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
    {
        if (histograma[i] == maximo)
        {
            if (moda->cantidad < NUM_EDADES)
                moda->valores[moda->cantidad] = (int)i;
            moda->cantidad++;
        }
    }
}
```

La moda se calcula con un **histograma** de 101 contadores:

1. Se limpia el histograma con `memset`.
2. Se recorre el arreglo una vez y se incrementa `histograma[edad]`.
3. Se busca la frecuencia máxima.
4. Se recorren las edades 1–100 y se guardan todas las que alcanzaron esa frecuencia.

No se ordenan los 130 millones de datos. Gracias a que las edades solo pueden tomar 100 valores distintos, el conteo es lineal y la memoria extra es fija.

Complejidad: **O(n + 100)** en tiempo y **O(100)** en memoria adicional.

### 5.9 Función `calcular_varianza` (líneas 102–115)

```c
static long double calcular_varianza(const uint8_t *datos, size_t n,
                                     long double promedio)
{
    long double suma = 0.0L;
    size_t i;

    for (i = 0; i < n; i++)
    {
        long double diferencia = (long double)datos[i] - promedio;
        suma += diferencia * diferencia;
    }

    return suma / (long double)n;
}
```

Calcula la varianza poblacional:

```text
varianza = Σ (x_i - promedio)² / n
```

Recorre el arreglo una vez, calcula la diferencia de cada edad contra el promedio, la eleva al cuadrado y acumula. Se usa `long double` porque las diferencias pueden ser fraccionarias y así se reduce el error de redondeo.

Complejidad: **O(n)** en tiempo y **O(1)** en memoria adicional.

### 5.10 Función `calcular_mediana` (líneas 117–150)

```c
static long double calcular_mediana(const uint8_t *datos, size_t n)
{
    size_t histograma[NUM_EDADES];
    size_t objetivo1 = (n + 1) / 2;
    size_t objetivo2 = (n + 2) / 2;
    size_t acumulado = 0;
    size_t i;
    int valor1 = -1;
    int valor2 = -1;

    memset(histograma, 0, sizeof(histograma));

    for (i = 0; i < n; i++)
        histograma[datos[i]]++;

    for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
    {
        acumulado += histograma[i];

        if (valor1 < 0 && acumulado >= objetivo1)
            valor1 = (int)i;

        if (acumulado >= objetivo2)
        {
            valor2 = (int)i;
            break;
        }
    }

    if (valor1 < 0 || valor2 < 0)
        return 0.0L;

    return ((long double)valor1 + (long double)valor2) / 2.0L;
}
```

La mediana también usa un histograma, sin ordenar los datos:

1. Se cuentan las frecuencias de cada edad.
2. Se calculan las posiciones centrales:
   - `objetivo1 = (n + 1) / 2`
   - `objetivo2 = (n + 2) / 2`
3. Se recorre el histograma acumulando frecuencias hasta alcanzar cada posición central.
4. Si `n` es impar, ambas posiciones coinciden y la mediana es ese valor.
5. Si `n` es par, se promedian los dos valores centrales.

Para 130 000 000 (par), las posiciones son 65 000 000 y 65 000 001.

Complejidad: **O(n + 100)** en tiempo y **O(100)** en memoria adicional.

### 5.11 Función `imprimir_moda` (líneas 152–174)

```c
static void imprimir_moda(const Moda *moda)
{
    size_t i;
    size_t limite = moda->cantidad;

    if (limite > 10)
        limite = 10;

    printf("Moda                  : ");

    for (i = 0; i < limite; i++)
        printf("%s%d", (i == 0) ? "" : ", ", moda->valores[i]);

    if (moda->cantidad > limite)
        printf(", ...");

    printf(" (frecuencia %zu", moda->frecuencia);

    if (moda->cantidad > 1)
        printf(", %zu valores empatados", moda->cantidad);

    printf(")\n");
}
```

Imprime la moda. Si hay varios valores empatados, muestra hasta 10 y avisa cuántos hay en total. En la ejecución real solo hubo un valor con la frecuencia máxima.

### 5.12 Función `main` — recorrido completo (líneas 176–266)

```c
int main(int argc, char **argv)
{
    size_t n = (size_t)N_DEFECTO;
    uint8_t *datos;
    long double promedio;
    long double varianza;
    long double mediana;
    Moda moda;
    double inicio;
    double t_generacion;
    double t_promedio;
    double t_moda;
    double t_varianza;
    double t_mediana;
    double t_total;
```

Declara la cantidad (130 millones por defecto), el apuntador a los datos, los resultados y las variables de tiempo.

```c
    if (argc > 2)
    {
        uso(argv[0]);
        return 1;
    }

    if (argc == 2 && !leer_cantidad(argv[1], &n))
    {
        fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
        uso(argv[0]);
        return 1;
    }
```

Valida la línea de comandos. Sin argumentos se usan los 130 millones; con un argumento se usa esa cantidad para pruebas.

```c
    if (n > SIZE_MAX / sizeof(*datos))
    {
        fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
        return 1;
    }

    datos = (uint8_t *)malloc(n * sizeof(*datos));
    if (datos == NULL)
    {
        perror("malloc");
        return 1;
    }
```

Comprueba que la multiplicación no desborde `size_t` y reserva el arreglo. Para 130 millones de `uint8_t` se piden 130 000 000 bytes, aproximadamente 123.98 MiB.

```c
    srand((unsigned)time(NULL));
```

Inicializa la semilla de `rand()` con la hora actual para que cada ejecución genere datos distintos.

```c
    printf("=== PROGRAMA 7: ESTADISTICOS SECUENCIALES ===\n\n");
    printf("Cantidad de edades    : %zu\n", n);
    printf("Rango de edades       : %d a %d\n", EDAD_MIN, EDAD_MAX);
    printf("Memoria del arreglo   : %.2f MB\n",
           (double)(n * sizeof(*datos)) / (1024.0 * 1024.0));

    inicio = ahora();
```

Muestra la configuración y guarda el tiempo de inicio de la parte medida.

```c
    t_generacion = ahora();
    generar_edades(datos, n);
    t_generacion = ahora() - t_generacion;

    t_promedio = ahora();
    promedio = calcular_promedio(datos, n);
    t_promedio = ahora() - t_promedio;

    t_moda = ahora();
    calcular_moda(datos, n, &moda);
    t_moda = ahora() - t_moda;

    t_varianza = ahora();
    varianza = calcular_varianza(datos, n, promedio);
    t_varianza = ahora() - t_varianza;

    t_mediana = ahora();
    mediana = calcular_mediana(datos, n);
    t_mediana = ahora() - t_mediana;

    t_total = ahora() - inicio;
```

Cada estadístico se ejecuta **uno tras otro**. Antes de cada llamada se toma el tiempo y después se calcula la diferencia. La varianza necesita el promedio ya calculado, por eso se pasa como argumento. `t_total` mide generación + los cuatro estadísticos.

```c
    printf("\n--- RESULTADOS ---\n");
    printf("Promedio              : %.6Lf\n", promedio);
    imprimir_moda(&moda);
    printf("Varianza              : %.6Lf\n", varianza);
    printf("Mediana               : %.6Lf\n", mediana);

    printf("\n--- TIEMPOS ---\n");
    printf("Generacion            : %.6f s\n", t_generacion);
    printf("Promedio              : %.6f s\n", t_promedio);
    printf("Moda                  : %.6f s\n", t_moda);
    printf("Varianza              : %.6f s\n", t_varianza);
    printf("Mediana               : %.6f s\n", t_mediana);
    printf("Total                 : %.6f s\n", t_total);

    free(datos);
    return 0;
}
```

Muestra los cuatro resultados y todos los tiempos, libera el arreglo y termina.

### 5.13 Funciones del sistema utilizadas

La lista se obtuvo del código fuente eliminando comentarios y cadenas. Hay diez funciones nativas y cuatro macros nativos; en las macros no hay parámetros ni valor de retorno porque se expanden en texto, por lo que esos campos se indican explícitamente.

#### `printf()`

- Requerimiento: `<stdio.h>`.
- Parámetros: `const char *formato` y los argumentos que consume cada especificador (`%s`, `%llu`, `%d`, `%zu`, `%Lf`, `%f`).
- Valor de retorno: `int` con el número de caracteres escritos (negativo si falla); se ignora.
- Uso concreto: imprime la cabecera y la configuración, incluida la memoria del arreglo (líneas 220–224), los resultados (250–254) y los seis tiempos (256–262); también se usa dentro de `imprimir_moda` (160–173).

#### `fprintf()`

- Requerimiento: `<stdio.h>`.
- Parámetros: `FILE *flujo` (`stderr`), `const char *formato` y los argumentos del formato.
- Valor de retorno: `int` con el número de caracteres escritos; se ignora.
- Uso concreto: escribe la ayuda en `uso()` (31–35) y los mensajes de error en `main` (200 y 207).

#### `perror()`

- Requerimiento: `<stdio.h>`.
- Parámetros: `const char *mensaje`; en el código es `"malloc"`.
- Valor de retorno: `void`; escribe en `stderr` el mensaje seguido del texto asociado a `errno`.
- Uso concreto: línea 214, informa de que la reserva del arreglo falló antes de devolver 1.

#### `malloc()`

- Requerimiento: `<stdlib.h>`.
- Parámetros: `size_t` con el número de bytes solicitados, aquí `n * sizeof(*datos)`.
- Valor de retorno: `void *` convertible a `uint8_t *`, o `NULL` si no hay memoria.
- Uso concreto: línea 211, reserva los 130 000 000 bytes del arreglo de edades; el resultado se comprueba en 212.

#### `free()`

- Requerimiento: `<stdlib.h>`.
- Parámetros: `void *` con el bloque liberado, aquí `datos`.
- Valor de retorno: `void`.
- Uso concreto: línea 264, devuelve al sistema el arreglo antes de terminar `main`.

#### `rand()`

- Requerimiento: `<stdlib.h>`.
- Parámetros: ninguno.
- Valor de retorno: `int` no negativo entre 0 y `RAND_MAX`.
- Uso concreto: línea 57, `rand() % (EDAD_MAX - EDAD_MIN + 1) + EDAD_MIN` produce edades de 1 a 100 dentro de `generar_edades`.

#### `srand()`

- Requerimiento: `<stdlib.h>`.
- Parámetros: `unsigned int` con la semilla, aquí `(unsigned)time(NULL)`.
- Valor de retorno: `void`.
- Uso concreto: línea 218, inicializa la secuencia pseudoaleatoria una sola vez en `main`.

#### `strtoull()`

- Requerimiento: `<stdlib.h>`.
- Parámetros: `const char *texto` (cadena a convertir), `char **fin` (`&fin`, primer carácter no convertido) e `int base` (10).
- Valor de retorno: `unsigned long long` con el valor parseado; `fin` permite detectar caracteres sobrantes.
- Uso concreto: línea 43 de `leer_cantidad`, convierte el argumento opcional y valida que se consumió toda la cadena, que no es cero ni negativa y que cabe en `size_t`.

#### `memset()`

- Requerimiento: `<string.h>`.
- Parámetros: `void *destino` (el histograma), `int valor` (0) y `size_t longitud` (`sizeof(histograma)`).
- Valor de retorno: `void *` (el mismo `destino`); se ignora.
- Uso concreto: líneas 77 y 127, ponen a cero los 101 contadores del histograma en `calcular_moda` y `calcular_mediana`.

#### `clock_gettime()`

- Requerimiento: `<time.h>` (interfaz POSIX).
- Parámetros: `clockid_t id` (`CLOCK_MONOTONIC`) y `struct timespec *tp` (`&ts`).
- Valor de retorno: `int`, 0 si tiene éxito y -1 si falla.
- Uso concreto: línea 23 dentro de `ahora()`; el código comprueba el retorno y devuelve 0.0 si falla, y convierte `tv_sec` y `tv_nsec` a segundos para medir cada etapa.

#### `time()`

- Requerimiento: `<time.h>`.
- Parámetros: `time_t *tip` con puntero donde guardar la hora; aquí `NULL` porque solo interesa el retorno.
- Valor de retorno: `time_t` con los segundos transcurridos desde el epoch, o -1 en caso de error.
- Uso concreto: línea 218, `(unsigned)time(NULL)` entrega la semilla de `srand`.

#### `SIZE_MAX()` (macro)

- Requerimiento: `<stdint.h>`.
- Parámetros: ninguno; es una constante, no una llamada (se escribe `SIZE_MAX`, sin paréntesis).
- Valor de retorno: no aplica; se expande al valor máximo representable en `size_t`.
- Uso concreto: línea 45, verifica que el valor convertido por `strtoull` quepa en `size_t`; línea 205, verifica que `n * sizeof(*datos)` no desborde antes de `malloc`.

#### `CLOCK_MONOTONIC()` (macro)

- Requerimiento: `<time.h>`.
- Parámetros: ninguno; se usa como identificador, sin paréntesis.
- Valor de retorno: no aplica; se expande a un valor de `clockid_t` que identifica el reloj monotónico.
- Uso concreto: línea 23, primer argumento de `clock_gettime` en `ahora()`; ese reloj no se ve afectado por ajustes de hora del sistema.

#### `NULL()` (macro)

- Requerimiento: `<stdlib.h>` (también lo definen `<stdio.h>` y `<stddef.h>`).
- Parámetros: ninguno; se usa como identificador, sin paréntesis.
- Valor de retorno: no aplica; se expande a un puntero nulo.
- Uso concreto: línea 40 inicializa `fin`, línea 212 comprueba el resultado de `malloc` y línea 218 se pasa a `time`.

Además aparecen el operador `sizeof` y los tipos `size_t`, `uint8_t`, `uint64_t` y `struct timespec`; son constructos/tipos del lenguaje, no funciones ni macros, y se detallan en las secciones 5.1 a 5.3.

### 5.14 Funciones auxiliares propias — resumen

- `ahora()` (19–27) — tiempo monotónico en segundos.
- `uso()` (29–36) — ayuda de línea de comandos.
- `leer_cantidad()` (38–50) — valida la cantidad opcional.
- `generar_edades()` (52–58) — llena el arreglo con valores 1–100.
- `calcular_promedio()` (60–69) — suma y divide entre `n`.
- `calcular_moda()` (71–100) — histograma y frecuencia máxima.
- `calcular_varianza()` (102–115) — suma de diferencias al cuadrado.
- `calcular_mediana()` (117–150) — histograma acumulado y posiciones centrales.
- `imprimir_moda()` (152–174) — salida legible de la moda.
- `main()` (176–266) — punto de entrada: valida argumentos, reserva el arreglo, cronometra las cinco etapas, imprime resultados y libera memoria.

## 6. Algoritmos y complejidad

| Cálculo | Técnica | Tiempo | Memoria extra |
|---------|---------|--------|---------------|
| Generación | `rand()` por elemento | O(n) | O(1) |
| Promedio | suma acumulada | O(n) | O(1) |
| Moda | histograma de 101 contadores | O(n + 100) | O(100) |
| Varianza | suma de cuadrados de diferencias | O(n) | O(1) |
| Mediana | histograma acumulado | O(n + 100) | O(100) |
| Total | cuatro recorridos | O(n) | O(1) adicional |

No se ordena el arreglo. La moda y la mediana aprovechan que las edades solo pueden ser 1–100, por lo que un histograma es mucho más barato que ordenar 130 millones de elementos.

## 7. Diagramas de flujo

### 7.1 Flujo principal

```mermaid
flowchart TD
    A[Inicio] --> B[Leer cantidad opcional]
    B --> C[Reservar arreglo de uint8_t]
    C --> D[Inicializar semilla]
    D --> E[Mostrar configuracion]
    E --> F[Generar 130 millones de edades]
    F --> G[Calcular promedio]
    G --> H[Calcular moda con histograma]
    H --> I[Calcular varianza]
    I --> J[Calcular mediana con histograma]
    J --> K[Mostrar resultados y tiempos]
    K --> L[Liberar arreglo]
    L --> M[Fin]
```

### 7.2 Cálculo de la moda

```mermaid
flowchart TD
    A[Limpiar histograma de 101 posiciones] --> B[Recorrer datos]
    B --> C[Incrementar histograma de la edad]
    C --> D{Quedan datos}
    D -->|Si| B
    D -->|No| E[Buscar frecuencia maxima]
    E --> F[Recorrer edades 1 a 100]
    F --> G{Frecuencia igual al maximo}
    G -->|Si| H[Guardar valor como moda]
    G -->|No| I[Continuar]
    H --> I
    I --> J{Quedan edades}
    J -->|Si| F
    J -->|No| K[Regresar moda y frecuencia]
```

### 7.3 Cálculo de la mediana

```mermaid
flowchart TD
    A[Limpiar histograma] --> B[Contar frecuencias]
    B --> C[Calcular posiciones centrales]
    C --> D[Recorrer edades 1 a 100]
    D --> E[Acumular frecuencia]
    E --> F{Alcanzo posicion 1}
    F -->|Si| G[Guardar valor 1]
    F -->|No| H[Continuar]
    G --> H
    H --> I{Alcanzo posicion 2}
    I -->|Si| J[Guardar valor 2 y salir]
    I -->|No| D
    J --> K[Promediar valores centrales]
    K --> L[Regresar mediana]
```

### 7.4 Cálculo de la varianza

```mermaid
flowchart TD
    A[Recibir promedio] --> B[suma = 0]
    B --> C[Recorrer datos]
    C --> D[diferencia = edad - promedio]
    D --> E[suma += diferencia al cuadrado]
    E --> F{Quedan datos}
    F -->|Si| C
    F -->|No| G[varianza = suma / n]
    G --> H[Regresar varianza]
```

## 8. Ejecución

Compilación:

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-7 program-7.c
```

Ejecución con la cantidad pedida:

```bash
./program-7
```

Salida real obtenida en el equipo:

```text
=== PROGRAMA 7: ESTADISTICOS SECUENCIALES ===

Cantidad de edades    : 130000000
Rango de edades       : 1 a 100
Memoria del arreglo   : 123.98 MB

--- RESULTADOS ---
Promedio              : 50.502166
Moda                  : 9 (frecuencia 1303327)
Varianza              : 833.315321
Mediana               : 51.000000

--- TIEMPOS ---
Generacion            : 0.675211 s
Promedio              : 0.033309 s
Moda                  : 0.032050 s
Varianza              : 0.181854 s
Mediana               : 0.030807 s
Total                 : 0.953232 s
```

Nota sobre la unidad: el programa imprime la etiqueta `MB`, pero divide entre `1024.0 * 1024.0` (líneas 223–224). Por tanto la cifra mostrada es **123.98 MiB** (130 000 000 bytes entre 1 048 576), no megabytes decimales. El bloque de salida anterior se conserva tal como lo produjo el ejecutable.

Mediciones externas representativas:

```text
Tiempo de pared: 0.96 s
Memoria maxima: 128172 KB
```

El tiempo de pared se midió con `/usr/bin/time -f 'Tiempo de pared: %e s' ./program-7`. La cifra de memoria procede del campo `Maximum resident set size (kbytes)` de `/usr/bin/time -v ./program-7` (comando documentado en el anexo); en una corrida de verificación ese campo marcó 127916 KB con 0:01.74 de tiempo de pared, del mismo orden de magnitud que los 123.98 MiB del arreglo.

La semilla se toma de `time(NULL)`, así que los valores exactos cambian entre ejecuciones. Los tiempos y resultados mostrados corresponden a una corrida representativa; en una segunda corrida el promedio fue `50.501036`, la moda `52`, la varianza `833.234278` y el tiempo total `0.943072 s`.

También se verificó con una muestra pequeña:

```bash
./program-7 1000
```

```text
Cantidad de edades    : 1000
Rango de edades       : 1 a 100
Memoria del arreglo   : 0.00 MB

--- RESULTADOS ---
Promedio              : 50.900000
Moda                  : 2 (frecuencia 20)
Varianza              : 835.426000
Mediana               : 51.000000
```

La muestra pequeña permite comprobar que los cuatro cálculos funcionan sin esperar los 130 millones. Los valores son razonables para edades uniformes entre 1 y 100: promedio cercano a 50.5, mediana cercana a 50.5–51, moda con frecuencia cercana a `n/100` y varianza cercana a 833.25, que es la varianza teórica de una distribución uniforme de 1 a 100.

## 9. Cumplimiento del enunciado

| Requisito | Cumplimiento |
|-----------|--------------|
| Generar 130 millones de edades | `N_DEFECTO = 130000000` y `generar_edades()` llenan el arreglo. |
| Edades entre 1 y 100 | `rand() % 100 + 1` y constantes `EDAD_MIN` / `EDAD_MAX`. |
| Calcular promedio | `calcular_promedio()` con suma `uint64_t`. |
| Calcular moda | `calcular_moda()` con histograma de 101 contadores. |
| Calcular varianza | `calcular_varianza()` con suma de diferencias al cuadrado. |
| Calcular mediana | `calcular_mediana()` con histograma acumulado. |
| Reportar tiempos | Se mide generación, cada estadístico y total con `clock_gettime`. |
| Versión secuencial | Los cuatro cálculos se ejecutan uno después de otro en `main`. |

## 10. Conceptos clave para la defensa

### 10.1 ¿Por qué usar `uint8_t`?

Porque las edades están entre 1 y 100 y caben en un byte. Así 130 millones de datos ocupan 130 MB en lugar de 520 MB si se usara `int` de 4 bytes.

### 10.2 ¿Por qué `long double`?

Porque el promedio, la varianza y la mediana pueden tener decimales. `long double` reduce el error de redondeo en las sumas grandes.

### 10.3 ¿Por qué la moda no ordena?

Porque solo hay 100 valores posibles. Un histograma cuenta cuántas veces aparece cada edad en una sola pasada y luego se busca el máximo.

### 10.4 ¿Por qué la mediana no ordena?

Porque el histograma acumulado permite saber en qué edad cae la posición central sin ordenar los 130 millones de elementos.

### 10.5 ¿Qué mide `CLOCK_MONOTONIC`?

Un reloj que solo avanza y no se ajusta con cambios de hora. Es adecuado para medir duraciones.

### 10.6 ¿Por qué se separa la versión secuencial de la paralela?

Porque el enunciado pide comparar tiempos. `program-7` es la referencia secuencial; `program-8` repartirá el trabajo entre hilos y comparará contra estos resultados.

## 11. Conclusión

El programa calcula los cuatro estadísticos en cuatro recorridos lineales sobre 130 millones de edades. La generación tarda aproximadamente 0.68 s y el conjunto completo alrededor de 0.95 s en el equipo de prueba. El uso de histogramas evita ordenar y mantiene el consumo de memoria adicional en solo 101 contadores. Los resultados son coherentes con una distribución uniforme de edades entre 1 y 100 y dejan una base clara para comparar con la versión paralela.

## 12. Anexo A - Comandos usados

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-7 program-7.c
./program-7
./program-7 1000
/usr/bin/time -f 'Tiempo de pared: %e s' ./program-7
/usr/bin/time -v ./program-7
```

`/usr/bin/time -v` muestra estadísticas completas del proceso; en particular `Maximum resident set size (kbytes)`, que es el campo usado para reportar la memoria máxima residente (RSS) en la sección 8, y `Elapsed (wall clock) time`, equivalente al tiempo de pared. Un `maximum resident set size` de unas 128 000 KB es coherente con un arreglo de 130 000 000 bytes más el código, la pila y las bibliotecas.

## 13. Bitácora de prompts

- Se solicitó continuar con el programa 7 después de terminar el programa 6.
- Se implementó la generación de 130 millones de edades en `uint8_t` y los cuatro estadísticos secuenciales.
- Se usaron histogramas para moda y mediana, evitando ordenar los datos.
- Se midieron tiempos por etapa con `clock_gettime(CLOCK_MONOTONIC)`.
- Se compiló con `gcc -O2 -Wall -Wextra` sin errores ni advertencias.
- Se probó con 1000 datos y con los 130 millones completos; la corrida completa tardó 0.953232 s y usó aproximadamente 128 MB de memoria residente.
