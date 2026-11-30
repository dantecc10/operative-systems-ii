# Código del Programa 9: un hilo por núcleo y una métrica por hilo
Código completo y documentación de funciones de `programs/program-9.c` (445 líneas). El programa genera edades, calcula cuatro métricas en secuencial y las reparte entre cuatro hilos.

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
  10 | 
  11 | #define N_DEFECTO 130000000ULL
  12 | #define EDAD_MIN 1
  13 | #define EDAD_MAX 100
  14 | #define NUM_EDADES 101
  15 | #define NUM_METRICAS 4
  16 | 
  17 | typedef enum {
  18 |     MET_PROMEDIO = 0,
  19 |     MET_MODA,
  20 |     MET_VARIANZA,
  21 |     MET_MEDIANA
  22 | } Metrica;
  23 | 
  24 | typedef struct {
  25 |     long double promedio;
  26 |     size_t moda;
  27 |     size_t frecuencia_moda;
  28 |     long double varianza;
  29 |     long double mediana;
  30 | } Resultados;
  31 | 
  32 | typedef struct {
  33 |     int id;
  34 |     Metrica metrica;
  35 |     int nucleo;
  36 |     int nucleo_real;
  37 |     uint8_t *datos;
  38 |     size_t n;
  39 |     long double promedio_base;
  40 |     uint64_t suma;
  41 |     size_t histo[NUM_EDADES];
  42 |     long double suma_cuad;
  43 |     long double resultado;
  44 |     size_t frecuencia_resultado;
  45 |     double tiempo;
  46 | } Tarea;
  47 | 
  48 | /* Nombre legible de cada metrica */
  49 | static const char *nombre_metrica(Metrica m) {
  50 |     switch (m) {
  51 |         case MET_PROMEDIO: return "Promedio";
  52 |         case MET_MODA:     return "Moda";
  53 |         case MET_VARIANZA: return "Varianza";
  54 |         case MET_MEDIANA:  return "Mediana";
  55 |         default:           return "?";
  56 |     }
  57 | }
  58 | 
  59 | /* Instante actual en segundos con reloj monotonico */
  60 | static double ahora(void) {
  61 |     struct timespec ts;
  62 | 
  63 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
  64 |         return 0.0;
  65 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
  66 | }
  67 | 
  68 | /* Ayuda de uso del programa */
  69 | static void uso(const char *prog) {
  70 |     fprintf(stderr,
  71 |             "Uso: %s [cantidad]\n"
  72 |             "  cantidad por defecto: %llu edades\n",
  73 |             prog, (unsigned long long)N_DEFECTO);
  74 | }
  75 | 
  76 | /* Parsea un numero entero positivo */
  77 | static int leer_numero(const char *texto, size_t *valor) {
  78 |     char *fin = NULL;
  79 |     unsigned long long numero;
  80 | 
  81 |     numero = strtoull(texto, &fin, 10);
  82 |     if (fin == texto || *fin != '\0' || numero == 0 || texto[0] == '-' ||
  83 |         numero > (unsigned long long)SIZE_MAX)
  84 |         return 0;
  85 |     *valor = (size_t)numero;
  86 |     return 1;
  87 | }
  88 | 
  89 | /* Genera edades aleatorias entre EDAD_MIN y EDAD_MAX */
  90 | static void generar_edades(uint8_t *datos, size_t n) {
  91 |     size_t i;
  92 | 
  93 |     for (i = 0; i < n; i++)
  94 |         datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
  95 | }
  96 | 
  97 | /* -------------------------- parte secuencial -------------------------- */
  98 | 
  99 | /* Media aritmetica usando una suma de 64 bits */
 100 | static long double promedio_secuencial(const uint8_t *datos, size_t n) {
 101 |     uint64_t suma = 0;
 102 |     size_t i;
 103 | 
 104 |     for (i = 0; i < n; i++)
 105 |         suma += datos[i];
 106 |     return (long double)suma / (long double)n;
 107 | }
 108 | 
 109 | /* Edad mas frecuente; en empate gana la menor */
 110 | static void moda_secuencial(const uint8_t *datos, size_t n,
 111 |                             size_t *moda, size_t *frecuencia) {
 112 |     size_t histo[NUM_EDADES];
 113 |     size_t i;
 114 | 
 115 |     memset(histo, 0, sizeof(histo));
 116 |     for (i = 0; i < n; i++)
 117 |         histo[datos[i]]++;
 118 |     *moda = EDAD_MIN;
 119 |     *frecuencia = 0;
 120 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 121 |         if (histo[i] > *frecuencia) {
 122 |             *frecuencia = histo[i];
 123 |             *moda = i;
 124 |         }
 125 |     }
 126 | }
 127 | 
 128 | /* Varianza poblacional a partir del promedio ya calculado */
 129 | static long double varianza_secuencial(const uint8_t *datos, size_t n,
 130 |                                        long double promedio) {
 131 |     long double suma = 0.0L;
 132 |     size_t i;
 133 | 
 134 |     for (i = 0; i < n; i++) {
 135 |         long double d = (long double)datos[i] - promedio;
 136 |         suma += d * d;
 137 |     }
 138 |     return suma / (long double)n;
 139 | }
 140 | 
 141 | /* Mediana obtenida del histograma acumulado */
 142 | static long double mediana_secuencial(const uint8_t *datos, size_t n) {
 143 |     size_t histo[NUM_EDADES];
 144 |     size_t objetivo1 = (n + 1) / 2;
 145 |     size_t objetivo2 = (n + 2) / 2;
 146 |     size_t acumulado = 0;
 147 |     size_t i;
 148 |     long double v1 = -1.0L;
 149 |     long double v2 = -1.0L;
 150 | 
 151 |     memset(histo, 0, sizeof(histo));
 152 |     for (i = 0; i < n; i++)
 153 |         histo[datos[i]]++;
 154 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 155 |         acumulado += histo[i];
 156 |         if (v1 < 0.0L && acumulado >= objetivo1)
 157 |             v1 = (long double)i;
 158 |         if (acumulado >= objetivo2) {
 159 |             v2 = (long double)i;
 160 |             break;
 161 |         }
 162 |     }
 163 |     return (v1 + v2) / 2.0L;
 164 | }
 165 | 
 166 | /* -------------------------- parte paralela --------------------------- */
 167 | 
 168 | /*
 169 |  * Cada hilo calcula una sola metrica sobre todos los datos.
 170 |  * Antes de trabajar se fija al nucleo indicado con pthread_setaffinity_np.
 171 |  */
 172 | static void *hilo_metrica(void *arg) {
 173 |     Tarea *t = (Tarea *)arg;
 174 |     cpu_set_t cpuset;
 175 |     size_t i;
 176 |     double inicio;
 177 | 
 178 |     CPU_ZERO(&cpuset);
 179 |     CPU_SET(t->nucleo, &cpuset);
 180 |     if (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) != 0)
 181 |         fprintf(stderr, "Aviso: no se pudo fijar el hilo %d al nucleo %d\n",
 182 |                 t->id, t->nucleo);
 183 |     t->nucleo_real = sched_getcpu();
 184 | 
 185 |     inicio = ahora();
 186 |     t->suma = 0;
 187 |     t->suma_cuad = 0.0L;
 188 |     memset(t->histo, 0, sizeof(t->histo));
 189 | 
 190 |     for (i = 0; i < t->n; i++) {
 191 |         uint8_t edad = t->datos[i];
 192 | 
 193 |         switch (t->metrica) {
 194 |             case MET_PROMEDIO:
 195 |                 t->suma += edad;
 196 |                 break;
 197 |             case MET_MODA:
 198 |             case MET_MEDIANA:
 199 |                 t->histo[edad]++;
 200 |                 break;
 201 |             case MET_VARIANZA: {
 202 |                 long double d = (long double)edad - t->promedio_base;
 203 |                 t->suma_cuad += d * d;
 204 |                 break;
 205 |             }
 206 |             default:
 207 |                 break;
 208 |         }
 209 |     }
 210 | 
 211 |     /* El resultado final se calcula en main durante la reduccion */
 212 |     t->tiempo = ahora() - inicio;
 213 |     return NULL;
 214 | }
 215 | 
 216 | /* Reduce los resultados parciales de los cuatro hilos en main */
 217 | static void reducir_resultados(Tarea tareas[NUM_METRICAS], size_t n,
 218 |                                Resultados *par) {
 219 |     size_t histo[NUM_EDADES];
 220 |     size_t acumulado = 0;
 221 |     size_t objetivo1 = (n + 1) / 2;
 222 |     size_t objetivo2 = (n + 2) / 2;
 223 |     size_t frecuencia = 0;
 224 |     size_t i;
 225 |     long double v1 = -1.0L;
 226 |     long double v2 = -1.0L;
 227 | 
 228 |     memset(histo, 0, sizeof(histo));
 229 |     memset(par, 0, sizeof(*par));
 230 | 
 231 |     par->promedio = (long double)tareas[MET_PROMEDIO].suma / (long double)n;
 232 |     par->varianza = tareas[MET_VARIANZA].suma_cuad / (long double)n;
 233 | 
 234 |     /*
 235 |      * Los hilos de moda y mediana recorren todos los datos y construyen
 236 |      * cada uno su histograma completo. main toma el del hilo de la moda
 237 |      * como histograma reducido; el otro es una copia redundante.
 238 |      */
 239 |     memcpy(histo, tareas[MET_MODA].histo, sizeof(histo));
 240 | 
 241 |     /* La moda recorre el histograma completo; en empate gana la menor edad */
 242 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 243 |         if (histo[i] > frecuencia) {
 244 |             frecuencia = histo[i];
 245 |             par->moda = i;
 246 |         }
 247 |     }
 248 |     par->frecuencia_moda = frecuencia;
 249 | 
 250 |     /* La mediana se detiene al alcanzar la mitad de los datos */
 251 |     for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
 252 |         acumulado += histo[i];
 253 |         if (v1 < 0.0L && acumulado >= objetivo1)
 254 |             v1 = (long double)i;
 255 |         if (acumulado >= objetivo2) {
 256 |             v2 = (long double)i;
 257 |             break;
 258 |         }
 259 |     }
 260 |     par->mediana = (v1 + v2) / 2.0L;
 261 | 
 262 |     /* Valores que se muestran en la tabla de hilos */
 263 |     tareas[MET_PROMEDIO].resultado = par->promedio;
 264 |     tareas[MET_MODA].resultado = (long double)par->moda;
 265 |     tareas[MET_MODA].frecuencia_resultado = par->frecuencia_moda;
 266 |     tareas[MET_VARIANZA].resultado = par->varianza;
 267 |     tareas[MET_MEDIANA].resultado = par->mediana;
 268 | }
 269 | 
 270 | /* Compara los resultados secuenciales y paralelos */
 271 | static int coinciden(const Resultados *a, const Resultados *b) {
 272 |     long double d1 = a->promedio - b->promedio;
 273 |     long double d2 = a->varianza - b->varianza;
 274 |     long double d3 = a->mediana - b->mediana;
 275 | 
 276 |     if (d1 < 0.0L) d1 = -d1;
 277 |     if (d2 < 0.0L) d2 = -d2;
 278 |     if (d3 < 0.0L) d3 = -d3;
 279 |     return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
 280 |            a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
 281 | }
 282 | 
 283 | /* Imprime la tabla de hilos con nucleo asignado, real, resultado y tiempo */
 284 | static void imprimir_tabla(const Tarea tareas[NUM_METRICAS]) {
 285 |     char resultado[32];
 286 |     int i;
 287 | 
 288 |     printf("\n%-6s %-10s %-14s %-11s %-14s %10s\n",
 289 |            "Hilo", "Metrica", "Core asignado", "Core real", "Resultado", "Tiempo(s)");
 290 |     printf("------------------------------------------------------------------------\n");
 291 |     for (i = 0; i < NUM_METRICAS; i++) {
 292 |         if (tareas[i].metrica == MET_MODA)
 293 |             snprintf(resultado, sizeof(resultado), "%d (f=%zu)",
 294 |                      (int)tareas[i].resultado, tareas[i].frecuencia_resultado);
 295 |         else
 296 |             snprintf(resultado, sizeof(resultado), "%.6Lf", tareas[i].resultado);
 297 |         printf("%-6d %-10s %-14d %-11d %-14s %10.4f\n",
 298 |                tareas[i].id, nombre_metrica(tareas[i].metrica),
 299 |                tareas[i].nucleo, tareas[i].nucleo_real,
 300 |                resultado, tareas[i].tiempo);
 301 |     }
 302 | }
 303 | 
 304 | /* Imprime los cuatro valores de un conjunto de resultados */
 305 | static void imprimir_resultados(const Resultados *r, const char *titulo) {
 306 |     printf("\n--- %s ---\n", titulo);
 307 |     printf("Promedio           : %.6Lf\n", r->promedio);
 308 |     printf("Moda               : %zu (frecuencia %zu)\n", r->moda, r->frecuencia_moda);
 309 |     printf("Varianza           : %.6Lf\n", r->varianza);
 310 |     printf("Mediana            : %.6Lf\n", r->mediana);
 311 | }
 312 | 
 313 | int main(int argc, char **argv) {
 314 |     size_t n = (size_t)N_DEFECTO;
 315 |     uint8_t *datos;
 316 |     Tarea tareas[NUM_METRICAS];
 317 |     pthread_t hilos[NUM_METRICAS];
 318 |     Resultados sec, par;
 319 |     double t_metrica[NUM_METRICAS];
 320 |     double inicio, generacion, t_sec, t_par;
 321 |     long cores = 0;
 322 |     int nucleos;
 323 |     int i, creados = 0;
 324 |     const char *nombres[NUM_METRICAS] = { "Promedio", "Moda", "Varianza", "Mediana" };
 325 | 
 326 |     if (argc > 2) {
 327 |         uso(argv[0]);
 328 |         return 1;
 329 |     }
 330 |     if (argc == 2 && !leer_numero(argv[1], &n)) {
 331 |         fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
 332 |         uso(argv[0]);
 333 |         return 1;
 334 |     }
 335 |     if (n > SIZE_MAX / sizeof(*datos)) {
 336 |         fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
 337 |         return 1;
 338 |     }
 339 | 
 340 |     cores = sysconf(_SC_NPROCESSORS_ONLN);
 341 |     nucleos = (cores > 0) ? (int)cores : 1;
 342 |     if (nucleos > CPU_SETSIZE)
 343 |         nucleos = CPU_SETSIZE;
 344 |     if (nucleos < NUM_METRICAS)
 345 |         printf("AVISO: solo hay %d nucleos; se asignan round-robin a 4 hilos.\n",
 346 |                nucleos);
 347 | 
 348 |     datos = (uint8_t *)malloc(n * sizeof(*datos));
 349 |     if (datos == NULL) {
 350 |         perror("malloc");
 351 |         return 1;
 352 |     }
 353 | 
 354 |     srand((unsigned)time(NULL));
 355 |     printf("=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===\n\n");
 356 |     printf("Cantidad de edades : %zu\n", n);
 357 |     printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
 358 |     printf("Nucleos detectados : %d\n", nucleos);
 359 |     printf("Hilos creados      : %d\n", NUM_METRICAS);
 360 |     printf("Memoria del arreglo: %.2f MiB\n\n",
 361 |            (double)n * sizeof(*datos) / (1024.0 * 1024.0));
 362 | 
 363 |     inicio = ahora();
 364 |     generar_edades(datos, n);
 365 |     generacion = ahora() - inicio;
 366 |     printf("Generacion         : %.4f s\n", generacion);
 367 | 
 368 |     /* ------------------------ secuencial ------------------------ */
 369 |     inicio = ahora();
 370 |     sec.promedio = promedio_secuencial(datos, n);
 371 |     t_metrica[0] = ahora() - inicio;
 372 | 
 373 |     inicio = ahora();
 374 |     moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
 375 |     t_metrica[1] = ahora() - inicio;
 376 | 
 377 |     inicio = ahora();
 378 |     sec.varianza = varianza_secuencial(datos, n, sec.promedio);
 379 |     t_metrica[2] = ahora() - inicio;
 380 | 
 381 |     inicio = ahora();
 382 |     sec.mediana = mediana_secuencial(datos, n);
 383 |     t_metrica[3] = ahora() - inicio;
 384 | 
 385 |     t_sec = t_metrica[0] + t_metrica[1] + t_metrica[2] + t_metrica[3];
 386 |     imprimir_resultados(&sec, "RESUMEN SECUENCIAL");
 387 |     printf("\n%-10s %12s %12s\n", "Metrica", "Tiempo(s)", "Porcentaje");
 388 |     printf("--------------------------------------\n");
 389 |     for (i = 0; i < NUM_METRICAS; i++)
 390 |         printf("%-10s %12.4f %11.2f%%\n", nombres[i], t_metrica[i],
 391 |                t_sec > 0.0 ? 100.0 * t_metrica[i] / t_sec : 0.0);
 392 |     printf("Total secuencial   : %.4f s\n", t_sec);
 393 | 
 394 |     /* ------------------------- paralelo ------------------------- */
 395 |     for (i = 0; i < NUM_METRICAS; i++) {
 396 |         tareas[i].id = i;
 397 |         tareas[i].metrica = (Metrica)i;
 398 |         tareas[i].nucleo = i % nucleos;
 399 |         tareas[i].nucleo_real = -1;
 400 |         tareas[i].datos = datos;
 401 |         tareas[i].n = n;
 402 |         tareas[i].promedio_base = sec.promedio;
 403 |         tareas[i].suma = 0;
 404 |         tareas[i].suma_cuad = 0.0L;
 405 |         tareas[i].resultado = 0.0L;
 406 |         tareas[i].frecuencia_resultado = 0;
 407 |         tareas[i].tiempo = 0.0;
 408 |         memset(tareas[i].histo, 0, sizeof(tareas[i].histo));
 409 |     }
 410 | 
 411 |     inicio = ahora();
 412 |     for (i = 0; i < NUM_METRICAS; i++) {
 413 |         if (pthread_create(&hilos[i], NULL, hilo_metrica, &tareas[i]) != 0) {
 414 |             fprintf(stderr, "Error: no se pudo crear el hilo %d\n", i);
 415 |             break;
 416 |         }
 417 |         creados++;
 418 |     }
 419 |     for (i = 0; i < creados; i++)
 420 |         pthread_join(hilos[i], NULL);
 421 |     t_par = ahora() - inicio;
 422 | 
 423 |     if (creados != NUM_METRICAS) {
 424 |         free(datos);
 425 |         return 1;
 426 |     }
 427 | 
 428 |     reducir_resultados(tareas, n, &par);
 429 |     imprimir_resultados(&par, "RESUMEN PARALELO");
 430 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 431 |     imprimir_tabla(tareas);
 432 | 
 433 |     printf("\n--- COMPARACION Y VERIFICACION ---\n");
 434 |     printf("Tiempo secuencial  : %.4f s\n", t_sec);
 435 |     printf("Tiempo paralelo    : %.4f s\n", t_par);
 436 |     printf("Tiempo paralelo    : %.2f%% del secuencial\n",
 437 |            t_sec > 0.0 ? 100.0 * t_par / t_sec : 0.0);
 438 |     if (t_par > 0.0)
 439 |         printf("Aceleracion        : %.2fx\n", t_sec / t_par);
 440 |     printf("Resultados         : %s\n",
 441 |            coinciden(&sec, &par) ? "coinciden" : "difieren");
 442 | 
 443 |     free(datos);
 444 |     return 0;
 445 | }
