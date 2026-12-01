# Programa 8 — Código y referencia de funciones

Copia exacta de `programs/program-8.c` (569 líneas). Este documenté es autónomo.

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
  53 |  * ============================================================================
  54 |  *  NUCLEOS FISICOS DEL EQUIPO
  55 |  * ============================================================================
  56 |  *
  57 |  * Que cuenta esto y por que hace falta
  58 |  * ------------------------------------
  59 |  * La llamada al sistema que usa el programa para saber cuantas CPUs hay,
  60 |  *
  61 |  *     sysconf(_SC_NPROCESSORS_ONLN)
  62 |  *
  63 |  * devuelve el numero de CPU LOGICAS (los "procesadores" que el planificador
  64 |  * puede usar), NO el numero de nucleos fisicos. En un equipo con SMT (Simultaneous
  65 |  * Multi-Threading, aka Hyper-Threading) cada nucleo fisico expone DOS CPU
  66 |  * logicas, de modo que se puede ver el doble de nucleos reales.
  67 |  *
  68 |  * Ejemplo real (este equipo): un Ryzen 7 con SMT activo
  69 |  *
  70 |  *     nproc                              -> 16   (CPU logicas)
  71 |  *     lscpu | grep Core                  ->  8   (nucleos fisicos)
  72 |  *     cat /sys/devices/system/cpu/cpu0/topology/core_id   -> 0
  73 |  *     cat /sys/devices/system/cpu/cpu8/topology/core_id   -> 0
  74 |  *     cat /sys/devices/system/cpu/cpu8/topology/thread_siblings_list -> 0,8
  75 |  *
  76 |  * Es decir: las CPU 0 y 8 son las dos halves del MISMO nucleo fisico 0.
  77 |  *
  78 |  * De donde sale la informacion
  79 |  * ----------------------------
  80 |  * En Linux, sysfs expone la topologia de cada CPU en:
  81 |  *
  82 |  *     /sys/devices/system/cpu/cpuN/topology/core_id
  83 |  *
  84 |  * que contiene el indice del nucleo FISICO al que pertenece la CPU logica N.
  85 |  * Hay un archivo por CPU logica; contando los valores DISTINTOS se obtiene el
  86 |  * numero de nucleos fisicos (8 en el ejemplo).
  87 |  *
  88 |  * Lo que hace este programa con los datos
  89 |  * ---------------------------------------
  90 |  *  1. Abre /sys/devices/system/cpu con opendir().
  91 |  *  2. Recorre las entradas con readdir() y se queda solo con las que se
  92 |  *     llaman "cpu" seguido de digitos (cpu0, cpu1, ... cpu15). Se descartan
  93 |  *     "cpuidle", "cpufreq", "cpuidle" y el resto de entradas del directorio.
  94 |  *  3. Para cada CPU valida el numero con strtol() y exige que no sobre
  95 |  *     ningun caracter (asi "cpufreq" queda descartado).
  96 |  *  4. Construye la ruta .../cpuN/topology/core_id y lee el numero con
  97 |  *     fopen() + fscanf().
  98 |  *  5. Guarda el valor en un arreglo pequeno y cuenta solo los que NO estaban
  99 |  *     antes (comparacion lineal: son poche entradas, no compensa ordenar).
 100 |  *  6. Devuelve cuantos nucleos fisicos hay.
 101 |  *
 102 |  * Valores de retorno
 103 |  * ------------------
 104 |  *   > 0  numero de nucleos fisicos detectados.
 105 |  *   = 0  no se pudo determinar (sysfs ausente, por ejemplo en otro sistema
 106 |  *        operativo). En ese caso el programa NO muestra el dato: es mejor
 107 |  *        callar que inventar un numero.
 108 |  */
 109 | static int nucleos_fisicos(void) {
 110 |     static const char *raiz = "/sys/devices/system/cpu"; /* raiz del sysfs */
 111 |     char ruta[256];                       /* ruta completa al archivo core_id */
 112 |     int ids[MAX_HILOS * 4];               /* nucleos fisicos ya vistos */
 113 |     int total = 0;                        /* CPUs examinate (diagnostico) */
 114 |     int unicos = 0;                       /* nucleos fisicos distintos */
 115 |     int j;
 116 |     DIR *dir;
 117 |     struct dirent *entrada;
 118 | 
 119 |     dir = opendir(raiz);
 120 |     if (dir == NULL)
 121 |         return 0;                          /* sin sysfs: no hay dato */
 122 | 
 123 |     while ((entrada = readdir(dir)) != NULL && total < (int)(sizeof(ids) / sizeof(ids[0]))) {
 124 |         char *fin;                         /* puntero al final del numero leido */
 125 |         long valor;                        /* valor de core_id */
 126 |         int cpu;                           /* indice de la CPU logica */
 127 | 
 128 |         /* Solo interesan las entradas "cpu" + digitos (cpu0, cpu1, ...). */
 129 |         if (strncmp(entrada->d_name, "cpu", 3) != 0)
 130 |             continue;
 131 |         cpu = (int)strtol(entrada->d_name + 3, &fin, 10);
 132 |         if (fin == entrada->d_name + 3 || *fin != '\0')
 133 |             continue;                      /* "cpufreq", "cpuidle", ... no valen */
 134 | 
 135 |         /* Lee el indice del nucleo fisico de esta CPU logica. */
 136 |         snprintf(ruta, sizeof(ruta), "%s/cpu%d/topology/core_id", raiz, cpu);
 137 |         FILE *f = fopen(ruta, "r");
 138 |         if (f == NULL)
 139 |             continue;                      /* esa CPU no expone topologia */
 140 |         if (fscanf(f, "%ld", &valor) != 1)
 141 |             valor = cpu; /* sin core_id: cada CPU se cuenta aparte */
 142 |         fclose(f);
 143 | 
 144 |         /* cuenta el valor solo si es un nucleo fisico nuevo. */
 145 |         for (j = 0; j < unicos; j++) {
 146 |             if (ids[j] == (int)valor)
 147 |                 break;
 148 |         }
 149 |         if (j == unicos)
 150 |             ids[unicos++] = (int)valor;
 151 |         total++;
 152 |     }
 153 |     closedir(dir);
 154 |     return unicos;
 155 | }
 156 | 
 157 | /* Instante actual en segundos (reloj monotonic) */
 158 | static double ahora(void) {
 159 |     struct timespec ts;
 160 | 
 161 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
 162 |         return 0.0;
 163 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
 164 | }
 165 | 
 166 | static void uso(const char *prog) {
 167 |     fprintf(stderr,
 168 |             "Uso: %s [cantidad] [hilos]\n"
 169 |             "  cantidad por defecto: %llu edades\n"
 170 |             "  hilos por defecto: las CPU logicas disponibles (maximo %d)\n",
 171 |             prog, (unsigned long long)N_DEFECTO, MAX_HILOS);
 172 | }
 173 | 
 174 | /* Parsea un numero entero positivo */
 175 | static int leer_numero(const char *texto, size_t *valor) {
 176 |     char *fin = NULL;
 177 |     unsigned long long numero;
 178 | 
 179 |     numero = strtoull(texto, &fin, 10);
 180 |     if (fin == texto || *fin != '\0' || numero == 0 || texto[0] == '-' ||
 181 |         numero > (unsigned long long)SIZE_MAX)
 182 |         return 0;
 183 |     *valor = (size_t)numero;
 184 |     return 1;
 185 | }
 186 | 
 187 | /* Genera edades aleatorias entre EDAD_MIN y EDAD_MAX */
 188 | static void generar_edades(uint8_t *datos, size_t n) {
 189 |     size_t i;
 190 | 
 191 |     for (i = 0; i < n; i++)
 192 |         datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
 193 | }
 194 | 
 195 | /* -------------------------- version secuencial -------------------------- */
 196 | 
 197 | static long double promedio_secuencial(const uint8_t *datos, size_t n) {
 198 |     uint64_t suma = 0;
 199 |     size_t i;
 200 | 
 201 |     for (i = 0; i < n; i++)
 202 |         suma += datos[i];
 203 |     return (long double)suma / (long double)n;
 204 | }
 205 | 
 206 | static void moda_secuencial(const uint8_t *datos, size_t n,
 207 |                             size_t *moda, size_t *frecuencia) {
 208 |     size_t histo[NUM_EDADES];
 209 |     size_t i;
 210 | 
 211 |     memset(histo, 0, sizeof(histo));
 212 |     for (i = 0; i < n; i++)
 213 |         histo[datos[i]]++;
 214 |     *moda = EDAD_MIN;
 215 |     *frecuencia = 0;
 216 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 217 |         if (histo[i] > *frecuencia) {
 218 |             *frecuencia = histo[i];
 219 |             *moda = i;
 220 |         }
 221 |     }
 222 | }
 223 | 
 224 | static long double varianza_secuencial(const uint8_t *datos, size_t n,
 225 |                                        long double promedio) {
 226 |     long double suma = 0.0L;
 227 |     size_t i;
 228 | 
 229 |     for (i = 0; i < n; i++) {
 230 |         long double d = (long double)datos[i] - promedio;
 231 |         suma += d * d;
 232 |     }
 233 |     return suma / (long double)n;
 234 | }
 235 | 
 236 | static long double mediana_secuencial(const uint8_t *datos, size_t n) {
 237 |     size_t histo[NUM_EDADES];
 238 |     size_t objetivo1 = (n + 1) / 2;
 239 |     size_t objetivo2 = (n + 2) / 2;
 240 |     size_t acumulado = 0;
 241 |     size_t i;
 242 |     long double v1 = -1.0L;
 243 |     long double v2 = -1.0L;
 244 | 
 245 |     memset(histo, 0, sizeof(histo));
 246 |     for (i = 0; i < n; i++)
 247 |         histo[datos[i]]++;
 248 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 249 |         acumulado += histo[i];
 250 |         if (v1 < 0.0L && acumulado >= objetivo1)
 251 |             v1 = (long double)i;
 252 |         if (acumulado >= objetivo2) {
 253 |             v2 = (long double)i;
 254 |             break;
 255 |         }
 256 |     }
 257 |     return (v1 + v2) / 2.0L;
 258 | }
 259 | 
 260 | /* -------------------------- version paralela --------------------------- */
 261 | 
 262 | /* Cada hilo procesa solo su rango y la fase indicada */
 263 | static void *trabajar(void *arg) {
 264 |     Tarea *t = (Tarea *)arg;
 265 |     size_t i;
 266 |     double inicio = ahora();
 267 | 
 268 |     t->suma = 0.0L;
 269 |     t->suma_cuad = 0.0L;
 270 |     memset(&t->histo, 0, sizeof(t->histo));
 271 | 
 272 |     for (i = t->inicio; i < t->fin; i++) {
 273 |         uint8_t edad = t->datos[i];
 274 |         switch (t->fase) {
 275 |             case FASE_PROMEDIO:
 276 |                 t->suma += (long double)edad;
 277 |                 break;
 278 |             case FASE_MODA:
 279 |             case FASE_MEDIANA:
 280 |                 t->histo.frecuencia[edad]++;
 281 |                 break;
 282 |             case FASE_VARIANZA:
 283 |                 break;
 284 |             default:
 285 |                 break;
 286 |         }
 287 |     }
 288 |     t->tiempo = ahora() - inicio;
 289 |     return NULL;
 290 | }
 291 | 
 292 | /* Fase de varianza: necesita el promedio ya calculado */
 293 | static void *trabajar_varianza(void *arg) {
 294 |     Tarea *t = (Tarea *)arg;
 295 |     size_t i;
 296 |     double inicio = ahora();
 297 | 
 298 |     t->suma_cuad = 0.0L;
 299 |     /* El promedio global se guarda temporalmente en t->suma */
 300 |     for (i = t->inicio; i < t->fin; i++) {
 301 |         long double d = (long double)t->datos[i] - t->suma;
 302 |         t->suma_cuad += d * d;
 303 |     }
 304 |     t->tiempo = ahora() - inicio;
 305 |     return NULL;
 306 | }
 307 | 
 308 | /* Lanza y espera los hilos de una fase; guarda el tiempo de cada uno */
 309 | static void ejecutar_fase(Tarea *tareas, int nhilos, Fase fase,
 310 |                           double tiempos[NUM_FASES][MAX_HILOS]) {
 311 |     pthread_t hilos[MAX_HILOS];
 312 |     int i;
 313 | 
 314 |     for (i = 0; i < nhilos; i++) {
 315 |         tareas[i].fase = fase;
 316 |         if (fase == FASE_VARIANZA)
 317 |             pthread_create(&hilos[i], NULL, trabajar_varianza, &tareas[i]);
 318 |         else
 319 |             pthread_create(&hilos[i], NULL, trabajar, &tareas[i]);
 320 |     }
 321 |     for (i = 0; i < nhilos; i++) {
 322 |         pthread_join(hilos[i], NULL);
 323 |         tiempos[fase][i] = tareas[i].tiempo;
 324 |     }
 325 | }
 326 | 
 327 | /* Reduce los histogramas parciales en uno solo */
 328 | static void reducir_histograma(const Tarea *tareas, int nhilos, Histograma *total) {
 329 |     int h, i;
 330 | 
 331 |     memset(total, 0, sizeof(*total));
 332 |     for (h = 0; h < nhilos; h++) {
 333 |         for (i = EDAD_MIN; i <= EDAD_MAX; i++)
 334 |             total->frecuencia[i] += tareas[h].histo.frecuencia[i];
 335 |     }
 336 | }
 337 | 
 338 | static long double reducir_suma(const Tarea *tareas, int nhilos, size_t n) {
 339 |     long double total = 0.0L;
 340 |     int i;
 341 | 
 342 |     for (i = 0; i < nhilos; i++)
 343 |         total += tareas[i].suma;
 344 |     return total / (long double)n;
 345 | }
 346 | 
 347 | static long double reducir_varianza(const Tarea *tareas, int nhilos, size_t n) {
 348 |     long double total = 0.0L;
 349 |     int i;
 350 | 
 351 |     for (i = 0; i < nhilos; i++)
 352 |         total += tareas[i].suma_cuad;
 353 |     return total / (long double)n;
 354 | }
 355 | 
 356 | static size_t reducir_moda(const Histograma *histo) {
 357 |     size_t mejor = EDAD_MIN;
 358 |     size_t frecuencia = 0;
 359 |     size_t i;
 360 | 
 361 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 362 |         if (histo->frecuencia[i] > frecuencia) {
 363 |             frecuencia = histo->frecuencia[i];
 364 |             mejor = i;
 365 |         }
 366 |     }
 367 |     return mejor;
 368 | }
 369 | 
 370 | static long double reducir_mediana(const Histograma *histo, size_t n) {
 371 |     size_t objetivo1 = (n + 1) / 2;
 372 |     size_t objetivo2 = (n + 2) / 2;
 373 |     size_t acumulado = 0;
 374 |     size_t i;
 375 |     long double v1 = -1.0L;
 376 |     long double v2 = -1.0L;
 377 | 
 378 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 379 |         acumulado += histo->frecuencia[i];
 380 |         if (v1 < 0.0L && acumulado >= objetivo1)
 381 |             v1 = (long double)i;
 382 |         if (acumulado >= objetivo2) {
 383 |             v2 = (long double)i;
 384 |             break;
 385 |         }
 386 |     }
 387 |     return (v1 + v2) / 2.0L;
 388 | }
 389 | 
 390 | /* Frecuencia de la moda calculada a partir del histograma reducido */
 391 | static size_t frecuencia_de_moda(const Histograma *histo, size_t moda) {
 392 |     return histo->frecuencia[moda];
 393 | }
 394 | 
 395 | /* Imprime la tabla de tiempos por hilo y fase */
 396 | static void imprimir_tiempos(const double tiempos[NUM_FASES][MAX_HILOS], int nhilos) {
 397 |     const char *nombres[NUM_FASES] = { "Promedio", "Moda", "Varianza", "Mediana" };
 398 |     int f, i;
 399 | 
 400 |     printf("\n%-8s", "Hilo");
 401 |     for (f = 0; f < NUM_FASES; f++)
 402 |         printf(" %10s", nombres[f]);
 403 |     printf("\n------------------------------------------------------------\n");
 404 | 
 405 |     for (i = 0; i < nhilos; i++) {
 406 |         printf("%-8d", i);
 407 |         for (f = 0; f < NUM_FASES; f++)
 408 |             printf(" %10.4f", tiempos[f][i]);
 409 |         printf("\n");
 410 |     }
 411 | }
 412 | 
 413 | /* Compara ambos resultados y devuelve 1 si coinciden */
 414 | static int coinciden(const Resultados *a, const Resultados *b) {
 415 |     long double d1 = a->promedio - b->promedio;
 416 |     long double d2 = a->varianza - b->varianza;
 417 |     long double d3 = a->mediana - b->mediana;
 418 | 
 419 |     if (d1 < 0.0L) d1 = -d1;
 420 |     if (d2 < 0.0L) d2 = -d2;
 421 |     if (d3 < 0.0L) d3 = -d3;
 422 |     return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
 423 |            a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
 424 | }
 425 | 
 426 | int main(int argc, char **argv) {
 427 |     size_t n = (size_t)N_DEFECTO;
 428 |     size_t nhilos_tmp;
 429 |     int nhilos;
 430 |     int nucleos;
 431 |     uint8_t *datos;
 432 |     Tarea tareas[MAX_HILOS];
 433 |     double tiempos[NUM_FASES][MAX_HILOS];
 434 |     double inicio, generacion, t_sec, t_par;
 435 |     long double tamanio;
 436 |     Resultados sec, par;
 437 |     Histograma histo;
 438 |     int i;
 439 | 
 440 |     nhilos = (int)sysconf(_SC_NPROCESSORS_ONLN);
 441 |     if (nhilos < 1)
 442 |         nhilos = 1;
 443 |     if (nhilos > MAX_HILOS)
 444 |         nhilos = MAX_HILOS;
 445 | 
 446 |     if (argc > 3) {
 447 |         uso(argv[0]);
 448 |         return 1;
 449 |     }
 450 |     if (argc >= 2 && !leer_numero(argv[1], &n)) {
 451 |         fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
 452 |         uso(argv[0]);
 453 |         return 1;
 454 |     }
 455 |     if (argc == 3 && !leer_numero(argv[2], &nhilos_tmp)) {
 456 |         fprintf(stderr, "Numero de hilos invalido: %s\n", argv[2]);
 457 |         uso(argv[0]);
 458 |         return 1;
 459 |     }
 460 |     if (argc == 3) {
 461 |         if (nhilos_tmp < 1 || nhilos_tmp > MAX_HILOS) {
 462 |             fprintf(stderr, "Los hilos deben estar entre 1 y %d\n", MAX_HILOS);
 463 |             return 1;
 464 |         }
 465 |         nhilos = (int)nhilos_tmp;
 466 |     }
 467 | 
 468 |     if (n > SIZE_MAX / sizeof(*datos)) {
 469 |         fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
 470 |         return 1;
 471 |     }
 472 | 
 473 |     datos = (uint8_t *)malloc(n * sizeof(*datos));
 474 |     if (datos == NULL) {
 475 |         perror("malloc");
 476 |         return 1;
 477 |     }
 478 | 
 479 |     srand((unsigned)time(NULL));
 480 |     printf("=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===\n\n");
 481 |     printf("Cantidad de edades : %zu\n", n);
 482 |     printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
 483 |     printf("Hilos              : %d\n", nhilos);
 484 |     printf("CPU logicas        : %d\n", (int)sysconf(_SC_NPROCESSORS_ONLN));
 485 |     nucleos = nucleos_fisicos();
 486 |     if (nucleos > 0) {
 487 |         printf("Nucleos fisicos    : %d", nucleos);
 488 |         if (nucleos < nhilos)
 489 |             printf(" (SMT x%d)", nhilos / nucleos);
 490 |         printf("\n");
 491 |     }
 492 |     tamanio = (long double)(n * sizeof(*datos)) / (1024.0L * 1024.0L);
 493 |     printf("Memoria del arreglo: %.2Lf MiB\n\n", tamanio);
 494 | 
 495 |     inicio = ahora();
 496 |     generar_edades(datos, n);
 497 |     generacion = ahora() - inicio;
 498 |     printf("Generacion         : %.4f s\n", generacion);
 499 | 
 500 |     /* ------------------------ secuencial ------------------------ */
 501 |     inicio = ahora();
 502 |     sec.promedio = promedio_secuencial(datos, n);
 503 |     moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
 504 |     sec.varianza = varianza_secuencial(datos, n, sec.promedio);
 505 |     sec.mediana = mediana_secuencial(datos, n);
 506 |     t_sec = ahora() - inicio;
 507 | 
 508 |     printf("\n--- RESULTADOS SECUENCIALES ---\n");
 509 |     printf("Promedio           : %.6Lf\n", sec.promedio);
 510 |     printf("Moda               : %zu (frecuencia %zu)\n", sec.moda, sec.frecuencia_moda);
 511 |     printf("Varianza           : %.6Lf\n", sec.varianza);
 512 |     printf("Mediana            : %.6Lf\n", sec.mediana);
 513 |     printf("Tiempo secuencial  : %.4f s\n", t_sec);
 514 | 
 515 |     /* ------------------------- paralelo ------------------------- */
 516 |     for (i = 0; i < nhilos; i++) {
 517 |         size_t inicio_rango = (n / (size_t)nhilos) * (size_t)i +
 518 |                               (size_t)i * (n % (size_t)nhilos) / (size_t)nhilos;
 519 |         size_t fin_rango = (n / (size_t)nhilos) * (size_t)(i + 1) +
 520 |                            (size_t)(i + 1) * (n % (size_t)nhilos) / (size_t)nhilos;
 521 |         tareas[i].id = i;
 522 |         tareas[i].datos = datos;
 523 |         tareas[i].inicio = inicio_rango;
 524 |         tareas[i].fin = fin_rango;
 525 |         tareas[i].tiempo = 0.0;
 526 |     }
 527 | 
 528 |     inicio = ahora();
 529 | 
 530 |     ejecutar_fase(tareas, nhilos, FASE_PROMEDIO, tiempos);
 531 |     par.promedio = reducir_suma(tareas, nhilos, n);
 532 | 
 533 |     ejecutar_fase(tareas, nhilos, FASE_MODA, tiempos);
 534 |     reducir_histograma(tareas, nhilos, &histo);
 535 |     par.moda = reducir_moda(&histo);
 536 |     par.frecuencia_moda = frecuencia_de_moda(&histo, par.moda);
 537 | 
 538 |     for (i = 0; i < nhilos; i++)
 539 |         tareas[i].suma = par.promedio; /* el promedio global para la varianza */
 540 |     ejecutar_fase(tareas, nhilos, FASE_VARIANZA, tiempos);
 541 |     par.varianza = reducir_varianza(tareas, nhilos, n);
 542 | 
 543 |     ejecutar_fase(tareas, nhilos, FASE_MEDIANA, tiempos);
 544 |     reducir_histograma(tareas, nhilos, &histo);
 545 |     par.mediana = reducir_mediana(&histo, n);
 546 | 
 547 |     t_par = ahora() - inicio;
 548 | 
 549 |     printf("\n--- RESULTADOS PARALELOS ---\n");
 550 |     printf("Promedio           : %.6Lf\n", par.promedio);
 551 |     printf("Moda               : %zu (frecuencia %zu)\n", par.moda, par.frecuencia_moda);
 552 |     printf("Varianza           : %.6Lf\n", par.varianza);
 553 |     printf("Mediana            : %.6Lf\n", par.mediana);
 554 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 555 | 
 556 |     imprimir_tiempos(tiempos, nhilos);
 557 | 
 558 |     printf("\n--- COMPARACION ---\n");
 559 |     printf("Secuencial         : %.4f s\n", t_sec);
 560 |     printf("Paralelo           : %.4f s\n", t_par);
 561 |     if (t_par > 0.0)
 562 |         printf("Aceleracion        : %.2fx %s\n", t_sec / t_par,
 563 |                t_sec / t_par > 1.0 ? VERDE "(mas rapido)" RESET : AMARILLO "(mas lento)" RESET);
 564 |     printf("Resultados         : %s\n",
 565 |            coinciden(&sec, &par) ? VERDE "coinciden" RESET : AMARILLO "difieren" RESET);
 566 | 
 567 |     free(datos);
 568 |     return 0;
 569 | }
