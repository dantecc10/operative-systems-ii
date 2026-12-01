# Programa 8 — Código y referencia de funciones

Copia exacta de `programs/program-8.c` (514 líneas). Este documenté es autónomo.

## 1. Código completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <stdint.h>
   4 | #include <string.h>
   5 | #include <time.h>
   6 | #include <pthread.h>
   7 | #include <unistd.h>
   8 | #include <dirent.h>
   9 | 
  10 | #define N_DEFECTO 130000000ULL
  11 | #define EDAD_MIN 1
  12 | #define EDAD_MAX 100
  13 | #define NUM_EDADES 101
  14 | #define MAX_HILOS 16
  15 | 
  16 | #define RESET  "\033[0m"
  17 | #define VERDE  "\033[32m"
  18 | #define AMARILLO "\033[33m"
  19 | 
  20 | typedef enum {
  21 |     FASE_PROMEDIO = 0,
  22 |     FASE_MODA,
  23 |     FASE_VARIANZA,
  24 |     FASE_MEDIANA,
  25 |     NUM_FASES
  26 | } Fase;
  27 | 
  28 | typedef struct {
  29 |     size_t frecuencia[NUM_EDADES];
  30 | } Histograma;
  31 | 
  32 | typedef struct {
  33 |     int id;
  34 |     uint8_t *datos;
  35 |     size_t inicio;
  36 |     size_t fin;
  37 |     Fase fase;
  38 |     long double suma;
  39 |     long double suma_cuad;
  40 |     Histograma histo;
  41 |     double tiempo;
  42 | } Tarea;
  43 | 
  44 | typedef struct {
  45 |     long double promedio;
  46 |     long double varianza;
  47 |     long double mediana;
  48 |     size_t moda;
  49 |     size_t frecuencia_moda;
  50 | } Resultados;
  51 | 
  52 | /*
  53 |  * Cuenta los nucleos fisicos del equipo leyendo el core_id de cada CPU de
  54 |  * /sys/devices/system/cpu. sysconf(_SC_NPROCESSORS_ONLN) devuelve las CPU
  55 |  * LOGICAS (con SMT son varias por nucleo); aqui se cuentan las distintas.
  56 |  * Devuelve 0 si el sysfs no esta disponible (por ejemplo, en otro sistema
  57 |  * operativo), y en ese caso el dato no se muestra.
  58 |  */
  59 | static int nucleos_fisicos(void) {
  60 |     static const char *raiz = "/sys/devices/system/cpu";
  61 |     char ruta[256];
  62 |     int ids[MAX_HILOS * 4];
  63 |     int total = 0;
  64 |     int unicos = 0;
  65 |     int j;
  66 |     DIR *dir;    struct dirent *entrada;
  67 | 
  68 |     dir = opendir(raiz);
  69 |     if (dir == NULL)
  70 |         return 0;
  71 | 
  72 |     while ((entrada = readdir(dir)) != NULL && total < (int)(sizeof(ids) / sizeof(ids[0]))) {
  73 |         char *fin;
  74 |         long valor;
  75 |         int cpu;
  76 | 
  77 |         if (strncmp(entrada->d_name, "cpu", 3) != 0)
  78 |             continue;
  79 |         cpu = (int)strtol(entrada->d_name + 3, &fin, 10);
  80 |         if (fin == entrada->d_name + 3 || *fin != '\0')
  81 |             continue;
  82 | 
  83 |         snprintf(ruta, sizeof(ruta), "%s/cpu%d/topology/core_id", raiz, cpu);
  84 |         FILE *f = fopen(ruta, "r");
  85 |         if (f == NULL)
  86 |             continue;
  87 |         if (fscanf(f, "%ld", &valor) != 1)
  88 |             valor = cpu; /* sin core_id: cada CPU se cuenta aparte */
  89 |         fclose(f);
  90 | 
  91 |         for (j = 0; j < unicos; j++) {
  92 |             if (ids[j] == (int)valor)
  93 |                 break;
  94 |         }
  95 |         if (j == unicos)
  96 |             ids[unicos++] = (int)valor;
  97 |         total++;
  98 |     }
  99 |     closedir(dir);
 100 |     return unicos;
 101 | }
 102 | 
 103 | /* Instante actual en segundos (reloj monotonic) */
 104 | static double ahora(void) {    struct timespec ts;
 105 | 
 106 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
 107 |         return 0.0;
 108 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
 109 | }
 110 | 
 111 | static void uso(const char *prog) {
 112 |     fprintf(stderr,
 113 |             "Uso: %s [cantidad] [hilos]\n"
 114 |             "  cantidad por defecto: %llu edades\n"
 115 |             "  hilos por defecto: las CPU logicas disponibles (maximo %d)\n",
 116 |             prog, (unsigned long long)N_DEFECTO, MAX_HILOS);
 117 | }
 118 | 
 119 | /* Parsea un numero entero positivo */
 120 | static int leer_numero(const char *texto, size_t *valor) {
 121 |     char *fin = NULL;
 122 |     unsigned long long numero;
 123 | 
 124 |     numero = strtoull(texto, &fin, 10);
 125 |     if (fin == texto || *fin != '\0' || numero == 0 || texto[0] == '-' ||
 126 |         numero > (unsigned long long)SIZE_MAX)
 127 |         return 0;
 128 |     *valor = (size_t)numero;
 129 |     return 1;
 130 | }
 131 | 
 132 | /* Genera edades aleatorias entre EDAD_MIN y EDAD_MAX */
 133 | static void generar_edades(uint8_t *datos, size_t n) {
 134 |     size_t i;
 135 | 
 136 |     for (i = 0; i < n; i++)
 137 |         datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
 138 | }
 139 | 
 140 | /* -------------------------- version secuencial -------------------------- */
 141 | 
 142 | static long double promedio_secuencial(const uint8_t *datos, size_t n) {
 143 |     uint64_t suma = 0;
 144 |     size_t i;
 145 | 
 146 |     for (i = 0; i < n; i++)
 147 |         suma += datos[i];
 148 |     return (long double)suma / (long double)n;
 149 | }
 150 | 
 151 | static void moda_secuencial(const uint8_t *datos, size_t n,
 152 |                             size_t *moda, size_t *frecuencia) {
 153 |     size_t histo[NUM_EDADES];
 154 |     size_t i;
 155 | 
 156 |     memset(histo, 0, sizeof(histo));
 157 |     for (i = 0; i < n; i++)
 158 |         histo[datos[i]]++;
 159 |     *moda = EDAD_MIN;
 160 |     *frecuencia = 0;
 161 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 162 |         if (histo[i] > *frecuencia) {
 163 |             *frecuencia = histo[i];
 164 |             *moda = i;
 165 |         }
 166 |     }
 167 | }
 168 | 
 169 | static long double varianza_secuencial(const uint8_t *datos, size_t n,
 170 |                                        long double promedio) {
 171 |     long double suma = 0.0L;
 172 |     size_t i;
 173 | 
 174 |     for (i = 0; i < n; i++) {
 175 |         long double d = (long double)datos[i] - promedio;
 176 |         suma += d * d;
 177 |     }
 178 |     return suma / (long double)n;
 179 | }
 180 | 
 181 | static long double mediana_secuencial(const uint8_t *datos, size_t n) {
 182 |     size_t histo[NUM_EDADES];
 183 |     size_t objetivo1 = (n + 1) / 2;
 184 |     size_t objetivo2 = (n + 2) / 2;
 185 |     size_t acumulado = 0;
 186 |     size_t i;
 187 |     long double v1 = -1.0L;
 188 |     long double v2 = -1.0L;
 189 | 
 190 |     memset(histo, 0, sizeof(histo));
 191 |     for (i = 0; i < n; i++)
 192 |         histo[datos[i]]++;
 193 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 194 |         acumulado += histo[i];
 195 |         if (v1 < 0.0L && acumulado >= objetivo1)
 196 |             v1 = (long double)i;
 197 |         if (acumulado >= objetivo2) {
 198 |             v2 = (long double)i;
 199 |             break;
 200 |         }
 201 |     }
 202 |     return (v1 + v2) / 2.0L;
 203 | }
 204 | 
 205 | /* -------------------------- version paralela --------------------------- */
 206 | 
 207 | /* Cada hilo procesa solo su rango y la fase indicada */
 208 | static void *trabajar(void *arg) {
 209 |     Tarea *t = (Tarea *)arg;
 210 |     size_t i;
 211 |     double inicio = ahora();
 212 | 
 213 |     t->suma = 0.0L;
 214 |     t->suma_cuad = 0.0L;
 215 |     memset(&t->histo, 0, sizeof(t->histo));
 216 | 
 217 |     for (i = t->inicio; i < t->fin; i++) {
 218 |         uint8_t edad = t->datos[i];
 219 |         switch (t->fase) {
 220 |             case FASE_PROMEDIO:
 221 |                 t->suma += (long double)edad;
 222 |                 break;
 223 |             case FASE_MODA:
 224 |             case FASE_MEDIANA:
 225 |                 t->histo.frecuencia[edad]++;
 226 |                 break;
 227 |             case FASE_VARIANZA:
 228 |                 break;
 229 |             default:
 230 |                 break;
 231 |         }
 232 |     }
 233 |     t->tiempo = ahora() - inicio;
 234 |     return NULL;
 235 | }
 236 | 
 237 | /* Fase de varianza: necesita el promedio ya calculado */
 238 | static void *trabajar_varianza(void *arg) {
 239 |     Tarea *t = (Tarea *)arg;
 240 |     size_t i;
 241 |     double inicio = ahora();
 242 | 
 243 |     t->suma_cuad = 0.0L;
 244 |     /* El promedio global se guarda temporalmente en t->suma */
 245 |     for (i = t->inicio; i < t->fin; i++) {
 246 |         long double d = (long double)t->datos[i] - t->suma;
 247 |         t->suma_cuad += d * d;
 248 |     }
 249 |     t->tiempo = ahora() - inicio;
 250 |     return NULL;
 251 | }
 252 | 
 253 | /* Lanza y espera los hilos de una fase; guarda el tiempo de cada uno */
 254 | static void ejecutar_fase(Tarea *tareas, int nhilos, Fase fase,
 255 |                           double tiempos[NUM_FASES][MAX_HILOS]) {
 256 |     pthread_t hilos[MAX_HILOS];
 257 |     int i;
 258 | 
 259 |     for (i = 0; i < nhilos; i++) {
 260 |         tareas[i].fase = fase;
 261 |         if (fase == FASE_VARIANZA)
 262 |             pthread_create(&hilos[i], NULL, trabajar_varianza, &tareas[i]);
 263 |         else
 264 |             pthread_create(&hilos[i], NULL, trabajar, &tareas[i]);
 265 |     }
 266 |     for (i = 0; i < nhilos; i++) {
 267 |         pthread_join(hilos[i], NULL);
 268 |         tiempos[fase][i] = tareas[i].tiempo;
 269 |     }
 270 | }
 271 | 
 272 | /* Reduce los histogramas parciales en uno solo */
 273 | static void reducir_histograma(const Tarea *tareas, int nhilos, Histograma *total) {
 274 |     int h, i;
 275 | 
 276 |     memset(total, 0, sizeof(*total));
 277 |     for (h = 0; h < nhilos; h++) {
 278 |         for (i = EDAD_MIN; i <= EDAD_MAX; i++)
 279 |             total->frecuencia[i] += tareas[h].histo.frecuencia[i];
 280 |     }
 281 | }
 282 | 
 283 | static long double reducir_suma(const Tarea *tareas, int nhilos, size_t n) {
 284 |     long double total = 0.0L;
 285 |     int i;
 286 | 
 287 |     for (i = 0; i < nhilos; i++)
 288 |         total += tareas[i].suma;
 289 |     return total / (long double)n;
 290 | }
 291 | 
 292 | static long double reducir_varianza(const Tarea *tareas, int nhilos, size_t n) {
 293 |     long double total = 0.0L;
 294 |     int i;
 295 | 
 296 |     for (i = 0; i < nhilos; i++)
 297 |         total += tareas[i].suma_cuad;
 298 |     return total / (long double)n;
 299 | }
 300 | 
 301 | static size_t reducir_moda(const Histograma *histo) {
 302 |     size_t mejor = EDAD_MIN;
 303 |     size_t frecuencia = 0;
 304 |     size_t i;
 305 | 
 306 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 307 |         if (histo->frecuencia[i] > frecuencia) {
 308 |             frecuencia = histo->frecuencia[i];
 309 |             mejor = i;
 310 |         }
 311 |     }
 312 |     return mejor;
 313 | }
 314 | 
 315 | static long double reducir_mediana(const Histograma *histo, size_t n) {
 316 |     size_t objetivo1 = (n + 1) / 2;
 317 |     size_t objetivo2 = (n + 2) / 2;
 318 |     size_t acumulado = 0;
 319 |     size_t i;
 320 |     long double v1 = -1.0L;
 321 |     long double v2 = -1.0L;
 322 | 
 323 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 324 |         acumulado += histo->frecuencia[i];
 325 |         if (v1 < 0.0L && acumulado >= objetivo1)
 326 |             v1 = (long double)i;
 327 |         if (acumulado >= objetivo2) {
 328 |             v2 = (long double)i;
 329 |             break;
 330 |         }
 331 |     }
 332 |     return (v1 + v2) / 2.0L;
 333 | }
 334 | 
 335 | /* Frecuencia de la moda calculada a partir del histograma reducido */
 336 | static size_t frecuencia_de_moda(const Histograma *histo, size_t moda) {
 337 |     return histo->frecuencia[moda];
 338 | }
 339 | 
 340 | /* Imprime la tabla de tiempos por hilo y fase */
 341 | static void imprimir_tiempos(const double tiempos[NUM_FASES][MAX_HILOS], int nhilos) {
 342 |     const char *nombres[NUM_FASES] = { "Promedio", "Moda", "Varianza", "Mediana" };
 343 |     int f, i;
 344 | 
 345 |     printf("\n%-8s", "Hilo");
 346 |     for (f = 0; f < NUM_FASES; f++)
 347 |         printf(" %10s", nombres[f]);
 348 |     printf("\n------------------------------------------------------------\n");
 349 | 
 350 |     for (i = 0; i < nhilos; i++) {
 351 |         printf("%-8d", i);
 352 |         for (f = 0; f < NUM_FASES; f++)
 353 |             printf(" %10.4f", tiempos[f][i]);
 354 |         printf("\n");
 355 |     }
 356 | }
 357 | 
 358 | /* Compara ambos resultados y devuelve 1 si coinciden */
 359 | static int coinciden(const Resultados *a, const Resultados *b) {
 360 |     long double d1 = a->promedio - b->promedio;
 361 |     long double d2 = a->varianza - b->varianza;
 362 |     long double d3 = a->mediana - b->mediana;
 363 | 
 364 |     if (d1 < 0.0L) d1 = -d1;
 365 |     if (d2 < 0.0L) d2 = -d2;
 366 |     if (d3 < 0.0L) d3 = -d3;
 367 |     return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
 368 |            a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
 369 | }
 370 | 
 371 | int main(int argc, char **argv) {
 372 |     size_t n = (size_t)N_DEFECTO;
 373 |     size_t nhilos_tmp;
 374 |     int nhilos;
 375 |     int nucleos;
 376 |     uint8_t *datos;
 377 |     Tarea tareas[MAX_HILOS];
 378 |     double tiempos[NUM_FASES][MAX_HILOS];
 379 |     double inicio, generacion, t_sec, t_par;
 380 |     long double tamanio;
 381 |     Resultados sec, par;
 382 |     Histograma histo;
 383 |     int i;
 384 | 
 385 |     nhilos = (int)sysconf(_SC_NPROCESSORS_ONLN);
 386 |     if (nhilos < 1)
 387 |         nhilos = 1;
 388 |     if (nhilos > MAX_HILOS)
 389 |         nhilos = MAX_HILOS;
 390 | 
 391 |     if (argc > 3) {
 392 |         uso(argv[0]);
 393 |         return 1;
 394 |     }
 395 |     if (argc >= 2 && !leer_numero(argv[1], &n)) {
 396 |         fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
 397 |         uso(argv[0]);
 398 |         return 1;
 399 |     }
 400 |     if (argc == 3 && !leer_numero(argv[2], &nhilos_tmp)) {
 401 |         fprintf(stderr, "Numero de hilos invalido: %s\n", argv[2]);
 402 |         uso(argv[0]);
 403 |         return 1;
 404 |     }
 405 |     if (argc == 3) {
 406 |         if (nhilos_tmp < 1 || nhilos_tmp > MAX_HILOS) {
 407 |             fprintf(stderr, "Los hilos deben estar entre 1 y %d\n", MAX_HILOS);
 408 |             return 1;
 409 |         }
 410 |         nhilos = (int)nhilos_tmp;
 411 |     }
 412 | 
 413 |     if (n > SIZE_MAX / sizeof(*datos)) {
 414 |         fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
 415 |         return 1;
 416 |     }
 417 | 
 418 |     datos = (uint8_t *)malloc(n * sizeof(*datos));
 419 |     if (datos == NULL) {
 420 |         perror("malloc");
 421 |         return 1;
 422 |     }
 423 | 
 424 |     srand((unsigned)time(NULL));
 425 |     printf("=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===\n\n");
 426 |     printf("Cantidad de edades : %zu\n", n);
 427 |     printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
 428 |     printf("Hilos              : %d\n", nhilos);
 429 |     printf("CPU logicas        : %d\n", (int)sysconf(_SC_NPROCESSORS_ONLN));
 430 |     nucleos = nucleos_fisicos();
 431 |     if (nucleos > 0) {
 432 |         printf("Nucleos fisicos    : %d", nucleos);
 433 |         if (nucleos < nhilos)
 434 |             printf(" (SMT x%d)", nhilos / nucleos);
 435 |         printf("\n");
 436 |     }
 437 |     tamanio = (long double)(n * sizeof(*datos)) / (1024.0L * 1024.0L);
 438 |     printf("Memoria del arreglo: %.2Lf MiB\n\n", tamanio);
 439 | 
 440 |     inicio = ahora();
 441 |     generar_edades(datos, n);
 442 |     generacion = ahora() - inicio;
 443 |     printf("Generacion         : %.4f s\n", generacion);
 444 | 
 445 |     /* ------------------------ secuencial ------------------------ */
 446 |     inicio = ahora();
 447 |     sec.promedio = promedio_secuencial(datos, n);
 448 |     moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
 449 |     sec.varianza = varianza_secuencial(datos, n, sec.promedio);
 450 |     sec.mediana = mediana_secuencial(datos, n);
 451 |     t_sec = ahora() - inicio;
 452 | 
 453 |     printf("\n--- RESULTADOS SECUENCIALES ---\n");
 454 |     printf("Promedio           : %.6Lf\n", sec.promedio);
 455 |     printf("Moda               : %zu (frecuencia %zu)\n", sec.moda, sec.frecuencia_moda);
 456 |     printf("Varianza           : %.6Lf\n", sec.varianza);
 457 |     printf("Mediana            : %.6Lf\n", sec.mediana);
 458 |     printf("Tiempo secuencial  : %.4f s\n", t_sec);
 459 | 
 460 |     /* ------------------------- paralelo ------------------------- */
 461 |     for (i = 0; i < nhilos; i++) {
 462 |         size_t inicio_rango = (n / (size_t)nhilos) * (size_t)i +
 463 |                               (size_t)i * (n % (size_t)nhilos) / (size_t)nhilos;
 464 |         size_t fin_rango = (n / (size_t)nhilos) * (size_t)(i + 1) +
 465 |                            (size_t)(i + 1) * (n % (size_t)nhilos) / (size_t)nhilos;
 466 |         tareas[i].id = i;
 467 |         tareas[i].datos = datos;
 468 |         tareas[i].inicio = inicio_rango;
 469 |         tareas[i].fin = fin_rango;
 470 |         tareas[i].tiempo = 0.0;
 471 |     }
 472 | 
 473 |     inicio = ahora();
 474 | 
 475 |     ejecutar_fase(tareas, nhilos, FASE_PROMEDIO, tiempos);
 476 |     par.promedio = reducir_suma(tareas, nhilos, n);
 477 | 
 478 |     ejecutar_fase(tareas, nhilos, FASE_MODA, tiempos);
 479 |     reducir_histograma(tareas, nhilos, &histo);
 480 |     par.moda = reducir_moda(&histo);
 481 |     par.frecuencia_moda = frecuencia_de_moda(&histo, par.moda);
 482 | 
 483 |     for (i = 0; i < nhilos; i++)
 484 |         tareas[i].suma = par.promedio; /* el promedio global para la varianza */
 485 |     ejecutar_fase(tareas, nhilos, FASE_VARIANZA, tiempos);
 486 |     par.varianza = reducir_varianza(tareas, nhilos, n);
 487 | 
 488 |     ejecutar_fase(tareas, nhilos, FASE_MEDIANA, tiempos);
 489 |     reducir_histograma(tareas, nhilos, &histo);
 490 |     par.mediana = reducir_mediana(&histo, n);
 491 | 
 492 |     t_par = ahora() - inicio;
 493 | 
 494 |     printf("\n--- RESULTADOS PARALELOS ---\n");
 495 |     printf("Promedio           : %.6Lf\n", par.promedio);
 496 |     printf("Moda               : %zu (frecuencia %zu)\n", par.moda, par.frecuencia_moda);
 497 |     printf("Varianza           : %.6Lf\n", par.varianza);
 498 |     printf("Mediana            : %.6Lf\n", par.mediana);
 499 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 500 | 
 501 |     imprimir_tiempos(tiempos, nhilos);
 502 | 
 503 |     printf("\n--- COMPARACION ---\n");
 504 |     printf("Secuencial         : %.4f s\n", t_sec);
 505 |     printf("Paralelo           : %.4f s\n", t_par);
 506 |     if (t_par > 0.0)
 507 |         printf("Aceleracion        : %.2fx %s\n", t_sec / t_par,
 508 |                t_sec / t_par > 1.0 ? VERDE "(mas rapido)" RESET : AMARILLO "(mas lento)" RESET);
 509 |     printf("Resultados         : %s\n",
 510 |            coinciden(&sec, &par) ? VERDE "coinciden" RESET : AMARILLO "difieren" RESET);
 511 | 
 512 |     free(datos);
 513 |     return 0;
 514 | }
