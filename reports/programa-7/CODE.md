# Programa 7 — Material de estudio: código fuente y funciones

Copia exacta de `programs/program-7.c` (266 líneas), numerada con anchura 4 y `|`; al quitar el prefijo `NNNN|` queda el fichero original.

## 1. Código completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <stdint.h>
   4 | #include <string.h>
   5 | #include <time.h>
   6 | 
   7 | #define N_DEFECTO 130000000ULL
   8 | #define EDAD_MIN 1
   9 | #define EDAD_MAX 100
  10 | #define NUM_EDADES 101
  11 | 
  12 | typedef struct
  13 | {
  14 |     size_t frecuencia;
  15 |     size_t cantidad;
  16 |     int valores[NUM_EDADES];
  17 | } Moda;
  18 | 
  19 | static double ahora(void)
  20 | {
  21 |     struct timespec ts;
  22 | 
  23 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
  24 |         return 0.0;
  25 | 
  26 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
  27 | }
  28 | 
  29 | static void uso(const char *prog)
  30 | {
  31 |     fprintf(stderr,
  32 |             "Uso: %s [cantidad]\n"
  33 |             "  cantidad por defecto: %llu edades\n"
  34 |             "  rango de edades: %d a %d\n",
  35 |             prog, (unsigned long long)N_DEFECTO, EDAD_MIN, EDAD_MAX);
  36 | }
  37 | 
  38 | static int leer_cantidad(const char *texto, size_t *cantidad)
  39 | {
  40 |     char *fin = NULL;
  41 |     unsigned long long valor;
  42 | 
  43 |     valor = strtoull(texto, &fin, 10);
  44 |     if (fin == texto || *fin != '\0' || valor == 0 || texto[0] == '-' ||
  45 |         valor > (unsigned long long)SIZE_MAX)
  46 |         return 0;
  47 | 
  48 |     *cantidad = (size_t)valor;
  49 |     return 1;
  50 | }
  51 | 
  52 | static void generar_edades(uint8_t *datos, size_t n)
  53 | {
  54 |     size_t i;
  55 | 
  56 |     for (i = 0; i < n; i++)
  57 |         datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
  58 | }
  59 | 
  60 | static long double calcular_promedio(const uint8_t *datos, size_t n)
  61 | {
  62 |     uint64_t suma = 0;
  63 |     size_t i;
  64 | 
  65 |     for (i = 0; i < n; i++)
  66 |         suma += datos[i];
  67 | 
  68 |     return (long double)suma / (long double)n;
  69 | }
  70 | 
  71 | static void calcular_moda(const uint8_t *datos, size_t n, Moda *moda)
  72 | {
  73 |     size_t histograma[NUM_EDADES];
  74 |     size_t i;
  75 |     size_t maximo = 0;
  76 | 
  77 |     memset(histograma, 0, sizeof(histograma));
  78 | 
  79 |     for (i = 0; i < n; i++)
  80 |         histograma[datos[i]]++;
  81 | 
  82 |     for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
  83 |     {
  84 |         if (histograma[i] > maximo)
  85 |             maximo = histograma[i];
  86 |     }
  87 | 
  88 |     moda->frecuencia = maximo;
  89 |     moda->cantidad = 0;
  90 | 
  91 |     for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
  92 |     {
  93 |         if (histograma[i] == maximo)
  94 |         {
  95 |             if (moda->cantidad < NUM_EDADES)
  96 |                 moda->valores[moda->cantidad] = (int)i;
  97 |             moda->cantidad++;
  98 |         }
  99 |     }
 100 | }
 101 | 
 102 | static long double calcular_varianza(const uint8_t *datos, size_t n,
 103 |                                      long double promedio)
 104 | {
 105 |     long double suma = 0.0L;
 106 |     size_t i;
 107 | 
 108 |     for (i = 0; i < n; i++)
 109 |     {
 110 |         long double diferencia = (long double)datos[i] - promedio;
 111 |         suma += diferencia * diferencia;
 112 |     }
 113 | 
 114 |     return suma / (long double)n;
 115 | }
 116 | 
 117 | static long double calcular_mediana(const uint8_t *datos, size_t n)
 118 | {
 119 |     size_t histograma[NUM_EDADES];
 120 |     size_t objetivo1 = (n + 1) / 2;
 121 |     size_t objetivo2 = (n + 2) / 2;
 122 |     size_t acumulado = 0;
 123 |     size_t i;
 124 |     int valor1 = -1;
 125 |     int valor2 = -1;
 126 | 
 127 |     memset(histograma, 0, sizeof(histograma));
 128 | 
 129 |     for (i = 0; i < n; i++)
 130 |         histograma[datos[i]]++;
 131 | 
 132 |     for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
 133 |     {
 134 |         acumulado += histograma[i];
 135 | 
 136 |         if (valor1 < 0 && acumulado >= objetivo1)
 137 |             valor1 = (int)i;
 138 | 
 139 |         if (acumulado >= objetivo2)
 140 |         {
 141 |             valor2 = (int)i;
 142 |             break;
 143 |         }
 144 |     }
 145 | 
 146 |     if (valor1 < 0 || valor2 < 0)
 147 |         return 0.0L;
 148 | 
 149 |     return ((long double)valor1 + (long double)valor2) / 2.0L;
 150 | }
 151 | 
 152 | static void imprimir_moda(const Moda *moda)
 153 | {
 154 |     size_t i;
 155 |     size_t limite = moda->cantidad;
 156 | 
 157 |     if (limite > 10)
 158 |         limite = 10;
 159 | 
 160 |     printf("Moda                  : ");
 161 | 
 162 |     for (i = 0; i < limite; i++)
 163 |         printf("%s%d", (i == 0) ? "" : ", ", moda->valores[i]);
 164 | 
 165 |     if (moda->cantidad > limite)
 166 |         printf(", ...");
 167 | 
 168 |     printf(" (frecuencia %zu", moda->frecuencia);
 169 | 
 170 |     if (moda->cantidad > 1)
 171 |         printf(", %zu valores empatados", moda->cantidad);
 172 | 
 173 |     printf(")\n");
 174 | }
 175 | 
 176 | int main(int argc, char **argv)
 177 | {
 178 |     size_t n = (size_t)N_DEFECTO;
 179 |     uint8_t *datos;
 180 |     long double promedio;
 181 |     long double varianza;
 182 |     long double mediana;
 183 |     Moda moda;
 184 |     double inicio;
 185 |     double t_generacion;
 186 |     double t_promedio;
 187 |     double t_moda;
 188 |     double t_varianza;
 189 |     double t_mediana;
 190 |     double t_total;
 191 | 
 192 |     if (argc > 2)
 193 |     {
 194 |         uso(argv[0]);
 195 |         return 1;
 196 |     }
 197 | 
 198 |     if (argc == 2 && !leer_cantidad(argv[1], &n))
 199 |     {
 200 |         fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
 201 |         uso(argv[0]);
 202 |         return 1;
 203 |     }
 204 | 
 205 |     if (n > SIZE_MAX / sizeof(*datos))
 206 |     {
 207 |         fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
 208 |         return 1;
 209 |     }
 210 | 
 211 |     datos = (uint8_t *)malloc(n * sizeof(*datos));
 212 |     if (datos == NULL)
 213 |     {
 214 |         perror("malloc");
 215 |         return 1;
 216 |     }
 217 | 
 218 |     srand((unsigned)time(NULL));
 219 | 
 220 |     printf("=== PROGRAMA 7: ESTADISTICOS SECUENCIALES ===\n\n");
 221 |     printf("Cantidad de edades    : %zu\n", n);
 222 |     printf("Rango de edades       : %d a %d\n", EDAD_MIN, EDAD_MAX);
 223 |     printf("Memoria del arreglo   : %.2f MB\n",
 224 |            (double)(n * sizeof(*datos)) / (1024.0 * 1024.0));
 225 | 
 226 |     inicio = ahora();
 227 | 
 228 |     t_generacion = ahora();
 229 |     generar_edades(datos, n);
 230 |     t_generacion = ahora() - t_generacion;
 231 | 
 232 |     t_promedio = ahora();
 233 |     promedio = calcular_promedio(datos, n);
 234 |     t_promedio = ahora() - t_promedio;
 235 | 
 236 |     t_moda = ahora();
 237 |     calcular_moda(datos, n, &moda);
 238 |     t_moda = ahora() - t_moda;
 239 | 
 240 |     t_varianza = ahora();
 241 |     varianza = calcular_varianza(datos, n, promedio);
 242 |     t_varianza = ahora() - t_varianza;
 243 | 
 244 |     t_mediana = ahora();
 245 |     mediana = calcular_mediana(datos, n);
 246 |     t_mediana = ahora() - t_mediana;
 247 | 
 248 |     t_total = ahora() - inicio;
 249 | 
 250 |     printf("\n--- RESULTADOS ---\n");
 251 |     printf("Promedio              : %.6Lf\n", promedio);
 252 |     imprimir_moda(&moda);
 253 |     printf("Varianza              : %.6Lf\n", varianza);
 254 |     printf("Mediana               : %.6Lf\n", mediana);
 255 | 
 256 |     printf("\n--- TIEMPOS ---\n");
 257 |     printf("Generacion            : %.6f s\n", t_generacion);
 258 |     printf("Promedio              : %.6f s\n", t_promedio);
 259 |     printf("Moda                  : %.6f s\n", t_moda);
 260 |     printf("Varianza              : %.6f s\n", t_varianza);
 261 |     printf("Mediana               : %.6f s\n", t_mediana);
 262 |     printf("Total                 : %.6f s\n", t_total);
 263 | 
 264 |     free(datos);
 265 |     return 0;
 266 | }