```

## 2. Funciones propias

#### `nucleos_fisicos()`

- **Línea de inicio:** 109
- **Propósito:** contar los núcleos físicos reales del equipo, que no coinciden con el número de CPU lógicas cuando hay SMT (hyper-threading) activo.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `int` — cantidad de núcleos físicos distintos detectados; `0` si `/sys/devices/system/cpu` no existe o no se puede abrir, en cuyo caso el dato no se muestra.
- **Papel concreto en el programa:** recorre `/sys/devices/system/cpu` con `opendir`/`readdir`, filtra las entradas `cpu<dígitos>`, lee `topology/core_id` de cada CPU con `fopen`/`fscanf` y cuenta los valores distintos. `main` la invoca en la línea 485 e imprime `Nucleos fisicos : 8 (SMT x2)`; los 16 hilos por fase siguen siendo 16 porque son CPU lógicas.
- **Comentarios añadidos en el fuente (líneas 52-108 y en línea):** el bloque de comentario previo a la función documenta qué es el **sysfs** (el sistema de archivos virtual que el kernel monta en `/sys`, donde cada CPU publica `cpuN/topology/core_id` con el índice del núcleo físico que la contiene), por qué **`sysconf(_SC_NPROCESSORS_ONLN)` devuelve CPU lógicas y no núcleos** (con SMT cada núcleo expone dos hilos de hardware, así que 16 CPU lógicas son 8 núcleos), los **seis pasos del recorrido** (`opendir` → `readdir` + filtro → `strtol` → `fopen`/`fscanf` → comparación lineal → conteo) y los **valores de retorno** (`> 0` núcleos detectados, `= 0` sysfs ausente y el dato no se muestra). En línea, cada variable lleva su comentario (`raiz`, `ruta`, `ids`, `total`, `unicos`, `fin`, `valor`, `cpu`) y cada rama explica su caso (`return 0` sin sysfs, `continue` para entradas que no son CPU o que no exponen topología, y el `valor = cpu` de reserva cuando no se puede leer el `core_id`).

#### `ahora()`

- **Línea de inicio:** 158
- **Propósito:** obtener el instante actual del reloj monotónico en segundos como número de punto flotante.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `double` — segundos desde un origen arbitrario y estable; devuelve `0.0` si `clock_gettime` falla.
- **Papel concreto en el programa:** es la base de todas las mediciones: generación, bloque secuencial, bloque paralelo y el tiempo interno de cada hilo en `trabajar` y `trabajar_varianza`.

#### `uso()`

- **Línea de inicio:** 166
- **Propósito:** imprimir en `stderr` la ayuda de invocacion del programa.
- **Parámetros:** `const char *prog` — nombre del ejecutable, que se inserta en el mensaje.
- **Valor de retorno:** `void` — no devuelve valor.
- **Papel concreto en el programa:** se llama desde `main` cuando hay mas de tres argumentos o cuando la cantidad o el número de hilos no son validos.

#### `leer_numero()`

- **Línea de inicio:** 175
- **Propósito:** convertir una cadena decimal en un `size_t` positivo con validación estricta.
- **Parámetros:** `const char *texto` — cadena a convertir; `size_t *valor` — destino del valor ya convertido.
- **Valor de retorno:** `int` — `1` si la cadena es valida y `0` si esta vacia, tiene caracteres sobrantes, es cero, negativa o excede `SIZE_MAX`.
- **Papel concreto en el programa:** valida los dos argumentos opcionales de `main` (`cantidad` y `hilos`) antes de usarlos.

#### `generar_edades()`

- **Línea de inicio:** 188
- **Propósito:** llenar el arreglo con edades aleatorias uniformes entre 1 y 100.
- **Parámetros:** `uint8_t *datos` — arreglo destino; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `void` — el resultado queda escrito en `datos`.
- **Papel concreto en el programa:** ejecuta la etapa de generación cronometrada en `main` (líneas 495-497), antes de que empiecen las comparaciones.

#### `promedio_secuencial()`

- **Línea de inicio:** 197
- **Propósito:** calcular la media aritmetica de las edades en una sola pasada.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad de elementos.
- **Valor de retorno:** `long double` — promedio de los `n` valores.
- **Papel concreto en el programa:** produce la referencia secuencial del promedio en `main` (línea 502); acumula en `uint64_t` y divide ya en `long double`.

#### `moda_secuencial()`

- **Línea de inicio:** 206
- **Propósito:** encontrar la edad mas frecuente mediante un histograma de 101 contadores.
- **Parámetros:** `const uint8_t *datos` — arreglo de edades; `size_t n` — cantidad; `size_t *moda` y `size_t *frecuencia` — salidas.
- **Valor de retorno:** `void` — devuelve la moda y su frecuencia a traves de los punteros.
- **Papel concreto en el programa:** referencia secuencial de la moda (línea 503); no ordena los datos y recorre las edades de 1 a 100 en orden creciente.

#### `varianza_secuencial()`

- **Línea de inicio:** 224
- **Propósito:** calcular la varianza poblacional como promedio de las diferencias al cuadrado respecto de la media.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad; `long double promedio` — media ya calculada.
- **Valor de retorno:** `long double` — varianza de los datos.
- **Papel concreto en el programa:** referencia secuencial de la varianza (línea 504); recibe el promedio secuencial para no recalcularlo.

#### `mediana_secuencial()`

- **Línea de inicio:** 236
- **Propósito:** obtener la mediana acumulando el histograma hasta las posiciones centrales.
- **Parámetros:** `const uint8_t *datos` — arreglo; `size_t n` — cantidad.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** referencia secuencial de la mediana (línea 505); usa los objetivos `(n+1)/2` y `(n+2)/2` sin ordenar el arreglo.

#### `trabajar()`

- **Línea de inicio:** 263
- **Propósito:** cuerpo generico de los hilos de las fases de promedio, moda y mediana.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; contiene el rango, la fase y los acumuladores del hilo.
- **Valor de retorno:** `void *` — siempre `NULL`; los resultados se dejan en la estructura `Tarea`.
- **Papel concreto en el programa:** pone a cero su suma y su histograma, recorre solo `[inicio, fin)` y segun la fase acumula la suma o incrementa el contador de la edad; cronometra su propia trabajo.

#### `trabajar_varianza()`

- **Línea de inicio:** 293
- **Propósito:** cuerpo especifico de los hilos de la fase de varianza.
- **Parámetros:** `void *arg` — se convierte a `Tarea *`; `t->suma` contiene el promedio global calculado en la fase anterior.
- **Valor de retorno:** `void *` — siempre `NULL`; deja la suma de cuadrados en `t->suma_cuad`.
- **Papel concreto en el programa:** resuelve la dependencia de la varianza respecto del promedio global sin necesidad de sincronización durante la fase; también mide su propio tiempo.

#### `ejecutar_fase()`

- **Línea de inicio:** 309
- **Propósito:** lanzar `nhilos` hilos para una fase, esperar a todos y guardar el tiempo de cada uno.
- **Parámetros:** `Tarea *tareas` — vector de tareas; `int nhilos` — número de hilos; `Fase fase` — fase a ejecutar; `double tiempos[NUM_FASES][MAX_HILOS]` — tabla de tiempos.
- **Valor de retorno:** `void` — no devuelve valor; actualiza `tiempos[fase][i]`.
- **Papel concreto en el programa:** centraliza `pthread_create` y `pthread_join`; elige `trabajar` o `trabajar_varianza` segun la fase y garantiza que las reducciones empiecen solo después de que todos los hilos terminaron.

#### `reducir_histograma()`

- **Línea de inicio:** 328
- **Propósito:** sumar los histogramas parciales de todos los hilos en un histograma global de 101 contadores.
- **Parámetros:** `const Tarea *tareas` — vector de tareas con sus histogramas; `int nhilos` — número de hilos; `Histograma *total` — histograma reducido de salida.
- **Valor de retorno:** `void` — el resultado queda en `total`.
- **Papel concreto en el programa:** se usa dos veces en `main`: antes de `reducir_moda` (línea 534) y antes de `reducir_mediana` (línea 544).

#### `reducir_suma()`

- **Línea de inicio:** 338
- **Propósito:** sumar las contribuciones parciales y dividir entre `n` para obtener el promedio global.
- **Parámetros:** `const Tarea *tareas` — sumas parciales; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio paralelo.
- **Papel concreto en el programa:** cierra la fase de promedio en `main` (línea 531) y entrega el valor que después se copiara a los hilos de la varianza.

#### `reducir_varianza()`

- **Línea de inicio:** 347
- **Propósito:** sumar las sumas de cuadrados parciales y dividir entre `n`.
- **Parámetros:** `const Tarea *tareas` — valores `suma_cuad` de cada hilo; `int nhilos` — número de hilos; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — varianza paralela.
- **Papel concreto en el programa:** produce la varianza del bloque paralelo en la línea 541 de `main`.

#### `reducir_moda()`

- **Línea de inicio:** 356
- **Propósito:** buscar la edad con la frecuencia maxima dentro del histograma ya reducido.
- **Parámetros:** `const Histograma *histo` — histograma global.
- **Valor de retorno:** `size_t` — edad que actua como moda.
- **Papel concreto en el programa:** determina la moda paralela en la línea 535; la comparación estricta hace que un empate se resuelva por la edad menor.

#### `reducir_mediana()`

- **Línea de inicio:** 370
- **Propósito:** localizar los dos valores centrales recorriendo el histograma acumulado.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t n` — total de edades.
- **Valor de retorno:** `long double` — promedio de los dos valores centrales.
- **Papel concreto en el programa:** determina la mediana paralela en la línea 545 sin ordenar los 130 millones de edades.

