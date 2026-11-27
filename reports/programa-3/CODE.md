# Programa 3 - Codigo completo y funciones

Copia exacta de `programs/program-3.c` (1392 lineas): el bloque siguiente reproduce el archivo completo, sin recortes ni texto anadido.

## 1. Codigo completo

```c
   1 | #ifndef _POSIX_C_SOURCE
   2 | #define _POSIX_C_SOURCE 200809L
   3 | #endif
   4 | #ifndef _DEFAULT_SOURCE
   5 | #define _DEFAULT_SOURCE 1
   6 | #endif
   7 | 
   8 | #include <stdio.h>
   9 | #include <stdlib.h>
  10 | #include <string.h>
  11 | #include <dirent.h>
  12 | #include <limits.h>
  13 | #include <unistd.h>
  14 | #include <errno.h>
  15 | #include <signal.h>
  16 | #include <fcntl.h>
  17 | #include <sys/select.h>
  18 | #include <sys/stat.h>
  19 | #include <sys/types.h>
  20 | #include <sys/wait.h>
  21 | #include <time.h>
  22 | #include <elf.h>
  23 | 
  24 | #define MAX_PROCESOS 26
  25 | #define MAX_NOMBRE 30
  26 | #define MAX_RUTA 256
  27 | #define MAX_ARGS 16
  28 | #define MAX_NOMBRE_CMD 128
  29 | #define MAX_RUTA_CMD 512
  30 | #define MAX_CATALOGO 4096
  31 | #define PAGINA_BYTES 4096
  32 | #define COLUMNAS_MAPA 16
  33 | 
  34 | #ifndef DURACION_TICK
  35 | #define DURACION_TICK 10
  36 | #endif
  37 | #define TICK_MIN 10
  38 | #define TICK_MAX 24
  39 | 
  40 | #define RESET   "\033[0m"
  41 | #define ROJO    "\033[31m"
  42 | #define VERDE   "\033[32m"
  43 | #define AMARILLO "\033[33m"
  44 | #define GRIS    "\033[90m"
  45 | 
  46 | /* Bandera modificada por el manejador de SIGINT */
  47 | static volatile sig_atomic_t terminar_simulacion = 0;
  48 | static int tick_global = 0;
  49 | 
  50 | /* Entrada de la tabla de paginas: pagina virtual -> marco fisico */
  51 | typedef struct EntradaPagina {
  52 |     int num_pagina;
  53 |     int num_marco;
  54 |     struct EntradaPagina *siguiente;
  55 | } EntradaPagina;
  56 | 
  57 | typedef struct {
  58 |     int pid;
  59 |     char nombre[MAX_NOMBRE];
  60 |     int bloques_total;
  61 |     int bloques_cargados;
  62 |     char ruta[MAX_RUTA];
  63 |     char etiqueta;
  64 |     size_t tamano_bytes;
  65 |     EntradaPagina *tabla_paginas;
  66 |     double inicio_seg;
  67 |     double tiempo_real;
  68 |     int terminado;
  69 |     int ticks_iniciales;
  70 |     int ticks_restantes;
  71 |     int activo;
  72 | } Proceso;
  73 | 
  74 | typedef struct {
  75 |     int *marcos;                       /* -1 = libre, si no = PID */
  76 |     unsigned char *memoria;            /* buffer fisico real (tamano maximo) */
  77 |     size_t *offset;                    /* offset del archivo en el marco */
  78 |     size_t *bytes;                     /* bytes copiados */
  79 |     int *pagina_virtual;               /* pagina virtual guardada en el marco */
  80 |     char *etiqueta;                    /* letra del proceso dueno */
  81 |     Proceso procesos[MAX_PROCESOS];    /* ranuras 'A' a 'Z' */
  82 |     int num_procesos;
  83 | } Sistema;
  84 | 
  85 | /* Catalogo de ejecutables encontrados en $PATH */
  86 | typedef struct {
  87 |     char nombre[MAX_NOMBRE_CMD];
  88 |     char ruta[MAX_RUTA_CMD];
  89 | } EntradaCatalogo;
  90 | 
  91 | typedef struct {
  92 |     EntradaCatalogo entradas[MAX_CATALOGO];
  93 |     int total;
  94 |     int directorios;
  95 | } Catalogo;
  96 | 
  97 | static Catalogo catalogo;
  98 | static int total_frames;   /* se calcula en tiempo de ejecucion */
  99 | 
 100 | /* Declaraciones adelantadas */
 101 | static int cargar_pendientes(Sistema *s, int idx);
 102 | static void liberar_slot(Sistema *s, int idx);
 103 | 
 104 | /* ----------------------------------------------------------------
 105 |  *  Senales y vida del sistema
 106 |  * ---------------------------------------------------------------- */
 107 | 
 108 | static void manejador_sigint(int sig) {
 109 |     (void)sig;
 110 |     terminar_simulacion = 1;
 111 | }
 112 | 
 113 | static void configurar_senales(void) {
 114 |     struct sigaction sa;
 115 | 
 116 |     memset(&sa, 0, sizeof(sa));
 117 |     sa.sa_handler = manejador_sigint;
 118 |     sigemptyset(&sa.sa_mask);
 119 |     sa.sa_flags = 0; /* sin SA_RESTART: select se interrumpe de inmediato */
 120 | 
 121 |     if (sigaction(SIGINT, &sa, NULL) == -1) {
 122 |         perror("sigaction");
 123 |         exit(1);
 124 |     }
 125 | }
 126 | 
 127 | /* Comprueba si un nombre ya fue indexado (se conserva el primero del PATH) */
 128 | static int catalogo_tiene(const Catalogo *cat, const char *nombre) {
 129 |     int i;
 130 | 
 131 |     for (i = 0; i < cat->total; i++) {
 132 |         if (strcmp(cat->entradas[i].nombre, nombre) == 0)
 133 |             return 1;
 134 |     }
 135 |     return 0;
 136 | }
 137 | 
 138 | /* Lee los 4 bytes magicos para evitar indexar scripts como ejecutables ELF */
 139 | static int archivo_es_elf(const char *ruta) {
 140 |     unsigned char ident[4];
 141 |     int fd = open(ruta, O_RDONLY);
 142 | 
 143 |     if (fd < 0)
 144 |         return 0;
 145 |     if (read(fd, ident, sizeof(ident)) != (ssize_t)sizeof(ident)) {
 146 |         close(fd);
 147 |         return 0;
 148 |     }
 149 |     close(fd);
 150 |     return ident[0] == ELFMAG0 && ident[1] == ELFMAG1 &&
 151 |            ident[2] == ELFMAG2 && ident[3] == ELFMAG3;
 152 | }
 153 | 
 154 | /* Indexa todos los ELF ejecutables de los directorios de $PATH */
 155 | static void inicializar_catalogo(Catalogo *cat) {
 156 |     char copia_path[4096];
 157 |     const char *path = getenv("PATH");
 158 |     char *directorio;
 159 |     char *saveptr = NULL;
 160 | 
 161 |     cat->total = 0;
 162 |     cat->directorios = 0;
 163 | 
 164 |     if (path == NULL || *path == '\0')
 165 |         path = "/bin:/usr/bin";
 166 |     strncpy(copia_path, path, sizeof(copia_path) - 1);
 167 |     copia_path[sizeof(copia_path) - 1] = '\0';
 168 | 
 169 |     directorio = strtok_r(copia_path, ":", &saveptr);
 170 |     while (directorio != NULL && cat->total < MAX_CATALOGO) {
 171 |         DIR *dir = opendir(directorio);
 172 |         struct dirent *entrada;
 173 | 
 174 |         if (dir == NULL) {
 175 |             directorio = strtok_r(NULL, ":", &saveptr);
 176 |             continue;
 177 |         }
 178 |         cat->directorios++;
 179 | 
 180 |         while ((entrada = readdir(dir)) != NULL && cat->total < MAX_CATALOGO) {
 181 |             char ruta[MAX_RUTA_CMD];
 182 |             struct stat st;
 183 | 
 184 |             if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0)
 185 |                 continue;
 186 |             if (catalogo_tiene(cat, entrada->d_name))
 187 |                 continue;
 188 | 
 189 |             snprintf(ruta, sizeof(ruta), "%s/%s", directorio, entrada->d_name);
 190 |             if (stat(ruta, &st) != 0 || !S_ISREG(st.st_mode))
 191 |                 continue;
 192 |             if (access(ruta, X_OK) != 0 || !archivo_es_elf(ruta))
 193 |                 continue;
 194 | 
 195 |             snprintf(cat->entradas[cat->total].nombre, MAX_NOMBRE_CMD,
 196 |                      "%.*s", MAX_NOMBRE_CMD - 1, entrada->d_name);
 197 |             snprintf(cat->entradas[cat->total].ruta, MAX_RUTA_CMD,
 198 |                      "%.*s", MAX_RUTA_CMD - 1, ruta);
 199 |             cat->total++;
 200 |         }
 201 |         closedir(dir);
 202 |         directorio = strtok_r(NULL, ":", &saveptr);
 203 |     }
 204 | 
 205 |     printf("[+] Catalogo: %d ejecutables ELF en %d directorios de $PATH\n",
 206 |            cat->total, cat->directorios);
 207 | }
 208 | 
 209 | /* Devuelve la primera ruta del catalogo para ese nombre */
 210 | static const char *resolver_comando(const Catalogo *cat, const char *nombre) {
 211 |     int i;
 212 | 
 213 |     for (i = 0; i < cat->total; i++) {
 214 |         if (strcmp(cat->entradas[i].nombre, nombre) == 0)
 215 |             return cat->entradas[i].ruta;
 216 |     }
 217 |     return NULL;
 218 | }
 219 | 
 220 | /* Muestra todas las rutas del catalogo para un nombre */
 221 | static void listar_coincidencias(const Catalogo *cat, const char *nombre) {
 222 |     int i, n = 0;
 223 | 
 224 |     for (i = 0; i < cat->total; i++) {
 225 |         if (strcmp(cat->entradas[i].nombre, nombre) == 0) {
 226 |             printf("  %s\n", cat->entradas[i].ruta);
 227 |             n++;
 228 |         }
 229 |     }
 230 |     if (n == 0)
 231 |         printf("[!] No encontrado en $PATH: %s\n", nombre);
 232 |     else
 233 |         printf("  %d ruta(s) encontrada(s).\n", n);
 234 | }
 235 | 
 236 | /* Comandos internos del shell que no tienen archivo ejecutable en disco */
 237 | static int es_builtin(const char *nombre) {
 238 |     static const char *builtins[] = {
 239 |         "cd", "alias", "export", "source", "history", "jobs",
 240 |         "fg", "bg", "wait", "read", "set", "shift", "trap",
 241 |         "umask", "unset", "times", "exit", "salir", NULL
 242 |     };
 243 |     int i;
 244 | 
 245 |     for (i = 0; builtins[i] != NULL; i++) {
 246 |         if (strcmp(nombre, builtins[i]) == 0)
 247 |             return 1;
 248 |     }
 249 |     return 0;
 250 | }
 251 | 
 252 | /* RAM fisica del equipo (tope para la busqueda del buffer maximo) */
 253 | static size_t physical_ram(void) {
 254 |     long paginas = sysconf(_SC_PHYS_PAGES);
 255 |     long tam_pagina = sysconf(_SC_PAGE_SIZE);
 256 | 
 257 |     if (paginas < 1 || tam_pagina < 1)
 258 |         return 0;
 259 |     return (size_t)paginas * (size_t)tam_pagina;
 260 | }
 261 | 
 262 | /* Comprueba si malloc puede otorgar un bloque de ese tamano */
 263 | static int se_puede(size_t tamano) {
 264 |     void *p;
 265 | 
 266 |     if (tamano == 0)
 267 |         return 0;
 268 |     p = malloc(tamano);
 269 |     if (p == NULL)
 270 |         return 0;
 271 |     free(p);
 272 |     return 1;
 273 | }
 274 | 
 275 | /* Busqueda binaria del bloque mas grande que malloc acepta */
 276 | static size_t buscar_maximo(size_t tope) {
 277 |     size_t lo = 0, hi = tope, mid;
 278 | 
 279 |     while (lo < hi) {
 280 |         mid = lo + (hi - lo + 1) / 2;
 281 |         if (se_puede(mid))
 282 |             lo = mid;
 283 |         else
 284 |             hi = mid - 1;
 285 |     }
 286 |     return lo;
 287 | }
 288 | 
 289 | static void sistema_init(Sistema *s) {
 290 |     int i;
 291 |     size_t tope = physical_ram();
 292 |     size_t max;
 293 |     size_t marcos_n;
 294 | 
 295 |     if (tope == 0)
 296 |         tope = (size_t)64 * 1024 * 1024;
 297 |     max = buscar_maximo(tope);
 298 |     if (max < (size_t)PAGINA_BYTES)
 299 |         max = (size_t)PAGINA_BYTES;
 300 | 
 301 |     s->memoria = (unsigned char *)calloc(max, 1);
 302 |     while (s->memoria == NULL && max > (size_t)PAGINA_BYTES) {
 303 |         max /= 2;
 304 |         s->memoria = (unsigned char *)calloc(max, 1);
 305 |     }
 306 |     if (s->memoria == NULL) {
 307 |         perror("calloc");
 308 |         exit(1);
 309 |     }
 310 | 
 311 |     marcos_n = max / (size_t)PAGINA_BYTES;
 312 |     if (marcos_n < 1)
 313 |         marcos_n = 1;
 314 |     if (marcos_n > (size_t)INT_MAX)
 315 |         marcos_n = (size_t)INT_MAX;
 316 |     total_frames = (int)marcos_n;
 317 | 
 318 |     s->marcos = (int *)calloc(marcos_n, sizeof(int));
 319 |     s->offset = (size_t *)calloc(marcos_n, sizeof(size_t));
 320 |     s->bytes = (size_t *)calloc(marcos_n, sizeof(size_t));
 321 |     s->pagina_virtual = (int *)calloc(marcos_n, sizeof(int));
 322 |     s->etiqueta = (char *)calloc(marcos_n, sizeof(char));
 323 |     if (s->marcos == NULL || s->offset == NULL || s->bytes == NULL ||
 324 |         s->pagina_virtual == NULL || s->etiqueta == NULL) {
 325 |         perror("calloc (metadatos de marcos)");
 326 |         exit(1);
 327 |     }
 328 | 
 329 |     printf("[+] Buffer maximo reservado: %zu bytes (%.2f GiB)\n", max,
 330 |            (double)max / (1024.0 * 1024.0 * 1024.0));
 331 |     printf("[+] Marcos fisicos disponibles: %d de %d bytes\n",
 332 |            total_frames, PAGINA_BYTES);
 333 | 
 334 |     for (i = 0; i < total_frames; i++) {
 335 |         s->marcos[i] = -1;
 336 |         s->offset[i] = 0;
 337 |         s->bytes[i] = 0;
 338 |         s->pagina_virtual[i] = -1;
 339 |         s->etiqueta[i] = '.';
 340 |     }
 341 |     for (i = 0; i < MAX_PROCESOS; i++) {
 342 |         s->procesos[i].activo = 0;
 343 |         s->procesos[i].pid = -1;
 344 |         s->procesos[i].etiqueta = (char)('A' + i);
 345 |         s->procesos[i].tabla_paginas = NULL;
 346 |         s->procesos[i].ruta[0] = '\0';
 347 |     }
 348 |     s->num_procesos = 0;
 349 |     tick_global = 0;
 350 |     terminar_simulacion = 0;
 351 | }
 352 | 
 353 | static void sistema_limpiar(Sistema *s) {
 354 |     int i;
 355 | 
 356 |     for (i = 0; i < MAX_PROCESOS; i++)
 357 |         liberar_slot(s, i);
 358 |     for (i = 0; i < total_frames; i++) {
 359 |         s->marcos[i] = -1;
 360 |         s->offset[i] = 0;
 361 |         s->bytes[i] = 0;
 362 |         s->pagina_virtual[i] = -1;
 363 |         s->etiqueta[i] = '.';
 364 |     }
 365 |     /* Los marcos ya se limpian uno por uno en liberar_tabla_paginas();
 366 |      * no se hace memset de todo el buffer para no tocar gigabytes. */
 367 | }
 368 | 
 369 | static void sistema_destruir(Sistema *s) {
 370 |     free(s->marcos);
 371 |     free(s->offset);
 372 |     free(s->bytes);
 373 |     free(s->pagina_virtual);
 374 |     free(s->etiqueta);
 375 |     free(s->memoria);
 376 |     s->marcos = NULL;
 377 |     s->offset = NULL;
 378 |     s->bytes = NULL;
 379 |     s->pagina_virtual = NULL;
 380 |     s->etiqueta = NULL;
 381 |     s->memoria = NULL;
 382 | }
 383 | 
 384 | /* Numero de marcos libres */
 385 | static int contar_marcos_libres(const Sistema *s) {
 386 |     int libres = 0;
 387 |     int i;
 388 | 
 389 |     for (i = 0; i < total_frames; i++) {
 390 |         if (s->marcos[i] == -1)
 391 |             libres++;
 392 |     }
 393 |     return libres;
 394 | }
 395 | 
 396 | /* ----------------------------------------------------------------
 397 |  *  Tabla de paginas y asignacion (first-fit)
 398 |  * ---------------------------------------------------------------- */
 399 | 
 400 | static int buscar_marco_libre(const Sistema *s) {
 401 |     int i;
 402 |     for (i = 0; i < total_frames; i++) {
 403 |         if (s->marcos[i] == -1)
 404 |             return i;
 405 |     }
 406 |     return -1;
 407 | }
 408 | 
 409 | static int insertar_entrada_pagina(Sistema *s, int idx, int pagina, int marco) {
 410 |     Proceso *p = &s->procesos[idx];
 411 |     EntradaPagina **cola = &p->tabla_paginas;
 412 |     EntradaPagina *nueva;
 413 | 
 414 |     while (*cola != NULL)
 415 |         cola = &(*cola)->siguiente;
 416 | 
 417 |     nueva = (EntradaPagina *)malloc(sizeof(EntradaPagina));
 418 |     if (nueva == NULL)
 419 |         return -1;
 420 | 
 421 |     nueva->num_pagina = pagina;
 422 |     nueva->num_marco = marco;
 423 |     nueva->siguiente = NULL;
 424 |     *cola = nueva;
 425 | 
 426 |     s->marcos[marco] = p->pid;
 427 |     s->pagina_virtual[marco] = pagina;
 428 |     s->etiqueta[marco] = p->etiqueta;
 429 |     p->bloques_cargados++;
 430 |     return 0;
 431 | }
 432 | 
 433 | static void liberar_tabla_paginas(Sistema *s, int idx) {
 434 |     EntradaPagina *actual = s->procesos[idx].tabla_paginas;
 435 | 
 436 |     while (actual != NULL) {
 437 |         int marco = actual->num_marco;
 438 |         EntradaPagina *siguiente = actual->siguiente;
 439 | 
 440 |         if (marco >= 0 && marco < total_frames) {
 441 |             if (s->memoria != NULL)
 442 |                 memset(s->memoria + (size_t)marco * PAGINA_BYTES, 0, PAGINA_BYTES);
 443 |             s->marcos[marco] = -1;
 444 |             s->offset[marco] = 0;
 445 |             s->bytes[marco] = 0;
 446 |             s->pagina_virtual[marco] = -1;
 447 |             s->etiqueta[marco] = '.';
 448 |         }
 449 |         free(actual);
 450 |         actual = siguiente;
 451 |     }
 452 |     s->procesos[idx].tabla_paginas = NULL;
 453 |     s->procesos[idx].bloques_cargados = 0;
 454 | }
 455 | 
 456 | /* Asigna un marco a un proceso simulado (sin archivo que copiar) */
 457 | static int asignar_marco_simulado(Sistema *s, int idx) {
 458 |     int libre = buscar_marco_libre(s);
 459 | 
 460 |     if (libre < 0)
 461 |         return -1;
 462 |     if (s->memoria != NULL)
 463 |         memset(s->memoria + (size_t)libre * PAGINA_BYTES, 0, PAGINA_BYTES);
 464 |     return insertar_entrada_pagina(s, idx, s->procesos[idx].bloques_cargados, libre);
 465 | }
 466 | 
 467 | /* first-fit para los procesos simulados de los modos 1-4 */
 468 | static void asignar_memoria(Sistema *s) {
 469 |     int j;
 470 | 
 471 |     for (j = 0; j < MAX_PROCESOS; j++) {
 472 |         Proceso *p = &s->procesos[j];
 473 |         if (!p->activo || p->ruta[0] != '\0')
 474 |             continue;
 475 |         while (p->bloques_cargados < p->bloques_total) {
 476 |             if (asignar_marco_simulado(s, j) != 0)
 477 |                 break;
 478 |         }
 479 |     }
 480 | }
 481 | 
 482 | /* Busca la ranura de un PID; devuelve indice o -1 */
 483 | static int buscar_proceso(const Sistema *s, int pid) {
 484 |     int i;
 485 |     for (i = 0; i < MAX_PROCESOS; i++) {
 486 |         if (s->procesos[i].activo && s->procesos[i].pid == pid)
 487 |             return i;
 488 |     }
 489 |     return -1;
 490 | }
 491 | 
 492 | /* Busca una ranura libre para un proceso nuevo */
 493 | static int buscar_slot_libre(const Sistema *s) {
 494 |     int i;
 495 |     for (i = 0; i < MAX_PROCESOS; i++) {
 496 |         if (!s->procesos[i].activo)
 497 |             return i;
 498 |     }
 499 |     return -1;
 500 | }
 501 | 
 502 | /* ----------------------------------------------------------------
 503 |  *  Visualizacion
 504 |  * ---------------------------------------------------------------- */
 505 | 
 506 | static void barra_progreso(int restantes, int iniciales, char *buf, size_t tam) {
 507 |     int ancho = 20;
 508 |     int llenos = (iniciales > 0) ? (restantes * ancho) / iniciales : 0;
 509 |     int i;
 510 | 
 511 |     if (tam < (size_t)ancho + 1)
 512 |         return;
 513 |     for (i = 0; i < ancho; i++)
 514 |         buf[i] = (i < llenos) ? '#' : '-';
 515 |     buf[ancho] = '\0';
 516 | }
 517 | 
 518 | /* Mapa de 256 marcos en cuadricula 16x16 (estilo referencia) */
 519 | static void imprimir_mapa_memoria(const Sistema *s) {
 520 |     int libres = contar_marcos_libres(s);
 521 |     int ocupados = total_frames - libres;
 522 |     int fila, col, i, hay_activos = 0;
 523 |     int mostrados = (total_frames < 256) ? total_frames : 256;
 524 | 
 525 |     printf("\n============================================================\n");
 526 |     printf(" SIMULADOR DE PAGINACION | TICK #%d | MARCOS: %d/%d ocupados (%.1f%%)\n",
 527 |            tick_global, ocupados, total_frames, (ocupados * 100.0f) / total_frames);
 528 |     printf("============================================================\n");
 529 | 
 530 |     for (fila = 0; fila < mostrados / COLUMNAS_MAPA; fila++) {
 531 |         printf("  %03d-%03d: ", fila * COLUMNAS_MAPA, (fila + 1) * COLUMNAS_MAPA - 1);
 532 |         for (col = 0; col < COLUMNAS_MAPA; col++) {
 533 |             int marco = fila * COLUMNAS_MAPA + col;
 534 |             printf("[%c]", s->etiqueta[marco]);
 535 |         }
 536 |         printf("\n");
 537 |     }
 538 |     if (mostrados < total_frames)
 539 |         printf("  ... (%d marcos mas; %d en total)\n",
 540 |                total_frames - mostrados, total_frames);
 541 | 
 542 |     printf("------------------------------------------------------------\n");
 543 |     printf(" PROCESOS ACTIVOS Y TIEMPO DE VIDA RESTANTE:\n");
 544 |     for (i = 0; i < MAX_PROCESOS; i++) {
 545 |         const Proceso *p = &s->procesos[i];
 546 |         char barra[21];
 547 | 
 548 |         if (!p->activo)
 549 |             continue;
 550 |         hay_activos = 1;
 551 |         barra_progreso(p->ticks_restantes, p->ticks_iniciales, barra, sizeof(barra));
 552 |         printf("  [%c] PID:%4d | Pags:%3d | [%s] %2d/%2d ticks | real %.3f s | %s",
 553 |                p->etiqueta, p->pid, p->bloques_total, barra,
 554 |                p->ticks_restantes, p->ticks_iniciales, p->tiempo_real, p->nombre);
 555 |         if (p->ruta[0] != '\0')
 556 |             printf(" -> %s", p->ruta);
 557 |         printf("\n");
 558 |     }
 559 |     if (!hay_activos)
 560 |         printf("  (Ningun proceso activo en memoria en este momento)\n");
 561 |     printf("============================================================\n");
 562 | }
 563 | 
 564 | /* Estado antiguo de los modos 1-4 */
 565 | static void mostrar_estado(const Sistema *s) {
 566 |     int i;
 567 | 
 568 |     printf("\n============================================================\n");
 569 |     printf("  SIMULADOR DE ADMINISTRACION DE MEMORIA Y PAGINACION\n");
 570 |     printf("============================================================\n\n");
 571 | 
 572 |     printf("Memoria Fisica (Marcos de Pagina: %d):\n[ ", total_frames);
 573 |     for (i = 0; i < (total_frames < 256 ? total_frames : 256); i++) {
 574 |         if (s->marcos[i] == -1)
 575 |             printf(GRIS "." RESET " ");
 576 |         else
 577 |             printf(VERDE "%c" RESET " ", s->etiqueta[i]);
 578 |     }
 579 |     printf("]\n\n");
 580 | 
 581 |     printf("%-5s | %-5s | %-15s | %-8s | %-8s | %s\n",
 582 |            "Slot", "Etq", "Nombre", "Bloques", "Cargados", "Estado");
 583 |     printf("---------------------------------------------------------------------------\n");
 584 |     for (i = 0; i < MAX_PROCESOS; i++) {
 585 |         const Proceso *p = &s->procesos[i];
 586 |         const char *estado;
 587 | 
 588 |         if (!p->activo)
 589 |             continue;
 590 |         if (p->bloques_cargados >= p->bloques_total)
 591 |             estado = VERDE "EN MEMORIA (COMPLETO)" RESET;
 592 |         else if (p->bloques_cargados > 0)
 593 |             estado = AMARILLO "PARCIALMENTE CARGADO" RESET;
 594 |         else
 595 |             estado = ROJO "EN ESPERA (SWAP)" RESET;
 596 | 
 597 |         printf("%-5d | %-5c | %-15s | %-8d | %-8d | %s\n",
 598 |                i, p->etiqueta, p->nombre, p->bloques_total,
 599 |                p->bloques_cargados, estado);
 600 |     }
 601 |     printf("---------------------------------------------------------------------------\n\n");
 602 | }
 603 | 
 604 | /* Volcado hexadecimal de un marco */
 605 | static void mostrar_marco(const Sistema *s, int marco) {
 606 |     const unsigned char *datos;
 607 |     size_t i, j;
 608 | 
 609 |     if (marco < 0 || marco >= total_frames || s->marcos[marco] == -1) {
 610 |         printf("[!] El marco %d no esta ocupado.\n", marco);
 611 |         return;
 612 |     }
 613 | 
 614 |     datos = s->memoria + (size_t)marco * PAGINA_BYTES;
 615 |     printf("\nMarco %d (PID %d, etiqueta %c, pagina virtual %d, offset %zu, %zu bytes):\n",
 616 |            marco, s->marcos[marco], s->etiqueta[marco],
 617 |            s->pagina_virtual[marco], s->offset[marco], s->bytes[marco]);
 618 | 
 619 |     for (i = 0; i < 64; i += 16) {
 620 |         printf("  %04zx  ", i);
 621 |         for (j = 0; j < 16; j++)
 622 |             printf("%02x ", datos[i + j]);
 623 |         printf(" |");
 624 |         for (j = 0; j < 16; j++) {
 625 |             unsigned char c = datos[i + j];
 626 |             putchar((c >= 32 && c < 127) ? c : '.');
 627 |         }
 628 |         printf("|\n");
 629 |     }
 630 | }
 631 | 
 632 | /* ----------------------------------------------------------------
 633 |  *  Procesos simulados (modos 1-4)
 634 |  * ---------------------------------------------------------------- */
 635 | 
 636 | static int agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques) {
 637 |     int idx = buscar_slot_libre(s);
 638 |     Proceso *p;
 639 | 
 640 |     if (idx < 0)
 641 |         return -1;
 642 |     if (buscar_proceso(s, pid) != -1)
 643 |         return -2;
 644 |     if (bloques <= 0)
 645 |         return -3;
 646 | 
 647 |     p = &s->procesos[idx];
 648 |     p->pid = pid;
 649 |     strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
 650 |     p->nombre[MAX_NOMBRE - 1] = '\0';
 651 |     p->bloques_total = bloques;
 652 |     p->bloques_cargados = 0;
 653 |     p->ruta[0] = '\0';
 654 |     p->tamano_bytes = 0;
 655 |     p->tabla_paginas = NULL;
 656 |     p->inicio_seg = 0.0;
 657 |     p->tiempo_real = 0.0;
 658 |     p->terminado = 0;
 659 |     p->ticks_iniciales = TICK_MIN;
 660 |     p->ticks_restantes = TICK_MIN;
 661 |     p->activo = 1;
 662 |     s->num_procesos++;
 663 | 
 664 |     asignar_memoria(s);
 665 |     return 0;
 666 | }
 667 | 
 668 | static void liberar_slot(Sistema *s, int idx) {
 669 |     Proceso *p = &s->procesos[idx];
 670 | 
 671 |     if (!p->activo)
 672 |         return;
 673 | 
 674 |     liberar_tabla_paginas(s, idx);
 675 |     printf("\n[-] Proceso [%c] (PID %d - '%s') termino: %d marcos liberados.\n",
 676 |            p->etiqueta, p->pid, p->nombre, p->bloques_total);
 677 | 
 678 |     p->activo = 0;
 679 |     p->pid = -1;
 680 |     p->ruta[0] = '\0';
 681 |     p->tamano_bytes = 0;
 682 |     p->etiqueta = (char)('A' + idx);
 683 |     p->ticks_restantes = 0;
 684 |     p->terminado = 0;
 685 |     s->num_procesos--;
 686 | }
 687 | 
 688 | static int liberar_proceso(Sistema *s, int pid) {
 689 |     int idx = buscar_proceso(s, pid);
 690 |     int j;
 691 | 
 692 |     if (idx < 0)
 693 |         return -1;
 694 | 
 695 |     liberar_slot(s, idx);
 696 |     asignar_memoria(s);
 697 |     for (j = 0; j < MAX_PROCESOS; j++) {
 698 |         if (s->procesos[j].activo && s->procesos[j].ruta[0] != '\0')
 699 |             cargar_pendientes(s, j);
 700 |     }
 701 |     return 0;
 702 | }
 703 | 
 704 | void modo_crear(Sistema *s) {
 705 |     int pid, bloques;
 706 |     char nombre[MAX_NOMBRE];
 707 |     char linea[128];
 708 |     char respuesta;
 709 | 
 710 |     do {
 711 |         if (s->num_procesos >= MAX_PROCESOS) {
 712 |             printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 713 |             return;
 714 |         }
 715 | 
 716 |         printf("\n--- CREAR NUEVO PROCESO ---\n");
 717 | 
 718 |         printf("PID: ");
 719 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 720 |         pid = atoi(linea);
 721 |         if (pid <= 0) {
 722 |             printf("[!] PID invalido.\n");
 723 |             continue;
 724 |         }
 725 | 
 726 |         if (buscar_proceso(s, pid) != -1) {
 727 |             printf("[!] Ya existe un proceso con PID %d.\n", pid);
 728 |             continue;
 729 |         }
 730 | 
 731 |         printf("Nombre: ");
 732 |         if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
 733 |         nombre[strcspn(nombre, "\n")] = '\0';
 734 | 
 735 |         printf("Bloques (>=1): ");
 736 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 737 |         bloques = atoi(linea);
 738 | 
 739 |         switch (agregar_proceso(s, pid, nombre, bloques)) {
 740 |             case -1: printf("[!] Cola llena.\n"); break;
 741 |             case -2: printf("[!] PID duplicado.\n"); break;
 742 |             case -3: printf("[!] Bloques invalidos.\n"); break;
 743 |             default:
 744 |                 printf("[+] Proceso '%s' agregado como [%c].\n", nombre,
 745 |                        s->procesos[buscar_proceso(s, pid)].etiqueta);
 746 |                 mostrar_estado(s);
 747 |                 break;
 748 |         }
 749 | 
 750 |         if (s->num_procesos >= MAX_PROCESOS) {
 751 |             printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 752 |             return;
 753 |         }
 754 | 
 755 |         printf("\nAgregar otro proceso? (s/n): ");
 756 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 757 |         respuesta = linea[0];
 758 | 
 759 |     } while (respuesta == 's' || respuesta == 'S');
 760 | }
 761 | 
 762 | void modo_liberar(Sistema *s) {
 763 |     int pid;
 764 |     char linea[128];
 765 | 
 766 |     if (s->num_procesos == 0) {
 767 |         printf("\n[!] No hay procesos activos.\n");
 768 |         return;
 769 |     }
 770 | 
 771 |     printf("\n--- FINALIZAR PROCESO ---\n");
 772 |     printf("PID a finalizar: ");
 773 |     if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 774 |     pid = atoi(linea);
 775 | 
 776 |     if (liberar_proceso(s, pid) == -1)
 777 |         printf("[!] No se encontro proceso con PID %d.\n", pid);
 778 | }
 779 | 
 780 | static void menu_mostrar_opciones(void) {
 781 |     printf("\n1. Agregar proceso\n");
 782 |     printf("2. Liberar proceso\n");
 783 |     printf("3. Ver estado\n");
 784 |     printf("4. Salir\n");
 785 |     printf("Seleccione: ");
 786 | }
 787 | 
 788 | void modo_menu(Sistema *s) {
 789 |     int opcion;
 790 |     char linea[128];
 791 |     int pid, bloques;
 792 |     char nombre[MAX_NOMBRE];
 793 | 
 794 |     do {
 795 |         mostrar_estado(s);
 796 |         menu_mostrar_opciones();
 797 | 
 798 |         if (fgets(linea, sizeof(linea), stdin) == NULL) break;
 799 |         opcion = atoi(linea);
 800 | 
 801 |         switch (opcion) {
 802 |             case 1:
 803 |                 if (s->num_procesos >= MAX_PROCESOS) {
 804 |                     printf("[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 805 |                     break;
 806 |                 }
 807 |                 printf("PID: ");
 808 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 809 |                 pid = atoi(linea);
 810 |                 if (pid <= 0) { printf("[!] PID invalido.\n"); break; }
 811 |                 if (buscar_proceso(s, pid) != -1) {
 812 |                     printf("[!] Ya existe un proceso con PID %d.\n", pid);
 813 |                     break;
 814 |                 }
 815 |                 printf("Nombre: ");
 816 |                 if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
 817 |                 nombre[strcspn(nombre, "\n")] = '\0';
 818 |                 printf("Bloques (>=1): ");
 819 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 820 |                 bloques = atoi(linea);
 821 |                 switch (agregar_proceso(s, pid, nombre, bloques)) {
 822 |                     case -1: printf("[!] Cola llena.\n"); break;
 823 |                     case -2: printf("[!] PID duplicado.\n"); break;
 824 |                     case -3: printf("[!] Bloques invalidos.\n"); break;
 825 |                     default: printf("[+] Proceso '%s' agregado.\n", nombre); break;
 826 |                 }
 827 |                 break;
 828 | 
 829 |             case 2:
 830 |                 if (s->num_procesos == 0) {
 831 |                     printf("[!] No hay procesos activos.\n");
 832 |                     break;
 833 |                 }
 834 |                 printf("PID a finalizar: ");
 835 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 836 |                 pid = atoi(linea);
 837 |                 if (liberar_proceso(s, pid) == -1)
 838 |                     printf("[!] No se encontro proceso con PID %d.\n", pid);
 839 |                 break;
 840 | 
 841 |             case 3:
 842 |                 break;
 843 | 
 844 |             case 4:
 845 |                 printf("Saliendo del menu...\n");
 846 |                 break;
 847 | 
 848 |             default:
 849 |                 printf("[!] Opcion invalida.\n");
 850 |                 break;
 851 |         }
 852 |     } while (opcion != 4);
 853 | }
 854 | 
 855 | void modo_auto(Sistema *s) {
 856 |     printf("\n>>> MODO AUTOMATICO - Demostracion de paginacion <<<\n");
 857 |     usleep(800000);
 858 | 
 859 |     printf("\n[1] Creando procesos...\n");
 860 |     agregar_proceso(s, 100, "navegador", 5);
 861 |     mostrar_estado(s);
 862 |     usleep(1200000);
 863 |     agregar_proceso(s, 200, "editor", 3);
 864 |     mostrar_estado(s);
 865 |     usleep(1200000);
 866 |     agregar_proceso(s, 300, "terminal", 4);
 867 |     mostrar_estado(s);
 868 |     usleep(1200000);
 869 | 
 870 |     printf("\n[2] Agregando mas procesos...\n");
 871 |     agregar_proceso(s, 400, "servidor", 3);
 872 |     mostrar_estado(s);
 873 |     usleep(1200000);
 874 |     agregar_proceso(s, 500, "compilador", 2);
 875 |     mostrar_estado(s);
 876 |     usleep(1200000);
 877 | 
 878 |     printf("\n[3] Liberando proceso 'editor' (PID 200)...\n");
 879 |     liberar_proceso(s, 200);
 880 |     mostrar_estado(s);
 881 |     usleep(1200000);
 882 | 
 883 |     printf("\n[4] Liberando 'terminal' (PID 300) y creando 'juego' (PID 600)...\n");
 884 |     liberar_proceso(s, 300);
 885 |     agregar_proceso(s, 600, "juego", 6);
 886 |     mostrar_estado(s);
 887 |     usleep(1200000);
 888 | 
 889 |     printf("\n[5] Intentando crear proceso que excede la memoria disponible...\n");
 890 |     agregar_proceso(s, 700, "gigante", 15);
 891 |     mostrar_estado(s);
 892 |     usleep(1200000);
 893 | 
 894 |     printf("\n[6] Liberando todos los procesos...\n");
 895 |     liberar_proceso(s, 100);
 896 |     liberar_proceso(s, 400);
 897 |     liberar_proceso(s, 500);
 898 |     liberar_proceso(s, 600);
 899 |     liberar_proceso(s, 700);
 900 |     mostrar_estado(s);
 901 | 
 902 |     printf(">>> DEMO COMPLETADA <<<\n");
 903 | }
 904 | 
 905 | /* ----------------------------------------------------------------
 906 |  *  Carga real de binarios (modo 5)
 907 |  * ---------------------------------------------------------------- */
 908 | 
 909 | static double ahora_segundos(void) {
 910 |     struct timespec ts;
 911 | 
 912 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
 913 |         return 0.0;
 914 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
 915 | }
 916 | 
 917 | static unsigned int duracion_aleatoria(void) {
 918 |     return (unsigned int)(TICK_MIN + (rand() % (TICK_MAX - TICK_MIN + 1)));
 919 | }
 920 | 
 921 | static int es_ejecutable(const char *ruta) {
 922 |     struct stat st;
 923 | 
 924 |     if (stat(ruta, &st) != 0 || !S_ISREG(st.st_mode))
 925 |         return 0;
 926 |     if (access(ruta, X_OK) != 0)
 927 |         return 0;
 928 |     return 1;
 929 | }
 930 | 
 931 | /* Valida la cabecera ELF; devuelve el fd abierto o -1 */
 932 | static int validar_elf(const char *ruta, size_t *tamano) {
 933 |     unsigned char ident[EI_NIDENT];
 934 |     struct stat st;
 935 |     int fd;
 936 | 
 937 |     fd = open(ruta, O_RDONLY);
 938 |     if (fd < 0) {
 939 |         perror("open");
 940 |         return -1;
 941 |     }
 942 |     if (fstat(fd, &st) != 0) {
 943 |         perror("fstat");
 944 |         close(fd);
 945 |         return -1;
 946 |     }
 947 |     if (st.st_size < (off_t)sizeof(Elf64_Ehdr)) {
 948 |         printf("[!] '%s' es demasiado pequeno para ser un ELF.\n", ruta);
 949 |         close(fd);
 950 |         return -1;
 951 |     }
 952 |     if (read(fd, ident, EI_NIDENT) != EI_NIDENT) {
 953 |         perror("read");
 954 |         close(fd);
 955 |         return -1;
 956 |     }
 957 |     if (ident[EI_MAG0] != ELFMAG0 || ident[EI_MAG1] != ELFMAG1 ||
 958 |         ident[EI_MAG2] != ELFMAG2 || ident[EI_MAG3] != ELFMAG3) {
 959 |         printf("[!] '%s' no es un ejecutable ELF valido.\n", ruta);
 960 |         close(fd);
 961 |         return -1;
 962 |     }
 963 |     if (lseek(fd, 0, SEEK_SET) < 0) {
 964 |         perror("lseek");
 965 |         close(fd);
 966 |         return -1;
 967 |     }
 968 |     *tamano = (size_t)st.st_size;
 969 |     return fd;
 970 | }
 971 | 
 972 | /* Copia una pagina del ELF al marco y registra la entrada de pagina */
 973 | static int cargar_pagina(Sistema *s, int idx, int fd, int pagina, int marco) {
 974 |     unsigned char *destino = s->memoria + (size_t)marco * PAGINA_BYTES;
 975 |     ssize_t leidos = pread(fd, destino, PAGINA_BYTES, (off_t)pagina * PAGINA_BYTES);
 976 | 
 977 |     if (leidos < 0) {
 978 |         perror("pread");
 979 |         return -1;
 980 |     }
 981 |     memset(destino + leidos, 0, (size_t)(PAGINA_BYTES - leidos));
 982 |     s->offset[marco] = (size_t)pagina * PAGINA_BYTES;
 983 |     s->bytes[marco] = (size_t)leidos;
 984 |     if (insertar_entrada_pagina(s, idx, pagina, marco) != 0)
 985 |         return -1;
 986 | 
 987 |     printf("  [+] marco %3d  <- %s  pagina %d  offset %8zu  %zu bytes\n",
 988 |            marco, s->procesos[idx].nombre, pagina, s->offset[marco], s->bytes[marco]);
 989 |     return 0;
 990 | }
 991 | 
 992 | /* Copia las paginas pendientes de un proceso real (carga atomica: todas) */
 993 | static int cargar_pendientes(Sistema *s, int idx) {
 994 |     Proceso *p = &s->procesos[idx];
 995 |     int fd;
 996 | 
 997 |     if (p->ruta[0] == '\0')
 998 |         return 0;
 999 |     fd = open(p->ruta, O_RDONLY);
1000 |     if (fd < 0)
1001 |         return -1;
1002 | 
1003 |     while (p->bloques_cargados < p->bloques_total) {
1004 |         int libre = buscar_marco_libre(s);
1005 |         if (libre < 0)
1006 |             break;
1007 |         if (cargar_pagina(s, idx, fd, p->bloques_cargados, libre) != 0)
1008 |             break;
1009 |     }
1010 |     close(fd);
1011 |     return p->bloques_cargados;
1012 | }
1013 | 
1014 | /* Registra el proceso real y copia todas sus paginas desde el fd */
1015 | static int agregar_proceso_real(Sistema *s, const char *ruta, int pid,
1016 |                                 int paginas, size_t tamano, int fd, int ticks) {
1017 |     int idx = buscar_slot_libre(s);
1018 |     Proceso *p;
1019 |     const char *nombre;
1020 |     int i;
1021 | 
1022 |     if (idx < 0)
1023 |         return -1;
1024 | 
1025 |     nombre = strrchr(ruta, '/');
1026 |     nombre = (nombre != NULL) ? nombre + 1 : ruta;
1027 | 
1028 |     p = &s->procesos[idx];
1029 |     p->pid = pid;
1030 |     strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
1031 |     p->nombre[MAX_NOMBRE - 1] = '\0';
1032 |     p->bloques_total = paginas;
1033 |     p->bloques_cargados = 0;
1034 |     strncpy(p->ruta, ruta, MAX_RUTA - 1);
1035 |     p->ruta[MAX_RUTA - 1] = '\0';
1036 |     p->tamano_bytes = tamano;
1037 |     p->tabla_paginas = NULL;
1038 |     p->inicio_seg = ahora_segundos();
1039 |     p->tiempo_real = 0.0;
1040 |     p->terminado = 0;
1041 |     p->ticks_iniciales = ticks;
1042 |     p->ticks_restantes = ticks;
1043 |     p->activo = 1;
1044 |     s->num_procesos++;
1045 | 
1046 |     for (i = 0; i < paginas; i++) {
1047 |         int marco = buscar_marco_libre(s);
1048 |         if (marco < 0 || cargar_pagina(s, idx, fd, i, marco) != 0)
1049 |             break;
1050 |     }
1051 |     return 0;
1052 | }
1053 | 
1054 | /* Divide una linea en tokens */
1055 | static int dividir_comandos(char *linea, char **argv, int max) {
1056 |     int n = 0;
1057 |     char *p = linea;
1058 | 
1059 |     while (*p != '\0' && n < max - 1) {
1060 |         while (*p == ' ' || *p == '\t')
1061 |             p++;
1062 |         if (*p == '\0')
1063 |             break;
1064 |         argv[n++] = p;
1065 |         while (*p != '\0' && *p != ' ' && *p != '\t')
1066 |             p++;
1067 |         if (*p != '\0')
1068 |             *p++ = '\0';
1069 |     }
1070 |     argv[n] = NULL;
1071 |     return n;
1072 | }
1073 | 
1074 | /* Lanza un ELF real con execv y carga sus paginas en marcos fisicos */
1075 | static int ejecutar_binario(Sistema *s, int argc, char **argv, int start) {
1076 |     char *args[MAX_ARGS];
1077 |     char *ruta;
1078 |     size_t tamano = 0;
1079 |     int paginas, fd, nargs = 0;
1080 |     int ticks;
1081 |     pid_t hijo;
1082 | 
1083 |     if (start >= argc) {
1084 |         printf("[!] Uso: e <ruta> [argumentos...]\n");
1085 |         return -1;
1086 |     }
1087 |     ruta = argv[start];
1088 |     if (!es_ejecutable(ruta)) {
1089 |         printf("[!] '%s' no es un archivo ejecutable valido.\n", ruta);
1090 |         return -1;
1091 |     }
1092 | 
1093 |     fd = validar_elf(ruta, &tamano);
1094 |     if (fd < 0)
1095 |         return -1;
1096 | 
1097 |     paginas = (int)((tamano + PAGINA_BYTES - 1) / PAGINA_BYTES);
1098 |     if (paginas < 1)
1099 |         paginas = 1;
1100 | 
1101 |     if (paginas > contar_marcos_libres(s)) {
1102 |         printf("[!] Memoria insuficiente para '%s': necesita %d paginas, hay %d marcos libres.\n",
1103 |                ruta, paginas, contar_marcos_libres(s));
1104 |         close(fd);
1105 |         return -1;
1106 |     }
1107 |     if (buscar_slot_libre(s) < 0) {
1108 |         printf("[!] Limite de procesos simultaneos alcanzado (%d).\n", MAX_PROCESOS);
1109 |         close(fd);
1110 |         return -1;
1111 |     }
1112 | 
1113 |     while (start + nargs < argc && nargs < MAX_ARGS - 1) {
1114 |         args[nargs] = argv[start + nargs];
1115 |         nargs++;
1116 |     }
1117 |     args[nargs] = NULL;
1118 |     ticks = (int)duracion_aleatoria();
1119 | 
1120 |     hijo = fork();
1121 |     if (hijo < 0) {
1122 |         perror("fork");
1123 |         close(fd);
1124 |         return -1;
1125 |     }
1126 |     if (hijo == 0) {
1127 |         int devnull;
1128 | 
1129 |         close(fd);
1130 |         /* El binario no debe robar las teclas del simulador ni ensuciar
1131 |          * el mapa con su propia salida: se aísla su E/S antes de execv. */
1132 |         devnull = open("/dev/null", O_RDWR);
1133 |         if (devnull >= 0) {
1134 |             dup2(devnull, STDIN_FILENO);
1135 |             dup2(devnull, STDOUT_FILENO);
1136 |             dup2(devnull, STDERR_FILENO);
1137 |             if (devnull > STDERR_FILENO)
1138 |                 close(devnull);
1139 |         }
1140 |         execv(ruta, args);
1141 |         perror("execv");
1142 |         _exit(127);
1143 |     }
1144 | 
1145 |     if (agregar_proceso_real(s, ruta, (int)hijo, paginas, tamano, fd, ticks) != 0) {
1146 |         close(fd);
1147 |         kill(hijo, SIGTERM);
1148 |         waitpid(hijo, NULL, 0);
1149 |         printf("[!] No se pudo registrar '%s'.\n", ruta);
1150 |         return -1;
1151 |     }
1152 |     close(fd);
1153 | 
1154 |     printf("[+] Proceso [%c] (PID %d) cargado: '%s' (%zu bytes -> %d paginas, vida %d ticks)\n",
1155 |            s->procesos[buscar_proceso(s, (int)hijo)].etiqueta, (int)hijo,
1156 |            ruta, tamano, paginas, ticks);
1157 |     return 0;
1158 | }
1159 | 
1160 | /* Recolecta hijos reales y anota su tiempo real */
1161 | static int reapear_hijos(Sistema *s) {
1162 |     int estado, idx, cambios = 0;
1163 |     pid_t pid;
1164 | 
1165 |     while ((pid = waitpid(-1, &estado, WNOHANG)) > 0) {
1166 |         idx = buscar_proceso(s, (int)pid);
1167 |         if (idx >= 0) {
1168 |             s->procesos[idx].terminado = 1;
1169 |             s->procesos[idx].tiempo_real = ahora_segundos() - s->procesos[idx].inicio_seg;
1170 |             cambios = 1;
1171 |         }
1172 |     }
1173 |     return cambios;
1174 | }
1175 | 
1176 | /* Descuenta un tick a todos los procesos; libera los que llegan a cero */
1177 | static void procesar_tick(Sistema *s) {
1178 |     int i;
1179 | 
1180 |     tick_global++;
1181 |     printf("\n[RELOJ] Tick #%d completado (%d segundos transcurridos)...\n",
1182 |            tick_global, DURACION_TICK);
1183 | 
1184 |     for (i = 0; i < MAX_PROCESOS; i++) {
1185 |         Proceso *p = &s->procesos[i];
1186 |         if (!p->activo)
1187 |             continue;
1188 |         p->ticks_restantes--;
1189 |         if (p->ticks_restantes <= 0) {
1190 |             if (!p->terminado && p->pid > 0) {
1191 |                 kill((pid_t)p->pid, SIGTERM);
1192 |                 waitpid((pid_t)p->pid, NULL, 0);
1193 |             }
1194 |             liberar_slot(s, i);
1195 |         }
1196 |     }
1197 | }
1198 | 
1199 | /* Termina hijos reales y limpia todos los marcos */
1200 | static void terminar_todos(Sistema *s) {
1201 |     int i;
1202 | 
1203 |     for (i = 0; i < MAX_PROCESOS; i++) {
1204 |         if (s->procesos[i].activo && s->procesos[i].pid > 0) {
1205 |             kill((pid_t)s->procesos[i].pid, SIGTERM);
1206 |             waitpid((pid_t)s->procesos[i].pid, NULL, 0);
1207 |         }
1208 |     }
1209 |     sistema_limpiar(s);
1210 |     printf("[OK] Procesos terminados, tablas de paginas y marcos liberados.\n");
1211 | }
1212 | 
1213 | /* Resuelve un nombre desde $PATH (o usa la ruta tal cual) y lo lanza */
1214 | static void lanzar_token(Sistema *s, const char *token) {
1215 |     const char *ruta = token;
1216 |     char *args[2];
1217 | 
1218 |     if (strchr(token, '/') == NULL) {
1219 |         if (es_builtin(token)) {
1220 |             printf("[!] '%s' es un comando interno del shell, no tiene ejecutable en disco.\n",
1221 |                    token);
1222 |             return;
1223 |         }
1224 |         ruta = resolver_comando(&catalogo, token);
1225 |         if (ruta == NULL) {
1226 |             printf("[!] No encontrado en $PATH: %s\n", token);
1227 |             return;
1228 |         }
1229 |     }
1230 |     args[0] = (char *)ruta;
1231 |     args[1] = NULL;
1232 |     ejecutar_binario(s, 1, args, 0);
1233 | }
1234 | 
1235 | void modo_fork(Sistema *s, int argc, char **argv) {
1236 |     char linea[512];
1237 |     char *args[MAX_ARGS];
1238 |     fd_set rfds;
1239 |     struct timeval tv;
1240 |     int listo, i;
1241 | 
1242 |     configurar_senales();
1243 |     inicializar_catalogo(&catalogo);
1244 |     srand((unsigned int)time(NULL) ^ (unsigned int)getpid());
1245 | 
1246 |     for (i = 2; i < argc && !terminar_simulacion; i++)
1247 |         ejecutar_binario(s, argc, argv, i);
1248 | 
1249 |     printf("\n=== MODO 5: CARGA REAL DE BINARIOS (tick cada %d s) ===\n", DURACION_TICK);
1250 |     printf("Comandos:\n");
1251 |     printf("  ls, cat, ...     cargar por nombre (se resuelve en $PATH)\n");
1252 |     printf("  e <ruta|nombre>  cargar y ejecutar un ELF\n");
1253 |     printf("  bin <nombre>     mostrar todas las rutas del catalogo\n");
1254 |     printf("  v <marco>        volcar 64 bytes de un marco\n");
1255 |     printf("  l / mapa         mostrar el estado\n");
1256 |     printf("  t               terminar todos los procesos\n");
1257 |     printf("  q / salir       salir\n\n");
1258 | 
1259 |     imprimir_mapa_memoria(s);
1260 |     printf("Carga en caliente activa > ");
1261 |     fflush(stdout);
1262 | 
1263 |     while (!terminar_simulacion) {
1264 |         FD_ZERO(&rfds);
1265 |         FD_SET(STDIN_FILENO, &rfds);
1266 |         tv.tv_sec = DURACION_TICK;
1267 |         tv.tv_usec = 0;
1268 | 
1269 |         listo = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
1270 |         if (listo < 0) {
1271 |             if (errno == EINTR)
1272 |                 break;
1273 |             perror("select");
1274 |             break;
1275 |         }
1276 |         if (listo == 0) {
1277 |             procesar_tick(s);
1278 |             imprimir_mapa_memoria(s);
1279 |             if (!terminar_simulacion) {
1280 |                 printf("Carga en caliente activa > ");
1281 |                 fflush(stdout);
1282 |             }
1283 |             continue;
1284 |         }
1285 | 
1286 |         if (fgets(linea, sizeof(linea), stdin) == NULL) {
1287 |             terminar_simulacion = 1;
1288 |             break;
1289 |         }
1290 |         linea[strcspn(linea, "\r\n")] = '\0';
1291 | 
1292 |         if (strcmp(linea, "q") == 0 || strcmp(linea, "salir") == 0 ||
1293 |             strcmp(linea, "exit") == 0) {
1294 |             terminar_simulacion = 1;
1295 |         } else if (strcmp(linea, "t") == 0) {
1296 |             terminar_todos(s);
1297 |             imprimir_mapa_memoria(s);
1298 |         } else if (strcmp(linea, "l") == 0 || strcmp(linea, "mapa") == 0 || linea[0] == '\0') {
1299 |             imprimir_mapa_memoria(s);
1300 |         } else if (linea[0] == 'v' || linea[0] == 'V') {
1301 |             mostrar_marco(s, atoi(linea + 1));
1302 |         } else if (linea[0] == 'e' || linea[0] == 'E') {
1303 |             int n = dividir_comandos(linea + 1, args, MAX_ARGS);
1304 |             if (n < 1)
1305 |                 printf("[!] Uso: e <ruta_o_nombre> [argumentos...]\n");
1306 |             else {
1307 |                 for (i = 0; i < n && !terminar_simulacion; i++)
1308 |                     lanzar_token(s, args[i]);
1309 |             }
1310 |             imprimir_mapa_memoria(s);
1311 |         } else if (strncmp(linea, "bin", 3) == 0 &&
1312 |                    (linea[3] == ' ' || linea[3] == '\0')) {
1313 |             int n = dividir_comandos(linea + 3, args, MAX_ARGS);
1314 |             if (n < 1)
1315 |                 printf("[!] Uso: bin <nombre>\n");
1316 |             else {
1317 |                 for (i = 0; i < n; i++)
1318 |                     listar_coincidencias(&catalogo, args[i]);
1319 |             }
1320 |         } else {
1321 |             /* Nombres de comando o rutas, varios por linea */
1322 |             int n = dividir_comandos(linea, args, MAX_ARGS);
1323 |             for (i = 0; i < n && !terminar_simulacion; i++)
1324 |                 lanzar_token(s, args[i]);
1325 |             imprimir_mapa_memoria(s);
1326 |         }
1327 | 
1328 |         reapear_hijos(s);
1329 |         if (!terminar_simulacion) {
1330 |             printf("Carga en caliente activa > ");
1331 |             fflush(stdout);
1332 |         }
1333 |     }
1334 | 
1335 |     terminar_todos(s);
1336 |     printf("Saliendo del modo fork. Simulacion finalizada sin fugas de memoria.\n");
1337 | }
1338 | 
1339 | void uso(const char *prog) {
1340 |     fprintf(stderr,
1341 |         "Uso: %s <opcion> [rutas...]\n\n"
1342 |         "Opciones:\n"
1343 |         "  1   Crear nuevo proceso (PID, nombre, bloques)\n"
1344 |         "  2   Finalizar proceso (PID)\n"
1345 |         "  3   Demostracion automatica\n"
1346 |         "  4   Menu interactivo\n"
1347 |         "  5   Cargar y ejecutar ELF reales (tick cada %d s)\n"
1348 |         "\n"
1349 |         "Ejemplo: %s 5 /bin/ls /bin/true\n"
1350 |         "Dentro del modo 5: ls, cd, bin ls, e /bin/sleep 5, mapa, v 0, t, q\n",
1351 |         prog, DURACION_TICK, prog);
1352 | }
1353 | 
1354 | int main(int argc, char **argv) {
1355 |     Sistema s;
1356 | 
1357 |     if (argc < 2) {
1358 |         uso(argv[0]);
1359 |         return 1;
1360 |     }
1361 | 
1362 |     sistema_init(&s);
1363 | 
1364 |     switch (atoi(argv[1])) {
1365 |         case 1:
1366 |             mostrar_estado(&s);
1367 |             modo_crear(&s);
1368 |             mostrar_estado(&s);
1369 |             break;
1370 |         case 2:
1371 |             mostrar_estado(&s);
1372 |             modo_liberar(&s);
1373 |             mostrar_estado(&s);
1374 |             break;
1375 |         case 3:
1376 |             modo_auto(&s);
1377 |             break;
1378 |         case 4:
1379 |             modo_menu(&s);
1380 |             break;
1381 |         case 5:
1382 |             modo_fork(&s, argc, argv);
1383 |             break;
1384 |         default:
1385 |             uso(argv[0]);
1386 |             sistema_destruir(&s);
1387 |             return 1;
1388 |     }
1389 | 
1390 |     sistema_destruir(&s);
1391 |     return 0;
1392 | }
```