```

## 2. Funciones propias

### `ahora()` — líneas 19–27

- **Propósito:** obtener el instante actual del reloj monotónico expresado en segundos de punto flotante.
- **Parámetros:** `void`, ninguno; declara localmente `struct timespec ts`.
- **Retorno:** `double` con `ts.tv_sec + ts.tv_nsec / 1e9`, o `0.0` si `clock_gettime` falla.
- **Papel concreto:** en `main` (226–248) marca el inicio de la parte medida y antes/después de cada una de las cinco etapas; las restas producen `t_generacion`, `t_promedio`, `t_moda`, `t_varianza`, `t_mediana` y `t_total`.

### `uso()` — líneas 29–36

- **Propósito:** escribir en `stderr` la sintaxis de invocación, la cantidad por defecto y el rango de edades.
- **Parámetros:** `const char *prog`, el nombre del programa (`argv[0]`).
- **Retorno:** `void`.
- **Papel concreto:** se llama en 194 cuando hay más de un argumento y en 201 cuando el argumento opcional no es válido, antes de devolver el código de error 1.

### `leer_cantidad()` — líneas 38–50

- **Propósito:** convertir el argumento opcional de la línea de comandos y comprobar que representa una cantidad usable.
- **Parámetros:** `const char *texto`, cadena a convertir; `size_t *cantidad`, puntero de salida donde se escribe el valor validado.
- **Retorno:** `int`: 1 si la conversión es válida, 0 en caso contrario.
- **Papel concreto:** en 198 convierte `argv[1]` con `strtoull(texto, &fin, 10)` y rechaza cadena vacía o con sufijo (`fin == texto || *fin != '\0'`), cero, guion inicial (`texto[0] == '-'`) y valores mayores que `SIZE_MAX`; el valor aceptado sustituye a los 130 000 000 por defecto.

### `generar_edades()` — líneas 52–58

- **Propósito:** llenar el arreglo con edades aleatorias uniformes de 1 a 100.
- **Parámetros:** `uint8_t *datos`, arreglo de salida; `size_t n`, número de edades a generar.
- **Retorno:** `void`; el resultado queda escrito en `datos`.
- **Papel concreto:** llamada en 229 con los 130 000 000 bytes reservados; cada posición recibe `(uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN)`, que cabe en un byte.

### `calcular_promedio()` — líneas 60–69

- **Propósito:** calcular la media aritmética de las edades.
- **Parámetros:** `const uint8_t *datos`, arreglo de solo lectura; `size_t n`, longitud del arreglo.
- **Retorno:** `long double` con `suma / n`, donde `suma` es un `uint64_t` acumulado en una pasada.
- **Papel concreto:** se ejecuta en 233; acumular en 64 bits evita desbordar con la suma máxima de 13 000 000 000 y la división en `long double` conserva decimales. Es O(n) en tiempo y O(1) en memoria extra.

### `calcular_moda()` — líneas 71–100

- **Propósito:** determinar la frecuencia máxima y todos los valores que la alcanzan, usando un histograma de 101 contadores.
- **Parámetros:** `const uint8_t *datos`, arreglo de entrada; `size_t n`, longitud; `Moda *moda`, estructura de salida con `frecuencia`, `cantidad` y `valores`.
- **Retorno:** `void`; el resultado se devuelve a través de `moda`.
- **Papel concreto:** llamada en 237; limpia el histograma con `memset`, cuenta `histograma[datos[i]]++`, busca el máximo y guarda las edades empatadas en `moda->valores`. No ordena los 130 millones de datos; es O(n + 100) en tiempo y O(100) en memoria adicional.

### `calcular_varianza()` — líneas 102–115

- **Propósito:** calcular la varianza poblacional Σ(x_i − promedio)² / n.
- **Parámetros:** `const uint8_t *datos`, arreglo de entrada; `size_t n`, longitud; `long double promedio`, media calculada antes.
- **Retorno:** `long double` con la suma de cuadrados dividida entre `n`.
- **Papel concreto:** se ejecuta en 241 y recibe `promedio` de `calcular_promedio`; usa `long double` para las diferencias fraccionarias y reduce el error de redondeo. Es O(n) en tiempo y O(1) en memoria extra.

### `calcular_mediana()` — líneas 117–150

- **Propósito:** obtener la mediana acumulando frecuencias de un histograma, sin ordenar los datos.
- **Parámetros:** `const uint8_t *datos`, arreglo de entrada; `size_t n`, longitud.
- **Retorno:** `long double` con el promedio de los dos valores centrales, o `0.0L` si no se localizan.
- **Papel concreto:** llamada en 245; calcula `objetivo1 = (n + 1) / 2` y `objetivo2 = (n + 2) / 2`, recorre las edades de 1 a 100 acumulando el histograma y devuelve `((long double)valor1 + valor2) / 2.0L`. Para 130 000 000 (par) las posiciones son 65 000 000 y 65 000 001. Es O(n + 100) en tiempo y O(100) en memoria adicional.

### `imprimir_moda()` — líneas 152–174

- **Propósito:** presentar la moda en una sola línea legible.
- **Parámetros:** `const Moda *moda`, resultado ya calculado.
- **Retorno:** `void`.
- **Papel concreto:** se invoca en 252 entre la impresión del promedio y la de la varianza; muestra como máximo 10 valores (`limite`), añade `, ...` si hay más, e informa de la frecuencia y del número de valores empatados.

### `main()` — líneas 176–266

- **Propósito:** punto de entrada: validar argumentos, reservar los datos, ejecutar y cronometrar cada etapa, imprimir los resultados y liberar recursos.
- **Parámetros:** `int argc`, número de argumentos; `char **argv`, vector de argumentos (`argv[1]` es la cantidad opcional).
- **Retorno:** `int`, 0 si termina correctamente y 1 si hay demasiados argumentos, cantidad inválida, desbordamiento de tamaño o fallo de `malloc`.
- **Papel concreto:** declara `n = N_DEFECTO` y las variables de tiempo; valida la línea de comandos (192–203), comprueba `n > SIZE_MAX / sizeof(*datos)` y reserva con `malloc` (205–216), inicializa `srand((unsigned)time(NULL))` (218), imprime la configuración (220–224) —incluida la memoria, calculada con divisor 1024×1024—, ejecuta generación y los cuatro estadísticos con sus mediciones (226–248), imprime resultados y tiempos (250–262) y termina con `free(datos)` (264).

## 3. Funciones del sistema

Lista completa de funciones y macros nativos que aparecen en el fuente una vez eliminados comentarios y cadenas.

### `printf()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en `stdout`.
- **Parámetros:** `const char *formato` y tantos argumentos como especificadores (`%s`, `%llu`, `%d`, `%zu`, `%Lf`, `%f`).
- **Retorno:** `int` con el número de caracteres escritos, negativo si hay error; no se comprueba.
- **Uso concreto:** líneas 160–173 de `imprimir_moda` y 220–262 de `main`: cabecera, configuración, memoria, resultados y tiempos.