```

## 2. Funciones propias

| Función | Líneas | Propósito | Parámetros | Retorno |
| --- | --- | --- | --- | --- |
| `nombre_metrica()` | 49–57 | Traduce el enum `Metrica` a texto para la tabla. | `Metrica m`: métrica a nombrar. | `const char *`: etiqueta fija ("Promedio", "Moda", "Varianza" o "Mediana"). |
| `ahora()` | 60–66 | Entrega el instante actual en segundos con reloj monotónico. | Ninguno. | `double`: segundos desde un punto arbitrario; `0.0` si falla `clock_gettime`. |
| `uso()` | 69–74 | Muestra la sintaxis y el valor por defecto de `cantidad`. | `const char *prog`: nombre del ejecutable. | `void`. |
| `leer_numero()` | 77–87 | Convierte y valida el argumento de cantidad. | `const char *texto`: cadena a convertir; `size_t *valor`: destino. | `int`: 1 si es positivo y cabe en `size_t`, 0 en caso contrario. |
| `generar_edades()` | 90–95 | Llena el arreglo con edades aleatorias de 1 a 100. | `uint8_t *datos`: arreglo destino; `size_t n`: cantidad. | `void`. |
| `promedio_secuencial()` | 100–107 | Suma todas las edades en `uint64_t` y divide entre `n`. | `const uint8_t *datos`: edades; `size_t n`: cantidad. | `long double`: promedio secuencial. |
| `moda_secuencial()` | 110–126 | Construye un histograma de 101 contadores y busca la edad más frecuente; en empate gana la menor. | `const uint8_t *datos`: edades; `size_t n`: cantidad; `size_t *moda` y `size_t *frecuencia`: salidas. | `void`; escribe las dos salidas. |
| `varianza_secuencial()` | 129–139 | Acumula diferencias cuadradas usando el promedio ya calculado y divide entre `n`. | `const uint8_t *datos`: edades; `size_t n`: cantidad; `long double promedio`: media de referencia. | `long double`: varianza poblacional. |
| `mediana_secuencial()` | 142–164 | Acumula el histograma hasta las posiciones centrales y promedia los dos valores centrales. | `const uint8_t *datos`: edades; `size_t n`: cantidad. | `long double`: mediana secuencial. |
| `hilo_metrica()` | 172–214 | Fija el hilo a su núcleo, comprueba el núcleo real y calcula una sola métrica sobre todos los datos, midiendo su tiempo. | `void *arg`: puntero a `Tarea` con id, métrica, núcleo y arreglo. | `void *`: `NULL`; deja suma, suma de cuadrados, histogramas y tiempo en la `Tarea`. |
| `reducir_resultados()` | 217–268 | Reduce en `main` los resultados de los cuatro hilos: suma, suma cuadrática e histograma, y calcula las cuatro métricas finales. | `Tarea tareas[NUM_METRICAS]`: tareas ya unidas; `size_t n`: cantidad; `Resultados *par`: salida. | `void`; también llena los valores mostrados en la tabla. |
| `coinciden()` | 271–281 | Compara los resultados secuenciales y paralelos con tolerancia de 1e-6. | `const Resultados *a` y `const Resultados *b`: conjuntos a comparar. | `int`: 1 si coinciden, 0 si difieren. |
| `imprimir_tabla()` | 284–302 | Imprime Hilo, Métrica, núcleo asignado, núcleo real, resultado y tiempo de cada hilo. | `const Tarea tareas[NUM_METRICAS]`: tareas con resultados reducidos. | `void`. |
| `imprimir_resultados()` | 305–311 | Imprime promedio, moda con frecuencia, varianza y mediana de un conjunto. | `const Resultados *r`: resultados; `const char *titulo`: encabezado. | `void`. |
| `main()` | 313–445 | Genera los datos, calcula en secuencial, lanza 4 hilos fijados a núcleos distintos, reduce, compara y libera memoria. | `int argc`, `char **argv`: permite `[cantidad]`. | `int`: 0 si termina correctamente, 1 por error de argumentos, memoria o creación de hilos. |

## 3. Funciones del sistema

| Función o macro | Papel concreto en este programa |
| --- | --- |
| `_GNU_SOURCE` (macro) | Habilita las declaraciones GNU de `pthread_setaffinity_np` y `sched_getcpu` antes de los includes. |
| `printf()` | Imprime cabeceras, resúmenes, tabla, porcentajes y aceleración en salida estándar. |
| `fprintf()` | Escribe la ayuda y los avisos de error en `stderr`. |
| `snprintf()` | Da formato al resultado de cada hilo dentro de un búfer de 32 bytes para la tabla. |
| `perror()` | Informa del fallo de `malloc`. |
| `malloc()` | Reserva `n` bytes para el arreglo de edades. |
| `free()` | Libera el arreglo al terminar o ante un error. |
| `rand()` | Genera el valor aleatorio usado por `generar_edades`. |
| `srand()` | Inicializa la semilla aleatoria con la hora actual. |
| `time()` | Entrega la hora usada como semilla. |
| `strtoull()` | Convierte el argumento de texto a entero y valida que se consumió por completo. |
| `memset()` | Pone a cero histogramas y campos de las tareas. |
| `memcpy()` | Copia el histograma reducido del hilo de la moda al arreglo local de `main`. |
| `clock_gettime()` | Lee `CLOCK_MONOTONIC` para medir generación, tiempos secuenciales, paralelos y por hilo. |
| `CLOCK_MONOTONIC` (macro) | Selecciona el reloj monotónico, inmune a cambios de hora del sistema. |
| `sysconf()` | Consulta `_SC_NPROCESSORS_ONLN` para saber cuántos núcleos hay disponibles. |
| `_SC_NPROCESSORS_ONLN` (macro) | Parámetro de `sysconf` que solicita el número de CPU activas. |
| `pthread_create()` | Crea los cuatro hilos, uno por métrica, con `hilo_metrica` como función de entrada. |
| `pthread_join()` | Espera a los cuatro hilos; es la sincronización que permite la reducción en `main`. |
| `pthread_setaffinity_np()` | Fija cada hilo al núcleo indicado en su `Tarea` usando una máscara `cpu_set_t`. |
| `pthread_self()` | Obtiene el identificador del hilo actual para pasarlo a `pthread_setaffinity_np`. |
| `CPU_ZERO()` (macro) | Inicializa a vacío la máscara de CPUs antes de añadir el núcleo deseado. |
| `CPU_SET()` (macro) | Añade el núcleo asignado a la máscara de afinidad. |
| `CPU_SETSIZE` (macro) | Cota superior de la máscara; evita núcleos fuera del conjunto representable. |
| `sched_getcpu()` | Devuelve el núcleo real donde se ejecuta el hilo tras fijar la afinidad. |
| `SIZE_MAX` (macro) | Verifica que la cantidad solicitada no desborde `size_t` ni el cálculo de memoria. |
| `NULL` (macro) | Valor nulo usado como atributos de hilo, fin de cadena y comparación de `malloc`. |