## 2. Funciones propias

Las 50 funciones definidas en el archivo, en orden de aparicion. El numero entre parentesis es la linea de inicio en el bloque anterior.

### `static void manejador_sigint(int sig)` (linea 108)


- Proposito: Manejador de la señal SIGINT: marca la bandera global de terminación sin llamar a funciones inseguras desde el contexto de señal.
- Parametros: `sig`: número de señal recibido; se descarta con `(void)sig`.
- Retorno: `void`.
- Papel concreto: Asigna `terminar_simulacion = 1` (tipo `volatile sig_atomic_t`); el bucle de `select` de `modo_fork` observa la bandera y sale con limpieza.

### `static void configurar_senales(void)` (linea 113)


- Proposito: Instala el manejador de SIGINT con `sigaction`.
- Parametros: Sin parámetros.
- Retorno: `void`; termina con `exit(1)` si `sigaction` falla.
- Papel concreto: Rellena `struct sigaction` con `memset`, asigna `sa_handler = manejador_sigint`, vacía la máscara con `sigemptyset` y deja `sa_flags = 0` (sin `SA_RESTART`) para que `select` se interrumpa de inmediato.

### `static int catalogo_tiene(const Catalogo *cat, const char *nombre)` (linea 128)

- Proposito: Comprobar si un nombre ya fue indexado en el catalogo, conservando el primer `match` en orden de `$PATH` (la ruta que `execv` elegiria).
- Parametros: `cat`: puntero constante al catalogo; `nombre`: nombre del ejecutable buscado.
- Retorno: `int`: `1` si el nombre ya existe en el catalogo, `0` si no.
- Papel concreto: recorre `cat->entradas[0..total)` con `strcmp` y lo invoca `inicializar_catalogo` antes de aceptar cada entrada de `readdir`; por eso gana la primera aparicion del nombre en `$PATH`.