### `fprintf()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un flujo arbitrario, aquí `stderr`.
- **Parámetros:** `FILE *flujo`, `const char *formato` y los argumentos del formato.
- **Retorno:** `int` con el número de caracteres escritos; no se comprueba.
- **Uso concreto:** líneas 31–35 en `uso()` (ayuda) y 200 y 207 en `main` (cantidad inválida y tamaño excesivo).

### `perror()`

- **Cabecera:** `<stdio.h>`.
- **Propósito:** emitir en `stderr` un mensaje seguido de la descripción del error actual de `errno`.
- **Parámetros:** `const char *mensaje`; en el código, `"malloc"`.
- **Retorno:** `void`.
- **Uso concreto:** línea 214, cuando `malloc` devuelve `NULL`, antes de devolver 1 desde `main`.

### `malloc()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** reservar un bloque de memoria dinámica.
- **Parámetros:** `size_t` con el tamaño en bytes; aquí `n * sizeof(*datos)`.
- **Retorno:** `void *` al bloque reservado, o `NULL` si falla; se convierte a `uint8_t *`.
- **Uso concreto:** línea 211 reserva el arreglo de 130 000 000 edades de un byte; la línea 212 comprueba el resultado.

### `free()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** liberar un bloque obtenido con `malloc`.
- **Parámetros:** `void *` con la dirección del bloque, aquí `datos`.
- **Retorno:** `void`.
- **Uso concreto:** línea 264, liberación final del arreglo en `main`.