```

## 2. Funciones propias

#### `nucleos_fisicos()`

- **Línea de inicio:** 59
- **Propósito:** contar los núcleos físicos reales del equipo, que no coinciden con el número de CPU lógicas cuando hay SMT (hyper-threading) activo.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `int` — cantidad de núcleos físicos distintos detectados; `0` si `/sys/devices/system/cpu` no existe o no se puede abrir, en cuyo caso el dato no se muestra.
- **Papel concreto en el programa:** recorre `/sys/devices/system/cpu` con `opendir`/`readdir`, filtra las entradas `cpu<dígitos>`, lee `topology/core_id` de cada CPU con `fopen`/`fscanf` y cuenta los valores distintos. `main` la invoca en la línea 430 e imprime `Nucleos fisicos : 8 (SMT x2)`; los 16 hilos por fase siguen siendo 16 porque son CPU lógicas.

#### `ahora()`

- **Línea de inicio:** 104
- **Propósito:** obtener el instante actual del reloj monotónico en segundos como número de punto flotante.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `double` — segundos desde un origen arbitrario y estable; devuelve `0.0` si `clock_gettime` falla.
- **Papel concreto en el programa:** es la base de todas las mediciones: generación, bloque secuencial, bloque paralelo y el tiempo interno de cada hilo en `trabajar` y `trabajar_varianza`.

#### `uso()`

- **Línea de inicio:** 111
- **Propósito:** imprimir en `stderr` la ayuda de invocacion del programa.
- **Parámetros:** `const char *prog` — nombre del ejecutable, que se inserta en el mensaje.
- **Valor de retorno:** `void` — no devuelve valor.
- **Papel concreto en el programa:** se llama desde `main` cuando hay mas de tres argumentos o cuando la cantidad o el número de hilos no son validos.

#### `leer_numero()`

- **Línea de inicio:** 120
- **Propósito:** convertir una cadena decimal en un `size_t` positivo con validación estricta.
- **Parámetros:** `const char *texto` — cadena a convertir; `size_t *valor` — destino del valor ya convertido.
- **Valor de retorno:** `int` — `1` si la cadena es valida y `0` si esta vacia, tiene caracteres sobrantes, es cero, negativa o excede `SIZE_MAX`.
- **Papel concreto en el programa:** valida los dos argumentos opcionales de `main` (`cantidad` y `hilos`) antes de usarlos.

#### `generar_edades()`

- **Línea de inicio:** 133
- **Propósito:** llenar el arreglo con edades aleatorias uniformes entre 1 y 100.
- **Parámetros:** `uint8_t *datos` — arreglo destino; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `void` — el resultado queda escrito en `datos`.
- **Papel concreto en el programa:** ejecuta la etapa de generación cronometrada en `main` (líneas 440-442), antes de que empiecen las comparaciones.

#### `promedio_secuencial()`

- **Línea de inicio:** 142
- **Propósito:** calcular la media aritmetica de las edades en una sola pasada.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `long double` — promedio de los `n` valores.
- **Papel concreto en el programa:** produce la referencia secuencial del promedio en `main` (línea 447); acumula en `uint64_t` y divide ya en `long double`.

#### `moda_secuencial()`

- **Línea de inicio:** 151
- **Propósito:** encontrar la edad mas frecuente mediante un histograma de 101 contadores.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad; `size_t *moda` y `size_t *frecuencia` — salidas.
- **Valor de retorno:** `void` — devuelve la moda y su frecuencia a traves de los punteros.
- **Papel concreto en el programa:** referencia secuencial de la moda (línea 448); no ordena los datos y recorre las edades de 1 a 100 en orden creciente.

#### `varianza_secuencial()`

- **Línea de inicio:** 169
- **Propósito:** calcular la varianza poblacional como promedio de las diferencias al cuadrado respecto de la media.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad; `long double promedio` — media ya calculada.
- **Valor de retorno:** `long double` — varianza de los datos.
- **Papel concreto en el programa:** referencia secuencial de la varianza (línea 449); recibe el promedio secuencial para no recalcularlo.

#### `mediana_secuencial()`

- **Línea de inicio:** 181
- **Propósito:** obtener la mediana acumulando el histograma hasta las posiciones centrales.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** referencia secuencial de la mediana (línea 450); usa los objetivos `(n+1)/2` y `(n+2)/2` sin ordenar el arreglo.

#### `trabajar()`

- **Línea de inicio:** 208
- **Propósito:** cuerpo generico de los hilos de las fases de promedio, moda y mediana.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; contiene el rango, la fase y los acumuladores del hilo.
- **Valor de retorno:** `void *` — siempre `NULL`; los resultados se dejan en la estructura `Tarea`.
- **Papel concreto en el programa:** pone a cero su suma y su histograma, recorre solo `[inicio, fin)` y segun la fase acumula la suma o incrementa el contador de la edad; cronometra su propia trabajo.

#### `trabajar_varianza()`

- **Línea de inicio:** 238
- **Propósito:** cuerpo especifico de los hilos de la fase de varianza.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; `t->suma` contiene el promedio global calculado en la fase anterior.
- **Valor de retorno:** `void *` — siempre `NULL`; deja la suma de cuadrados en `t->suma_cuad`.
- **Papel concreto en el programa:** resuelve la dependencia de la varianza respecto del promedio global sin necesidad de sincronización durante la fase; también mide su propio tiempo.

#### `ejecutar_fase()`

- **Línea de inicio:** 254
- **Propósito:** lanzar `nhilos` hilos para una fase, esperar a todos y guardar el tiempo de cada uno.
- **Parámetros:** `Tarea *tareas` — vector de tareas; `int nhilos` — número de hilos; `Fase fase` — fase a ejecutar; `double tiempos[NUM_FASES][MAX_HILOS]` — tabla de tiempos.
- **Valor de retorno:** `void` — no devuelve valor; actualiza `tiempos[fase][i]`.
- **Papel concreto en el programa:** centraliza `pthread_create` y `pthread_join`; elige `trabajar` o `trabajar_varianza` segun la fase y garantiza que las reducciones empiecen solo después de que todos los hilos terminaron.

#### `reducir_histograma()`

- **Línea de inicio:** 273
- **Propósito:** sumar los histogramas parciales de todos los hilos en un histograma global de 101 contadores.
- **Parámetros:** `const Tarea *tareas` — vector de tareas con sus histogramas; `int nhilos` — número de hilos; `Histograma *total` — histograma reducido de salida.
- **Valor de retorno:** `void` — el resultado queda en `total`.
- **Papel concreto en el programa:** se usa dos veces en `main`: antes de `reducir_moda` (línea 479) y antes de `reducir_mediana` (línea 489).

#### `reducir_suma()`

- **Línea de inicio:** 283
- **Propósito:** sumar las contribuciones parciales y dividir entre `n` para obtener el promedio global.
- **Parámetros:** `const Tarea *tareas` — sumas parciales; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio paralelo.
- **Papel concreto en el programa:** cierra la fase de promedio en `main` (línea 476) y entrega el valor que después se copiara a los hilos de la varianza.

#### `reducir_varianza()`

- **Línea de inicio:** 292
- **Propósito:** sumar las sumas de cuadrados parciales y dividir entre `n`.
- **Parámetros:** `const Tarea *tareas` — valores `suma_cuad` de cada hilo; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — varianza paralela.
- **Papel concreto en el programa:** produce la varianza del bloque paralelo en la línea 486 de `main`.

#### `reducir_moda()`

- **Línea de inicio:** 301
- **Propósito:** buscar la edad con la frecuencia maxima dentro del histograma ya reducido.
- **Parámetros:** `const Histograma *histo` — histograma global.
- **Valor de retorno:** `size_t` — edad que actua como moda.
- **Papel concreto en el programa:** determina la moda paralela en la línea 480; la comparación estricta hace que un empate se resuelva por la edad menor.

#### `reducir_mediana()`

- **Línea de inicio:** 315
- **Propósito:** localizar los dos valores centrales recorriendo el histograma acumulado.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** determina la mediana paralela en la línea 490 sin ordenar los 130 millones de edades.

#### `frecuencia_de_moda()`

- **Línea de inicio:** 336
- **Propósito:** consultar cuantas veces aparece la moda en el histograma reducido.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t moda` — edad ya elegida.
- **Valor de retorno:** `size_t` — frecuencia de esa edad.
- **Papel concreto en el programa:** completa el resultado paralelo de la moda en la línea 481 para poder compararlo con el secuencial.

