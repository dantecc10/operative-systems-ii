# Código del Programa 9: un hilo por núcleo y una métrica por hilo
Código completo y documentación de funciones de `programs/program-9.c` (571 líneas). El programa genera edades, calcula cuatro métricas en secuencial y las reparte entre cuatro hilos. Cada hilo se fija a una **CPU lógica** y el programa comprueba en qué **núcleo físico** terminó realmente, leyendo `core_id` de `/sys/devices/system/cpu` (el equipo de prueba tiene 16 CPU lógicas y 8 núcleos físicos con SMT x2).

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
 171 |  * ============================================================================
 172 |  *  NUCLEO FISICO DE UNA CPU LOGICA
 173 |  * ============================================================================
 174 |  *
 175 |  * sched_getcpu() devuelve la CPU LOGICA en la que se esta ejecutando el
 176 |  * hilo, no el nucleo fisico. Con SMT (Simultaneous Multi-Threading) dos CPU
 177 |  * logicas pueden pertenecer al MISMO nucleo fisico, de modo que "el hilo 0 y
 178 |  * el hilo 8" estan en un solo nucleo de hardware.
 179 |  *
 180 |  * En Linux la topologia se publica en sysfs:
 181 |  *
 182 |  *     /sys/devices/system/cpu/cpuN/topology/core_id
 183 |  *
 184 |  * donde N es el indice de la CPU LOGICA y el contenido es el indice del
 185 |  * nucleo FISICO. Ejemplo en este equipo (8 nucleos, SMT x2):
 186 |  *
 187 |  *     cpu0  -> core_id 0        (y su hermano SMT es la cpu8)
 188 |  *     cpu8  -> core_id 0
 189 |  *     cpu15 -> core_id 7
 190 |  *
 191 |  * Con este dato el programa puede demostrar que los cuatro hilos fijados
 192 |  * (CPU logicas 0..3) quedaron en cuatro nucleos FISICOS distintos y no en
 193 |  * hermanos SMT del mismo.
 194 |  *
 195 |  * Valor de retorno
 196 |  * ----------------
 197 |  *   >= 0  indice del nucleo fisico.
 198 |  *   = -1  no se pudo determinar (sysfs ausente o la CPU no expone topologia).
 199 |  */
 200 | static int nucleo_fisico_de(int cpu_logica) {
 201 |     char ruta[256];
 202 |     int valor = -1;
 203 |     FILE *f;
 204 | 
 205 |     snprintf(ruta, sizeof(ruta), "/sys/devices/system/cpu/cpu%d/topology/core_id",
 206 |              cpu_logica);
 207 |     f = fopen(ruta, "r");
 208 |     if (f == NULL)
 209 |         return -1;
 210 |     if (fscanf(f, "%d", &valor) != 1)
 211 |         valor = -1;
 212 |     fclose(f);
 213 |     return valor;
 214 | }
 215 | 
 216 | /*
 217 |  * ============================================================================
 218 |  *  CUANTOS NUCLEOS FISICOS TIENE EL EQUIPO
 219 |  * ============================================================================
 220 |  *
 221 |  * sysconf(_SC_NPROCESSORS_ONLN) devuelve las CPU LOGICAS disponibles (16 en
 222 |  * este equipo), que no son los nucleos fisicos (8): con SMT cada nucleo
 223 |  * publica dos hilos de hardware.
 224 |  *
 225 |  * Para obtener los nucleos reales se recorre /sys/devices/system/cpu y se lee
 226 |  * el core_id de cada CPU logica; contando los valores DISTINTOS se obtiene el
 227 |  * numero de nucleos fisicos.
 228 |  *
 229 |  * Pasos:
 230 |  *  1. opendir() sobre /sys/devices/system/cpu.
 231 |  *  2. readdir() y filtro de las entradas "cpu" + digitos (cpu0, cpu1, ...).
 232 |  *     Se descartan cpufreq, cpuidle y demas.
 233 |  *  3. strtol() valida que tras "cpu" solo haya digitos.
 234 |  *  4. Se lee topology/core_id de esa CPU (nucleo_fisico_de()).
 235 |  *  5. Si la CPU no expone core_id, se usa su propio indice como valor unico
 236 |  *     (caso conservador: se cuentan como nucleos distintos).
 237 |  *  6. Se cuentan los valores distintos (comparacion lineal: son pocas CPUs).
 238 |  *
 239 |  * Devuelve 0 si el sysfs no esta disponible; en ese caso el programa no
 240 |  * muestra el dato en lugar de suponer un numero.
 241 |  */
 242 | static int nucleos_fisicos(void) {
 243 |     static const char *raiz = "/sys/devices/system/cpu";
 244 |     char ruta[256];
 245 |     int ids[CPU_SETSIZE];
 246 |     int unicos = 0;
 247 |     int j;
 248 |     DIR *dir;
 249 |     struct dirent *entrada;
 250 | 
 251 |     dir = opendir(raiz);
 252 |     if (dir == NULL)
 253 |         return 0;
 254 | 
 255 |     while ((entrada = readdir(dir)) != NULL && unicos < (int)(sizeof(ids) / sizeof(ids[0]))) {
 256 |         char *fin;
 257 |         long valor;
 258 |         int cpu;
 259 | 
 260 |         /* Solo las entradas "cpu" + digitos. */
 261 |         if (strncmp(entrada->d_name, "cpu", 3) != 0)
 262 |             continue;
 263 |         cpu = (int)strtol(entrada->d_name + 3, &fin, 10);
 264 |         if (fin == entrada->d_name + 3 || *fin != '\0')
 265 |             continue;
 266 | 
 267 |         /* Nucleo fisico de esta CPU logica (si el sysfs lo publica). */
 268 |         snprintf(ruta, sizeof(ruta), "%s/cpu%d/topology/core_id", raiz, cpu);
 269 |         int fisico = nucleo_fisico_de(cpu);
 270 |         valor = (fisico >= 0) ? fisico : cpu;
 271 | 
 272 |         for (j = 0; j < unicos; j++) {
 273 |             if (ids[j] == (int)valor)
 274 |                 break;
 275 |         }
 276 |         if (j == unicos)
 277 |             ids[unicos++] = (int)valor;
 278 |     }
 279 |     closedir(dir);
 280 |     return unicos;
 281 | }
 282 | 
 283 | /*
 284 |  * Cada hilo calcula una sola metrica sobre todos los datos.
 285 |  * Antes de trabajar se fija al nucleo indicado con pthread_setaffinity_np.
 286 |  */
 287 | static void *hilo_metrica(void *arg) {
 288 |     Tarea *t = (Tarea *)arg;
 289 |     cpu_set_t cpuset;
 290 |     size_t i;
 291 |     double inicio;
 292 | 
 293 |     CPU_ZERO(&cpuset);
 294 |     CPU_SET(t->nucleo, &cpuset);
 295 |     if (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) != 0)
 296 |         fprintf(stderr, "Aviso: no se pudo fijar el hilo %d al nucleo %d\n",
 297 |                 t->id, t->nucleo);
 298 |     t->nucleo_real = sched_getcpu();
 299 |     t->nucleo_fisico = nucleo_fisico_de(t->nucleo_real);
 300 | 
 301 |     inicio = ahora();
 302 |     t->suma = 0;
 303 |     t->suma_cuad = 0.0L;
 304 |     memset(t->histo, 0, sizeof(t->histo));
 305 | 
 306 |     for (i = 0; i < t->n; i++) {
 307 |         uint8_t edad = t->datos[i];
 308 | 
 309 |         switch (t->metrica) {
 310 |             case MET_PROMEDIO:
 311 |                 t->suma += edad;
 312 |                 break;
 313 |             case MET_MODA:
 314 |             case MET_MEDIANA:
 315 |                 t->histo[edad]++;
 316 |                 break;
 317 |             case MET_VARIANZA: {
 318 |                 long double d = (long double)edad - t->promedio_base;
 319 |                 t->suma_cuad += d * d;
 320 |                 break;
 321 |             }
 322 |             default:
 323 |                 break;
 324 |         }
 325 |     }
 326 | 
 327 |     /* El resultado final se calcula en main durante la reduccion */
 328 |     t->tiempo = ahora() - inicio;
 329 |     return NULL;
 330 | }
 331 | 
 332 | /* Reduce los resultados parciales de los cuatro hilos en main */
 333 | static void reducir_resultados(Tarea tareas[NUM_METRICAS], size_t n,
 334 |                                Resultados *par) {
 335 |     size_t histo[NUM_EDADES];
 336 |     size_t acumulado = 0;
 337 |     size_t objetivo1 = (n + 1) / 2;
 338 |     size_t objetivo2 = (n + 2) / 2;
 339 |     size_t frecuencia = 0;
 340 |     size_t i;
 341 |     long double v1 = -1.0L;
 342 |     long double v2 = -1.0L;
 343 | 
 344 |     memset(histo, 0, sizeof(histo));
 345 |     memset(par, 0, sizeof(*par));
 346 | 
 347 |     par->promedio = (long double)tareas[MET_PROMEDIO].suma / (long double)n;
 348 |     par->varianza = tareas[MET_VARIANZA].suma_cuad / (long double)n;
 349 | 
 350 |     /*
 351 |      * Los hilos de moda y mediana recorren todos los datos y construyen
 352 |      * cada uno su histograma completo. main toma el del hilo de la moda
 353 |      * como histograma reducido; el otro es una copia redundante.
 354 |      */
 355 |     memcpy(histo, tareas[MET_MODA].histo, sizeof(histo));
 356 | 
 357 |     /* La moda recorre el histograma completo; en empate gana la menor edad */
 358 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 359 |         if (histo[i] > frecuencia) {
 360 |             frecuencia = histo[i];
 361 |             par->moda = i;
 362 |         }
 363 |     }
 364 |     par->frecuencia_moda = frecuencia;
 365 | 
 366 |     /* La mediana se detiene al alcanzar la mitad de los datos */
 367 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 368 |         acumulado += histo[i];
 369 |         if (v1 < 0.0L && acumulado >= objetivo1)
 370 |             v1 = (long double)i;
 371 |         if (acumulado >= objetivo2) {
 372 |             v2 = (long double)i;
 373 |             break;
 374 |         }
 375 |     }
 376 |     par->mediana = (v1 + v2) / 2.0L;
 377 | 
 378 |     /* Valores que se muestran en la tabla de hilos */
 379 |     tareas[MET_PROMEDIO].resultado = par->promedio;
 380 |     tareas[MET_MODA].resultado = (long double)par->moda;
 381 |     tareas[MET_MODA].frecuencia_resultado = par->frecuencia_moda;
 382 |     tareas[MET_VARIANZA].resultado = par->varianza;
 383 |     tareas[MET_MEDIANA].resultado = par->mediana;
 384 | }
 385 | 
 386 | /* Compara los resultados secuenciales y paralelos */
 387 | static int coinciden(const Resultados *a, const Resultados *b) {
 388 |     long double d1 = a->promedio - b->promedio;
 389 |     long double d2 = a->varianza - b->varianza;
 390 |     long double d3 = a->mediana - b->mediana;
 391 | 
 392 |     if (d1 < 0.0L) d1 = -d1;
 393 |     if (d2 < 0.0L) d2 = -d2;
 394 |     if (d3 < 0.0L) d3 = -d3;
 395 |     return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
 396 |            a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
 397 | }
 398 | 
 399 | /* Imprime la tabla de hilos con nucleo asignado, real, resultado y tiempo */
 400 | static void imprimir_tabla(const Tarea tareas[NUM_METRICAS]) {
 401 |     char resultado[32];
 402 |     int i;
 403 | 
 404 |     printf("\n%-6s %-10s %-14s %-11s %-13s %-14s %10s\n",
 405 |            "Hilo", "Metrica", "CPU logica", "CPU real", "Nucleo fisico",
 406 |            "Resultado", "Tiempo(s)");
 407 |     printf("--------------------------------------------------------------------------\n");
 408 |     for (i = 0; i < NUM_METRICAS; i++) {
 409 |         if (tareas[i].metrica == MET_MODA)
 410 |             snprintf(resultado, sizeof(resultado), "%d (f=%zu)",
 411 |                      (int)tareas[i].resultado, tareas[i].frecuencia_resultado);
 412 |         else
 413 |             snprintf(resultado, sizeof(resultado), "%.6Lf", tareas[i].resultado);
 414 |         if (tareas[i].nucleo_fisico >= 0)
 415 |             printf("%-6d %-10s %-14d %-11d %-13d %-14s %10.4f\n",
 416 |                    tareas[i].id, nombre_metrica(tareas[i].metrica),
 417 |                    tareas[i].nucleo, tareas[i].nucleo_real, tareas[i].nucleo_fisico,
 418 |                    resultado, tareas[i].tiempo);
 419 |         else
 420 |             printf("%-6d %-10s %-14d %-11d %-13s %-14s %10.4f\n",
 421 |                    tareas[i].id, nombre_metrica(tareas[i].metrica),
 422 |                    tareas[i].nucleo, tareas[i].nucleo_real, "n/d",
 423 |                    resultado, tareas[i].tiempo);
 424 |     }
 425 | }
 426 | 
 427 | /* Imprime los cuatro valores de un conjunto de resultados */
 428 | static void imprimir_resultados(const Resultados *r, const char *titulo) {
 429 |     printf("\n--- %s ---\n", titulo);
 430 |     printf("Promedio           : %.6Lf\n", r->promedio);
 431 |     printf("Moda               : %zu (frecuencia %zu)\n", r->moda, r->frecuencia_moda);
 432 |     printf("Varianza           : %.6Lf\n", r->varianza);
 433 |     printf("Mediana            : %.6Lf\n", r->mediana);
 434 | }
 435 | 
 436 | int main(int argc, char **argv) {
 437 |     size_t n = (size_t)N_DEFECTO;
 438 |     uint8_t *datos;
 439 |     Tarea tareas[NUM_METRICAS];
 440 |     pthread_t hilos[NUM_METRICAS];
 441 |     Resultados sec, par;
 442 |     double t_metrica[NUM_METRICAS];
 443 |     double inicio, generacion, t_sec, t_par;
 444 |     long cores = 0;
 445 |     int nucleos;
 446 |     int fisicos;
 447 |     int i, creados = 0;
 448 |     const char *nombres[NUM_METRICAS] = { "Promedio", "Moda", "Varianza", "Mediana" };
 449 | 
 450 |     if (argc > 2) {
 451 |         uso(argv[0]);
 452 |         return 1;
 453 |     }
 454 |     if (argc == 2 && !leer_numero(argv[1], &n)) {
 455 |         fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
 456 |         uso(argv[0]);
 457 |         return 1;
 458 |     }
 459 |     if (n > SIZE_MAX / sizeof(*datos)) {
 460 |         fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
 461 |         return 1;
 462 |     }
 463 | 
 464 |     cores = sysconf(_SC_NPROCESSORS_ONLN);
 465 |     nucleos = (cores > 0) ? (int)cores : 1;
 466 |     if (nucleos > CPU_SETSIZE)
 467 |         nucleos = CPU_SETSIZE;
 468 |     if (nucleos < NUM_METRICAS)
 469 |         printf("AVISO: solo hay %d CPU logicas; se asignan round-robin a 4 hilos.\n",
 470 |                nucleos);
 471 |     fisicos = nucleos_fisicos();
 472 | 
 473 |     datos = (uint8_t *)malloc(n * sizeof(*datos));
 474 |     if (datos == NULL) {
 475 |         perror("malloc");
 476 |         return 1;
 477 |     }
 478 | 
 479 |     srand((unsigned)time(NULL));
 480 |     printf("=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===\n\n");
 481 |     printf("Cantidad de edades : %zu\n", n);
 482 |     printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
 483 |     printf("CPU logicas        : %d\n", (int)cores);
 484 |     printf("Nucleos fisicos    : %d\n", fisicos);
 485 |     printf("Hilos creados      : %d\n", NUM_METRICAS);
 486 |     printf("Memoria del arreglo: %.2f MiB\n\n",
 487 |            (double)n * sizeof(*datos) / (1024.0 * 1024.0));
 488 | 
 489 |     inicio = ahora();
 490 |     generar_edades(datos, n);
 491 |     generacion = ahora() - inicio;
 492 |     printf("Generacion         : %.4f s\n", generacion);
 493 | 
 494 |     /* ------------------------ secuencial ------------------------ */
 495 |     inicio = ahora();
 496 |     sec.promedio = promedio_secuencial(datos, n);
 497 |     t_metrica[0] = ahora() - inicio;
 498 | 
 499 |     inicio = ahora();
 500 |     moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
 501 |     t_metrica[1] = ahora() - inicio;
 502 | 
 503 |     inicio = ahora();
 504 |     sec.varianza = varianza_secuencial(datos, n, sec.promedio);
 505 |     t_metrica[2] = ahora() - inicio;
 506 | 
 507 |     inicio = ahora();
 508 |     sec.mediana = mediana_secuencial(datos, n);
 509 |     t_metrica[3] = ahora() - inicio;
 510 | 
 511 |     t_sec = t_metrica[0] + t_metrica[1] + t_metrica[2] + t_metrica[3];
 512 |     imprimir_resultados(&sec, "RESUMEN SECUENCIAL");
 513 |     printf("\n%-10s %12s %12s\n", "Metrica", "Tiempo(s)", "Porcentaje");
 514 |     printf("--------------------------------------\n");
 515 |     for (i = 0; i < NUM_METRICAS; i++)
 516 |         printf("%-10s %12.4f %11.2f%%\n", nombres[i], t_metrica[i],
 517 |                t_sec > 0.0 ? 100.0 * t_metrica[i] / t_sec : 0.0);
 518 |     printf("Total secuencial   : %.4f s\n", t_sec);
 519 | 
 520 |     /* ------------------------- paralelo ------------------------- */
 521 |     for (i = 0; i < NUM_METRICAS; i++) {
 522 |         tareas[i].id = i;
 523 |         tareas[i].metrica = (Metrica)i;
 524 |         tareas[i].nucleo = i % nucleos;
 525 |         tareas[i].nucleo_real = -1;
 526 |         tareas[i].datos = datos;
 527 |         tareas[i].n = n;
 528 |         tareas[i].promedio_base = sec.promedio;
 529 |         tareas[i].suma = 0;
 530 |         tareas[i].suma_cuad = 0.0L;
 531 |         tareas[i].resultado = 0.0L;
 532 |         tareas[i].frecuencia_resultado = 0;
 533 |         tareas[i].tiempo = 0.0;
 534 |         memset(tareas[i].histo, 0, sizeof(tareas[i].histo));
 535 |     }
 536 | 
 537 |     inicio = ahora();
 538 |     for (i = 0; i < NUM_METRICAS; i++) {
 539 |         if (pthread_create(&hilos[i], NULL, hilo_metrica, &tareas[i]) != 0) {
 540 |             fprintf(stderr, "Error: no se pudo crear el hilo %d\n", i);
 541 |             break;
 542 |         }
 543 |         creados++;
 544 |     }
 545 |     for (i = 0; i < creados; i++)
 546 |         pthread_join(hilos[i], NULL);
 547 |     t_par = ahora() - inicio;
 548 | 
 549 |     if (creados != NUM_METRICAS) {
 550 |         free(datos);
 551 |         return 1;
 552 |     }
 553 | 
 554 |     reducir_resultados(tareas, n, &par);
 555 |     imprimir_resultados(&par, "RESUMEN PARALELO");
 556 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 557 |     imprimir_tabla(tareas);
 558 | 
 559 |     printf("\n--- COMPARACION Y VERIFICACION ---\n");
 560 |     printf("Tiempo secuencial  : %.4f s\n", t_sec);
 561 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 562 |     printf("Tiempo paralelo    : %.2f%% del secuencial\n",
 563 |            t_sec > 0.0 ? 100.0 * t_par / t_sec : 0.0);
 564 |     if (t_par > 0.0)
 565 |         printf("Aceleracion        : %.2fx\n", t_sec / t_par);
 566 |     printf("Resultados         : %s\n",
 567 |            coinciden(&sec, &par) ? "coinciden" : "difieren");
 568 | 
 569 |     free(datos);
 570 |     return 0;
 571 | }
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
| `nucleo_fisico_de()` | 200–214 | Traduce una CPU lógica a su núcleo físico leyendo `core_id` en `/sys/devices/system/cpu/cpuN/topology/core_id`. | `int cpu_logica`: índice lógico de la CPU. | `int`: índice del núcleo físico, o `-1` si el sysfs no está disponible. |
| `nucleos_fisicos()` | 242–281 | Cuenta los núcleos físicos distintos del equipo recorriendo `/sys/devices/system/cpu`. | Ninguno. | `int`: cantidad de núcleos físicos; `0` si el sysfs no está disponible. |
| `hilo_metrica()` | 287–330 | Fija el hilo a su CPU lógica, comprueba la CPU real y el núcleo físico donde terminó, y calcula una sola métrica sobre todos los datos midiendo su tiempo. | `void *arg`: puntero a `Tarea` con id, métrica, CPU asignada y arreglo. | `void *`: `NULL`; deja suma, suma de cuadrados, histogramas, CPU real, núcleo físico y tiempo en la `Tarea`. |
| `reducir_resultados()` | 333–384 | Reduce en `main` los resultados de los cuatro hilos: suma, suma cuadrática e histograma, y calcula las cuatro métricas finales. | `Tarea tareas[NUM_METRICAS]`: tareas ya unidas; `size_t n`: cantidad; `Resultados *par`: salida. | `void`; también llena los valores mostrados en la tabla. |
| `coinciden()` | 387–397 | Compara los resultados secuenciales y paralelos con tolerancia de 1e-6. | `const Resultados *a` y `const Resultados *b`: conjuntos a comparar. | `int`: 1 si coinciden, 0 si difieren. |
| `imprimir_tabla()` | 400–425 | Imprime Hilo, Métrica, CPU lógica, CPU real, Núcleo físico, resultado y tiempo de cada hilo. | `const Tarea tareas[NUM_METRICAS]`: tareas con resultados reducidos. | `void`. |
| `imprimir_resultados()` | 428–434 | Imprime promedio, moda con frecuencia, varianza y mediana de un conjunto. | `const Resultados *r`: resultados; `const char *titulo`: encabezado. | `void`. |
| `main()` | 436–571 | Genera los datos, calcula en secuencial, lanza 4 hilos fijados a CPUs lógicas distintas, reduce, compara y libera memoria. | `int argc`, `char **argv`: permite `[cantidad]`. | `int`: 0 si termina correctamente, 1 por error de argumentos, memoria o creación de hilos. |