#### `frecuencia_de_moda()`

- **Línea de inicio:** 391
- **Propósito:** consultar cuantas veces aparece la moda en el histograma reducido.
- **Parámetros:** `const Histograma *histo` — histograma global; `size_t moda` — edad ya elegida.
- **Valor de retorno:** `size_t` — frecuencia de esa edad.
- **Papel concreto en el programa:** completa el resultado paralelo de la moda en la línea 536 para poder compararlo con el secuencial.

#### `imprimir_tiempos()`

- **Línea de inicio:** 396
- **Propósito:** mostrar la tabla de tiempos de cada hilo en cada una de las cuatro fases.
- **Parámetros:** `const double tiempos[NUM_FASES][MAX_HILOS]` — tabla llenada por `ejecutar_fase`; `int nhilos` — número de filas.
- **Valor de retorno:** `void` — no devuelve valor; imprime por salida estandar.
- **Papel concreto en el programa:** cumple la exigencia de mostrar el tiempo por hilo o núcleo; se invoca en la línea 556 de `main`.

#### `coinciden()`

- **Línea de inicio:** 414
- **Propósito:** comparar los resultados secuencial y paralelo con una tolerancia numerica.
- **Parámetros:** `const Resultados *a` — resultados secuenciales; `const Resultados *b` — resultados paralelos.
- **Valor de retorno:** `int` — `1` si coinciden y `0` si difieren.
- **Papel concreto en el programa:** decide la última línea de la salida (líneas 564-565); promedio, varianza y mediana se comparan con tolerancia `1e-6`, moda y frecuencia de forma exacta.

