# Programa 8 — Código y referencia de funciones

Copia exacta de `programs/program-8.c` (454 líneas). Este documenté es autónomo.

## 1. Código completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <stdint.h>
   4 | #include <string.h>
   5 | #include <time.h>
   6 | #include <pthread.h>
   7 | #include <unistd.h>
   8 | 
   9 | #define N_DEFECTO 130000000ULL
  10 | #define EDAD_MIN 1
  11 | #define EDAD_MAX 100
  12 | #define NUM_EDADES 101
  13 | #define MAX_HILOS 16
  14 | 
  15 | #define RESET  "\033[0m"
  16 | #define VERDE  "\033[32m"
  17 | #define AMARILLO "\033[33m"
  18 | 
  19 | typedef enum {
  20 |     FASE_PROMEDIO = 0,
  21 |     FASE_MODA,
  22 |     FASE_VARIANZA,
  23 |     FASE_MEDIANA,
  24 |     NUM_FASES
  25 | } Fase;
  26 | 
  27 | typedef struct {
  28 |     size_t frecuencia[NUM_EDADES];
  29 | } Histograma;
  30 | 
  31 | typedef struct {
  32 |     int id;
  33 |     uint8_t *datos;
  34 |     size_t inicio;
  35 |     size_t fin;
  36 |     Fase fase;
  37 |     long double suma;
  38 |     long double suma_cuad;
  39 |     Histograma histo;
  40 |     double tiempo;
  41 | } Tarea;
  42 | 
  43 | typedef struct {
  44 |     long double promedio;
  45 |     long double varianza;
  46 |     long double mediana;
  47 |     size_t moda;
  48 |     size_t frecuencia_moda;
  49 | } Resultados;
  50 | 
  51 | /* Instante actual en segundos (reloj monotonic) */
  52 | static double ahora(void) {
  53 |     struct timespec ts;
  54 | 
  55 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
  56 |         return 0.0;
  57 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
  58 | }
  59 | 
  60 | static void uso(const char *prog) {
  61 |     fprintf(stderr,
  62 |             "Uso: %s [cantidad] [hilos]\n"
  63 |             "  cantidad por defecto: %llu edades\n"
  64 |             "  hilos por defecto: los nucleos disponibles (maximo %d)\n",
  65 |             prog, (unsigned long long)N_DEFECTO, MAX_HILOS);
  66 | }
  67 | 
  68 | /* Parsea un numero entero positivo */
  69 | static int leer_numero(const char *texto, size_t *valor) {
  70 |     char *fin = NULL;
  71 |     unsigned long long numero;
  72 | 
  73 |     numero = strtoull(texto, &fin, 10);
  74 |     if (fin == texto || *fin != '\0' || numero == 0 || texto[0] == '-' ||
  75 |         numero > (unsigned long long)SIZE_MAX)
  76 |         return 0;
  77 |     *valor = (size_t)numero;
  78 |     return 1;
  79 | }
  80 | 
  81 | /* Genera edades aleatorias entre EDAD_MIN y EDAD_MAX */
  82 | static void generar_edades(uint8_t *datos, size_t n) {
  83 |     size_t i;
  84 | 
  85 |     for (i = 0; i < n; i++)
  86 |         datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
  87 | }
  88 | 
  89 | /* -------------------------- version secuencial -------------------------- */
  90 | 
  91 | static long double promedio_secuencial(const uint8_t *datos, size_t n) {
  92 |     uint64_t suma = 0;
  93 |     size_t i;
  94 | 
  95 |     for (i = 0; i < n; i++)
  96 |         suma += datos[i];
  97 |     return (long double)suma / (long double)n;
  98 | }
  99 | 
 100 | static void moda_secuencial(const uint8_t *datos, size_t n,
 101 |                             size_t *moda, size_t *frecuencia) {
 102 |     size_t histo[NUM_EDADES];
 103 |     size_t i;
 104 | 
 105 |     memset(histo, 0, sizeof(histo));
 106 |     for (i = 0; i < n; i++)
 107 |         histo[datos[i]]++;
 108 |     *moda = EDAD_MIN;
 109 |     *frecuencia = 0;
 110 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 111 |         if (histo[i] > *frecuencia) {
 112 |             *frecuencia = histo[i];
 113 |             *moda = i;
 114 |         }
 115 |     }
 116 | }
 117 | 
 118 | static long double varianza_secuencial(const uint8_t *datos, size_t n,
 119 |                                        long double promedio) {
 120 |     long double suma = 0.0L;
 121 |     size_t i;
 122 | 
 123 |     for (i = 0; i < n; i++) {
 124 |         long double d = (long double)datos[i] - promedio;
 125 |         suma += d * d;
 126 |     }
 127 |     return suma / (long double)n;
 128 | }
 129 | 
 130 | static long double mediana_secuencial(const uint8_t *datos, size_t n) {
 131 |     size_t histo[NUM_EDADES];
 132 |     size_t objetivo1 = (n + 1) / 2;
 133 |     size_t objetivo2 = (n + 2) / 2;
 134 |     size_t acumulado = 0;
 135 |     size_t i;
 136 |     long double v1 = -1.0L;
 137 |     long double v2 = -1.0L;
 138 | 
 139 |     memset(histo, 0, sizeof(histo));
 140 |     for (i = 0; i < n; i++)
 141 |         histo[datos[i]]++;
 142 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 143 |         acumulado += histo[i];
 144 |         if (v1 < 0.0L && acumulado >= objetivo1)
 145 |             v1 = (long double)i;
 146 |         if (acumulado >= objetivo2) {
 147 |             v2 = (long double)i;
 148 |             break;
 149 |         }
 150 |     }
 151 |     return (v1 + v2) / 2.0L;
 152 | }
 153 | 
 154 | /* -------------------------- version paralela --------------------------- */
 155 | 
 156 | /* Cada hilo procesa solo su rango y la fase indicada */
 157 | static void *trabajar(void *arg) {
 158 |     Tarea *t = (Tarea *)arg;
 159 |     size_t i;
 160 |     double inicio = ahora();
 161 | 
 162 |     t->suma = 0.0L;
 163 |     t->suma_cuad = 0.0L;
 164 |     memset(&t->histo, 0, sizeof(t->histo));
 165 | 
 166 |     for (i = t->inicio; i < t->fin; i++) {
 167 |         uint8_t edad = t->datos[i];
 168 |         switch (t->fase) {
 169 |             case FASE_PROMEDIO:
 170 |                 t->suma += (long double)edad;
 171 |                 break;
 172 |             case FASE_MODA:
 173 |             case FASE_MEDIANA:
 174 |                 t->histo.frecuencia[edad]++;
 175 |                 break;
 176 |             case FASE_VARIANZA:
 177 |                 break;
 178 |             default:
 179 |                 break;
 180 |         }
 181 |     }
 182 |     t->tiempo = ahora() - inicio;
 183 |     return NULL;
 184 | }
 185 | 
 186 | /* Fase de varianza: necesita el promedio ya calculado */
 187 | static void *trabajar_varianza(void *arg) {
 188 |     Tarea *t = (Tarea *)arg;
 189 |     size_t i;
 190 |     double inicio = ahora();
 191 | 
 192 |     t->suma_cuad = 0.0L;
 193 |     /* El promedio global se guarda temporalmente en t->suma */
 194 |     for (i = t->inicio; i < t->fin; i++) {
 195 |         long double d = (long double)t->datos[i] - t->suma;
 196 |         t->suma_cuad += d * d;
 197 |     }
 198 |     t->tiempo = ahora() - inicio;
 199 |     return NULL;
 200 | }
 201 | 
 202 | /* Lanza y espera los hilos de una fase; guarda el tiempo de cada uno */
 203 | static void ejecutar_fase(Tarea *tareas, int nhilos, Fase fase,
 204 |                           double tiempos[NUM_FASES][MAX_HILOS]) {
 205 |     pthread_t hilos[MAX_HILOS];
 206 |     int i;
 207 | 
 208 |     for (i = 0; i < nhilos; i++) {
 209 |         tareas[i].fase = fase;
 210 |         if (fase == FASE_VARIANZA)
 211 |             pthread_create(&hilos[i], NULL, trabajar_varianza, &tareas[i]);
 212 |         else
 213 |             pthread_create(&hilos[i], NULL, trabajar, &tareas[i]);
 214 |     }
 215 |     for (i = 0; i < nhilos; i++) {
 216 |         pthread_join(hilos[i], NULL);
 217 |         tiempos[fase][i] = tareas[i].tiempo;
 218 |     }
 219 | }
 220 | 
 221 | /* Reduce los histogramas parciales en uno solo */
 222 | static void reducir_histograma(const Tarea *tareas, int nhilos, Histograma *total) {
 223 |     int h, i;
 224 | 
 225 |     memset(total, 0, sizeof(*total));
 226 |     for (h = 0; h < nhilos; h++) {
 227 |         for (i = EDAD_MIN; i <= EDAD_MAX; i++)
 228 |             total->frecuencia[i] += tareas[h].histo.frecuencia[i];
 229 |     }
 230 | }
 231 | 
 232 | static long double reducir_suma(const Tarea *tareas, int nhilos, size_t n) {
 233 |     long double total = 0.0L;
 234 |     int i;
 235 | 
 236 |     for (i = 0; i < nhilos; i++)
 237 |         total += tareas[i].suma;
 238 |     return total / (long double)n;
 239 | }
 240 | 
 241 | static long double reducir_varianza(const Tarea *tareas, int nhilos, size_t n) {
 242 |     long double total = 0.0L;
 243 |     int i;
 244 | 
 245 |     for (i = 0; i < nhilos; i++)
 246 |         total += tareas[i].suma_cuad;
 247 |     return total / (long double)n;
 248 | }
 249 | 
 250 | static size_t reducir_moda(const Histograma *histo) {
 251 |     size_t mejor = EDAD_MIN;
 252 |     size_t frecuencia = 0;
 253 |     size_t i;
 254 | 
 255 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 256 |         if (histo->frecuencia[i] > frecuencia) {
 257 |             frecuencia = histo->frecuencia[i];
 258 |             mejor = i;
 259 |         }
 260 |     }
 261 |     return mejor;
 262 | }
 263 | 
 264 | static long double reducir_mediana(const Histograma *histo, size_t n) {
 265 |     size_t objetivo1 = (n + 1) / 2;
 266 |     size_t objetivo2 = (n + 2) / 2;
 267 |     size_t acumulado = 0;
 268 |     size_t i;
 269 |     long double v1 = -1.0L;
 270 |     long double v2 = -1.0L;
 271 | 
 272 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 273 |         acumulado += histo->frecuencia[i];
 274 |         if (v1 < 0.0L && acumulado >= objetivo1)
 275 |             v1 = (long double)i;
 276 |         if (acumulado >= objetivo2) {
 277 |             v2 = (long double)i;
 278 |             break;
 279 |         }
 280 |     }
 281 |     return (v1 + v2) / 2.0L;
 282 | }
 283 | 
 284 | /* Frecuencia de la moda calculada a partir del histograma reducido */
 285 | static size_t frecuencia_de_moda(const Histograma *histo, size_t moda) {
 286 |     return histo->frecuencia[moda];
 287 | }
 288 | 
 289 | /* Imprime la tabla de tiempos por hilo y fase */
 290 | static void imprimir_tiempos(const double tiempos[NUM_FASES][MAX_HILOS], int nhilos) {
 291 |     const char *nombres[NUM_FASES] = { "Promedio", "Moda", "Varianza", "Mediana" };
 292 |     int f, i;
 293 | 
 294 |     printf("\n%-8s", "Hilo");
 295 |     for (f = 0; f < NUM_FASES; f++)
 296 |         printf(" %10s", nombres[f]);
 297 |     printf("\n------------------------------------------------------------\n");
 298 | 
 299 |     for (i = 0; i < nhilos; i++) {
 300 |         printf("%-8d", i);
 301 |         for (f = 0; f < NUM_FASES; f++)
 302 |             printf(" %10.4f", tiempos[f][i]);
 303 |         printf("\n");
 304 |     }
 305 | }
 306 | 
 307 | /* Compara ambos resultados y devuelve 1 si coinciden */
 308 | static int coinciden(const Resultados *a, const Resultados *b) {
 309 |     long double d1 = a->promedio - b->promedio;
 310 |     long double d2 = a->varianza - b->varianza;
 311 |     long double d3 = a->mediana - b->mediana;
 312 | 
 313 |     if (d1 < 0.0L) d1 = -d1;
 314 |     if (d2 < 0.0L) d2 = -d2;
 315 |     if (d3 < 0.0L) d3 = -d3;
 316 |     return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
 317 |            a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
 318 | }
 319 | 
 320 | int main(int argc, char **argv) {
 321 |     size_t n = (size_t)N_DEFECTO;
 322 |     size_t nhilos_tmp;
 323 |     int nhilos;
 324 |     uint8_t *datos;
 325 |     Tarea tareas[MAX_HILOS];
 326 |     double tiempos[NUM_FASES][MAX_HILOS];
 327 |     double inicio, generacion, t_sec, t_par;
 328 |     long double tamanio;
 329 |     Resultados sec, par;
 330 |     Histograma histo;
 331 |     int i;
 332 | 
 333 |     nhilos = (int)sysconf(_SC_NPROCESSORS_ONLN);
 334 |     if (nhilos < 1)
 335 |         nhilos = 1;
 336 |     if (nhilos > MAX_HILOS)
 337 |         nhilos = MAX_HILOS;
 338 | 
 339 |     if (argc > 3) {
 340 |         uso(argv[0]);
 341 |         return 1;
 342 |     }
 343 |     if (argc >= 2 && !leer_numero(argv[1], &n)) {
 344 |         fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
 345 |         uso(argv[0]);
 346 |         return 1;
 347 |     }
 348 |     if (argc == 3 && !leer_numero(argv[2], &nhilos_tmp)) {
 349 |         fprintf(stderr, "Numero de hilos invalido: %s\n", argv[2]);
 350 |         uso(argv[0]);
 351 |         return 1;
 352 |     }
 353 |     if (argc == 3) {
 354 |         if (nhilos_tmp < 1 || nhilos_tmp > MAX_HILOS) {
 355 |             fprintf(stderr, "Los hilos deben estar entre 1 y %d\n", MAX_HILOS);
 356 |             return 1;
 357 |         }
 358 |         nhilos = (int)nhilos_tmp;
 359 |     }
 360 | 
 361 |     if (n > SIZE_MAX / sizeof(*datos)) {
 362 |         fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
 363 |         return 1;
 364 |     }
 365 | 
 366 |     datos = (uint8_t *)malloc(n * sizeof(*datos));
 367 |     if (datos == NULL) {
 368 |         perror("malloc");
 369 |         return 1;
 370 |     }
 371 | 
 372 |     srand((unsigned)time(NULL));
 373 |     printf("=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===\n\n");
 374 |     printf("Cantidad de edades : %zu\n", n);
 375 |     printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
 376 |     printf("Hilos              : %d\n", nhilos);
 377 |     tamanio = (long double)(n * sizeof(*datos)) / (1024.0L * 1024.0L);
 378 |     printf("Memoria del arreglo: %.2Lf MiB\n\n", tamanio);
 379 | 
 380 |     inicio = ahora();
 381 |     generar_edades(datos, n);
 382 |     generacion = ahora() - inicio;
 383 |     printf("Generacion         : %.4f s\n", generacion);
 384 | 
 385 |     /* ------------------------ secuencial ------------------------ */
 386 |     inicio = ahora();
 387 |     sec.promedio = promedio_secuencial(datos, n);
 388 |     moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
 389 |     sec.varianza = varianza_secuencial(datos, n, sec.promedio);
 390 |     sec.mediana = mediana_secuencial(datos, n);
 391 |     t_sec = ahora() - inicio;
 392 | 
 393 |     printf("\n--- RESULTADOS SECUENCIALES ---\n");
 394 |     printf("Promedio           : %.6Lf\n", sec.promedio);
 395 |     printf("Moda               : %zu (frecuencia %zu)\n", sec.moda, sec.frecuencia_moda);
 396 |     printf("Varianza           : %.6Lf\n", sec.varianza);
 397 |     printf("Mediana            : %.6Lf\n", sec.mediana);
 398 |     printf("Tiempo secuencial  : %.4f s\n", t_sec);
 399 | 
 400 |     /* ------------------------- paralelo ------------------------- */
 401 |     for (i = 0; i < nhilos; i++) {
 402 |         size_t inicio_rango = (n / (size_t)nhilos) * (size_t)i +
 403 |                               (size_t)i * (n % (size_t)nhilos) / (size_t)nhilos;
 404 |         size_t fin_rango = (n / (size_t)nhilos) * (size_t)(i + 1) +
 405 |                            (size_t)(i + 1) * (n % (size_t)nhilos) / (size_t)nhilos;
 406 |         tareas[i].id = i;
 407 |         tareas[i].datos = datos;
 408 |         tareas[i].inicio = inicio_rango;
 409 |         tareas[i].fin = fin_rango;
 410 |         tareas[i].tiempo = 0.0;
 411 |     }
 412 | 
 413 |     inicio = ahora();
 414 | 
 415 |     ejecutar_fase(tareas, nhilos, FASE_PROMEDIO, tiempos);
 416 |     par.promedio = reducir_suma(tareas, nhilos, n);
 417 | 
 418 |     ejecutar_fase(tareas, nhilos, FASE_MODA, tiempos);
 419 |     reducir_histograma(tareas, nhilos, &histo);
 420 |     par.moda = reducir_moda(&histo);
 421 |     par.frecuencia_moda = frecuencia_de_moda(&histo, par.moda);
 422 | 
 423 |     for (i = 0; i < nhilos; i++)
 424 |         tareas[i].suma = par.promedio; /* el promedio global para la varianza */
 425 |     ejecutar_fase(tareas, nhilos, FASE_VARIANZA, tiempos);
 426 |     par.varianza = reducir_varianza(tareas, nhilos, n);
 427 | 
 428 |     ejecutar_fase(tareas, nhilos, FASE_MEDIANA, tiempos);
 429 |     reducir_histograma(tareas, nhilos, &histo);
 430 |     par.mediana = reducir_mediana(&histo, n);
 431 | 
 432 |     t_par = ahora() - inicio;
 433 | 
 434 |     printf("\n--- RESULTADOS PARALELOS ---\n");
 435 |     printf("Promedio           : %.6Lf\n", par.promedio);
 436 |     printf("Moda               : %zu (frecuencia %zu)\n", par.moda, par.frecuencia_moda);
 437 |     printf("Varianza           : %.6Lf\n", par.varianza);
 438 |     printf("Mediana            : %.6Lf\n", par.mediana);
 439 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 440 | 
 441 |     imprimir_tiempos(tiempos, nhilos);
 442 | 
 443 |     printf("\n--- COMPARACION ---\n");
 444 |     printf("Secuencial         : %.4f s\n", t_sec);
 445 |     printf("Paralelo           : %.4f s\n", t_par);
 446 |     if (t_par > 0.0)
 447 |         printf("Aceleracion        : %.2fx %s\n", t_sec / t_par,
 448 |                t_sec / t_par > 1.0 ? VERDE "(mas rapido)" RESET : AMARILLO "(mas lento)" RESET);
 449 |     printf("Resultados         : %s\n",
 450 |            coinciden(&sec, &par) ? VERDE "coinciden" RESET : AMARILLO "difieren" RESET);
 451 | 
 452 |     free(datos);
 453 |     return 0;
 454 | }