#### `imprimir_tiempos()`

- **Línea de inicio:** 341
- **Propósito:** mostrar la tabla de tiempos de cada hilo en cada una de las cuatro fases.
- **Parámetros:** `const double tiempos[NUM_FASES][MAX_HILOS]` — tabla llenada por `ejecutar_fase`; `int nhilos` — número de filas.
- **Valor de retorno:** `void` — no devuelve valor; imprime por salida estandar.
- **Papel concreto en el programa:** cumple la exigencia de mostrar el tiempo por hilo o núcleo; se invoca en la línea 501 de `main`.

#### `coinciden()`

- **Línea de inicio:** 359
- **Propósito:** comparar los resultados secuencial y paralelo con una tolerancia numerica.
- **Parámetros:** `const Resultados *a` — resultados secuenciales; `const Resultados *b` — resultados paralelos.
- **Valor de retorno:** `int` — `1` si coinciden y `0` si difieren.
- **Papel concreto en el programa:** decide la última línea de la salida (líneas 509-510); promedio, varianza y mediana se comparan con tolerancia `1e-6`, moda y frecuencia de forma exacta.

#### `main()`

- **Línea de inicio:** 371
- **Propósito:** punto de entrada: configurar, validar, generar, calcular en las dos versiones, medir, comparar y liberar.
- **Parámetros:** `int argc` — número de argumentos; `char **argv` — vector de argumentos.
- **Valor de retorno:** `int` — `0` si termina correctamente y `1` ante argumentos, cantidad o memoria invalidos.
- **Papel concreto en el programa:** detecta las CPU lógicas con `sysconf` y los núcleos físicos con `nucleos_fisicos()`, reparte los rangos continuos entre los hilos (líneas 461-471), ejecuta las cuatro fases con sus reducciones (475-490), imprime la comparación y libera el arreglo.