#### `main()`

- **Línea de inicio:** 426
- **Propósito:** punto de entrada: configurar, validar, generar, calcular en las dos versiones, medir, comparar y liberar.
- **Parámetros:** `int argc` — número de argumentos; `char **argv` — vector de argumentos.
- **Valor de retorno:** `int` — `0` si termina correctamente y `1` ante argumentos, cantidad o memoria invalidos.
- **Papel concreto en el programa:** detecta las CPU lógicas con `sysconf` y los núcleos físicos con `nucleos_fisicos()`, reparte los rangos continuos entre los hilos (líneas 516-526), ejecuta las cuatro fases con sus reducciones (530-545), imprime la comparación y libera el arreglo.

## 3. Funciones del sistema

#### `clock_gettime()`

- **Cabecera requerida:** `<time.h>` (interfaz POSIX; requiere `CLOCK_MONOTONIC`).
- **Propósito:** leer el instante actual de un reloj del sistema con resolución de nanosegundos.
- **Parámetros:** `clockid_t id` — identificador del reloj, aquí `CLOCK_MONOTONIC`; `struct timespec *tp` — destino con los campos `tv_sec` y `tv_nsec`.
- **Valor de retorno:** `int` — `0` si tiene exito y `-1` en caso de error.
- **Uso concreto en este programa:** línea 161, dentro de `ahora()`; se comprueba el retorno y se convierten segundos y nanosegundos a `double`.