```

## 2. Funciones propias

#### `ahora()`

- **Línea de inicio:** 52
- **Propósito:** obtener el instante actual del reloj monotónico en segundos como número de punto flotante.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `double` — segundos desde un origen arbitrario y estable; devuelve `0.0` si `clock_gettime` falla.
- **Papel concreto en el programa:** es la base de todas las mediciones: generación, bloque secuencial, bloque paralelo y el tiempo interno de cada hilo en `trabajar` y `trabajar_varianza`.

#### `uso()`

- **Línea de inicio:** 60
- **Propósito:** imprimir en `stderr` la ayuda de invocacion del programa.
- **Parámetros:** `const char *prog` — nombre del ejecutable, que se inserta en el mensaje.
- **Valor de retorno:** `void` — no devuelve valor.
- **Papel concreto en el programa:** se llama desde `main` cuando hay mas de tres argumentos o cuando la cantidad o el número de hilos no son validos.

#### `leer_numero()`

- **Línea de inicio:** 69
- **Propósito:** convertir una cadena decimal en un `size_t` positivo con validación estricta.
- **Parámetros:** `const char *texto` — cadena a convertir; `size_t *valor` — destino del valor ya convertido.
- **Valor de retorno:** `int` — `1` si la cadena es valida y `0` si esta vacia, tiene caracteres sobrantes, es cero, negativa o excede `SIZE_MAX`.
- **Papel concreto en el programa:** valida los dos argumentos opcionales de `main` (`cantidad` y `hilos`) antes de usarlos.

#### `generar_edades()`

- **Línea de inicio:** 82
- **Propósito:** llenar el arreglo con edades aleatorias uniformes entre 1 y 100.
- **Parámetros:** `uint8_t *datos` — arreglo destino; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `void` — el resultado queda escrito en `datos`.
- **Papel concreto en el programa:** ejecuta la etapa de generación cronometrada en `main` (líneas 380-383), antes de que empiecen las comparaciones.

#### `promedio_secuencial()`

- **Línea de inicio:** 91
- **Propósito:** calcular la media aritmetica de las edades en una sola pasada.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `long double` — promedio de los `n` valores.
- **Papel concreto en el programa:** produce la referencia secuencial del promedio en `main` (línea 387); acumula en `uint64_t` y divide ya en `long double`.

#### `moda_secuencial()`

- **Línea de inicio:** 100
- **Propósito:** encontrar la edad mas frecuente mediante un histograma de 101 contadores.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad; `size_t *moda` y `size_t *frecuencia` — salidas.
- **Valor de retorno:** `void` — devuelve la moda y su frecuencia a traves de los punteros.
- **Papel concreto en el programa:** referencia secuencial de la moda (línea 388); no ordena los datos y recorre las edades de 1 a 100 en orden creciente.

#### `varianza_secuencial()`

- **Línea de inicio:** 118
- **Propósito:** calcular la varianza poblacional como promedio de las diferencias al cuadrado respecto de la media.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad; `long double promedio` — media ya calculada.
- **Valor de retorno:** `long double` — varianza de los datos.
- **Papel concreto en el programa:** referencia secuencial de la varianza (línea 389); recibe el promedio secuencial para no recalcularlo.

#### `mediana_secuencial()`

- **Línea de inicio:** 130
- **Propósito:** obtener la mediana acumulando el histograma hasta las posiciones centrales.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** referencia secuencial de la mediana (línea 390); usa los objetivos `(n+1)/2` y `(n+2)/2` sin ordenar el arreglo.

#### `trabajar()`

- **Línea de inicio:** 157
- **Propósito:** cuerpo generico de los hilos de las fases de promedio, moda y mediana.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; contiene el rango, la fase y los acumuladores del hilo.
- **Valor de retorno:** `void *` — siempre `NULL`; los resultados se dejan en la estructura `Tarea`.
- **Papel concreto en el programa:** pone a cero su suma y su histograma, recorre solo `[inicio, fin)` y segun la fase acumula la suma o incrementa el contador de la edad; cronometra su propia trabajo.

#### `trabajar_varianza()`

- **Línea de inicio:** 187
- **Propósito:** cuerpo especifico de los hilos de la fase de varianza.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; `t->suma` contiene el promedio global calculado en la fase anterior.
- **Valor de retorno:** `void *` — siempre `NULL`; deja la suma de cuadrados en `t->suma_cuad`.
- **Papel concreto en el programa:** resuelve la dependencia de la varianza respecto del promedio global sin necesidad de sincronización durante la fase; también mide su propio tiempo.

#### `ejecutar_fase()`

- **Línea de inicio:** 203
- **Propósito:** lanzar `nhilos` hilos para una fase, esperar a todos y guardar el tiempo de cada uno.
- **Parámetros:** `Tarea *tareas` — vector de tareas; `int nhilos` — número de hilos; `Fase fase` — fase a ejecutar; `double tiempos[NUM_FASES][MAX_HILOS]` — tabla de tiempos.
- **Valor de retorno:** `void` — no devuelve valor; actualiza `tiempos[fase][i]`.
- **Papel concreto en el programa:** centraliza `pthread_create` y `pthread_join`; elige `trabajar` o `trabajar_varianza` segun la fase y garantiza que las reducciones empiecen solo después de que todos los hilos terminaron.

#### `reducir_histograma()`

- **Línea de inicio:** 222
- **Propósito:** sumar los histogramas parciales de todos los hilos en un histograma global de 101 contadores.
- **Parámetros:** `const Tarea *tareas` — vector de tareas con sus histogramas; `int nhilos` — número de hilos; `Histograma *total` — histograma reducido de salida.
- **Valor de retorno:** `void` — el resultado queda en `total`.
- **Papel concreto en el programa:** se usa dos veces en `main`: antes de `reducir_moda` (línea 419) y antes de `reducir_mediana` (línea 429).

#### `reducir_suma()`

- **Línea de inicio:** 232
- **Propósito:** sumar las contribuciones parciales y dividir entre `n` para obtener el promedio global.
- **Parámetros:** `const Tarea *tareas` — sumas parciales; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio paralelo.
- **Papel concreto en el programa:** cierra la fase de promedio en `main` (línea 416) y entrega el valor que después se copiara a los hilos de la varianza.

#### `reducir_varianza()`

- **Línea de inicio:** 241
- **Propósito:** sumar las sumas de cuadrados parciales y dividir entre `n`.
- **Parámetros:** `const Tarea *tareas` — valores `suma_cuad` de cada hilo; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — varianza paralela.
- **Papel concreto en el programa:** produce la varianza del bloque paralelo en la línea 426 de `main`.

#### `reducir_moda()`

- **Línea de inicio:** 250
- **Propósito:** buscar la edad con la frecuencia maxima dentro del histograma ya reducido.
- **Parámetros:** `const Histograma *histo` — histograma global.
- **Valor de retorno:** `size_t` — edad que actua como moda.
- **Papel concreto en el programa:** determina la moda paralela en la línea 420; la comparación estricta hace que un empate se resuelva por la edad menor.

#### `reducir_mediana()`

- **Línea de inicio:** 264
- **Propósito:** localizar los dos valores centrales recorriendo el histograma acumulado.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** determina la mediana paralela en la línea 430 sin ordenar los 130 millones de edades.

#### `frecuencia_de_moda()`

- **Línea de inicio:** 285
- **Propósito:** consultar cuantas veces aparece la moda en el histograma reducido.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t moda` — edad ya elegida.
- **Valor de retorno:** `size_t` — frecuencia de esa edad.
- **Papel concreto en el programa:** completa el resultado paralelo de la moda en la línea 421 para poder compararlo con el secuencial.