## 3. Funciones del sistema

#### `clock_gettime()`

- **Cabecera requerida:** `<time.h>` (interfaz POSIX; requiere `CLOCK_MONOTONIC`).
- **Propósito:** leer el instante actual de un reloj del sistema con resolución de nanosegundos.
- **Parámetros:** `clockid_t id` — identificador del reloj, aquí `CLOCK_MONOTONIC`; `struct timespec *tp` — destino con los campos `tv_sec` y `tv_nsec`.
- **Valor de retorno:** `int` — `0` si tiene exito y `-1` en caso de error.
- **Uso concreto en este programa:** línea 106, dentro de `ahora()`; se comprueba el retorno y se convierten segundos y nanosegundos a `double`.

#### `closedir()`

- **Cabecera requerida:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** cerrar el directorio abierto con `opendir` y liberar su descriptor.
- **Parámetros:** `DIR *dirp` — directorio abierto.
- **Valor de retorno:** `int` — `0` si se cierra correctamente, `-1` si falla; se ignora.
- **Uso concreto en este programa:** línea 99, al final de `nucleos_fisicos()`, después de recorrer todas las entradas de `/sys/devices/system/cpu`.

#### `fclose()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** cerrar un flujo de archivo abierto con `fopen`.
- **Parámetros:** `FILE *stream` — flujo a cerrar.
- **Valor de retorno:** `int` — `0` si se cierra correctamente, `EOF` si falla; se ignora.
- **Uso concreto en este programa:** línea 89 de `nucleos_fisicos()`, después de leer con `fscanf` el `core_id` de una CPU.