### `rand()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** producir el siguiente número pseudoaleatorio de la secuencia.
- **Parámetros:** ninguno.
- **Retorno:** `int` entre 0 y `RAND_MAX`.
- **Uso concreto:** línea 57 de `generar_edades`; `rand() % 100 + 1` genera edades del 1 al 100.

### `srand()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** fijar la semilla de la secuencia pseudoaleatoria.
- **Parámetros:** `unsigned int` con la semilla; aquí `(unsigned)time(NULL)`.
- **Retorno:** `void`.
- **Uso concreto:** línea 218, una única vez al comienzo de `main`, de modo que cada ejecución use edades distintas.

### `strtoull()`

- **Cabecera:** `<stdlib.h>`.
- **Propósito:** convertir una cadena a `unsigned long long` indicando dónde terminó la conversión.
- **Parámetros:** `const char *texto`, `char **fin` (`&fin`) e `int base` (10).
- **Retorno:** `unsigned long long` con el valor convertido.
- **Uso concreto:** línea 43 de `leer_cantidad`; junto con `fin` valida que la cadena sea completamente numérica, mayor que cero, no negativa y menor o igual que `SIZE_MAX`.

### `memset()`

- **Cabecera:** `<string.h>`.
- **Propósito:** rellenar un bloque de memoria con un byte dado.
- **Parámetros:** `void *destino`, `int valor` (0) y `size_t longitud` (`sizeof(histograma)`).
- **Retorno:** `void *` igual a `destino`; se ignora.
- **Uso concreto:** líneas 77 y 127 dejan a cero los 101 contadores del histograma en `calcular_moda` y `calcular_mediana`.