#### `closedir()`

- **Cabecera requerida:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** cerrar el directorio abierto con `opendir` y liberar su descriptor.
- **Parámetros:** `DIR *dirp` — directorio abierto.
- **Valor de retorno:** `int` — `0` si se cierra correctamente, `-1` si falla; se ignora.
- **Uso concreto en este programa:** línea 153, al final de `nucleos_fisicos()`, después de recorrer todas las entradas de `/sys/devices/system/cpu`.

#### `fclose()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** cerrar un flujo de archivo abierto con `fopen`.
- **Parámetros:** `FILE *stream` — flujo a cerrar.
- **Valor de retorno:** `int` — `0` si se cierra correctamente, `EOF` si falla; se ignora.
- **Uso concreto en este programa:** línea 142 de `nucleos_fisicos()`, después de leer con `fscanf` el `core_id` de una CPU.

#### `fopen()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** abrir un archivo en modo lectura y devolver un descriptor de flujo.
- **Parámetros:** `const char *pathname` — ruta a abrir, aquí `<raiz>/cpu<N>/topology/core_id`; `const char *mode` — modo, aquí `"r"`.
- **Valor de retorno:** `FILE *` — flujo de lectura, o `NULL` si no se pudo abrir.
- **Uso concreto en este programa:** línea 137 de `nucleos_fisicos()`: si `fopen` devuelve `NULL` (por ejemplo, si esa CPU no expone `topology`), el bucle hace `continue` y esa CPU se descarta.