#### `fopen()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** abrir un archivo en modo lectura y devolver un descriptor de flujo.
- **Parámetros:** `const char *pathname` — ruta a abrir, aquí `<raiz>/cpu<N>/topology/core_id`; `const char *mode` — modo, aquí `"r"`.
- **Valor de retorno:** `FILE *` — flujo de lectura, o `NULL` si no se pudo abrir.
- **Uso concreto en este programa:** línea 84 de `nucleos_fisicos()`: si `fopen` devuelve `NULL` (por ejemplo, si esa CPU no expone `topology`), el bucle hace `continue` y esa CPU se descarta.

#### `fprintf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un flujo arbitrario, aquí la salida de error estandar.
- **Parámetros:** `FILE *flujo` (`stderr`), `const char *formato` y los argumentos que consume el formato.
- **Valor de retorno:** `int` — número de caracteres escritos, o negativo si falla; se ignora.
- **Uso concreto en este programa:** líneas 112-116 en `uso()` y líneas 396, 401, 407 y 414 de `main` para los mensajes de error.

#### `free()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** devolver al asignador la memoria reservada dinamicamente.
- **Parámetros:** `void *puntero` — bloque a liberar, aquí `datos`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 512, al final de `main`, después de haber impreso todos los resultados.

#### `fscanf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** leer datos de un flujo y convertirlos segun un formato, indicando cuantos elementos se leyeron.
- **Parámetros:** `FILE *stream` — flujo abierto con `fopen`; `const char *format` — aquí `"%ld"`; `long *valor` — destino del `core_id`.
- **Valor de retorno:** `int` — número de elementos convertidos (`1` si se leyo uno), o `EOF`/cero si falla.
- **Uso concreto en este programa:** línea 87 de `nucleos_fisicos()`: si `fscanf` no devuelve `1`, se usa el índice de la CPU como `core_id` alternativo para no perderla.

