# Código del Programa 9: un hilo por núcleo y una métrica por hilo
Código completo y documentación de funciones de `programs/program-9.c` (524 líneas). El programa genera edades, calcula cuatro métricas en secuencial y las reparte entre cuatro hilos. Cada hilo se fija a una **CPU lógica** y el programa comprueba en qué **núcleo físico** terminó realmente, leyendo `core_id` de `/sys/devices/system/cpu` (el equipo de prueba tiene 16 CPU lógicas y 8 núcleos físicos con SMT x2).

## 1. Código completo
```c
   1 | #define _GNU_SOURCE
   2 | #include <stdio.h>
   3 | #include <stdlib.h>
   4 | #include <stdint.h>
   5 | #include <string.h>
   6 | #include <time.h>
   7 | #include <pthread.h>
   8 | #include <sched.h>
   9 | #include <unistd.h>
  10 | #include <dirent.h>
  11 | 
  12 | #define N_DEFECTO 130000000ULL
  13 | #define EDAD_MIN 1
  14 | #define EDAD_MAX 100
  15 | #define NUM_EDADES 101
  16 | #define NUM_METRICAS 4
  17 | 
  18 | typedef enum {
  19 |     MET_PROMEDIO = 0,
  20 |     MET_MODA,
  21 |     MET_VARIANZA,
  22 |     MET_MEDIANA
  23 | } Metrica;
  24 | 
  25 | typedef struct {
  26 |     long double promedio;
  27 |     size_t moda;
  28 |     size_t frecuencia_moda;
  29 |     long double varianza;
  30 |     long double mediana;
  31 | } Resultados;
  32 | 
  33 | typedef struct {
  34 |     int id;
  35 |     Metrica metrica;
  36 |     int nucleo;
  37 |     int nucleo_real;
  38 |     int nucleo_fisico;
  39 |     uint8_t *datos;
  40 |     size_t n;
  41 |     long double promedio_base;
  42 |     uint64_t suma;
  43 |     size_t histo[NUM_EDADES];
  44 |     long double suma_cuad;
  45 |     long double resultado;
  46 |     size_t frecuencia_resultado;
  47 |     double tiempo;
  48 | } Tarea;
  49 | 
  50 | /* Nombre legible de cada metrica */
  51 | static const char *nombre_metrica(Metrica m) {
  52 |     switch (m) {
  53 |         case MET_PROMEDIO: return "Promedio";
  54 |         case MET_MODA:     return "Moda";
  55 |         case MET_VARIANZA: return "Varianza";
  56 |         case MET_MEDIANA:  return "Mediana";
  57 |         default:           return "?";
  58 |     }
  59 | }
  60 | 
  61 | /* Instante actual en segundos con reloj monotonico */
  62 | static double ahora(void) {
  63 |     struct timespec ts;
  64 | 
  65 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
  66 |         return 0.0;
  67 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
  68 | }
  69 | 
  70 | /* Ayuda de uso del programa */
  71 | static void uso(const char *prog) {
  72 |     fprintf(stderr,
  73 |             "Uso: %s [cantidad]\n"
  74 |             "  cantidad por defecto: %llu edades\n",
  75 |             prog, (unsigned long long)N_DEFECTO);
  76 | }
  77 | 
  78 | /* Parsea un numero entero positivo */
  79 | static int leer_numero(const char *texto, size_t *valor) {
  80 |     char *fin = NULL;
  81 |     unsigned long long numero;
  82 | 
  83 |     numero = strtoull(texto, &fin, 10);
  84 |     if (fin == texto || *fin != '\0' || numero == 0 || texto[0] == '-' ||
  85 |         numero > (unsigned long long)SIZE_MAX)
  86 |         return 0;
  87 |     *valor = (size_t)numero;
  88 |     return 1;
  89 | }
  90 | 
  91 | /* Genera edades aleatorias entre EDAD_MIN y EDAD_MAX */
  92 | static void generar_edades(uint8_t *datos, size_t n) {
  93 |     size_t i;
  94 | 
  95 |     for (i = 0; i < n; i++)
  96 |         datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
  97 | }
  98 | 
  99 | /* -------------------------- parte secuencial -------------------------- */
 100 | 
 101 | /* Media aritmetica usando una suma de 64 bits */
 102 | static long double promedio_secuencial(const uint8_t *datos, size_t n) {
 103 |     uint64_t suma = 0;
 104 |     size_t i;
 105 | 
 106 |     for (i = 0; i < n; i++)
 107 |         suma += datos[i];
 108 |     return (long double)suma / (long double)n;
 109 | }
 110 | 
 111 | /* Edad mas frecuente; en empate gana la menor */
 112 | static void moda_secuencial(const uint8_t *datos, size_t n,
 113 |                             size_t *moda, size_t *frecuencia) {
 114 |     size_t histo[NUM_EDADES];
 115 |     size_t i;
 116 | 
 117 |     memset(histo, 0, sizeof(histo));
 118 |     for (i = 0; i < n; i++)
 119 |         histo[datos[i]]++;
 120 |     *moda = EDAD_MIN;
 121 |     *frecuencia = 0;
 122 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 123 |         if (histo[i] > *frecuencia) {
 124 |             *frecuencia = histo[i];
 125 |             *moda = i;
 126 |         }
 127 |     }
 128 | }
 129 | 
 130 | /* Varianza poblacional a partir del promedio ya calculado */
 131 | static long double varianza_secuencial(const uint8_t *datos, size_t n,
 132 |                                        long double promedio) {
 133 |     long double suma = 0.0L;
 134 |     size_t i;
 135 | 
 136 |     for (i = 0; i < n; i++) {
 137 |         long double d = (long double)datos[i] - promedio;
 138 |         suma += d * d;
 139 |     }
 140 |     return suma / (long double)n;
 141 | }
 142 | 
 143 | /* Mediana obtenida del histograma acumulado */
 144 | static long double mediana_secuencial(const uint8_t *datos, size_t n) {
 145 |     size_t histo[NUM_EDADES];
 146 |     size_t objetivo1 = (n + 1) / 2;
 147 |     size_t objetivo2 = (n + 2) / 2;
 148 |     size_t acumulado = 0;
 149 |     size_t i;
 150 |     long double v1 = -1.0L;
 151 |     long double v2 = -1.0L;
 152 | 
 153 |     memset(histo, 0, sizeof(histo));
 154 |     for (i = 0; i < n; i++)
 155 |         histo[datos[i]]++;
 156 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 157 |         acumulado += histo[i];
 158 |         if (v1 < 0.0L && acumulado >= objetivo1)
 159 |             v1 = (long double)i;
 160 |         if (acumulado >= objetivo2) {
 161 |             v2 = (long double)i;
 162 |             break;
 163 |         }
 164 |     }
 165 |     return (v1 + v2) / 2.0L;
 166 | }
 167 | 
 168 | /* -------------------------- parte paralela --------------------------- */
 169 | 
 170 | /*
 171 |  * Devuelve el indice del nucleo FISICO de una CPU logica, leyendo
 172 |  * /sys/devices/system/cpu/cpuN/topology/core_id. Con SMT, las CPUs logicas
 173 |  * 0..n-1 pueden ser hermanas de un mismo nucleo fisico; este dato permite
 174 |  * comprobar que cada hilo quedo en un nucleo fisico distinto.
 175 |  * Devuelve -1 si el sysfs no esta disponible.
 176 |  */
 177 | static int nucleo_fisico_de(int cpu_logica) {
 178 |     char ruta[256];
 179 |     int valor = -1;
 180 |     FILE *f;
 181 | 
 182 |     snprintf(ruta, sizeof(ruta), "/sys/devices/system/cpu/cpu%d/topology/core_id",
 183 |              cpu_logica);
 184 |     f = fopen(ruta, "r");
 185 |     if (f == NULL)
 186 |         return -1;
 187 |     if (fscanf(f, "%d", &valor) != 1)
 188 |         valor = -1;
 189 |     fclose(f);
 190 |     return valor;
 191 | }
 192 | 
 193 | /*
 194 |  * Cuenta los nucleos fisicos del equipo leyendo el core_id de cada CPU de
 195 |  * /sys/devices/system/cpu. Devuelve 0 si el sysfs no esta disponible.
 196 |  */
 197 | static int nucleos_fisicos(void) {
 198 |     static const char *raiz = "/sys/devices/system/cpu";
 199 |     char ruta[256];
 200 |     int ids[CPU_SETSIZE];
 201 |     int unicos = 0;
 202 |     int j;
 203 |     DIR *dir;
 204 |     struct dirent *entrada;
 205 | 
 206 |     dir = opendir(raiz);
 207 |     if (dir == NULL)
 208 |         return 0;
 209 | 
 210 |     while ((entrada = readdir(dir)) != NULL && unicos < (int)(sizeof(ids) / sizeof(ids[0]))) {
 211 |         char *fin;
 212 |         long valor;
 213 |         int cpu;
 214 | 
 215 |         if (strncmp(entrada->d_name, "cpu", 3) != 0)
 216 |             continue;
 217 |         cpu = (int)strtol(entrada->d_name + 3, &fin, 10);
 218 |         if (fin == entrada->d_name + 3 || *fin != '\0')
 219 |             continue;
 220 | 
 221 |         snprintf(ruta, sizeof(ruta), "%s/cpu%d/topology/core_id", raiz, cpu);
 222 |         int fisico = nucleo_fisico_de(cpu);
 223 |         valor = (fisico >= 0) ? fisico : cpu;
 224 | 
 225 |         for (j = 0; j < unicos; j++) {
 226 |             if (ids[j] == (int)valor)
 227 |                 break;
 228 |         }
 229 |         if (j == unicos)
 230 |             ids[unicos++] = (int)valor;
 231 |     }
 232 |     closedir(dir);
 233 |     return unicos;
 234 | }
 235 | 
 236 | /*
 237 |  * Cada hilo calcula una sola metrica sobre todos los datos.
 238 |  * Antes de trabajar se fija al nucleo indicado con pthread_setaffinity_np.
 239 |  */
 240 | static void *hilo_metrica(void *arg) {
 241 |     Tarea *t = (Tarea *)arg;
 242 |     cpu_set_t cpuset;
 243 |     size_t i;
 244 |     double inicio;
 245 | 
 246 |     CPU_ZERO(&cpuset);
 247 |     CPU_SET(t->nucleo, &cpuset);
 248 |     if (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) != 0)
 249 |         fprintf(stderr, "Aviso: no se pudo fijar el hilo %d al nucleo %d\n",
 250 |                 t->id, t->nucleo);
 251 |     t->nucleo_real = sched_getcpu();
 252 |     t->nucleo_fisico = nucleo_fisico_de(t->nucleo_real);
 253 | 
 254 |     inicio = ahora();
 255 |     t->suma = 0;
 256 |     t->suma_cuad = 0.0L;
 257 |     memset(t->histo, 0, sizeof(t->histo));
 258 | 
 259 |     for (i = 0; i < t->n; i++) {
 260 |         uint8_t edad = t->datos[i];
 261 | 
 262 |         switch (t->metrica) {
 263 |             case MET_PROMEDIO:
 264 |                 t->suma += edad;
 265 |                 break;
 266 |             case MET_MODA:
 267 |             case MET_MEDIANA:
 268 |                 t->histo[edad]++;
 269 |                 break;
 270 |             case MET_VARIANZA: {
 271 |                 long double d = (long double)edad - t->promedio_base;
 272 |                 t->suma_cuad += d * d;
 273 |                 break;
 274 |             }
 275 |             default:
 276 |                 break;
 277 |         }
 278 |     }
 279 | 
 280 |     /* El resultado final se calcula en main durante la reduccion */
 281 |     t->tiempo = ahora() - inicio;
 282 |     return NULL;
 283 | }
 284 | 
 285 | /* Reduce los resultados parciales de los cuatro hilos en main */
 286 | static void reducir_resultados(Tarea tareas[NUM_METRICAS], size_t n,
 287 |                                Resultados *par) {
 288 |     size_t histo[NUM_EDADES];
 289 |     size_t acumulado = 0;
 290 |     size_t objetivo1 = (n + 1) / 2;
 291 |     size_t objetivo2 = (n + 2) / 2;
 292 |     size_t frecuencia = 0;
 293 |     size_t i;
 294 |     long double v1 = -1.0L;
 295 |     long double v2 = -1.0L;
 296 | 
 297 |     memset(histo, 0, sizeof(histo));
 298 |     memset(par, 0, sizeof(*par));
 299 | 
 300 |     par->promedio = (long double)tareas[MET_PROMEDIO].suma / (long double)n;
 301 |     par->varianza = tareas[MET_VARIANZA].suma_cuad / (long double)n;
 302 | 
 303 |     /*
 304 |      * Los hilos de moda y mediana recorren todos los datos y construyen
 305 |      * cada uno su histograma completo. main toma el del hilo de la moda
 306 |      * como histograma reducido; el otro es una copia redundante.
 307 |      */
 308 |     memcpy(histo, tareas[MET_MODA].histo, sizeof(histo));
 309 | 
 310 |     /* La moda recorre el histograma completo; en empate gana la menor edad */
 311 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 312 |         if (histo[i] > frecuencia) {
 313 |             frecuencia = histo[i];
 314 |             par->moda = i;
 315 |         }
 316 |     }
 317 |     par->frecuencia_moda = frecuencia;
 318 | 
 319 |     /* La mediana se detiene al alcanzar la mitad de los datos */
 320 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 321 |         acumulado += histo[i];
 322 |         if (v1 < 0.0L && acumulado >= objetivo1)
 323 |             v1 = (long double)i;
 324 |         if (acumulado >= objetivo2) {
 325 |             v2 = (long double)i;
 326 |             break;
 327 |         }
 328 |     }
 329 |     par->mediana = (v1 + v2) / 2.0L;
 330 | 
 331 |     /* Valores que se muestran en la tabla de hilos */
 332 |     tareas[MET_PROMEDIO].resultado = par->promedio;
 333 |     tareas[MET_MODA].resultado = (long double)par->moda;
 334 |     tareas[MET_MODA].frecuencia_resultado = par->frecuencia_moda;
 335 |     tareas[MET_VARIANZA].resultado = par->varianza;
 336 |     tareas[MET_MEDIANA].resultado = par->mediana;
 337 | }
 338 | 
 339 | /* Compara los resultados secuenciales y paralelos */
 340 | static int coinciden(const Resultados *a, const Resultados *b) {
 341 |     long double d1 = a->promedio - b->promedio;
 342 |     long double d2 = a->varianza - b->varianza;
 343 |     long double d3 = a->mediana - b->mediana;
 344 | 
 345 |     if (d1 < 0.0L) d1 = -d1;
 346 |     if (d2 < 0.0L) d2 = -d2;
 347 |     if (d3 < 0.0L) d3 = -d3;
 348 |     return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
 349 |            a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
 350 | }
 351 | 
 352 | /* Imprime la tabla de hilos con nucleo asignado, real, resultado y tiempo */
 353 | static void imprimir_tabla(const Tarea tareas[NUM_METRICAS]) {
 354 |     char resultado[32];
 355 |     int i;
 356 | 
 357 |     printf("\n%-6s %-10s %-14s %-11s %-13s %-14s %10s\n",
 358 |            "Hilo", "Metrica", "CPU logica", "CPU real", "Nucleo fisico",
 359 |            "Resultado", "Tiempo(s)");
 360 |     printf("--------------------------------------------------------------------------\n");
 361 |     for (i = 0; i < NUM_METRICAS; i++) {
 362 |         if (tareas[i].metrica == MET_MODA)
 363 |             snprintf(resultado, sizeof(resultado), "%d (f=%zu)",
 364 |                      (int)tareas[i].resultado, tareas[i].frecuencia_resultado);
 365 |         else
 366 |             snprintf(resultado, sizeof(resultado), "%.6Lf", tareas[i].resultado);
 367 |         if (tareas[i].nucleo_fisico >= 0)
 368 |             printf("%-6d %-10s %-14d %-11d %-13d %-14s %10.4f\n",
 369 |                    tareas[i].id, nombre_metrica(tareas[i].metrica),
 370 |                    tareas[i].nucleo, tareas[i].nucleo_real, tareas[i].nucleo_fisico,
 371 |                    resultado, tareas[i].tiempo);
 372 |         else
 373 |             printf("%-6d %-10s %-14d %-11d %-13s %-14s %10.4f\n",
 374 |                    tareas[i].id, nombre_metrica(tareas[i].metrica),
 375 |                    tareas[i].nucleo, tareas[i].nucleo_real, "n/d",
 376 |                    resultado, tareas[i].tiempo);
 377 |     }
 378 | }
 379 | 
 380 | /* Imprime los cuatro valores de un conjunto de resultados */
 381 | static void imprimir_resultados(const Resultados *r, const char *titulo) {
 382 |     printf("\n--- %s ---\n", titulo);
 383 |     printf("Promedio           : %.6Lf\n", r->promedio);
 384 |     printf("Moda               : %zu (frecuencia %zu)\n", r->moda, r->frecuencia_moda);
 385 |     printf("Varianza           : %.6Lf\n", r->varianza);
 386 |     printf("Mediana            : %.6Lf\n", r->mediana);
 387 | }
 388 | 
 389 | int main(int argc, char **argv) {
 390 |     size_t n = (size_t)N_DEFECTO;
 391 |     uint8_t *datos;
 392 |     Tarea tareas[NUM_METRICAS];
 393 |     pthread_t hilos[NUM_METRICAS];
 394 |     Resultados sec, par;
 395 |     double t_metrica[NUM_METRICAS];
 396 |     double inicio, generacion, t_sec, t_par;
 397 |     long cores = 0;
 398 |     int nucleos;
 399 |     int fisicos;
 400 |     int i, creados = 0;
 401 |     const char *nombres[NUM_METRICAS] = { "Promedio", "Moda", "Varianza", "Mediana" };
 402 | 
 403 |     if (argc > 2) {
 404 |         uso(argv[0]);
 405 |         return 1;
 406 |     }
 407 |     if (argc == 2 && !leer_numero(argv[1], &n)) {
 408 |         fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
 409 |         uso(argv[0]);
 410 |         return 1;
 411 |     }
 412 |     if (n > SIZE_MAX / sizeof(*datos)) {
 413 |         fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
 414 |         return 1;
 415 |     }
 416 | 
 417 |     cores = sysconf(_SC_NPROCESSORS_ONLN);
 418 |     nucleos = (cores > 0) ? (int)cores : 1;
 419 |     if (nucleos > CPU_SETSIZE)
 420 |         nucleos = CPU_SETSIZE;
 421 |     if (nucleos < NUM_METRICAS)
 422 |         printf("AVISO: solo hay %d CPU logicas; se asignan round-robin a 4 hilos.\n",
 423 |                nucleos);
 424 |     fisicos = nucleos_fisicos();
 425 | 
 426 |     datos = (uint8_t *)malloc(n * sizeof(*datos));
 427 |     if (datos == NULL) {
 428 |         perror("malloc");
 429 |         return 1;
 430 |     }
 431 | 
 432 |     srand((unsigned)time(NULL));
 433 |     printf("=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===\n\n");
 434 |     printf("Cantidad de edades : %zu\n", n);
 435 |     printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
 436 |     printf("CPU logicas        : %d\n", (int)cores);
 437 |     printf("Nucleos fisicos    : %d\n", fisicos);
 438 |     printf("Hilos creados      : %d\n", NUM_METRICAS);
 439 |     printf("Memoria del arreglo: %.2f MiB\n\n",
 440 |            (double)n * sizeof(*datos) / (1024.0 * 1024.0));
 441 | 
 442 |     inicio = ahora();
 443 |     generar_edades(datos, n);
 444 |     generacion = ahora() - inicio;
 445 |     printf("Generacion         : %.4f s\n", generacion);
 446 | 
 447 |     /* ------------------------ secuencial ------------------------ */
 448 |     inicio = ahora();
 449 |     sec.promedio = promedio_secuencial(datos, n);
 450 |     t_metrica[0] = ahora() - inicio;
 451 | 
 452 |     inicio = ahora();
 453 |     moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
 454 |     t_metrica[1] = ahora() - inicio;
 455 | 
 456 |     inicio = ahora();
 457 |     sec.varianza = varianza_secuencial(datos, n, sec.promedio);
 458 |     t_metrica[2] = ahora() - inicio;
 459 | 
 460 |     inicio = ahora();
 461 |     sec.mediana = mediana_secuencial(datos, n);
 462 |     t_metrica[3] = ahora() - inicio;
 463 | 
 464 |     t_sec = t_metrica[0] + t_metrica[1] + t_metrica[2] + t_metrica[3];
 465 |     imprimir_resultados(&sec, "RESUMEN SECUENCIAL");
 466 |     printf("\n%-10s %12s %12s\n", "Metrica", "Tiempo(s)", "Porcentaje");
 467 |     printf("--------------------------------------\n");
 468 |     for (i = 0; i < NUM_METRICAS; i++)
 469 |         printf("%-10s %12.4f %11.2f%%\n", nombres[i], t_metrica[i],
 470 |                t_sec > 0.0 ? 100.0 * t_metrica[i] / t_sec : 0.0);
 471 |     printf("Total secuencial   : %.4f s\n", t_sec);
 472 | 
 473 |     /* ------------------------- paralelo ------------------------- */
 474 |     for (i = 0; i < NUM_METRICAS; i++) {
 475 |         tareas[i].id = i;
 476 |         tareas[i].metrica = (Metrica)i;
 477 |         tareas[i].nucleo = i % nucleos;
 478 |         tareas[i].nucleo_real = -1;
 479 |         tareas[i].datos = datos;
 480 |         tareas[i].n = n;
 481 |         tareas[i].promedio_base = sec.promedio;
 482 |         tareas[i].suma = 0;
 483 |         tareas[i].suma_cuad = 0.0L;
 484 |         tareas[i].resultado = 0.0L;
 485 |         tareas[i].frecuencia_resultado = 0;
 486 |         tareas[i].tiempo = 0.0;
 487 |         memset(tareas[i].histo, 0, sizeof(tareas[i].histo));
 488 |     }
 489 | 
 490 |     inicio = ahora();
 491 |     for (i = 0; i < NUM_METRICAS; i++) {
 492 |         if (pthread_create(&hilos[i], NULL, hilo_metrica, &tareas[i]) != 0) {
 493 |             fprintf(stderr, "Error: no se pudo crear el hilo %d\n", i);
 494 |             break;
 495 |         }
 496 |         creados++;
 497 |     }
 498 |     for (i = 0; i < creados; i++)
 499 |         pthread_join(hilos[i], NULL);
 500 |     t_par = ahora() - inicio;
 501 | 
 502 |     if (creados != NUM_METRICAS) {
 503 |         free(datos);
 504 |         return 1;
 505 |     }
 506 | 
 507 |     reducir_resultados(tareas, n, &par);
 508 |     imprimir_resultados(&par, "RESUMEN PARALELO");
 509 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 510 |     imprimir_tabla(tareas);
 511 | 
 512 |     printf("\n--- COMPARACION Y VERIFICACION ---\n");
 513 |     printf("Tiempo secuencial  : %.4f s\n", t_sec);
 514 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 515 |     printf("Tiempo paralelo    : %.2f%% del secuencial\n",
 516 |            t_sec > 0.0 ? 100.0 * t_par / t_sec : 0.0);
 517 |     if (t_par > 0.0)
 518 |         printf("Aceleracion        : %.2fx\n", t_sec / t_par);
 519 |     printf("Resultados         : %s\n",
 520 |            coinciden(&sec, &par) ? "coinciden" : "difieren");
 521 | 
 522 |     free(datos);
 523 |     return 0;
 524 | }
```