#### `fprintf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un flujo arbitrario, aquí la salida de error estandar.
- **Parámetros:** `FILE *flujo` (`stderr`), `const char *formato` y los argumentos que consume el formato.
- **Valor de retorno:** `int` — número de caracteres escritos, o negativo si falla; se ignora.
- **Uso concreto en este programa:** líneas 167-171 en `uso()` y líneas 451, 456, 462 y 469 de `main` para los mensajes de error.

#### `free()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** devolver al asignador la memoria reservada dinamicamente.
- **Parámetros:** `void *puntero` — bloque a liberar, aquí `datos`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 567, al final de `main`, después de haber impreso todos los resultados.

#### `fscanf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** leer datos de un flujo y convertirlos segun un formato, indicando cuantos elementos se leyeron.
- **Parámetros:** `FILE *stream` — flujo abierto con `fopen`; `const char *format` — aquí `"%ld"`; `long *valor` — destino del `core_id`.
- **Valor de retorno:** `int` — número de elementos convertidos (`1` si se leyo uno), o `EOF`/cero si falla.
- **Uso concreto en este programa:** línea 140 de `nucleos_fisicos()`: si `fscanf` no devuelve `1`, se usa el índice de la CPU como `core_id` alternativo para no perderla.

#### `malloc()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** reservar un bloque contiguo de memoria de `n` bytes para el arreglo de edades.
- **Parámetros:** `size_t tamano` — número de bytes, aquí `n * sizeof(*datos)`.
- **Valor de retorno:** `void *` — puntero al bloque, convertible a `uint8_t *`, o `NULL` si falla.
- **Uso concreto en este programa:** línea 473 de `main`; el resultado se comprueba en la línea 474 antes de seguir.