### `static int archivo_es_elf(const char *ruta)` (linea 139)

- Proposito: Leer los 4 bytes magicos de un archivo para evitar indexar scripts u otros ejecutables no ELF.
- Parametros: `ruta`: cadena con la ruta completa al archivo candidato.
- Retorno: `int`: `1` si los cuatro bytes son `ELFMAG0..ELFMAG3`, `0` si no se puede abrir, leer o no coincide.
- Papel concreto: abre con `open(O_RDONLY)`, lee 4 bytes con `read`, cierra con `close` y compara la magia; `inicializar_catalogo` lo usa junto a `S_ISREG` y `access(X_OK)` como filtro de entrada al catalogo.


### `static void inicializar_catalogo(Catalogo *cat)` (linea 155)

- Proposito: Construir el catalogo automatico de ejecutables ELF de los directorios de `$PATH`.
- Parametros: `cat`: puntero al catalogo global que se rellena (se ponen a cero `total` y `directorios`).
- Retorno: `void`; al terminar imprime `[+] Catalogo: N ejecutables ELF en M directorios de $PATH`.
- Papel concreto: lee `getenv("PATH")` (con respaldo `/bin:/usr/bin`), copia la cadena en `copia_path[4096]` y la recorre con `strtok_r(..., ":", &saveptr)`; por cada directorio usa `opendir`/`readdir`, omite `.` y `..`, descarta duplicados con `catalogo_tiene`, exige `S_ISREG`, `access(X_OK)` y magia ELF, y guarda `nombre -> ruta` con `snprintf` hasta `MAX_CATALOGO` entradas. Cierra cada directorio con `closedir`.