#### `imprimir_tiempos()`

- **Línea de inicio:** 290
- **Propósito:** mostrar la tabla de tiempos de cada hilo en cada una de las cuatro fases.
- **Parámetros:** `const double tiempos[NUM_FASES][MAX_HILOS]` — tabla llenada por `ejecutar_fase`; `int nhilos` — número de filas.
- **Valor de retorno:** `void` — no devuelve valor; imprime por salida estandar.
- **Papel concreto en el programa:** cumple la exigencia de mostrar el tiempo por hilo o núcleo; se invoca en la línea 441 de `main`.

#### `coinciden()`

- **Línea de inicio:** 308
- **Propósito:** comparar los resultados secuencial y paralelo con una tolerancia numerica.
- **Parámetros:** `const Resultados *a` — resultados secuenciales; `const Resultados *b` — resultados paralelos.
- **Valor de retorno:** `int` — `1` si coinciden y `0` si difieren.
- **Papel concreto en el programa:** decide la última línea de la salida (líneas 449-450); promedio, varianza y mediana se comparan con tolerancia `1e-6`, moda y frecuencia de forma exacta.

#### `main()`

- **Línea de inicio:** 320
- **Propósito:** punto de entrada: configurar, validar, generar, calcular en las dos versiones, medir, comparar y liberar.
- **Parámetros:** `int argc` — número de argumentos; `char **argv` — vector de argumentos.
- **Valor de retorno:** `int` — `0` si termina correctamente y `1` ante argumentos, cantidad o memoria invalidos.
- **Papel concreto en el programa:** detecta los núcleos con `sysconf`, reparte los rangos continuos entre los hilos (líneas 401-411), ejecuta las cuatro fases con sus reducciones (415-430), imprime la comparación y libera el arreglo.