## 2. Funciones propias

| Función | Líneas | Propósito | Parámetros | Retorno |
| --- | --- | --- | --- | --- |
| `nombre_metrica()` | 51–59 | Traduce el enum `Metrica` a texto para la tabla. | `Metrica m`: métrica a nombrar. | `const char *`: etiqueta fija ("Promedio", "Moda", "Varianza" o "Mediana"). |
| `ahora()` | 62–68 | Entrega el instante actual en segundos con reloj monotónico. | Ninguno. | `double`: segundos desde un punto arbitrario; `0.0` si falla `clock_gettime`. |
| `uso()` | 71–76 | Muestra la sintaxis y el valor por defecto de `cantidad`. | `const char *prog`: nombre del ejecutable. | `void`. |
| `leer_numero()` | 79–89 | Convierte y valida el argumento de cantidad. | `const char *texto`: cadena a convertir; `size_t *valor`: destino. | `int`: 1 si es positivo y cabe en `size_t`, 0 en caso contrario. |
| `generar_edades()` | 92–97 | Llena el arreglo con edades aleatorias de 1 a 100. | `uint8_t *datos`: arreglo destino; `size_t n`: cantidad. | `void`. |
| `promedio_secuencial()` | 102–109 | Suma todas las edades en `uint64_t` y divide entre `n`. | `const uint8_t *datos`: edades; `size_t n`: cantidad. | `long double`: promedio secuencial. |
| `moda_secuencial()` | 112–128 | Construye un histograma de 101 contadores y busca la edad más frecuente; en empate gana la menor. | `const uint8_t *datos`: edades; `size_t n`: cantidad; `size_t *moda` y `size_t *frecuencia`: salidas. | `void`; escribe las dos salidas. |
| `varianza_secuencial()` | 131–141 | Acumula diferencias cuadradas usando el promedio ya calculado y divide entre `n`. | `const uint8_t *datos`: edades; `size_t n`: cantidad; `long double promedio`: media de referencia. | `long double`: varianza poblacional. |
| `mediana_secuencial()` | 144–166 | Acumula el histograma hasta las posiciones centrales y promedia los dos valores centrales. | `const uint8_t *datos`: edades; `size_t n`: cantidad. | `long double`: mediana secuencial. |
| `nucleo_fisico_de()` | 177–191 | Traduce una CPU lógica a su núcleo físico leyendo `core_id` en `/sys/devices/system/cpu/cpuN/topology/core_id`. | `int cpu_logica`: índice lógico de la CPU. | `int`: índice del núcleo físico, o `-1` si el sysfs no está disponible. |
| `nucleos_fisicos()` | 197–234 | Cuenta los núcleos físicos distintos del equipo recorriendo `/sys/devices/system/cpu`. | Ninguno. | `int`: cantidad de núcleos físicos; `0` si el sysfs no está disponible. |
| `hilo_metrica()` | 240–283 | Fija el hilo a su CPU lógica, comprueba la CPU real y el núcleo físico donde terminó, y calcula una sola métrica sobre todos los datos midiendo su tiempo. | `void *arg`: puntero a `Tarea` con id, métrica, CPU asignada y arreglo. | `void *`: `NULL`; deja suma, suma de cuadrados, histogramas, CPU real, núcleo físico y tiempo en la `Tarea`. |
| `reducir_resultados()` | 286–337 | Reduce en `main` los resultados de los cuatro hilos: suma, suma cuadrática e histograma, y calcula las cuatro métricas finales. | `Tarea tareas[NUM_METRICAS]`: tareas ya unidas; `size_t n`: cantidad; `Resultados *par`: salida. | `void`; también llena los valores mostrados en la tabla. |
| `coinciden()` | 340–350 | Compara los resultados secuenciales y paralelos con tolerancia de 1e-6. | `const Resultados *a` y `const Resultados *b`: conjuntos a comparar. | `int`: 1 si coinciden, 0 si difieren. |
| `imprimir_tabla()` | 353–378 | Imprime Hilo, Métrica, CPU lógica, CPU real, Núcleo físico, resultado y tiempo de cada hilo. | `const Tarea tareas[NUM_METRICAS]`: tareas con resultados reducidos. | `void`. |
| `imprimir_resultados()` | 381–387 | Imprime promedio, moda con frecuencia, varianza y mediana de un conjunto. | `const Resultados *r`: resultados; `const char *titulo`: encabezado. | `void`. |
| `main()` | 389–524 | Genera los datos, calcula en secuencial, lanza 4 hilos fijados a CPUs lógicas distintas, reduce, compara y libera memoria. | `int argc`, `char **argv`: permite `[cantidad]`. | `int`: 0 si termina correctamente, 1 por error de argumentos, memoria o creación de hilos. |