#### `malloc()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** reservar un bloque contiguo de memoria de `n` bytes para el arreglo de edades.
- **Parámetros:** `size_t tamano` — número de bytes, aquí `n * sizeof(*datos)`.
- **Valor de retorno:** `void *` — puntero al bloque, convertible a `uint8_t *`, o `NULL` si falla.
- **Uso concreto en este programa:** línea 418 de `main`; el resultado se comprueba en la línea 419 antes de seguir.

#### `memset()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** rellenar un bloque de memoria con un byte constante, usado aquí para poner contadores a cero.
- **Parámetros:** `void *destino` — histograma; `int valor` — `0`; `size_t longitud` — `sizeof` del histograma.
- **Valor de retorno:** `void *` — el mismo `destino`; se ignora.
- **Uso concreto en este programa:** líneas 156 y 190 (histogramas secuenciales), 215 (histograma de cada hilo) y 276 (histograma reducido).

#### `opendir()`

- **Cabecera requerida:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** abrir un directorio y devolver un descriptor para recorrer sus entradas.
- **Parámetros:** `const char *name` — ruta del directorio, aquí `"/sys/devices/system/cpu"`.
- **Valor de retorno:** `DIR *` — descriptor del directorio, o `NULL` si no se pudo abrir.
- **Uso concreto en este programa:** línea 68 de `nucleos_fisicos()`: si el sysfs no está disponible (por ejemplo, en otro sistema operativo) devuelve `NULL` y la función retorna `0`, de modo que el programa omite la línea de núcleos físicos sin fallar.