## 3. Funciones del sistema

#### `clock_gettime()`

- **Cabecera requerida:** `<time.h>` (interfaz POSIX; requiere `CLOCK_MONOTONIC`).
- **Propósito:** leer el instante actual de un reloj del sistema con resolución de nanosegundos.
- **Parámetros:** `clockid_t id` — identificador del reloj, aquí `CLOCK_MONOTONIC`; `struct timespec *tp` — destino con los campos `tv_sec` y `tv_nsec`.
- **Valor de retorno:** `int` — `0` si tiene exito y `-1` en caso de error.
- **Uso concreto en este programa:** línea 55, dentro de `ahora()`; se comprueba el retorno y se convierten segundos y nanosegundos a `double`.

#### `fprintf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un flujo arbitrario, aquí la salida de error estandar.
- **Parámetros:** `FILE *flujo` (`stderr`), `const char *formato` y los argumentos que consume el formato.
- **Valor de retorno:** `int` — número de caracteres escritos, o negativo si falla; se ignora.
- **Uso concreto en este programa:** líneas 61-65 en `uso()` y líneas 344, 349, 355 y 362 de `main` para los mensajes de error.

#### `free()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** devolver al asignador la memoria reservada dinamicamente.
- **Parámetros:** `void *puntero` — bloque a liberar, aquí `datos`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 452, al final de `main`, después de haber impreso todos los resultados.