#### `memset()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** rellenar un bloque de memoria con un byte constante, usado aquí para poner contadores a cero.
- **Parámetros:** `void *destino` — histograma; `int valor` — `0`; `size_t longitud` — `sizeof` del histograma.
- **Valor de retorno:** `void *` — el mismo `destino`; se ignora.
- **Uso concreto en este programa:** líneas 211 y 245 (histogramas secuenciales), 270 (histograma de cada hilo) y 331 (histograma reducido).

#### `opendir()`

- **Cabecera requerida:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** abrir un directorio y devolver un descriptor para recorrer sus entradas.
- **Parámetros:** `const char *name` — ruta del directorio, aquí `"/sys/devices/system/cpu"`.
- **Valor de retorno:** `DIR *` — descriptor del directorio, o `NULL` si no se pudo abrir.
- **Uso concreto en este programa:** línea 119 de `nucleos_fisicos()`: si el sysfs no está disponible (por ejemplo, en otro sistema operativo) devuelve `NULL` y la función retorna `0`, de modo que el programa omite la línea de núcleos físicos sin fallar.

#### `perror()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` un mensaje seguido de la descripción del error actual de `errno`.
- **Parámetros:** `const char *mensaje` — texto previo, aquí `"malloc"`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 475: informa de que la reserva del arreglo fallo y después `main` devuelve `1`.

#### `printf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en la salida estandar.
- **Parámetros:** `const char *formato` y los argumentos de cada especificador (`%d`, `%zu`, `%llu`, `%s`, `%f`, `%Lf`).
- **Valor de retorno:** `int` — número de caracteres escritos; se ignora.
- **Uso concreto en este programa:** líneas 400-409 de `imprimir_tiempos`; líneas 480-493, 498, 508-513, 549-554, 556 y 558-565 de `main`.