### `static const char *resolver_comando(const Catalogo *cat, const char *nombre)` (linea 210)

- Proposito: Resolver un nombre suelto a la primera ruta completa del catalogo.
- Parametros: `cat`: puntero constante al catalogo; `nombre`: nombre del comando tecleado.
- Retorno: `const char *`: puntero a la ruta del catalogo, o `NULL` si el nombre no esta indexado.
- Papel concreto: recorre el catalogo en orden y devuelve `cat->entradas[i].ruta` del primer `strcmp` igual; `lanzar_token` lo usa para convertir `ls` en `/usr/bin/ls` antes de llamar a `ejecutar_binario`.


### `static void listar_coincidencias(const Catalogo *cat, const char *nombre)` (linea 221)

- Proposito: Mostrar todas las rutas del catalogo asociadas a un nombre y su conteo.
- Parametros: `cat`: puntero constante al catalogo; `nombre`: nombre consultado por el comando `bin`.
- Retorno: `void`; imprime `[!] No encontrado en $PATH: ...` si no hay coincidencias o `  N ruta(s) encontrada(s).` si las hay.
- Papel concreto: implementa `bin <nombre>` en `modo_fork`; como el catalogo conserva solo el primer `match`, la corrida documentada muestra una sola ruta para `bin ls`.