#### `perror()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` un mensaje seguido de la descripción del error actual de `errno`.
- **Parámetros:** `const char *mensaje` — texto previo, aquí `"malloc"`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 420: informa de que la reserva del arreglo fallo y después `main` devuelve `1`.

#### `printf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en la salida estandar.
- **Parámetros:** `const char *formato` y los argumentos de cada especificador (`%d`, `%zu`, `%llu`, `%s`, `%f`, `%Lf`).
- **Valor de retorno:** `int` — número de caracteres escritos; se ignora.
- **Uso concreto en este programa:** líneas 345-354 de `imprimir_tiempos`; líneas 425-438, 443, 453-458, 494-499, 501 y 503-510 de `main`.

#### `pthread_create()`

- **Cabecera requerida:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** crear un nuevo hilo que empieza ejecutando una función.
- **Parámetros:** `pthread_t *hilo` — identificador de salida; `const pthread_attr_t *attr` — atributos, aquí `NULL`; `void *(*start)(void *)` — rutina; `void *arg` — argumento, aquí `&tareas[i]`.
- **Valor de retorno:** `int` — `0` si se crea, o un código de error.
- **Uso concreto en este programa:** líneas 262 y 264 de `ejecutar_fase`: segun la fase lanza `trabajar_varianza` o `trabajar`.