#### `pthread_create()`

- **Cabecera requerida:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** crear un nuevo hilo que empieza ejecutando una función.
- **Parámetros:** `pthread_t *hilo` — identificador de salida; `const pthread_attr_t *attr` — atributos, aquí `NULL`; `void *(*start)(void *)` — rutina; `void *arg` — argumento, aquí `&tareas[i]`.
- **Valor de retorno:** `int` — `0` si se crea, o un código de error.
- **Uso concreto en este programa:** líneas 317 y 319 de `ejecutar_fase`: segun la fase lanza `trabajar_varianza` o `trabajar`.

#### `pthread_join()`

- **Cabecera requerida:** `<pthread.h>` (enlazado con `-pthread`).
- **Propósito:** esperar a que un hilo termine antes de continuar.
- **Parámetros:** `pthread_t hilo` — hilo a esperar; `void **retval` — valor de retorno, aquí `NULL` porque no interesa.
- **Valor de retorno:** `int` — `0` si tiene exito, o un código de error.
- **Uso concreto en este programa:** línea 322 de `ejecutar_fase`; después de unir cada hilo se copia `tareas[i].tiempo` a la tabla.

#### `rand()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** devolver el siguiente número pseudoaleatorio de la secuencia.
- **Parámetros:** ninguno.
- **Valor de retorno:** `int` no negativo entre `0` y `RAND_MAX`.
- **Uso concreto en este programa:** línea 192: `rand() % (EDAD_MAX - EDAD_MIN + 1) + EDAD_MIN` genera edades de 1 a 100.

#### `readdir()`

- **Cabecera requerida:** `<dirent.h>` (interfaz POSIX).
- **Propósito:** devolver la siguiente entrada de un directorio abierto con `opendir`.
- **Parámetros:** `DIR *dirp` — directorio abierto.
- **Valor de retorno:** `struct dirent *` — entrada leída (`d_name` con el nombre), o `NULL` al final del directorio.
- **Uso concreto en este programa:** línea 123 de `nucleos_fisicos()`: recorre `/sys/devices/system/cpu` y se queda solo con las entradas cuyo nombre empieza por `cpu` y termina en dígitos.

#### `srand()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** inicializar la semilla de la secuencia pseudoaleatoria.
- **Parámetros:** `unsigned int semilla` — aquí `(unsigned)time(NULL)`.
- **Valor de retorno:** `void`.
- **Uso concreto en este programa:** línea 479 de `main`, una sola vez y antes de `generar_edades`, para que secuencial y paralelo usen el mismo arreglo.

#### `snprintf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir texto formateado en un buffer de tamaño limitado, sin desbordarlo.
- **Parámetros:** `char *str` — buffer destino (`ruta`, de 256 bytes); `size_t size` — tamaño del buffer; `const char *format` — aquí `"%s/cpu%d/topology/core_id"`; los argumentos `raiz` y `cpu`.
- **Valor de retorno:** `int` — número de caracteres que se habrian escrito, sin contar el terminador; se ignora.
- **Uso concreto en este programa:** línea 136 de `nucleos_fisicos()`: construye la ruta del archivo `core_id` de cada CPU lógica.

#### `strncmp()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** comparar los primeros `n` caracteres de dos cadenas.
- **Parámetros:** `const char *s1` — `entrada->d_name`; `const char *s2` — `"cpu"`; `size_t n` — `3`.
- **Valor de retorno:** `int` — `0` si los tres primeros caracteres coinciden, distinto de `0` si no.
- **Uso concreto en este programa:** linea 129 de `nucleos_fisicos()`: descarta las entradas que no empiezan por `cpu` (`cpuidle`, `cpufreq`, `cpuset`...).

#### `strtol()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** convertir el inicio de una cadena decimal en `long` e indicar donde termino la conversion.
- **Parámetros:** `const char *nptr` — `entrada->d_name + 3`; `char **endptr` — `&fin`; `int base` — `10`.
- **Valor de retorno:** `long` — valor convertido (el índice de la CPU).
- **Uso concreto en este programa:** linea 131 de `nucleos_fisicos()`: extrae el número de CPU del nombre de la entrada; la línea 132 descarta las entradas cuyo sufijo no es puramente numérico (`cpufreq`).

#### `strtoull()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** convertir una cadena a `unsigned long long` indicando donde termino la conversion.
- **Parámetros:** `const char *texto`, `char **fin` (`&fin`) e `int base` (`10`).
- **Valor de retorno:** `unsigned long long` — valor convertido; `fin` permite detectar caracteres sobrantes.
- **Uso concreto en este programa:** línea 179 de `leer_numero`, que valida consumo completo, positividad y que quepa en `size_t`.

#### `sysconf()`

- **Cabecera requerida:** `<unistd.h>`.
- **Propósito:** consultar valores de configuración del sistema en tiempo de ejecución.
- **Parámetros:** `int name` — propiedad solicitada, aquí `_SC_NPROCESSORS_ONLN`.
- **Valor de retorno:** `long` — valor de la propiedad, o `-1` si falla.
- **Uso concreto en este programa:** líneas 440 y 484 de `main`: fija el número de hilos a las CPU lógicas disponibles (con límite inferior 1 y superior `MAX_HILOS` = 16) e imprime el total de CPU lógicas. Ojo: devuelve CPU lógicas, no núcleos físicos; por eso el programa llama además a `nucleos_fisicos()`.

#### `time()`

- **Cabecera requerida:** `<time.h>`.
- **Propósito:** devolver la hora actual del sistema en segundos desde el epoch.
- **Parámetros:** `time_t *tip` — destino opcional; aquí `NULL` porque solo interesa el retorno.
- **Valor de retorno:** `time_t` — segundos transcurridos, o `-1` en caso de error.
- **Uso concreto en este programa:** línea 479: `(unsigned)time(NULL)` entrega la semilla de `srand`; no se usa para medir duraciones.