### `static int es_builtin(const char *nombre)` (linea 237)

- Proposito: Reconocer comandos internos del shell que no tienen ejecutable en disco.
- Parametros: `nombre`: token tecleado por el usuario.
- Retorno: `int`: `1` si pertenece a la lista, `0` en caso contrario.
- Papel concreto: compara contra la tabla estatica `cd`, `alias`, `export`, `source`, `history`, `jobs`, `fg`, `bg`, `wait`, `read`, `set`, `shift`, `trap`, `umask`, `unset`, `times`, `exit`, `salir`; `lanzar_token` avisa `[!] 'cd' es un comando interno del shell, no tiene ejecutable en disco.` en vez de buscarlo en el catalogo.


### `static size_t physical_ram(void)` (linea 253)

- Proposito: Consultar la RAM fisica del equipo para fijar el tope de la busqueda del buffer maximo.
- Parametros: Sin parametros.
- Retorno: `size_t`: bytes de RAM fisica (`paginas * tam_pagina`), o `0` si `sysconf` falla.
- Papel concreto: llama a `sysconf(_SC_PHYS_PAGES)` y `sysconf(_SC_PAGE_SIZE)`; si alguno devuelve menos de 1 retorna `0` y `sistema_init` usa un respaldo de 64 MiB.

### `static int se_puede(size_t tamano)` (linea 263)

- Proposito: Probar experimentalmente si `malloc` otorga un bloque de un tamano dado.
- Parametros: `tamano`: numero de bytes que se intenta reservar.
- Retorno: `int`: `1` si `malloc` devuelve un puntero no nulo, `0` si es `NULL` o el tamano es cero.
- Papel concreto: reserva con `malloc(tamano)` y libera de inmediato con `free(p)`; `buscar_maximo` la usa como predicado de su busqueda binaria sin retener memoria.

### `static void buscar_maximo(size_t tope)` (linea 276)

- Proposito: Encontrar por busqueda binaria el mayor bloque que `malloc` acepta dentro de un tope.
- Parametros: `tope`: cota superior de bytes, normalmente `physical_ram()`.
- Retorno: `size_t`: el mayor tamano aceptado (`lo` al terminar el bucle).
- Papel concreto: mantiene `lo`/`hi` y prueba `mid = lo + (hi - lo + 1) / 2` con `se_puede`; si funciona sube `lo`, si no baja `hi = mid - 1`. `sistema_init` usa el resultado para `calloc`.

### `static void sistema_init(Sistema *s)` (linea 289)


- Proposito: Inicializa el simulador calculando el mayor bloque que `malloc` acepta y reservando dinámicamente el buffer y los metadatos de marcos.
- Parametros: `s`: puntero al `Sistema` que se inicializa.
- Retorno: `void`; termina con `exit(1)` si falla alguna `calloc` (buffer o metadatos).
- Papel concreto: obtiene `max = buscar_maximo(physical_ram())`, reserva `calloc(max, 1)` (reduciendo a la mitad mientras falle), calcula `total_frames = max / PAGINA_BYTES` limitado a `INT_MAX`, reserva con `calloc` los arreglos `marcos`, `offset`, `bytes`, `pagina_virtual` y `etiqueta`, imprime `[+] Buffer maximo reservado: ... bytes (... GiB)` y `[+] Marcos fisicos disponibles: ... de 4096 bytes`, marca todos los marcos como libres (`-1`, `0`, `-1`, `'.'`), prepara las 26 ranuras con `tabla_paginas = NULL`, fija `num_procesos = 0` y reinicia `tick_global` y `terminar_simulacion`.

### `static void sistema_limpiar(Sistema *s)` (linea 353)


- Proposito: Reinicia marcos y procesos conservando el buffer físico ya reservado.
- Parametros: `s`: puntero al `Sistema` que se limpia.
- Retorno: `void`.
- Papel concreto: llama a `liberar_slot` para las 26 ranuras; `liberar_tabla_paginas` ya pone a cero **solo los marcos ocupados**, uno por uno, y libera los nodos. Después restaura los `total_frames` metadatos a `-1`/`0`/`-1`/`'.'`; **no** hace `memset` de todo el buffer para no tocar gigabytes.

### `static void sistema_destruir(Sistema *s)` (linea 369)


- Proposito: Libera el buffer físico y todos los arreglos de metadatos al finalizar el programa.
- Parametros: `s`: puntero al `Sistema` cuyo buffer se libera.
- Retorno: `void`.
- Papel concreto: ejecuta `free` sobre `marcos`, `offset`, `bytes`, `pagina_virtual`, `etiqueta` y `memoria`, y deja los seis punteros en `NULL`; lo invoca `main` tanto en la salida normal como en la opción inválida.

### `static int contar_marcos_libres(const Sistema *s)` (linea 385)