### `clock_gettime()`

- **Cabecera:** `<time.h>` (interfaz POSIX).
- **Propósito:** leer la hora actual de un reloj indicado.
- **Parámetros:** `clockid_t id` (`CLOCK_MONOTONIC`) y `struct timespec *tp` (`&ts`).
- **Retorno:** `int`, 0 si tiene éxito y -1 si falla.
- **Uso concreto:** línea 23 de `ahora()`; el retorno se comprueba y `tv_sec` más `tv_nsec / 1e9` se convierte a segundos para medir las etapas.

### `time()`

- **Cabecera:** `<time.h>`.
- **Propósito:** obtener la hora actual en segundos desde el epoch.
- **Parámetros:** `time_t *tip`; aquí `NULL` porque no se necesita almacenar la hora por separado.
- **Retorno:** `time_t` con los segundos, o -1 si falla.
- **Uso concreto:** línea 218, `(unsigned)time(NULL)` se pasa a `srand` como semilla.

### `SIZE_MAX()` (macro)

- **Cabecera:** `<stdint.h>`.
- **Propósito:** representar el mayor valor posible de `size_t`.
- **Parámetros:** ninguno; es una constante, se escribe `SIZE_MAX` sin paréntesis.
- **Retorno:** no aplica; se expande al valor máximo de `size_t`.
- **Uso concreto:** línea 45 limita la cantidad aceptada por `leer_cantidad` y línea 205 evita que `n * sizeof(*datos)` desborde antes de `malloc`.

### `CLOCK_MONOTONIC()` (macro)

- **Cabecera:** `<time.h>`.
- **Propósito:** identificar el reloj monotónico del sistema, que no retrocede ni se ajusta por cambios de hora.
- **Parámetros:** ninguno; se usa como identificador, sin paréntesis.
- **Retorno:** no aplica; se expande a un valor de `clockid_t`.
- **Uso concreto:** línea 23, primer argumento de `clock_gettime` dentro de `ahora()`.

### `NULL()` (macro)

- **Cabecera:** `<stdlib.h>` (también lo definen `<stdio.h>` y `<stddef.h>`).
- **Propósito:** representar un puntero nulo.
- **Parámetros:** ninguno; se usa como identificador, sin paréntesis.
- **Retorno:** no aplica; se expande a un puntero nulo.
- **Uso concreto:** línea 40 inicializa `fin`, línea 212 detecta el fallo de `malloc` y línea 218 se pasa a `time` para ignorar el puntero de salida.

El operador `sizeof` y los tipos `size_t`, `uint8_t`, `uint64_t` y `struct timespec` también aparecen en el código; son construcciones y tipos del lenguaje, no funciones ni macros.