## 3. Funciones del sistema

Cabeceras incluidas (líneas 2–10): `stdio.h`, `stdlib.h`, `stdint.h`, `string.h`, `time.h`, `pthread.h`, `sched.h`, `unistd.h` y `dirent.h`. La última es la que aporta `DIR`, `struct dirent`, `opendir()`, `readdir()` y `closedir()`, necesarias para recorrer `/sys/devices/system/cpu` y leer el `core_id` de cada CPU.

| Función o macro | Papel concreto en este programa |
| --- | --- |
| `_GNU_SOURCE` (macro) | Habilita las declaraciones GNU de `pthread_setaffinity_np` y `sched_getcpu` antes de los includes. |
| `printf()` | Imprime cabeceras, resúmenes, tabla, porcentajes y aceleración en salida estándar. |
| `fprintf()` | Escribe la ayuda y los avisos de error en `stderr`. |
| `snprintf()` | Da formato al resultado de cada hilo dentro de un búfer de 32 bytes para la tabla y construye las rutas de `core_id` en sysfs. |
| `perror()` | Informa del fallo de `malloc`. |
| `malloc()` | Reserva `n` bytes para el arreglo de edades. |
| `free()` | Libera el arreglo al terminar o ante un error. |
| `rand()` | Genera el valor aleatorio usado por `generar_edades`. |
| `srand()` | Inicializa la semilla aleatoria con la hora actual. |
| `time()` | Entrega la hora usada como semilla. |
| `strtoull()` | Convierte el argumento de texto a entero y valida que se consumió por completo. |
| `strtol()` | Convierte el sufijo numérico de una entrada de directorio `cpuN` en el índice de CPU. |
| `strncmp()` | Descarta las entradas de `/sys/devices/system/cpu` que no empiezan por `cpu`. |
| `memset()` | Pone a cero histogramas y campos de las tareas. |
| `memcpy()` | Copia el histograma reducido del hilo de la moda al arreglo local de `main`. |
| `clock_gettime()` | Lee `CLOCK_MONOTONIC` para medir generación, tiempos secuenciales, paralelos y por hilo. |
| `CLOCK_MONOTONIC` (macro) | Selecciona el reloj monotónico, inmune a cambios de hora del sistema. |
| `sysconf()` | Consulta `_SC_NPROCESSORS_ONLN` para saber cuántas CPU lógicas hay disponibles. |
| `_SC_NPROCESSORS_ONLN` (macro) | Parámetro de `sysconf` que solicita el número de CPU activas. |
| `opendir()` | Abre `/sys/devices/system/cpu` para enumerar las CPU lógicas del equipo. |
| `readdir()` | Devuelve cada entrada del directorio de CPUs; se filtran las que empiezan por `cpu`. |
| `closedir()` | Cierra el directorio de CPUs una vez terminado el recorrido. |
| `fopen()` | Abre en lectura el archivo `topology/core_id` de una CPU concreta. |
| `fscanf()` | Lee el entero `core_id` del archivo abierto; un valor no numérico se traduce en `-1`. |
| `fclose()` | Cierra el archivo `core_id` ya leído. |
| `pthread_create()` | Crea los cuatro hilos, uno por métrica, con `hilo_metrica` como función de entrada. |
| `pthread_join()` | Espera a los cuatro hilos; es la sincronización que permite la reducción en `main`. |
| `pthread_setaffinity_np()` | Fija cada hilo a la CPU lógica indicada en su `Tarea` usando una máscara `cpu_set_t`. |
| `pthread_self()` | Obtiene el identificador del hilo actual para pasarlo a `pthread_setaffinity_np`. |
| `CPU_ZERO()` (macro) | Inicializa a vacío la máscara de CPUs antes de añadir la CPU deseada. |
| `CPU_SET()` (macro) | Añade la CPU lógica asignada a la máscara de afinidad. |
| `CPU_SETSIZE` (macro) | Cota superior de la máscara de CPUs y del arreglo de `core_id` únicos de `nucleos_fisicos()`. |
| `sched_getcpu()` | Devuelve la CPU lógica real donde se ejecuta el hilo tras fijar la afinidad. |
| `SIZE_MAX` (macro) | Verifica que la cantidad solicitada no desborde `size_t` ni el cálculo de memoria. |
| `NULL` (macro) | Valor nulo usado como atributos de hilo, fin de cadena, comparación de `malloc` y como resultado de `fopen`/`opendir`/`readdir`. |