- Proposito: Cuenta los marcos disponibles antes de aceptar un binario.
- Parametros: `s`: puntero constante al `Sistema`.
- Retorno: `int`: cantidad de marcos con `marcos[i] == -1`.
- Papel concreto: Es la base de la carga atómica: `ejecutar_binario` compara este valor con las páginas requeridas y rechaza el proceso antes de hacer `fork` si no alcanzan.

### `static int buscar_marco_libre(const Sistema *s)` (linea 400)


- Proposito: Localiza el primer marco libre (política first-fit).
- Parametros: `s`: puntero constante al `Sistema`.
- Retorno: `int`: índice del primer marco libre, o `-1` si no hay ninguno.
- Papel concreto: Lo usan `asignar_marco_simulado`, `cargar_pendientes` y `agregar_proceso_real` para asignar páginas sucesivas.

### `static int insertar_entrada_pagina(Sistema *s, int idx, int pagina, int marco)` (linea 409)


- Proposito: Agrega una entrada página virtual → marco físico a la tabla de páginas del proceso.
- Parametros: `s`: sistema con los marcos; `idx`: ranura del proceso; `pagina`: número de página virtual; `marco`: marco físico asignado.
- Retorno: `int`: `0` al insertar, `-1` si falla `malloc`.
- Papel concreto: Recorre la lista enlazada hasta el final, reserva un `EntradaPagina` con `malloc`, registra `marcos[marco] = pid`, `pagina_virtual`, `etiqueta` del dueño e incrementa `bloques_cargados`.

### `static void liberar_tabla_paginas(Sistema *s, int idx)` (linea 433)


- Proposito: Destruye la tabla de páginas de un proceso y devuelve todos sus marcos.
- Parametros: `s`: sistema; `idx`: ranura cuyo mapa se libera.
- Retorno: `void`.
- Papel concreto: Para cada entrada, hace `memset` de los 4096 bytes del marco, restaura `-1`/`0`/`'.'` en los metadatos, libera el nodo con `free` y al final deja `tabla_paginas = NULL` y `bloques_cargados = 0`.

### `static int asignar_marco_simulado(Sistema *s, int idx)` (linea 457)


- Proposito: Asigna un marco a un proceso simulado sin archivo que copiar.
- Parametros: `s`: sistema; `idx`: ranura del proceso simulado.
- Retorno: `int`: `0` si se asignó, `-1` si no hay marcos libres o falla la inserción.
- Papel concreto: Toma el primer marco libre, lo pone a cero e inserta la entrada de página con número `bloques_cargados`.

### `static void asignar_memoria(Sistema *s)` (linea 468)


- Proposito: Aplica first-fit a los procesos simulados de los modos 1–4.
- Parametros: `s`: sistema con la cola de procesos.
- Retorno: `void`; modifica `marcos` y `bloques_cargados`.
- Papel concreto: Recorre las 26 ranuras, omite las que tienen `ruta[0] != '\0'` (procesos reales) y completa sus bloques llamando a `asignar_marco_simulado` hasta agotar los marcos.

### `static int buscar_proceso(const Sistema *s, int pid)` (linea 483)


- Proposito: Busca la ranura de un PID activo.
- Parametros: `s`: puntero constante al sistema; `pid`: identificador buscado.
- Retorno: `int`: índice de la ranura, o `-1` si no existe.
- Papel concreto: Se usa para detectar PID duplicados, localizar el proceso al liberarlo, registrar el hijo real y anotar su tiempo al reapearlo.

### `static int buscar_slot_libre(const Sistema *s)` (linea 493)


- Proposito: Busca una ranura libre entre las 26 disponibles.
- Parametros: `s`: puntero constante al sistema.
- Retorno: `int`: índice de la primera ranura inactiva, o `-1` si las 26 están ocupadas.
- Papel concreto: Predetermina el rechazo por límite de procesos tanto en `agregar_proceso` como en `ejecutar_binario`.

### `static void barra_progreso(int restantes, int iniciales, char *buf, size_t tam)` (linea 506)


- Proposito: Construye la barra visual de ticks restantes para el mapa.
- Parametros: `restantes`: ticks que quedan; `iniciales`: vida asignada; `buf`: destino; `tam`: tamaño del destino.
- Retorno: `void`; escribe una cadena terminada en NUL.
- Papel concreto: Genera 20 caracteres: `'#'` en proporción a `restantes / iniciales` y `'-'` para el resto; se muestra como `[##################--]`.

### `static void imprimir_mapa_memoria(const Sistema *s)` (linea 519)


- Proposito: Dibuja el mapa en cuadrícula de 16 columnas (como máximo 16 filas / 256 marcos) y el estado de vida de los procesos.
- Parametros: `s`: puntero constante al sistema.
- Retorno: `void`.
- Papel concreto: imprime `TICK #`, marcos ocupados sobre `total_frames` y porcentaje; muestra como máximo 256 marcos con `... (N marcos mas; M en total)` cuando hay más, y para cada proceso activo muestra PID, páginas, barra de ticks, tiempo real, nombre y ruta (`ls -> /usr/bin/ls`).

### `static void mostrar_estado(const Sistema *s)` (linea 565)


- Proposito: Muestra la vista clásica de los modos 1–4.
- Parametros: `s`: puntero constante al sistema.
- Retorno: `void`.
- Papel concreto: lista como máximo 256 marcos (de `total_frames`) en una línea con colores ANSI y una tabla `Slot | Etq | Nombre | Bloques | Cargados | Estado` con los estados EN MEMORIA, PARCIALMENTE CARGADO o EN ESPERA.

### `static void mostrar_marco(const Sistema *s, int marco)` (linea 605)


- Proposito: Vuelca por hexadecimal los primeros 64 bytes de un marco ocupado.
- Parametros: `s`: puntero constante al sistema; `marco`: índice del marco.
- Retorno: `void`.
- Papel concreto: valida `0 <= marco < total_frames` y que esté ocupado; muestra PID, etiqueta, página virtual, offset y bytes, y cuatro filas de 16 bytes con su representación ASCII mediante `putchar`.

### `static int agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques)` (linea 636)


- Proposito: Registra un proceso simulado en una ranura libre.
- Parametros: `s`: sistema; `pid`: identificador; `nombre`: etiqueta textual; `bloques`: páginas solicitadas.
- Retorno: `int`: `0` correcto, `-1` cola llena, `-2` PID duplicado, `-3` bloques inválidos.
- Papel concreto: Inicializa todos los campos, fija la vida en `TICK_MIN` ticks, incrementa `num_procesos` y llama a `asignar_memoria`.

### `static void liberar_slot(Sistema *s, int idx)` (linea 668)


- Proposito: Libera una ranura, sus páginas y sus marcos.
- Parametros: `s`: sistema; `idx`: ranura a liberar.
- Retorno: `void`.
- Papel concreto: Llama a `liberar_tabla_paginas`, imprime el mensaje `termino: N marcos liberados`, restaura la etiqueta `'A' + idx`, pone `pid = -1`, `ticks_restantes = 0` y decrementa `num_procesos`.

### `static int liberar_proceso(Sistema *s, int pid)` (linea 688)


- Proposito: Finaliza un proceso por PID y reasigna la memoria liberada.
- Parametros: `s`: sistema; `pid`: proceso a finalizar.
- Retorno: `int`: `0` si se liberó, `-1` si el PID no existe.
- Papel concreto: Llama a `liberar_slot`, vuelve a ejecutar `asignar_memoria` y recarga con `cargar_pendientes` las páginas pendientes de los procesos reales que siguen activos.

### `void modo_crear(Sistema *s)` (linea 704)


- Proposito: Modo 1: creación interactiva de procesos simulados.
- Parametros: `s`: sistema donde se crean los procesos.
- Retorno: `void`.
- Papel concreto: Pide PID, nombre y bloques con `fgets`/`atoi`, valida duplicados y límites, llama a `agregar_proceso`, muestra el estado y repite mientras la respuesta sea `s`/`S`.

### `void modo_liberar(Sistema *s)` (linea 762)


- Proposito: Modo 2: finalización interactiva de un proceso simulado.
- Parametros: `s`: sistema del que se retira el proceso.
- Retorno: `void`.
- Papel concreto: Verifica que haya procesos activos, pide el PID por teclado y delega en `liberar_proceso`, informando si no existe.

### `static void menu_mostrar_opciones(void)` (linea 780)


- Proposito: Imprime las cuatro opciones del menú interactivo.
- Parametros: Sin parámetros.
- Retorno: `void`.
- Papel concreto: Escribe en `stdout` las opciones 1 a 4 y el prompt `Seleccione: `; lo invoca `modo_menu` en cada iteración.

### `void modo_menu(Sistema *s)` (linea 788)


- Proposito: Modo 4: menú interactivo con las operaciones clásicas.
- Parametros: `s`: sistema sobre el que opera el menú.
- Retorno: `void`.
- Papel concreto: Bucle con `mostrar_estado` y `menu_mostrar_opciones`; la opción 1 crea, la 2 libera, la 3 solo vuelve a mostrar y la 4 termina; todas las lecturas usan `fgets` + `atoi`.

### `void modo_auto(Sistema *s)` (linea 855)


- Proposito: Modo 3: demostración automática del ciclo de vida de la paginación.
- Parametros: `s`: sistema donde se ejecuta la demo.
- Retorno: `void`.
- Papel concreto: Crea seis procesos, libera `editor` y `terminal`, intenta un proceso `gigante` de 15 bloques, muestra el estado tras cada paso con pausas de `usleep` y libera todos al final.

### `static double ahora_segundos(void)` (linea 909)


- Proposito: Devuelve el instante actual del reloj monotónico en segundos.
- Parametros: Sin parámetros.
- Retorno: `double`: segundos desde un punto arbitrario, o `0.0` si `clock_gettime` falla.
- Papel concreto: Se usa para sellar `inicio_seg` al registrar un proceso real y para calcular `tiempo_real` al reapear el hijo.

### `static unsigned int duracion_aleatoria(void)` (linea 917)


- Proposito: Elige la vida del proceso real entre `TICK_MIN` y `TICK_MAX` ticks.
- Parametros: Sin parámetros.
- Retorno: `unsigned int`: valor aleatorio entre 10 y 24.
- Papel concreto: Calcula `TICK_MIN + rand() % (TICK_MAX - TICK_MIN + 1)`; ese valor se guarda en `ticks_iniciales` y `ticks_restantes`.

### `static int es_ejecutable(const char *ruta)` (linea 921)


- Proposito: Comprueba que una ruta corresponda a un archivo regular ejecutable.
- Parametros: `ruta`: cadena con la ruta al archivo.
- Retorno: `int`: `1` si es ejecutable, `0` en caso contrario.
- Papel concreto: Combina `stat` + `S_ISREG(st.st_mode)` + `access(ruta, X_OK)` antes de intentar abrir o ejecutar el binario.

### `static int validar_elf(const char *ruta, size_t *tamano)` (linea 932)


- Proposito: Valida que el archivo sea un ELF con cabecera completa y devuelve su descriptor.
- Parametros: `ruta`: archivo a validar; `tamano`: salida donde se escribe el tamaño en bytes.
- Retorno: `int`: descriptor abierto en lectura, o `-1` si falla cualquier comprobación (cerrando el fd).
- Papel concreto: Usa `open`, `fstat`, exige `st_size >= sizeof(Elf64_Ehdr)`, lee `EI_NIDENT` bytes con `read`, compara los cuatro bytes de `ELFMAG`, rebobina con `lseek` y devuelve el fd listo para `pread`.

### `static int cargar_pagina(Sistema *s, int idx, int fd, int pagina, int marco)` (linea 973)


- Proposito: Copia una página del ELF al marco físico y registra su entrada en la tabla.
- Parametros: `s`: sistema; `idx`: ranura; `fd`: descriptor validado; `pagina`: página virtual; `marco`: destino físico.
- Retorno: `int`: `0` al copiar, `-1` si falla `pread` o la inserción.
- Papel concreto: Hace `pread` de `PAGINA_BYTES` en el offset `pagina * PAGINA_BYTES`, rellena el resto con ceros, guarda `offset` y `bytes`, llama a `insertar_entrada_pagina` e imprime la línea `[+] marco ... <- nombre pagina ...`.

### `static int cargar_pendientes(Sistema *s, int idx)` (linea 993)


- Proposito: Carga las páginas que aún faltan de un proceso real.
- Parametros: `s`: sistema; `idx`: ranura del proceso real.
- Retorno: `int`: número de páginas cargadas, o `-1` si no se puede abrir la ruta.
- Papel concreto: Vuelve a abrir `p->ruta` y, mientras `bloques_cargados < bloques_total`, busca un marco libre y delega en `cargar_pagina`; cierra el descriptor al terminar.

### `static int agregar_proceso_real(Sistema *s, const char *ruta, int pid, int paginas, size_t tamano, int fd, int ticks)` (linea 1015)


- Proposito: Registra en una ranura el proceso hijo real y copia todas sus páginas desde el fd ya validado.
- Parametros: `s`: sistema; `ruta`: binario; `pid`: PID del hijo; `paginas`: páginas calculadas; `tamano`: bytes del ELF; `fd`: descriptor abierto; `ticks`: vida aleatoria.
- Retorno: `int`: `0` al registrar, `-1` si no hay ranura libre.
- Papel concreto: Extrae el nombre base con `strrchr`, guarda ruta, tamaño y tiempos, activa la ranura y copia las páginas con `cargar_pagina` (una por marco).

### `static int dividir_comandos(char *linea, char **argv, int max)` (linea 1055)


- Proposito: Divide una línea de comando en tokens separados por espacios o tabuladores.
- Parametros: `linea`: buffer modificable; `argv`: arreglo de salida; `max`: capacidad máxima.
- Retorno: `int`: cantidad de tokens obtenidos.
- Papel concreto: Escribe terminadores NUL sobre los separadores, respeta `max - 1` argumentos y termina `argv` con `NULL`; permite pasar rutas y argumentos en una sola línea.

### `static int ejecutar_binario(Sistema *s, int argc, char **argv, int start)` (linea 1075)