#### `malloc()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** reservar un bloque contiguo de memoria de `n` bytes para el arreglo de edades.
- **Parámetros:** `size_t tamano` — número de bytes, aquí `n * sizeof(*datos)`.
- **Valor de retorno:** `void *` — puntero al bloque, convertible a `uint8_t *`, o `NULL` si falla.
- **Uso concreto en este programa:** línea 366 de `main`; el resultado se comprueba en la línea 367 antes de seguir.

#### `memset()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** rellenar un bloque de memoria con un byte constante, usado aquí para poner contadores a cero.
- **Parámetros:** `void *destino` — histograma; `int valor` — `0`; `size_t longitud` — `sizeof` del histograma.
- **Valor de retorno:** `void *` — el mismo `destino`; se ignora.
- **Uso concreto en este programa:** líneas 105 y 139 (histogramas secuenciales), 164 (histograma de cada hilo) y 225 (histograma reducido).

#### `perror()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` un mensaje seguido de la descripción del error actual de `errno`.
- **Parámetros:** `const char *mensaje` — texto previo, aquí `"malloc"`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 368: informa de que la reserva del arreglo fallo y después `main` devuelve `1`.

#### `printf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en la salida estandar.
- **Parámetros:** `const char *formato` y los argumentos de cada especificador (`%d`, `%zu`, `%llu`, `%s`, `%f`, `%Lf`).
- **Valor de retorno:** `int` — número de caracteres escritos; se ignora.
- **Uso concreto en este programa:** líneas 294-304 de `imprimir_tiempos` y líneas 373-383, 393-398, 434-439 y 443-450 de `main`.