## 3. Funciones del sistema

Cabeceras incluidas (líneas 2–10): `stdio.h`, `stdlib.h`, `stdint.h`, `string.h`, `time.h`, `pthread.h`, `sched.h`, `unistd.h` y `dirent.h`. La última es la que aporta `DIR`, `struct dirent`, `opendir()`, `readdir()` y `closedir()`, necesarias para recorrer `/sys/devices/system/cpu` y leer el `core_id` de cada CPU.

Los bloques de comentario añadidos al fuente documentan, junto al código, los cuatro puntos que sostienen la distinción entre CPU lógica y núcleo físico:

- **`nucleo_fisico_de()` (líneas 170-199):** qué es el **sysfs** (el sistema de archivos virtual que el kernel monta en `/sys`, donde cada CPU lógica publica `cpuN/topology/core_id`), por qué **`sched_getcpu()` no basta** (devuelve la CPU **lógica**, no el núcleo físico, y con SMT dos CPU lógicas pueden compartir un mismo núcleo de hardware), el ejemplo del equipo (`cpu0 -> core_id 0`, `cpu8 -> core_id 0`, `cpu15 -> core_id 7`) y los **valores de retorno** (`>= 0` índice del núcleo físico, `= -1` sysfs ausente o CPU sin topología publicada).
- **`nucleos_fisicos()` (líneas 216-241):** por qué **`sysconf(_SC_NPROCESSORS_ONLN)` devuelve CPU lógicas y no núcleos** (16 frente a 8 con SMT activo), el método (contar los **valores distintos** de `core_id`), los **seis pasos** del recorrido, el caso conservador cuando una CPU no expone `core_id` y el hecho de que **devuelve `0` si el sysfs no está disponible**, en cuyo caso el programa no muestra el dato en lugar de suponer un número.
- **Comentarios en línea:** señalan el filtro de entradas del directorio (`/* Solo las entradas "cpu" + digitos. */`) y la lectura del núcleo físico (`/* Nucleo fisico de esta CPU logica (si el sysfs lo publica). */`).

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