- Proposito: Valida, reserva memoria y lanza un binario ELF real con `fork` + `execv`, aislando la E/S del hijo para que no interfiera con el simulador.
- Parametros: `s`: sistema; `argc`/`argv`: argumentos; `start`: índice del primero usado como ruta.
- Retorno: `int`: `0` si el proceso se lanzó y registró, `-1` ante cualquier error.
- Papel concreto: Comprueba `es_ejecutable` y `validar_elf`, calcula páginas, verifica que existan marcos libres y ranura (carga atómica: sin marcos no hay `fork`), prepara `args`, obtiene `ticks` aleatorios y hace `fork`. En la rama del hijo, antes de `execv`, cierra el descriptor `fd`, abre `/dev/null` con `O_RDWR` y redirige con `dup2` los descriptores `STDIN_FILENO`, `STDOUT_FILENO` y `STDERR_FILENO` hacia él (cerrando el descriptor sobrante si es mayor que `STDERR_FILENO`); así el binario no roba las teclas que el padre leerá con `select`/`fgets` ni ensucia el mapa con su propia salida. `execv(ruta, args)` ejecuta el ELF real y solo si falla se imprime `perror` y se llama a `_exit(127)`. El padre registra con `agregar_proceso_real` e imprime `[+] Proceso [X] (PID ...) cargado`.

### `static int reapear_hijos(Sistema *s)` (linea 1161)


- Proposito: Recolecta hijos terminados sin bloquear y anota su tiempo real.
- Parametros: `s`: sistema con los procesos reales.
- Retorno: `int`: `1` si hubo cambios, `0` en caso contrario.
- Papel concreto: Bucle con `waitpid(-1, &estado, WNOHANG)`; para cada PID conocido marca `terminado = 1` y calcula `tiempo_real = ahora_segundos() - inicio_seg`.

### `static void procesar_tick(Sistema *s)` (linea 1177)


- Proposito: Hace avanzar el reloj global un tick y descuenta la vida de los procesos.
- Parametros: `s`: sistema cuyos procesos se actualizan.
- Retorno: `void`.
- Papel concreto: Incrementa `tick_global`, imprime `[RELOJ] Tick #N completado (DURACION_TICK segundos transcurridos)`, decrementa `ticks_restantes` de cada ranura activa y, al llegar a cero, envía `SIGTERM`, espera al hijo si hace falta y llama a `liberar_slot`.

### `static void terminar_todos(Sistema *s)` (linea 1200)


- Proposito: Termina todos los hijos reales y limpia por completo las tablas y marcos.
- Parametros: `s`: sistema a vaciar.
- Retorno: `void`.
- Papel concreto: Para cada ranura activa con `pid > 0` envía `SIGTERM` y hace `waitpid`; luego invoca `sistema_limpiar` e imprime `[OK] Procesos terminados, tablas de paginas y marcos liberados.`

### `static void lanzar_token(Sistema *s, const char *token)` (linea 1214)

- Proposito: Resolver y lanzar un token tecleado en el modo 5, por nombre desde `$PATH` o por ruta directa.
- Parametros: `s`: sistema donde se carga el proceso; `token`: nombre o ruta del ejecutable.
- Retorno: `void`; no lanza nada si es builtin o si el nombre no se resuelve.
- Papel concreto: si `strchr(token, '/') == NULL` comprueba `es_builtin` y `resolver_comando` (avisando `No encontrado en $PATH` si hace falta); si el token contiene `/` lo usa tal cual. Prepara `args[0] = ruta`, `args[1] = NULL` y delega en `ejecutar_binario(s, 1, args, 0)`. Es el punto por el que pasan `ls`, `cd`, `noexiste` y las rutas absolutas.

### `void modo_fork(Sistema *s, int argc, char **argv)` (linea 1235)


- Proposito: Modo 5: carga real de ELF con interfaz no bloqueante y reloj de ticks.
- Parametros: `s`: sistema; `argc`/`argv`: binarios iniciales pasados por línea de comandos.
- Retorno: `void`.
- Papel concreto: Instala señales con `configurar_senales`, inicializa `srand`, carga las rutas iniciales, muestra el mapa y entra en un bucle con `select(STDIN_FILENO + 1, ..., DURACION_TICK)`: si expira llama a `procesar_tick`, si hay entrada atiende `e`, `v`, `l`/`mapa`, `t`, `q`/`salir`/`exit` o rutas directas, y al salir ejecuta `terminar_todos`.

### `void uso(const char *prog)` (linea 1339)


- Proposito: Imprime en stderr el uso y la lista de opciones del programa.
- Parametros: `prog`: nombre del ejecutable tal como se invocó.
- Retorno: `void`.
- Papel concreto: Usa `fprintf(stderr, ...)` para documentar las opciones 1–5, el ejemplo con dos binarios y los comandos internos del modo 5.

### `int main(int argc, char **argv)` (linea 1354)


- Proposito: Punto de entrada: valida argumentos, inicializa el sistema y despacha el modo solicitado.
- Parametros: `argc`: número de argumentos; `argv`: vector de argumentos (`argv[1]` es la opción).
- Retorno: `int`: `0` al terminar correctamente, `1` si faltan argumentos o la opción no existe.
- Papel concreto: Sin argumentos imprime `uso` y devuelve `1`; con argumentos llama a `sistema_init`, conmuta sobre `atoi(argv[1])` (1 crear, 2 liberar, 3 auto, 4 menú, 5 fork), muestra `uso` en el caso por defecto y siempre termina con `sistema_destruir`.

## 3. Funciones del sistema

Las 57 funciones, macros y tipos nativos que aparecen en el codigo, en orden alfabetico. Para cada uno se indica cabecera, proposito, parametros, retorno y uso concreto.

### `DIR`

- Cabecera: `<dirent.h>`.
- Proposito: tipo opaco que representa un flujo de directorio abierto.
- Parametros: tipo, sin parametros propios.
- Retorno: no aplica; `opendir` devuelve `DIR *`.
- Uso: `DIR *dir = opendir(directorio)` en `inicializar_catalogo`, comprobado contra `NULL` y cerrado con `closedir`.


### `ELFMAG`

- Cabecera: `<elf.h>` (macros `ELFMAG0`, `ELFMAG1`, `ELFMAG2`, `ELFMAG3` y `EI_NIDENT`).
- Proposito: constantes de la magia ELF (`7f 45 4c 46`) para identificar binarios.
- Parametros: macros sin parametros; se comparan con `ident[0..3]` y `ident[EI_MAG0..EI_MAG3]`.
- Retorno: no aplica.
- Uso: `archivo_es_elf` compara los 4 bytes leidos y `validar_elf` comprueba la cabecera completa antes de `pread`.


### `FD_SET()`


- Cabecera: `<sys/select.h>`.
- Proposito: Añade un descriptor al conjunto de descriptores que `select` vigila.
- Parametros: `fd`: descriptor; `&rfds`: puntero al `fd_set`.
- Retorno: Macro: no devuelve valor.
- Uso: En `modo_fork`, `FD_SET(STDIN_FILENO, &rfds)` incluye la entrada estándar antes de cada `select`.

### `FD_ZERO()`


- Cabecera: `<sys/select.h>`.
- Proposito: Inicializa a vacío un conjunto de descriptores.
- Parametros: `&rfds`: puntero al `fd_set` a vaciar.
- Retorno: Macro: no devuelve valor.
- Uso: Se llama al inicio de cada iteración del bucle de `modo_fork`, antes de `FD_SET`.

### `S_ISREG()`


- Cabecera: `<sys/stat.h>`.
- Proposito: Comprueba si el modo de un archivo corresponde a un archivo regular.
- Parametros: `st.st_mode`: modo devuelto por `stat`.
- Retorno: Macro: distinto de cero si es regular, cero si no.
- Uso: En `es_ejecutable` descarta directorios y otros tipos antes de aceptar una ruta.

### `_exit()`


- Cabecera: `<unistd.h>`.
- Proposito: Termina inmediatamente el proceso hijo sin vaciar buffers de stdio.
- Parametros: `127`: código de salida usado cuando `execv` falla.
- Retorno: `void` (no retorna).
- Uso: En la rama hija de `ejecutar_binario`, tras `perror("execv")`.

### `access()`


- Cabecera: `<unistd.h>`.
- Proposito: Comprueba permisos de acceso a una ruta.
- Parametros: `ruta`, `X_OK`: permiso de ejecución.
- Retorno: `int`: `0` si permitido, `-1` si no.
- Uso: Segunda comprobación de `es_ejecutable`, después de `stat` y `S_ISREG`.

### `atoi()`


- Cabecera: `<stdlib.h>`.
- Proposito: Convierte una cadena decimal a entero.
- Parametros: Cadena de entrada (`linea`, `argv[1]`, argumentos).
- Retorno: `int`: valor convertido, `0` si no hay dígitos.
- Uso: Parsea PID, bloques, opciones de menú, números de marco y la opción de `main`.

### `calloc()`


- Cabecera: `<stdlib.h>`.
- Proposito: Reserva memoria inicializada a cero.
- Parametros: `max` bytes (1 por elemento) para el buffer y `marcos_n` elementos para cada arreglo de metadatos.
- Retorno: `void *`: puntero al bloque, o `NULL` si falla.
- Uso: En `sistema_init` reserva el buffer físico máximo y, de forma dinámica, `marcos`, `offset`, `bytes`, `pagina_virtual` y `etiqueta`.

### `clock_gettime()`


- Cabecera: `<time.h>`.
- Proposito: Obtiene la hora de un reloj con resolución de nanosegundos.
- Parametros: `CLOCK_MONOTONIC`, `&ts` (`struct timespec`).
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: En `ahora_segundos` para sellar el inicio y el fin reales de cada proceso hijo.

### `close()`


- Cabecera: `<unistd.h>`.
- Proposito: Cierra un descriptor de archivo.
- Parametros: `fd`: descriptor a cerrar.
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: Se usa en cada ruta de error de `validar_elf`, al terminar `cargar_pendientes`, en el hijo antes de `execv` (tanto el `fd` del ELF como el descriptor sobrante de `/dev/null`) y en `ejecutar_binario` tras la carga.

### `closedir`

- Cabecera: `<dirent.h>`.
- Proposito: cerrar un flujo de directorio y liberar su descriptor.
- Parametros: `dir`.
- Retorno: `0` o `-1`.
- Uso: al terminar el recorrido de cada directorio dentro de `inicializar_catalogo`.


### `dirent`

- Cabecera: `<dirent.h>`.
- Proposito: `struct dirent`, entrada de directorio con el campo `d_name` usado como nombre del ejecutable.
- Parametros: tipo, sin parametros propios.
- Retorno: no aplica; `readdir` devuelve `struct dirent *`.
- Uso: `struct dirent *entrada` en `inicializar_catalogo`; cada `entrada->d_name` se filtra y se guarda en el catalogo.


### `dup2()`


- Cabecera: `<unistd.h>`.
- Proposito: Duplica un descriptor de archivo en otro descriptor concreto, cerrando antes el destino si estaba abierto; permite redirigir la entrada o salida estándar.
- Parametros: `oldfd`: descriptor de origen (el de `/dev/null` en el hijo); `newfd`: descriptor de destino (`STDIN_FILENO`, `STDOUT_FILENO` o `STDERR_FILENO`).
- Retorno: `int`: `newfd` si tiene éxito, `-1` si falla (se conserva `errno`).
- Uso: En la rama del hijo de `ejecutar_binario`, antes de `execv`, `dup2(devnull, STDIN_FILENO)`, `dup2(devnull, STDOUT_FILENO)` y `dup2(devnull, STDERR_FILENO)` aíslan al binario: `cat` no se come las teclas posteriores (`dir`, `pwd`, ...) y su salida no ensucia el mapa del simulador.


### `execv()`


- Cabecera: `<unistd.h>`.
- Proposito: Sustituye la imagen del proceso actual por el binario indicado.
- Parametros: `ruta`: binario; `args`: vector de argumentos terminado en `NULL`.
- Retorno: `int`: solo retorna `-1` si falla (en éxito no vuelve).
- Uso: El hijo de `ejecutar_binario` ejecuta de verdad el ELF solicitado, después de aislar su E/S con `/dev/null` y `dup2`; es la ejecución real conservada respecto de la referencia.

### `exit()`


- Cabecera: `<stdlib.h>`.
- Proposito: Termina el proceso con vaciado de buffers.
- Parametros: `1`: código de error.
- Retorno: `void` (no retorna).
- Uso: En `configurar_senales` y `sistema_init` si `sigaction` o `calloc` fallan.

### `fflush()`


- Cabecera: `<stdio.h>`.
- Proposito: Fuerza la escritura del buffer de salida.
- Parametros: `stdout`.
- Retorno: `int`: `0` si tiene éxito, `EOF` si falla.
- Uso: Tras imprimir el prompt `Carga en caliente activa > ` en `modo_fork`, para que aparezca antes del `select`.

### `fgets()`


- Cabecera: `<stdio.h>`.
- Proposito: Lee una línea de texto de un flujo con límite de tamaño.
- Parametros: `linea`/`nombre`, `sizeof(...)`, `stdin`.
- Retorno: `char *`: el buffer, o `NULL` en EOF/error.
- Uso: Lecturas interactivas de `modo_crear`, `modo_liberar`, `modo_menu` y del bucle de comandos de `modo_fork`; el `NULL` provoca salida limpia.

### `fork()`


- Cabecera: `<unistd.h>`.
- Proposito: Crea un proceso hijo clonando al padre.
- Parametros: Sin parámetros.
- Retorno: `pid_t`: `0` en el hijo, PID positivo en el padre, `-1` si falla.
- Uso: En `ejecutar_binario`, después de comprobar que hay marcos y ranura suficientes; el hijo llama a `execv`.

### `fprintf()`