#### `pthread_create()`

- **Cabecera requerida:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** crear un nuevo hilo que empieza ejecutando una función.
- **Parámetros:** `pthread_t *hilo` — identificador de salida; `const pthread_attr_t *attr` — atributos, aquí `NULL`; `void *(*start)(void *)` — rutina; `void *arg` — argumento, aquí `&tareas[i]`.
- **Valor de retorno:** `int` — `0` si se crea, o un código de error.
- **Uso concreto en este programa:** líneas 211 y 213 de `ejecutar_fase`: segun la fase lanza `trabajar_varianza` o `trabajar`.

#### `pthread_join()`

- **Cabecera requerida:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** esperar a que un hilo termine antes de continuar.
- **Parámetros:** `pthread_t hilo` — hilo a esperar; `void **retval` — valor de retorno, aquí `NULL` porque no interesa.
- **Valor de retorno:** `int` — `0` si tiene exito, o un código de error.
- **Uso concreto en este programa:** línea 216 de `ejecutar_fase`; después de unir cada hilo se copia `tareas[i].tiempo` a la tabla.

#### `rand()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** devolver el siguiente número pseudoaleatorio de la secuencia.
- **Parámetros:** ninguno.
- **Valor de retorno:** `int` no negativo entre `0` y `RAND_MAX`.
- **Uso concreto en este programa:** línea 86: `rand() % (EDAD_MAX - EDAD_MIN + 1) + EDAD_MIN` genera edades de 1 a 100.