#### `pthread_join()`

- **Cabecera requerida:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** esperar a que un hilo termine antes de continuar.
- **Parámetros:** `pthread_t hilo` — hilo a esperar; `void **retval` — valor de retorno, aquí `NULL` porque no interesa.
- **Valor de retorno:** `int` — `0` si tiene exito, o un código de error.
- **Uso concreto en este programa:** línea 267 de `ejecutar_fase`; después de unir cada hilo se copia `tareas[i].tiempo` a la tabla.

#### `rand()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** devolver el siguiente número pseudoaleatorio de la secuencia.
- **Parámetros:** ninguno.
- **Valor de retorno:** `int` no negativo entre `0` y `RAND_MAX`.
- **Uso concreto en este programa:** línea 137: `rand() % (EDAD_MAX - EDAD_MIN + 1) + EDAD_MIN` genera edades de 1 a 100.

#### `readdir()`

- **Cabecera requerida:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** devolver la siguiente entrada de un directorio abierto con `opendir`.
- **Parámetros:** `DIR *dirp` — directorio abierto.
- **Valor de retorno:** `struct dirent *` — entrada leída (`d_name` con el nombre), o `NULL` al final del directorio.
- **Uso concreto en este programa:** línea 72 de `nucleos_fisicos()`: recorre `/sys/devices/system/cpu` y se queda solo con las entradas cuyo nombre empieza por `cpu` y termina en dígitos.

#### `srand()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** inicializar la semilla de la secuencia pseudoaleatoria.
- **Parámetros:** `unsigned int semilla` — aquí `(unsigned)time(NULL)`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 424 de `main`, una sola vez y antes de `generar_edades`, para que secuencial y paralelo usen el mismo arreglo.

#### `snprintf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un buffer de tamaño limitado, sin desbordarlo.
- **Parámetros:** `char *str` — buffer destino (`ruta`, de 256 bytes); `size_t size` — tamaño del buffer; `const char *format` — aquí `"%s/cpu%d/topology/core_id"`; los argumentos `raiz` y `cpu`.
- **Valor de retorno:** `int` — número de caracteres que se habrian escrito, sin contar el terminador; se ignora.
- **Uso concreto en este programa:** línea 83 de `nucleos_fisicos()`: construye la ruta del archivo `core_id` de cada CPU lógica.

#### `strncmp()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** comparar los primeros `n` caracteres de dos cadenas.
- **Parámetros:** `const char *s1` — `entrada->d_name`; `const char *s2` — `"cpu"`; `size_t n` — `3`.
- **Valor de retorno:** `int` — `0` si los tres primeros caracteres coinciden, distinto de `0` si no.
- **Uso concreto en este programa:** linea 77 de `nucleos_fisicos()`: descarta las entradas que no empiezan por `cpu` (`cpuidle`, `cpufreq`, `cpuset`...).

#### `strtol()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** convertir el inicio de una cadena decimal en `long` e indicar donde termino la conversion.
- **Parámetros:** `const char *nptr` — `entrada->d_name + 3`; `char **endptr` — `&fin`; `int base` — `10`.
- **Valor de retorno:** `long` — valor convertido (el índice de la CPU).
- **Uso concreto en este programa:** linea 79 de `nucleos_fisicos()`: extrae el número de CPU del nombre de la entrada; la línea 80 descarta las entradas cuyo sufijo no es puramente numérico (`cpufreq`).

#### `strtoull()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** convertir una cadena a `unsigned long long` indicando donde termino la conversion.
- **Parámetros:** `const char *texto`, `char **fin` (`&fin`) e `int base` (`10`).
- **Valor de retorno:** `unsigned long long` — valor convertido; `fin` permite detectar caracteres sobrantes.
- **Uso concreto en este programa:** línea 124 de `leer_numero`, que valida consumo completo, positividad y que quepa en `size_t`.

#### `sysconf()`

- **Cabecera requerida:** `<unistd.h>`.
- **Propósito:** consultar valores de configuración del sistema en tiempo de ejecución.
- **Parámetros:** `int name` — propiedad solicitada, aquí `_SC_NPROCESSORS_ONLN`.
- **Valor de retorno:** `long` — valor de la propiedad, o `-1` si falla.
- **Uso concreto en este programa:** líneas 385 y 429 de `main`: fija el número de hilos a las CPU lógicas disponibles (con límite inferior 1 y superior `MAX_HILOS` = 16) e imprime el total de CPU lógicas. Ojo: devuelve CPU lógicas, no núcleos físicos; por eso el programa llama además a `nucleos_fisicos()`.

#### `time()`

- **Cabecera requerida:** `<time.h>`.
- **Propósito:** devolver la hora actual del sistema en segundos desde el epoch.
- **Parámetros:** `time_t *tip` — destino opcional; aquí `NULL` porque solo interesa el retorno.
- **Valor de retorno:** `time_t` — segundos transcurridos, o `-1` en caso de error.
- **Uso concreto en este programa:** línea 424: `(unsigned)time(NULL)` entrega la semilla de `srand`; no se usa para medir duraciones.