- Cabecera: `<stdio.h>`.
- Proposito: Escribe formateado en un flujo arbitrario.
- Parametros: `stderr`, cadena de formato y argumentos.
- Retorno: `int`: número de caracteres escritos, o negativo si falla.
- Uso: Implementa `uso`, que envía la ayuda a la salida de error.

### `free()`


- Cabecera: `<stdlib.h>`.
- Proposito: Libera memoria dinámica.
- Parametros: `s->memoria`, nodos `EntradaPagina`.
- Retorno: `void`.
- Uso: En `sistema_destruir` (buffer físico) y en `liberar_tabla_paginas` (cada entrada de la tabla).

### `fstat()`


- Cabecera: `<sys/stat.h>`.
- Proposito: Obtiene información del archivo asociado a un descriptor.
- Parametros: `fd`, `&st`.
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: En `validar_elf` para exigir un tamaño mínimo de `Elf64_Ehdr` y copiar `st.st_size` a `*tamano`.

### `getenv`

- Cabecera: `<stdlib.h>`.
- Proposito: leer el valor de una variable de entorno.
- Parametros: `"PATH"`.
- Retorno: `char *` o `NULL` si no existe.
- Uso: en `inicializar_catalogo`; si es `NULL` o vacia se usa `/bin:/usr/bin` como respaldo.


### `getpid()`


- Cabecera: `<unistd.h>`.
- Proposito: Devuelve el PID del proceso llamante.
- Parametros: Sin parámetros.
- Retorno: `pid_t`: PID del proceso.
- Uso: En `modo_fork` para sembrar `srand` junto con `time(NULL)`.

### `kill()`


- Cabecera: `<signal.h>`.
- Proposito: Envía una señal a un proceso.
- Parametros: `pid`, `SIGTERM` (también desde el manejador de señales).
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: En `procesar_tick` al agotarse la vida, en `terminar_todos` al salir y en `ejecutar_binario` si no se pudo registrar el hijo.

### `lseek()`


- Cabecera: `<unistd.h>`.
- Proposito: Reposiciona el puntero de lectura/escritura de un descriptor.
- Parametros: `fd`, `0`, `SEEK_SET`.
- Retorno: `off_t`: nueva posición, o `-1` si falla.
- Uso: En `validar_elf` para volver al inicio después de leer los 16 bytes de identificación ELF.

### `malloc()`


- Cabecera: `<stdlib.h>`.
- Proposito: Reserva memoria dinámica sin inicializar.
- Parametros: `sizeof(EntradaPagina)`.
- Retorno: `void *`: puntero al nodo, o `NULL` si falla.
- Uso: En `insertar_entrada_pagina`; un fallo devuelve `-1` para no marcar el marco como ocupado.

### `memset()`


- Cabecera: `<string.h>`.
- Proposito: Rellena un bloque de memoria con un byte dado.
- Parametros: Destino, valor `0`, longitud.
- Retorno: `void *`: el destino.
- Uso: Limpia `struct sigaction`, los marcos al asignarlos, el buffer completo en `sistema_limpiar` y el colchón de cada página en `cargar_pagina`/`liberar_tabla_paginas`.

### `open()`


- Cabecera: `<fcntl.h>`.
- Proposito: Abre un archivo y devuelve un descriptor.
- Parametros: `ruta`, `O_RDONLY`.
- Retorno: `int`: descriptor, o `-1` si falla.
- Uso: En `validar_elf` y en `cargar_pendientes` para volver a leer las páginas pendientes; también en la rama del hijo de `ejecutar_binario`, que abre `/dev/null` con `O_RDWR` para redirigir su E/S antes de `execv`.

### `opendir`

- Cabecera: `<dirent.h>`.
- Proposito: abrir un directorio para recorrerlo.
- Parametros: `directorio`, obtenido de `strtok_r` sobre `$PATH`.
- Retorno: `DIR *` o `NULL` si no se puede abrir.
- Uso: en `inicializar_catalogo`; un directorio que no abre se omite y no cuenta en `cat->directorios`.


### `perror()`


- Cabecera: `<stdio.h>`.
- Proposito: Imprime un mensaje de error en stderr con el `errno` actual.
- Parametros: Etiqueta textual (`sigaction`, `calloc`, `open`, `pread`, `fork`, ...).
- Retorno: `void`.
- Uso: Informa de fallos de llamadas del sistema en todo el programa.

### `pread()`


- Cabecera: `<unistd.h>`.
- Proposito: Lee bytes de un descriptor en un offset explícito sin mover el puntero.
- Parametros: `fd`, `destino`, `PAGINA_BYTES`, `(off_t)pagina * PAGINA_BYTES`.
- Retorno: `ssize_t`: bytes leídos, `0` al final, `-1` si falla.
- Uso: En `cargar_pagina`, copia cada página del ELF directamente en el marco físico.

### `printf()`


- Cabecera: `<stdio.h>`.
- Proposito: Escribe salida formateada en `stdout`.
- Parametros: Cadena de formato y argumentos.
- Retorno: `int`: caracteres escritos.
- Uso: Usada 99 veces: menús, estados, mapa, barras de ticks, volcados y mensajes `[+]`, `[-]`, `[RELOJ]` y `[OK]`.

### `putchar()`


- Cabecera: `<stdio.h>`.
- Proposito: Escribe un carácter en `stdout`.
- Parametros: Carácter ASCII legible o `'.'`.
- Retorno: `int`: carácter escrito o `EOF`.
- Uso: En `mostrar_marco` para la columna ASCII del volcado hexadecimal.

### `rand()`


- Cabecera: `<stdlib.h>`.
- Proposito: Genera un entero pseudoaleatorio.
- Parametros: Sin parámetros.
- Retorno: `int`: valor entre `0` y `RAND_MAX`.
- Uso: En `duracion_aleatoria` para elegir entre 10 y 24 ticks de vida.

### `read()`


- Cabecera: `<unistd.h>`.
- Proposito: Lee bytes de un descriptor en la posición actual.
- Parametros: `fd`, `ident`, `EI_NIDENT`.
- Retorno: `ssize_t`: bytes leídos, `-1` si falla.
- Uso: En `validar_elf` para obtener los 16 bytes iniciales y comprobar la magia `ELFMAG`, y en `archivo_es_elf` para leer los 4 bytes del catalogo.

### `readdir`

- Cabecera: `<dirent.h>`.
- Proposito: Leer sucesivamente las entradas de un directorio abierto.
- Parametros: `dir`, puntero `DIR *` devuelto por `opendir`.
- Retorno: `struct dirent *` con cada entrada, o `NULL` al terminar o si hay error.
- Uso: en el bucle `while ((entrada = readdir(dir)) != NULL ...)` de `inicializar_catalogo`, donde `entrada->d_name` se filtra y se indexa.

### `select()`


- Cabecera: `<sys/select.h>`.
- Proposito: Espera eventos en descriptores con un tiempo de espera.
- Parametros: `STDIN_FILENO + 1`, `&rfds`, `NULL`, `NULL`, `&tv` (`DURACION_TICK` s).
- Retorno: `int`: descriptores listos, `0` por timeout, `-1` si falla.
- Uso: Es el corazón no bloqueante de `modo_fork`: el timeout dispara `procesar_tick` y la entrada dispara un comando.

### `sigaction()`


- Cabecera: `<signal.h>`.
- Proposito: Instala una acción para una señal.
- Parametros: `SIGINT`, `&sa`, `NULL`.
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: En `configurar_senales` para instalar `manejador_sigint` sin `SA_RESTART`.

### `sigemptyset()`


- Cabecera: `<signal.h>`.
- Proposito: Inicializa una máscara de señales vacía.
- Parametros: `&sa.sa_mask`.
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: En `configurar_senales`, antes de `sigaction`.

### `sizeof()`


- Cabecera: operador del lenguaje C (sin cabecera).
- Proposito: Devuelve el tamaño en bytes de un tipo u objeto.
- Parametros: Tipo o expresión (`EntradaPagina`, `sa`, `linea`, `PAGINA_BYTES`, ...).
- Retorno: `size_t`: tamaño en bytes.
- Uso: Delimita reservas (`malloc`, `calloc`), `memset` y límites de `fgets`/`buf` en todo el archivo.

### `snprintf`

- Cabecera: `<stdio.h>`.
- Proposito: formatear una cadena con un limite de longitud.
- Parametros: buffer destino, tamano, formato y argumentos.
- Retorno: `int` con la longitud que se habria escrito.
- Uso: en `inicializar_catalogo` para construir `ruta = directorio + "/" + d_name` y copiar nombre/ruta sin desbordar `MAX_NOMBRE_CMD`/`MAX_RUTA_CMD`.


### `srand()`


- Cabecera: `<stdlib.h>`.
- Proposito: Siembra el generador pseudoaleatorio.
- Parametros: `time(NULL) ^ getpid()`.
- Retorno: `void`.
- Uso: En `modo_fork` para que cada ejecución tenga vidas de tick distintas.

### `stat()`


- Cabecera: `<sys/stat.h>`.
- Proposito: Obtiene información de un archivo por su ruta.
- Parametros: `ruta`, `&st`.
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: En `es_ejecutable` para verificar que la ruta exista y sea regular.

### `strchr`

- Cabecera: `<string.h>`.
- Proposito: buscar la primera aparicion de un caracter en una cadena.
- Parametros: `token`, `'/'`.
- Retorno: `char *` o `NULL`.
- Uso: en `lanzar_token` decide si el token es una ruta directa o un nombre que debe resolverse en el catalogo.


### `strcmp()`


- Cabecera: `<string.h>`.
- Proposito: Compara dos cadenas terminadas en NUL.
- Parametros: Línea leída y literales (`q`, `salir`, `exit`, `t`, `l`, `mapa`).
- Retorno: `int`: `0` si son iguales.
- Uso: Clasifica los comandos exactos del bucle de `modo_fork`.

### `strcspn()`


- Cabecera: `<string.h>`.
- Proposito: Devuelve la longitud del prefijo sin ninguno de los caracteres dados.
- Parametros: `linea`, `"\n"` o `"\r\n"`.
- Retorno: `size_t`: longitud del prefijo.
- Uso: Elimina el salto de línea de `fgets` en los modos interactivos y en el bucle de comandos.

### `strncmp`

- Cabecera: `<string.h>`.
- Proposito: comparar los primeros `n` caracteres de dos cadenas.
- Parametros: `linea`, `"bin"`, `3`.
- Retorno: `0` si los prefijos coinciden.
- Uso: en `modo_fork` reconoce el comando `bin <nombre>` sin confundirlo con otros tokens.

### `strncpy()`


- Cabecera: `<string.h>`.
- Proposito: Copia como máximo `n` bytes de una cadena a otra.
- Parametros: `p->nombre`/`p->ruta`, origen, `MAX_NOMBRE - 1`/`MAX_RUTA - 1`.
- Retorno: `char *`: el destino.
- Uso: Copia nombres y rutas con límite, forzando después el NUL final.

### `strrchr()`


- Cabecera: `<string.h>`.
- Proposito: Busca la última aparición de un carácter en una cadena.
- Parametros: `ruta`, `'/'`.
- Retorno: `char *`: puntero a la última barra, o `NULL`.
- Uso: En `agregar_proceso_real` para mostrar solo el nombre base del binario en la tabla.

### `strtok_r`

- Cabecera: `<string.h>` (extension POSIX).
- Proposito: dividir una cadena en tokens de forma reentrante.
- Parametros: `copia_path`, `":"`, `&saveptr`.
- Retorno: `char *` al siguiente token o `NULL` cuando se acaba `$PATH`.
- Uso: recorre los directorios de `$PATH` en orden dentro de `inicializar_catalogo`.

### `sysconf()`

- Cabecera: `<unistd.h>` (extension POSIX).
- Proposito: Consultar parametros de configuracion del sistema en tiempo de ejecucion.
- Parametros: `_SC_PHYS_PAGES` y `_SC_PAGE_SIZE` en `physical_ram`.
- Retorno: `long`: paginas fisicas y tamano de pagina, o `-1` si la consulta falla.
- Uso: `physical_ram` multiplica ambos valores para obtener el tope de RAM fisica de la busqueda del buffer maximo.

### `_SC_PHYS_PAGES` / `_SC_PAGE_SIZE`

- Cabecera: `<unistd.h>`.
- Proposito: constantes que identifican, respectivamente, el numero de paginas fisicas y el tamano de cada pagina.
- Parametros: macros sin parametros; se pasan a `sysconf`.
- Retorno: no aplica.
- Uso: `long paginas = sysconf(_SC_PHYS_PAGES); long tam_pagina = sysconf(_SC_PAGE_SIZE);` en `physical_ram`.

### `INT_MAX`

- Cabecera: `<limits.h>`.
- Proposito: constante con el maximo valor representable por `int`.
- Parametros: macro sin parametros.
- Retorno: no aplica.
- Uso: en `sistema_init` limita `total_frames` a `INT_MAX` antes de convertir `marcos_n` (`size_t`) en `int`.


### `time()`


- Cabecera: `<time.h>`.
- Proposito: Devuelve el tiempo actual en segundos desde el epoch.
- Parametros: `NULL`.
- Retorno: `time_t`: segundos actuales.
- Uso: En `modo_fork` como parte de la semilla de `srand`.

### `usleep()`


- Cabecera: `<unistd.h>`.
- Proposito: Suspende la ejecución durante microsegundos.
- Parametros: `800000`, `1200000` microsegundos.
- Retorno: `int`: `0` si tiene éxito, `-1` si falla.
- Uso: Pausas entre pasos de la demostración automática `modo_auto`.

### `waitpid()`


- Cabecera: `<sys/wait.h>`.
- Proposito: Espera el cambio de estado de un hijo.
- Parametros: `pid` o `-1`, `&estado`/`NULL`, opciones `0` o `WNOHANG`.
- Retorno: `pid_t`: PID del hijo atendido, `0` sin cambios con `WNOHANG`, `-1` si falla.
- Uso: En `reapear_hijos` (no bloqueante), al agotarse el tick en `procesar_tick`, en `terminar_todos` y si falla el registro del hijo.