#### `srand()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** inicializar la semilla de la secuencia pseudoaleatoria.
- **Parámetros:** `unsigned int semilla` — aquí `(unsigned)time(NULL)`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 372 de `main`, una sola vez y antes de `generar_edades`, para que secuencial y paralelo usen el mismo arreglo.

#### `strtoull()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** convertir una cadena a `unsigned long long` indicando donde termino la conversion.
- **Parámetros:** `const char *texto`, `char **fin` (`&fin`) e `int base` (`10`).
- **Valor de retorno:** `unsigned long long` — valor convertido; `fin` permite detectar caracteres sobrantes.
- **Uso concreto en este programa:** línea 73 de `leer_numero`, que valida consumo completo, positividad y que quepa en `size_t`.

#### `sysconf()`

- **Cabecera requerida:** `<unistd.h>`.
- **Propósito:** consultar valores de configuración del sistema en tiempo de ejecución.
- **Parámetros:** `int name` — propiedad solicitada, aquí `_SC_NPROCESSORS_ONLN`.
- **Valor de retorno:** `long` — valor de la propiedad, o `-1` si falla.
- **Uso concreto en este programa:** línea 333 de `main`: fija el número de hilos a los núcleos disponibles, con límite inferior 1 y superior `MAX_HILOS` (16).

#### `time()`

- **Cabecera requerida:** `<time.h>`.
- **Propósito:** devolver la hora actual del sistema en segundos desde el epoch.
- **Parámetros:** `time_t *tip` — destino opcional; aquí `NULL` porque solo interesa el retorno.
- **Valor de retorno:** `time_t` — segundos transcurridos, o `-1` en caso de error.
- **Uso concreto en este programa:** línea 372: `(unsigned)time(NULL)` entrega la semilla de `srand`; no se usa para medir duraciones.

