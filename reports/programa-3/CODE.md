# Programa 3 - Codigo completo y funciones

Copia exacta de `programs/program-3.c` (1291 lineas): el bloque siguiente reproduce el archivo completo, sin recortes ni texto anadido.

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
  12 | #include <unistd.h>
  13 | #include <errno.h>
  14 | #include <signal.h>
  15 | #include <fcntl.h>
  16 | #include <sys/select.h>
  17 | #include <sys/stat.h>
  18 | #include <sys/types.h>
  19 | #include <sys/wait.h>
  20 | #include <time.h>
  21 | #include <elf.h>
  22 | 
  23 | #define TOTAL_FRAMES 256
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
  75 |     int marcos[TOTAL_FRAMES];          /* -1 = libre, si no = PID */
  76 |     unsigned char *memoria;            /* buffer fisico real */
  77 |     size_t offset[TOTAL_FRAMES];       /* offset del archivo en el marco */
  78 |     size_t bytes[TOTAL_FRAMES];        /* bytes copiados */
  79 |     int pagina_virtual[TOTAL_FRAMES];  /* pagina virtual guardada en el marco */
  80 |     char etiqueta[TOTAL_FRAMES];       /* letra del proceso dueno */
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
  98 | 
  99 | /* Declaraciones adelantadas */
 100 | static int cargar_pendientes(Sistema *s, int idx);
 101 | static void liberar_slot(Sistema *s, int idx);
 102 | 
 103 | /* ----------------------------------------------------------------
 104 |  *  Senales y vida del sistema
 105 |  * ---------------------------------------------------------------- */
 106 | 
 107 | static void manejador_sigint(int sig) {
 108 |     (void)sig;
 109 |     terminar_simulacion = 1;
 110 | }
 111 | 
 112 | static void configurar_senales(void) {
 113 |     struct sigaction sa;
 114 | 
 115 |     memset(&sa, 0, sizeof(sa));
 116 |     sa.sa_handler = manejador_sigint;
 117 |     sigemptyset(&sa.sa_mask);
 118 |     sa.sa_flags = 0; /* sin SA_RESTART: select se interrumpe de inmediato */
 119 | 
 120 |     if (sigaction(SIGINT, &sa, NULL) == -1) {
 121 |         perror("sigaction");
 122 |         exit(1);
 123 |     }
 124 | }
 125 | 
 126 | /* Comprueba si un nombre ya fue indexado (se conserva el primero del PATH) */
 127 | static int catalogo_tiene(const Catalogo *cat, const char *nombre) {
 128 |     int i;
 129 | 
 130 |     for (i = 0; i < cat->total; i++) {
 131 |         if (strcmp(cat->entradas[i].nombre, nombre) == 0)
 132 |             return 1;
 133 |     }
 134 |     return 0;
 135 | }
 136 | 
 137 | /* Lee los 4 bytes magicos para evitar indexar scripts como ejecutables ELF */
 138 | static int archivo_es_elf(const char *ruta) {
 139 |     unsigned char ident[4];
 140 |     int fd = open(ruta, O_RDONLY);
 141 | 
 142 |     if (fd < 0)
 143 |         return 0;
 144 |     if (read(fd, ident, sizeof(ident)) != (ssize_t)sizeof(ident)) {
 145 |         close(fd);
 146 |         return 0;
 147 |     }
 148 |     close(fd);
 149 |     return ident[0] == ELFMAG0 && ident[1] == ELFMAG1 &&
 150 |            ident[2] == ELFMAG2 && ident[3] == ELFMAG3;
 151 | }
 152 | 
 153 | /* Indexa todos los ELF ejecutables de los directorios de $PATH */
 154 | static void inicializar_catalogo(Catalogo *cat) {
 155 |     char copia_path[4096];
 156 |     const char *path = getenv("PATH");
 157 |     char *directorio;
 158 |     char *saveptr = NULL;
 159 | 
 160 |     cat->total = 0;
 161 |     cat->directorios = 0;
 162 | 
 163 |     if (path == NULL || *path == '\0')
 164 |         path = "/bin:/usr/bin";
 165 |     strncpy(copia_path, path, sizeof(copia_path) - 1);
 166 |     copia_path[sizeof(copia_path) - 1] = '\0';
 167 | 
 168 |     directorio = strtok_r(copia_path, ":", &saveptr);
 169 |     while (directorio != NULL && cat->total < MAX_CATALOGO) {
 170 |         DIR *dir = opendir(directorio);
 171 |         struct dirent *entrada;
 172 | 
 173 |         if (dir == NULL) {
 174 |             directorio = strtok_r(NULL, ":", &saveptr);
 175 |             continue;
 176 |         }
 177 |         cat->directorios++;
 178 | 
 179 |         while ((entrada = readdir(dir)) != NULL && cat->total < MAX_CATALOGO) {
 180 |             char ruta[MAX_RUTA_CMD];
 181 |             struct stat st;
 182 | 
 183 |             if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0)
 184 |                 continue;
 185 |             if (catalogo_tiene(cat, entrada->d_name))
 186 |                 continue;
 187 | 
 188 |             snprintf(ruta, sizeof(ruta), "%s/%s", directorio, entrada->d_name);
 189 |             if (stat(ruta, &st) != 0 || !S_ISREG(st.st_mode))
 190 |                 continue;
 191 |             if (access(ruta, X_OK) != 0 || !archivo_es_elf(ruta))
 192 |                 continue;
 193 | 
 194 |             snprintf(cat->entradas[cat->total].nombre, MAX_NOMBRE_CMD,
 195 |                      "%.*s", MAX_NOMBRE_CMD - 1, entrada->d_name);
 196 |             snprintf(cat->entradas[cat->total].ruta, MAX_RUTA_CMD,
 197 |                      "%.*s", MAX_RUTA_CMD - 1, ruta);
 198 |             cat->total++;
 199 |         }
 200 |         closedir(dir);
 201 |         directorio = strtok_r(NULL, ":", &saveptr);
 202 |     }
 203 | 
 204 |     printf("[+] Catalogo: %d ejecutables ELF en %d directorios de $PATH\n",
 205 |            cat->total, cat->directorios);
 206 | }
 207 | 
 208 | /* Devuelve la primera ruta del catalogo para ese nombre */
 209 | static const char *resolver_comando(const Catalogo *cat, const char *nombre) {
 210 |     int i;
 211 | 
 212 |     for (i = 0; i < cat->total; i++) {
 213 |         if (strcmp(cat->entradas[i].nombre, nombre) == 0)
 214 |             return cat->entradas[i].ruta;
 215 |     }
 216 |     return NULL;
 217 | }
 218 | 
 219 | /* Muestra todas las rutas del catalogo para un nombre */
 220 | static void listar_coincidencias(const Catalogo *cat, const char *nombre) {
 221 |     int i, n = 0;
 222 | 
 223 |     for (i = 0; i < cat->total; i++) {
 224 |         if (strcmp(cat->entradas[i].nombre, nombre) == 0) {
 225 |             printf("  %s\n", cat->entradas[i].ruta);
 226 |             n++;
 227 |         }
 228 |     }
 229 |     if (n == 0)
 230 |         printf("[!] No encontrado en $PATH: %s\n", nombre);
 231 |     else
 232 |         printf("  %d ruta(s) encontrada(s).\n", n);
 233 | }
 234 | 
 235 | /* Comandos internos del shell que no tienen archivo ejecutable en disco */
 236 | static int es_builtin(const char *nombre) {
 237 |     static const char *builtins[] = {
 238 |         "cd", "alias", "export", "source", "history", "jobs",
 239 |         "fg", "bg", "wait", "read", "set", "shift", "trap",
 240 |         "umask", "unset", "times", "exit", "salir", NULL
 241 |     };
 242 |     int i;
 243 | 
 244 |     for (i = 0; builtins[i] != NULL; i++) {
 245 |         if (strcmp(nombre, builtins[i]) == 0)
 246 |             return 1;
 247 |     }
 248 |     return 0;
 249 | }
 250 | 
 251 | static void sistema_init(Sistema *s) {
 252 |     int i;
 253 | 
 254 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 255 |         s->marcos[i] = -1;
 256 |         s->offset[i] = 0;
 257 |         s->bytes[i] = 0;
 258 |         s->pagina_virtual[i] = -1;
 259 |         s->etiqueta[i] = '.';
 260 |     }
 261 |     for (i = 0; i < MAX_PROCESOS; i++) {
 262 |         s->procesos[i].activo = 0;
 263 |         s->procesos[i].pid = -1;
 264 |         s->procesos[i].etiqueta = (char)('A' + i);
 265 |         s->procesos[i].tabla_paginas = NULL;
 266 |         s->procesos[i].ruta[0] = '\0';
 267 |     }
 268 |     s->num_procesos = 0;
 269 |     s->memoria = (unsigned char *)calloc((size_t)TOTAL_FRAMES, PAGINA_BYTES);
 270 |     if (s->memoria == NULL) {
 271 |         perror("calloc");
 272 |         exit(1);
 273 |     }
 274 |     tick_global = 0;
 275 |     terminar_simulacion = 0;
 276 | }
 277 | 
 278 | static void sistema_limpiar(Sistema *s) {
 279 |     int i;
 280 | 
 281 |     for (i = 0; i < MAX_PROCESOS; i++)
 282 |         liberar_slot(s, i);
 283 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 284 |         s->marcos[i] = -1;
 285 |         s->offset[i] = 0;
 286 |         s->bytes[i] = 0;
 287 |         s->pagina_virtual[i] = -1;
 288 |         s->etiqueta[i] = '.';
 289 |     }
 290 |     if (s->memoria != NULL)
 291 |         memset(s->memoria, 0, (size_t)TOTAL_FRAMES * PAGINA_BYTES);
 292 | }
 293 | 
 294 | static void sistema_destruir(Sistema *s) {
 295 |     free(s->memoria);
 296 |     s->memoria = NULL;
 297 | }
 298 | 
 299 | /* Numero de marcos libres */
 300 | static int contar_marcos_libres(const Sistema *s) {
 301 |     int libres = 0;
 302 |     int i;
 303 | 
 304 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 305 |         if (s->marcos[i] == -1)
 306 |             libres++;
 307 |     }
 308 |     return libres;
 309 | }
 310 | 
 311 | /* ----------------------------------------------------------------
 312 |  *  Tabla de paginas y asignacion (first-fit)
 313 |  * ---------------------------------------------------------------- */
 314 | 
 315 | static int buscar_marco_libre(const Sistema *s) {
 316 |     int i;
 317 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 318 |         if (s->marcos[i] == -1)
 319 |             return i;
 320 |     }
 321 |     return -1;
 322 | }
 323 | 
 324 | static int insertar_entrada_pagina(Sistema *s, int idx, int pagina, int marco) {
 325 |     Proceso *p = &s->procesos[idx];
 326 |     EntradaPagina **cola = &p->tabla_paginas;
 327 |     EntradaPagina *nueva;
 328 | 
 329 |     while (*cola != NULL)
 330 |         cola = &(*cola)->siguiente;
 331 | 
 332 |     nueva = (EntradaPagina *)malloc(sizeof(EntradaPagina));
 333 |     if (nueva == NULL)
 334 |         return -1;
 335 | 
 336 |     nueva->num_pagina = pagina;
 337 |     nueva->num_marco = marco;
 338 |     nueva->siguiente = NULL;
 339 |     *cola = nueva;
 340 | 
 341 |     s->marcos[marco] = p->pid;
 342 |     s->pagina_virtual[marco] = pagina;
 343 |     s->etiqueta[marco] = p->etiqueta;
 344 |     p->bloques_cargados++;
 345 |     return 0;
 346 | }
 347 | 
 348 | static void liberar_tabla_paginas(Sistema *s, int idx) {
 349 |     EntradaPagina *actual = s->procesos[idx].tabla_paginas;
 350 | 
 351 |     while (actual != NULL) {
 352 |         int marco = actual->num_marco;
 353 |         EntradaPagina *siguiente = actual->siguiente;
 354 | 
 355 |         if (marco >= 0 && marco < TOTAL_FRAMES) {
 356 |             if (s->memoria != NULL)
 357 |                 memset(s->memoria + (size_t)marco * PAGINA_BYTES, 0, PAGINA_BYTES);
 358 |             s->marcos[marco] = -1;
 359 |             s->offset[marco] = 0;
 360 |             s->bytes[marco] = 0;
 361 |             s->pagina_virtual[marco] = -1;
 362 |             s->etiqueta[marco] = '.';
 363 |         }
 364 |         free(actual);
 365 |         actual = siguiente;
 366 |     }
 367 |     s->procesos[idx].tabla_paginas = NULL;
 368 |     s->procesos[idx].bloques_cargados = 0;
 369 | }
 370 | 
 371 | /* Asigna un marco a un proceso simulado (sin archivo que copiar) */
 372 | static int asignar_marco_simulado(Sistema *s, int idx) {
 373 |     int libre = buscar_marco_libre(s);
 374 | 
 375 |     if (libre < 0)
 376 |         return -1;
 377 |     if (s->memoria != NULL)
 378 |         memset(s->memoria + (size_t)libre * PAGINA_BYTES, 0, PAGINA_BYTES);
 379 |     return insertar_entrada_pagina(s, idx, s->procesos[idx].bloques_cargados, libre);
 380 | }
 381 | 
 382 | /* first-fit para los procesos simulados de los modos 1-4 */
 383 | static void asignar_memoria(Sistema *s) {
 384 |     int j;
 385 | 
 386 |     for (j = 0; j < MAX_PROCESOS; j++) {
 387 |         Proceso *p = &s->procesos[j];
 388 |         if (!p->activo || p->ruta[0] != '\0')
 389 |             continue;
 390 |         while (p->bloques_cargados < p->bloques_total) {
 391 |             if (asignar_marco_simulado(s, j) != 0)
 392 |                 break;
 393 |         }
 394 |     }
 395 | }
 396 | 
 397 | /* Busca la ranura de un PID; devuelve indice o -1 */
 398 | static int buscar_proceso(const Sistema *s, int pid) {
 399 |     int i;
 400 |     for (i = 0; i < MAX_PROCESOS; i++) {
 401 |         if (s->procesos[i].activo && s->procesos[i].pid == pid)
 402 |             return i;
 403 |     }
 404 |     return -1;
 405 | }
 406 | 
 407 | /* Busca una ranura libre para un proceso nuevo */
 408 | static int buscar_slot_libre(const Sistema *s) {
 409 |     int i;
 410 |     for (i = 0; i < MAX_PROCESOS; i++) {
 411 |         if (!s->procesos[i].activo)
 412 |             return i;
 413 |     }
 414 |     return -1;
 415 | }
 416 | 
 417 | /* ----------------------------------------------------------------
 418 |  *  Visualizacion
 419 |  * ---------------------------------------------------------------- */
 420 | 
 421 | static void barra_progreso(int restantes, int iniciales, char *buf, size_t tam) {
 422 |     int ancho = 20;
 423 |     int llenos = (iniciales > 0) ? (restantes * ancho) / iniciales : 0;
 424 |     int i;
 425 | 
 426 |     if (tam < (size_t)ancho + 1)
 427 |         return;
 428 |     for (i = 0; i < ancho; i++)
 429 |         buf[i] = (i < llenos) ? '#' : '-';
 430 |     buf[ancho] = '\0';
 431 | }
 432 | 
 433 | /* Mapa de 256 marcos en cuadricula 16x16 (estilo referencia) */
 434 | static void imprimir_mapa_memoria(const Sistema *s) {
 435 |     int libres = contar_marcos_libres(s);
 436 |     int ocupados = TOTAL_FRAMES - libres;
 437 |     int fila, col, i, hay_activos = 0;
 438 | 
 439 |     printf("\n============================================================\n");
 440 |     printf(" SIMULADOR DE PAGINACION | TICK #%d | MARCOS: %d/%d ocupados (%.1f%%)\n",
 441 |            tick_global, ocupados, TOTAL_FRAMES, (ocupados * 100.0f) / TOTAL_FRAMES);
 442 |     printf("============================================================\n");
 443 | 
 444 |     for (fila = 0; fila < TOTAL_FRAMES / COLUMNAS_MAPA; fila++) {
 445 |         printf("  %03d-%03d: ", fila * COLUMNAS_MAPA, (fila + 1) * COLUMNAS_MAPA - 1);
 446 |         for (col = 0; col < COLUMNAS_MAPA; col++) {
 447 |             int marco = fila * COLUMNAS_MAPA + col;
 448 |             printf("[%c]", s->etiqueta[marco]);
 449 |         }
 450 |         printf("\n");
 451 |     }
 452 | 
 453 |     printf("------------------------------------------------------------\n");
 454 |     printf(" PROCESOS ACTIVOS Y TIEMPO DE VIDA RESTANTE:\n");
 455 |     for (i = 0; i < MAX_PROCESOS; i++) {
 456 |         const Proceso *p = &s->procesos[i];
 457 |         char barra[21];
 458 | 
 459 |         if (!p->activo)
 460 |             continue;
 461 |         hay_activos = 1;
 462 |         barra_progreso(p->ticks_restantes, p->ticks_iniciales, barra, sizeof(barra));
 463 |         printf("  [%c] PID:%4d | Pags:%3d | [%s] %2d/%2d ticks | real %.3f s | %s",
 464 |                p->etiqueta, p->pid, p->bloques_total, barra,
 465 |                p->ticks_restantes, p->ticks_iniciales, p->tiempo_real, p->nombre);
 466 |         if (p->ruta[0] != '\0')
 467 |             printf(" -> %s", p->ruta);
 468 |         printf("\n");
 469 |     }
 470 |     if (!hay_activos)
 471 |         printf("  (Ningun proceso activo en memoria en este momento)\n");
 472 |     printf("============================================================\n");
 473 | }
 474 | 
 475 | /* Estado antiguo de los modos 1-4 */
 476 | static void mostrar_estado(const Sistema *s) {
 477 |     int i;
 478 | 
 479 |     printf("\n============================================================\n");
 480 |     printf("  SIMULADOR DE ADMINISTRACION DE MEMORIA Y PAGINACION\n");
 481 |     printf("============================================================\n\n");
 482 | 
 483 |     printf("Memoria Fisica (Marcos de Pagina: %d):\n[ ", TOTAL_FRAMES);
 484 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 485 |         if (s->marcos[i] == -1)
 486 |             printf(GRIS "." RESET " ");
 487 |         else
 488 |             printf(VERDE "%c" RESET " ", s->etiqueta[i]);
 489 |     }
 490 |     printf("]\n\n");
 491 | 
 492 |     printf("%-5s | %-5s | %-15s | %-8s | %-8s | %s\n",
 493 |            "Slot", "Etq", "Nombre", "Bloques", "Cargados", "Estado");
 494 |     printf("---------------------------------------------------------------------------\n");
 495 |     for (i = 0; i < MAX_PROCESOS; i++) {
 496 |         const Proceso *p = &s->procesos[i];
 497 |         const char *estado;
 498 | 
 499 |         if (!p->activo)
 500 |             continue;
 501 |         if (p->bloques_cargados >= p->bloques_total)
 502 |             estado = VERDE "EN MEMORIA (COMPLETO)" RESET;
 503 |         else if (p->bloques_cargados > 0)
 504 |             estado = AMARILLO "PARCIALMENTE CARGADO" RESET;
 505 |         else
 506 |             estado = ROJO "EN ESPERA (SWAP)" RESET;
 507 | 
 508 |         printf("%-5d | %-5c | %-15s | %-8d | %-8d | %s\n",
 509 |                i, p->etiqueta, p->nombre, p->bloques_total,
 510 |                p->bloques_cargados, estado);
 511 |     }
 512 |     printf("---------------------------------------------------------------------------\n\n");
 513 | }
 514 | 
 515 | /* Volcado hexadecimal de un marco */
 516 | static void mostrar_marco(const Sistema *s, int marco) {
 517 |     const unsigned char *datos;
 518 |     size_t i, j;
 519 | 
 520 |     if (marco < 0 || marco >= TOTAL_FRAMES || s->marcos[marco] == -1) {
 521 |         printf("[!] El marco %d no esta ocupado.\n", marco);
 522 |         return;
 523 |     }
 524 | 
 525 |     datos = s->memoria + (size_t)marco * PAGINA_BYTES;
 526 |     printf("\nMarco %d (PID %d, etiqueta %c, pagina virtual %d, offset %zu, %zu bytes):\n",
 527 |            marco, s->marcos[marco], s->etiqueta[marco],
 528 |            s->pagina_virtual[marco], s->offset[marco], s->bytes[marco]);
 529 | 
 530 |     for (i = 0; i < 64; i += 16) {
 531 |         printf("  %04zx  ", i);
 532 |         for (j = 0; j < 16; j++)
 533 |             printf("%02x ", datos[i + j]);
 534 |         printf(" |");
 535 |         for (j = 0; j < 16; j++) {
 536 |             unsigned char c = datos[i + j];
 537 |             putchar((c >= 32 && c < 127) ? c : '.');
 538 |         }
 539 |         printf("|\n");
 540 |     }
 541 | }
 542 | 
 543 | /* ----------------------------------------------------------------
 544 |  *  Procesos simulados (modos 1-4)
 545 |  * ---------------------------------------------------------------- */
 546 | 
 547 | static int agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques) {
 548 |     int idx = buscar_slot_libre(s);
 549 |     Proceso *p;
 550 | 
 551 |     if (idx < 0)
 552 |         return -1;
 553 |     if (buscar_proceso(s, pid) != -1)
 554 |         return -2;
 555 |     if (bloques <= 0)
 556 |         return -3;
 557 | 
 558 |     p = &s->procesos[idx];
 559 |     p->pid = pid;
 560 |     strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
 561 |     p->nombre[MAX_NOMBRE - 1] = '\0';
 562 |     p->bloques_total = bloques;
 563 |     p->bloques_cargados = 0;
 564 |     p->ruta[0] = '\0';
 565 |     p->tamano_bytes = 0;
 566 |     p->tabla_paginas = NULL;
 567 |     p->inicio_seg = 0.0;
 568 |     p->tiempo_real = 0.0;
 569 |     p->terminado = 0;
 570 |     p->ticks_iniciales = TICK_MIN;
 571 |     p->ticks_restantes = TICK_MIN;
 572 |     p->activo = 1;
 573 |     s->num_procesos++;
 574 | 
 575 |     asignar_memoria(s);
 576 |     return 0;
 577 | }
 578 | 
 579 | static void liberar_slot(Sistema *s, int idx) {
 580 |     Proceso *p = &s->procesos[idx];
 581 | 
 582 |     if (!p->activo)
 583 |         return;
 584 | 
 585 |     liberar_tabla_paginas(s, idx);
 586 |     printf("\n[-] Proceso [%c] (PID %d - '%s') termino: %d marcos liberados.\n",
 587 |            p->etiqueta, p->pid, p->nombre, p->bloques_total);
 588 | 
 589 |     p->activo = 0;
 590 |     p->pid = -1;
 591 |     p->ruta[0] = '\0';
 592 |     p->tamano_bytes = 0;
 593 |     p->etiqueta = (char)('A' + idx);
 594 |     p->ticks_restantes = 0;
 595 |     p->terminado = 0;
 596 |     s->num_procesos--;
 597 | }
 598 | 
 599 | static int liberar_proceso(Sistema *s, int pid) {
 600 |     int idx = buscar_proceso(s, pid);
 601 |     int j;
 602 | 
 603 |     if (idx < 0)
 604 |         return -1;
 605 | 
 606 |     liberar_slot(s, idx);
 607 |     asignar_memoria(s);
 608 |     for (j = 0; j < MAX_PROCESOS; j++) {
 609 |         if (s->procesos[j].activo && s->procesos[j].ruta[0] != '\0')
 610 |             cargar_pendientes(s, j);
 611 |     }
 612 |     return 0;
 613 | }
 614 | 
 615 | void modo_crear(Sistema *s) {
 616 |     int pid, bloques;
 617 |     char nombre[MAX_NOMBRE];
 618 |     char linea[128];
 619 |     char respuesta;
 620 | 
 621 |     do {
 622 |         if (s->num_procesos >= MAX_PROCESOS) {
 623 |             printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 624 |             return;
 625 |         }
 626 | 
 627 |         printf("\n--- CREAR NUEVO PROCESO ---\n");
 628 | 
 629 |         printf("PID: ");
 630 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 631 |         pid = atoi(linea);
 632 |         if (pid <= 0) {
 633 |             printf("[!] PID invalido.\n");
 634 |             continue;
 635 |         }
 636 | 
 637 |         if (buscar_proceso(s, pid) != -1) {
 638 |             printf("[!] Ya existe un proceso con PID %d.\n", pid);
 639 |             continue;
 640 |         }
 641 | 
 642 |         printf("Nombre: ");
 643 |         if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
 644 |         nombre[strcspn(nombre, "\n")] = '\0';
 645 | 
 646 |         printf("Bloques (>=1): ");
 647 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 648 |         bloques = atoi(linea);
 649 | 
 650 |         switch (agregar_proceso(s, pid, nombre, bloques)) {
 651 |             case -1: printf("[!] Cola llena.\n"); break;
 652 |             case -2: printf("[!] PID duplicado.\n"); break;
 653 |             case -3: printf("[!] Bloques invalidos.\n"); break;
 654 |             default:
 655 |                 printf("[+] Proceso '%s' agregado como [%c].\n", nombre,
 656 |                        s->procesos[buscar_proceso(s, pid)].etiqueta);
 657 |                 mostrar_estado(s);
 658 |                 break;
 659 |         }
 660 | 
 661 |         if (s->num_procesos >= MAX_PROCESOS) {
 662 |             printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 663 |             return;
 664 |         }
 665 | 
 666 |         printf("\nAgregar otro proceso? (s/n): ");
 667 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 668 |         respuesta = linea[0];
 669 | 
 670 |     } while (respuesta == 's' || respuesta == 'S');
 671 | }
 672 | 
 673 | void modo_liberar(Sistema *s) {
 674 |     int pid;
 675 |     char linea[128];
 676 | 
 677 |     if (s->num_procesos == 0) {
 678 |         printf("\n[!] No hay procesos activos.\n");
 679 |         return;
 680 |     }
 681 | 
 682 |     printf("\n--- FINALIZAR PROCESO ---\n");
 683 |     printf("PID a finalizar: ");
 684 |     if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 685 |     pid = atoi(linea);
 686 | 
 687 |     if (liberar_proceso(s, pid) == -1)
 688 |         printf("[!] No se encontro proceso con PID %d.\n", pid);
 689 | }
 690 | 
 691 | static void menu_mostrar_opciones(void) {
 692 |     printf("\n1. Agregar proceso\n");
 693 |     printf("2. Liberar proceso\n");
 694 |     printf("3. Ver estado\n");
 695 |     printf("4. Salir\n");
 696 |     printf("Seleccione: ");
 697 | }
 698 | 
 699 | void modo_menu(Sistema *s) {
 700 |     int opcion;
 701 |     char linea[128];
 702 |     int pid, bloques;
 703 |     char nombre[MAX_NOMBRE];
 704 | 
 705 |     do {
 706 |         mostrar_estado(s);
 707 |         menu_mostrar_opciones();
 708 | 
 709 |         if (fgets(linea, sizeof(linea), stdin) == NULL) break;
 710 |         opcion = atoi(linea);
 711 | 
 712 |         switch (opcion) {
 713 |             case 1:
 714 |                 if (s->num_procesos >= MAX_PROCESOS) {
 715 |                     printf("[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 716 |                     break;
 717 |                 }
 718 |                 printf("PID: ");
 719 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 720 |                 pid = atoi(linea);
 721 |                 if (pid <= 0) { printf("[!] PID invalido.\n"); break; }
 722 |                 if (buscar_proceso(s, pid) != -1) {
 723 |                     printf("[!] Ya existe un proceso con PID %d.\n", pid);
 724 |                     break;
 725 |                 }
 726 |                 printf("Nombre: ");
 727 |                 if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
 728 |                 nombre[strcspn(nombre, "\n")] = '\0';
 729 |                 printf("Bloques (>=1): ");
 730 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 731 |                 bloques = atoi(linea);
 732 |                 switch (agregar_proceso(s, pid, nombre, bloques)) {
 733 |                     case -1: printf("[!] Cola llena.\n"); break;
 734 |                     case -2: printf("[!] PID duplicado.\n"); break;
 735 |                     case -3: printf("[!] Bloques invalidos.\n"); break;
 736 |                     default: printf("[+] Proceso '%s' agregado.\n", nombre); break;
 737 |                 }
 738 |                 break;
 739 | 
 740 |             case 2:
 741 |                 if (s->num_procesos == 0) {
 742 |                     printf("[!] No hay procesos activos.\n");
 743 |                     break;
 744 |                 }
 745 |                 printf("PID a finalizar: ");
 746 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 747 |                 pid = atoi(linea);
 748 |                 if (liberar_proceso(s, pid) == -1)
 749 |                     printf("[!] No se encontro proceso con PID %d.\n", pid);
 750 |                 break;
 751 | 
 752 |             case 3:
 753 |                 break;
 754 | 
 755 |             case 4:
 756 |                 printf("Saliendo del menu...\n");
 757 |                 break;
 758 | 
 759 |             default:
 760 |                 printf("[!] Opcion invalida.\n");
 761 |                 break;
 762 |         }
 763 |     } while (opcion != 4);
 764 | }
 765 | 
 766 | void modo_auto(Sistema *s) {
 767 |     printf("\n>>> MODO AUTOMATICO - Demostracion de paginacion <<<\n");
 768 |     usleep(800000);
 769 | 
 770 |     printf("\n[1] Creando procesos...\n");
 771 |     agregar_proceso(s, 100, "navegador", 5);
 772 |     mostrar_estado(s);
 773 |     usleep(1200000);
 774 |     agregar_proceso(s, 200, "editor", 3);
 775 |     mostrar_estado(s);
 776 |     usleep(1200000);
 777 |     agregar_proceso(s, 300, "terminal", 4);
 778 |     mostrar_estado(s);
 779 |     usleep(1200000);
 780 | 
 781 |     printf("\n[2] Agregando mas procesos...\n");
 782 |     agregar_proceso(s, 400, "servidor", 3);
 783 |     mostrar_estado(s);
 784 |     usleep(1200000);
 785 |     agregar_proceso(s, 500, "compilador", 2);
 786 |     mostrar_estado(s);
 787 |     usleep(1200000);
 788 | 
 789 |     printf("\n[3] Liberando proceso 'editor' (PID 200)...\n");
 790 |     liberar_proceso(s, 200);
 791 |     mostrar_estado(s);
 792 |     usleep(1200000);
 793 | 
 794 |     printf("\n[4] Liberando 'terminal' (PID 300) y creando 'juego' (PID 600)...\n");
 795 |     liberar_proceso(s, 300);
 796 |     agregar_proceso(s, 600, "juego", 6);
 797 |     mostrar_estado(s);
 798 |     usleep(1200000);
 799 | 
 800 |     printf("\n[5] Intentando crear proceso que excede la memoria disponible...\n");
 801 |     agregar_proceso(s, 700, "gigante", 15);
 802 |     mostrar_estado(s);
 803 |     usleep(1200000);
 804 | 
 805 |     printf("\n[6] Liberando todos los procesos...\n");
 806 |     liberar_proceso(s, 100);
 807 |     liberar_proceso(s, 400);
 808 |     liberar_proceso(s, 500);
 809 |     liberar_proceso(s, 600);
 810 |     liberar_proceso(s, 700);
 811 |     mostrar_estado(s);
 812 | 
 813 |     printf(">>> DEMO COMPLETADA <<<\n");
 814 | }
 815 | 
 816 | /* ----------------------------------------------------------------
 817 |  *  Carga real de binarios (modo 5)
 818 |  * ---------------------------------------------------------------- */
 819 | 
 820 | static double ahora_segundos(void) {
 821 |     struct timespec ts;
 822 | 
 823 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
 824 |         return 0.0;
 825 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
 826 | }
 827 | 
 828 | static unsigned int duracion_aleatoria(void) {
 829 |     return (unsigned int)(TICK_MIN + (rand() % (TICK_MAX - TICK_MIN + 1)));
 830 | }
 831 | 
 832 | static int es_ejecutable(const char *ruta) {
 833 |     struct stat st;
 834 | 
 835 |     if (stat(ruta, &st) != 0 || !S_ISREG(st.st_mode))
 836 |         return 0;
 837 |     if (access(ruta, X_OK) != 0)
 838 |         return 0;
 839 |     return 1;
 840 | }
 841 | 
 842 | /* Valida la cabecera ELF; devuelve el fd abierto o -1 */
 843 | static int validar_elf(const char *ruta, size_t *tamano) {
 844 |     unsigned char ident[EI_NIDENT];
 845 |     struct stat st;
 846 |     int fd;
 847 | 
 848 |     fd = open(ruta, O_RDONLY);
 849 |     if (fd < 0) {
 850 |         perror("open");
 851 |         return -1;
 852 |     }
 853 |     if (fstat(fd, &st) != 0) {
 854 |         perror("fstat");
 855 |         close(fd);
 856 |         return -1;
 857 |     }
 858 |     if (st.st_size < (off_t)sizeof(Elf64_Ehdr)) {
 859 |         printf("[!] '%s' es demasiado pequeno para ser un ELF.\n", ruta);
 860 |         close(fd);
 861 |         return -1;
 862 |     }
 863 |     if (read(fd, ident, EI_NIDENT) != EI_NIDENT) {
 864 |         perror("read");
 865 |         close(fd);
 866 |         return -1;
 867 |     }
 868 |     if (ident[EI_MAG0] != ELFMAG0 || ident[EI_MAG1] != ELFMAG1 ||
 869 |         ident[EI_MAG2] != ELFMAG2 || ident[EI_MAG3] != ELFMAG3) {
 870 |         printf("[!] '%s' no es un ejecutable ELF valido.\n", ruta);
 871 |         close(fd);
 872 |         return -1;
 873 |     }
 874 |     if (lseek(fd, 0, SEEK_SET) < 0) {
 875 |         perror("lseek");
 876 |         close(fd);
 877 |         return -1;
 878 |     }
 879 |     *tamano = (size_t)st.st_size;
 880 |     return fd;
 881 | }
 882 | 
 883 | /* Copia una pagina del ELF al marco y registra la entrada de pagina */
 884 | static int cargar_pagina(Sistema *s, int idx, int fd, int pagina, int marco) {
 885 |     unsigned char *destino = s->memoria + (size_t)marco * PAGINA_BYTES;
 886 |     ssize_t leidos = pread(fd, destino, PAGINA_BYTES, (off_t)pagina * PAGINA_BYTES);
 887 | 
 888 |     if (leidos < 0) {
 889 |         perror("pread");
 890 |         return -1;
 891 |     }
 892 |     memset(destino + leidos, 0, (size_t)(PAGINA_BYTES - leidos));
 893 |     s->offset[marco] = (size_t)pagina * PAGINA_BYTES;
 894 |     s->bytes[marco] = (size_t)leidos;
 895 |     if (insertar_entrada_pagina(s, idx, pagina, marco) != 0)
 896 |         return -1;
 897 | 
 898 |     printf("  [+] marco %3d  <- %s  pagina %d  offset %8zu  %zu bytes\n",
 899 |            marco, s->procesos[idx].nombre, pagina, s->offset[marco], s->bytes[marco]);
 900 |     return 0;
 901 | }
 902 | 
 903 | /* Copia las paginas pendientes de un proceso real (carga atomica: todas) */
 904 | static int cargar_pendientes(Sistema *s, int idx) {
 905 |     Proceso *p = &s->procesos[idx];
 906 |     int fd;
 907 | 
 908 |     if (p->ruta[0] == '\0')
 909 |         return 0;
 910 |     fd = open(p->ruta, O_RDONLY);
 911 |     if (fd < 0)
 912 |         return -1;
 913 | 
 914 |     while (p->bloques_cargados < p->bloques_total) {
 915 |         int libre = buscar_marco_libre(s);
 916 |         if (libre < 0)
 917 |             break;
 918 |         if (cargar_pagina(s, idx, fd, p->bloques_cargados, libre) != 0)
 919 |             break;
 920 |     }
 921 |     close(fd);
 922 |     return p->bloques_cargados;
 923 | }
 924 | 
 925 | /* Registra el proceso real y copia todas sus paginas desde el fd */
 926 | static int agregar_proceso_real(Sistema *s, const char *ruta, int pid,
 927 |                                 int paginas, size_t tamano, int fd, int ticks) {
 928 |     int idx = buscar_slot_libre(s);
 929 |     Proceso *p;
 930 |     const char *nombre;
 931 |     int i;
 932 | 
 933 |     if (idx < 0)
 934 |         return -1;
 935 | 
 936 |     nombre = strrchr(ruta, '/');
 937 |     nombre = (nombre != NULL) ? nombre + 1 : ruta;
 938 | 
 939 |     p = &s->procesos[idx];
 940 |     p->pid = pid;
 941 |     strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
 942 |     p->nombre[MAX_NOMBRE - 1] = '\0';
 943 |     p->bloques_total = paginas;
 944 |     p->bloques_cargados = 0;
 945 |     strncpy(p->ruta, ruta, MAX_RUTA - 1);
 946 |     p->ruta[MAX_RUTA - 1] = '\0';
 947 |     p->tamano_bytes = tamano;
 948 |     p->tabla_paginas = NULL;
 949 |     p->inicio_seg = ahora_segundos();
 950 |     p->tiempo_real = 0.0;
 951 |     p->terminado = 0;
 952 |     p->ticks_iniciales = ticks;
 953 |     p->ticks_restantes = ticks;
 954 |     p->activo = 1;
 955 |     s->num_procesos++;
 956 | 
 957 |     for (i = 0; i < paginas; i++) {
 958 |         int marco = buscar_marco_libre(s);
 959 |         if (marco < 0 || cargar_pagina(s, idx, fd, i, marco) != 0)
 960 |             break;
 961 |     }
 962 |     return 0;
 963 | }
 964 | 
 965 | /* Divide una linea en tokens */
 966 | static int dividir_comandos(char *linea, char **argv, int max) {
 967 |     int n = 0;
 968 |     char *p = linea;
 969 | 
 970 |     while (*p != '\0' && n < max - 1) {
 971 |         while (*p == ' ' || *p == '\t')
 972 |             p++;
 973 |         if (*p == '\0')
 974 |             break;
 975 |         argv[n++] = p;
 976 |         while (*p != '\0' && *p != ' ' && *p != '\t')
 977 |             p++;
 978 |         if (*p != '\0')
 979 |             *p++ = '\0';
 980 |     }
 981 |     argv[n] = NULL;
 982 |     return n;
 983 | }
 984 | 
 985 | /* Lanza un ELF real con execv y carga sus paginas en marcos fisicos */
 986 | static int ejecutar_binario(Sistema *s, int argc, char **argv, int start) {
 987 |     char *args[MAX_ARGS];
 988 |     char *ruta;
 989 |     size_t tamano = 0;
 990 |     int paginas, fd, nargs = 0;
 991 |     int ticks;
 992 |     pid_t hijo;
 993 | 
 994 |     if (start >= argc) {
 995 |         printf("[!] Uso: e <ruta> [argumentos...]\n");
 996 |         return -1;
 997 |     }
 998 |     ruta = argv[start];
 999 |     if (!es_ejecutable(ruta)) {
1000 |         printf("[!] '%s' no es un archivo ejecutable valido.\n", ruta);
1001 |         return -1;
1002 |     }
1003 | 
1004 |     fd = validar_elf(ruta, &tamano);
1005 |     if (fd < 0)
1006 |         return -1;
1007 | 
1008 |     paginas = (int)((tamano + PAGINA_BYTES - 1) / PAGINA_BYTES);
1009 |     if (paginas < 1)
1010 |         paginas = 1;
1011 | 
1012 |     if (paginas > contar_marcos_libres(s)) {
1013 |         printf("[!] Memoria insuficiente para '%s': necesita %d paginas, hay %d marcos libres.\n",
1014 |                ruta, paginas, contar_marcos_libres(s));
1015 |         close(fd);
1016 |         return -1;
1017 |     }
1018 |     if (buscar_slot_libre(s) < 0) {
1019 |         printf("[!] Limite de procesos simultaneos alcanzado (%d).\n", MAX_PROCESOS);
1020 |         close(fd);
1021 |         return -1;
1022 |     }
1023 | 
1024 |     while (start + nargs < argc && nargs < MAX_ARGS - 1) {
1025 |         args[nargs] = argv[start + nargs];
1026 |         nargs++;
1027 |     }
1028 |     args[nargs] = NULL;
1029 |     ticks = (int)duracion_aleatoria();
1030 | 
1031 |     hijo = fork();
1032 |     if (hijo < 0) {
1033 |         perror("fork");
1034 |         close(fd);
1035 |         return -1;
1036 |     }
1037 |     if (hijo == 0) {
1038 |         close(fd);
1039 |         execv(ruta, args);
1040 |         perror("execv");
1041 |         _exit(127);
1042 |     }
1043 | 
1044 |     if (agregar_proceso_real(s, ruta, (int)hijo, paginas, tamano, fd, ticks) != 0) {
1045 |         close(fd);
1046 |         kill(hijo, SIGTERM);
1047 |         waitpid(hijo, NULL, 0);
1048 |         printf("[!] No se pudo registrar '%s'.\n", ruta);
1049 |         return -1;
1050 |     }
1051 |     close(fd);
1052 | 
1053 |     printf("[+] Proceso [%c] (PID %d) cargado: '%s' (%zu bytes -> %d paginas, vida %d ticks)\n",
1054 |            s->procesos[buscar_proceso(s, (int)hijo)].etiqueta, (int)hijo,
1055 |            ruta, tamano, paginas, ticks);
1056 |     return 0;
1057 | }
1058 | 
1059 | /* Recolecta hijos reales y anota su tiempo real */
1060 | static int reapear_hijos(Sistema *s) {
1061 |     int estado, idx, cambios = 0;
1062 |     pid_t pid;
1063 | 
1064 |     while ((pid = waitpid(-1, &estado, WNOHANG)) > 0) {
1065 |         idx = buscar_proceso(s, (int)pid);
1066 |         if (idx >= 0) {
1067 |             s->procesos[idx].terminado = 1;
1068 |             s->procesos[idx].tiempo_real = ahora_segundos() - s->procesos[idx].inicio_seg;
1069 |             cambios = 1;
1070 |         }
1071 |     }
1072 |     return cambios;
1073 | }
1074 | 
1075 | /* Descuenta un tick a todos los procesos; libera los que llegan a cero */
1076 | static void procesar_tick(Sistema *s) {
1077 |     int i;
1078 | 
1079 |     tick_global++;
1080 |     printf("\n[RELOJ] Tick #%d completado (%d segundos transcurridos)...\n",
1081 |            tick_global, DURACION_TICK);
1082 | 
1083 |     for (i = 0; i < MAX_PROCESOS; i++) {
1084 |         Proceso *p = &s->procesos[i];
1085 |         if (!p->activo)
1086 |             continue;
1087 |         p->ticks_restantes--;
1088 |         if (p->ticks_restantes <= 0) {
1089 |             if (!p->terminado && p->pid > 0) {
1090 |                 kill((pid_t)p->pid, SIGTERM);
1091 |                 waitpid((pid_t)p->pid, NULL, 0);
1092 |             }
1093 |             liberar_slot(s, i);
1094 |         }
1095 |     }
1096 | }
1097 | 
1098 | /* Termina hijos reales y limpia todos los marcos */
1099 | static void terminar_todos(Sistema *s) {
1100 |     int i;
1101 | 
1102 |     for (i = 0; i < MAX_PROCESOS; i++) {
1103 |         if (s->procesos[i].activo && s->procesos[i].pid > 0) {
1104 |             kill((pid_t)s->procesos[i].pid, SIGTERM);
1105 |             waitpid((pid_t)s->procesos[i].pid, NULL, 0);
1106 |         }
1107 |     }
1108 |     sistema_limpiar(s);
1109 |     printf("[OK] Procesos terminados, tablas de paginas y marcos liberados.\n");
1110 | }
1111 | 
1112 | /* Resuelve un nombre desde $PATH (o usa la ruta tal cual) y lo lanza */
1113 | static void lanzar_token(Sistema *s, const char *token) {
1114 |     const char *ruta = token;
1115 |     char *args[2];
1116 | 
1117 |     if (strchr(token, '/') == NULL) {
1118 |         if (es_builtin(token)) {
1119 |             printf("[!] '%s' es un comando interno del shell, no tiene ejecutable en disco.\n",
1120 |                    token);
1121 |             return;
1122 |         }
1123 |         ruta = resolver_comando(&catalogo, token);
1124 |         if (ruta == NULL) {
1125 |             printf("[!] No encontrado en $PATH: %s\n", token);
1126 |             return;
1127 |         }
1128 |     }
1129 |     args[0] = (char *)ruta;
1130 |     args[1] = NULL;
1131 |     ejecutar_binario(s, 1, args, 0);
1132 | }
1133 | 
1134 | void modo_fork(Sistema *s, int argc, char **argv) {
1135 |     char linea[512];
1136 |     char *args[MAX_ARGS];
1137 |     fd_set rfds;
1138 |     struct timeval tv;
1139 |     int listo, i;
1140 | 
1141 |     configurar_senales();
1142 |     inicializar_catalogo(&catalogo);
1143 |     srand((unsigned int)time(NULL) ^ (unsigned int)getpid());
1144 | 
1145 |     for (i = 2; i < argc && !terminar_simulacion; i++)
1146 |         ejecutar_binario(s, argc, argv, i);
1147 | 
1148 |     printf("\n=== MODO 5: CARGA REAL DE BINARIOS (tick cada %d s) ===\n", DURACION_TICK);
1149 |     printf("Comandos:\n");
1150 |     printf("  ls, cat, ...     cargar por nombre (se resuelve en $PATH)\n");
1151 |     printf("  e <ruta|nombre>  cargar y ejecutar un ELF\n");
1152 |     printf("  bin <nombre>     mostrar todas las rutas del catalogo\n");
1153 |     printf("  v <marco>        volcar 64 bytes de un marco\n");
1154 |     printf("  l / mapa         mostrar el estado\n");
1155 |     printf("  t               terminar todos los procesos\n");
1156 |     printf("  q / salir       salir\n\n");
1157 | 
1158 |     imprimir_mapa_memoria(s);
1159 |     printf("Carga en caliente activa > ");
1160 |     fflush(stdout);
1161 | 
1162 |     while (!terminar_simulacion) {
1163 |         FD_ZERO(&rfds);
1164 |         FD_SET(STDIN_FILENO, &rfds);
1165 |         tv.tv_sec = DURACION_TICK;
1166 |         tv.tv_usec = 0;
1167 | 
1168 |         listo = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
1169 |         if (listo < 0) {
1170 |             if (errno == EINTR)
1171 |                 break;
1172 |             perror("select");
1173 |             break;
1174 |         }
1175 |         if (listo == 0) {
1176 |             procesar_tick(s);
1177 |             imprimir_mapa_memoria(s);
1178 |             if (!terminar_simulacion) {
1179 |                 printf("Carga en caliente activa > ");
1180 |                 fflush(stdout);
1181 |             }
1182 |             continue;
1183 |         }
1184 | 
1185 |         if (fgets(linea, sizeof(linea), stdin) == NULL) {
1186 |             terminar_simulacion = 1;
1187 |             break;
1188 |         }
1189 |         linea[strcspn(linea, "\r\n")] = '\0';
1190 | 
1191 |         if (strcmp(linea, "q") == 0 || strcmp(linea, "salir") == 0 ||
1192 |             strcmp(linea, "exit") == 0) {
1193 |             terminar_simulacion = 1;
1194 |         } else if (strcmp(linea, "t") == 0) {
1195 |             terminar_todos(s);
1196 |             imprimir_mapa_memoria(s);
1197 |         } else if (strcmp(linea, "l") == 0 || strcmp(linea, "mapa") == 0 || linea[0] == '\0') {
1198 |             imprimir_mapa_memoria(s);
1199 |         } else if (linea[0] == 'v' || linea[0] == 'V') {
1200 |             mostrar_marco(s, atoi(linea + 1));
1201 |         } else if (linea[0] == 'e' || linea[0] == 'E') {
1202 |             int n = dividir_comandos(linea + 1, args, MAX_ARGS);
1203 |             if (n < 1)
1204 |                 printf("[!] Uso: e <ruta_o_nombre> [argumentos...]\n");
1205 |             else {
1206 |                 for (i = 0; i < n && !terminar_simulacion; i++)
1207 |                     lanzar_token(s, args[i]);
1208 |             }
1209 |             imprimir_mapa_memoria(s);
1210 |         } else if (strncmp(linea, "bin", 3) == 0 &&
1211 |                    (linea[3] == ' ' || linea[3] == '\0')) {
1212 |             int n = dividir_comandos(linea + 3, args, MAX_ARGS);
1213 |             if (n < 1)
1214 |                 printf("[!] Uso: bin <nombre>\n");
1215 |             else {
1216 |                 for (i = 0; i < n; i++)
1217 |                     listar_coincidencias(&catalogo, args[i]);
1218 |             }
1219 |         } else {
1220 |             /* Nombres de comando o rutas, varios por linea */
1221 |             int n = dividir_comandos(linea, args, MAX_ARGS);
1222 |             for (i = 0; i < n && !terminar_simulacion; i++)
1223 |                 lanzar_token(s, args[i]);
1224 |             imprimir_mapa_memoria(s);
1225 |         }
1226 | 
1227 |         reapear_hijos(s);
1228 |         if (!terminar_simulacion) {
1229 |             printf("Carga en caliente activa > ");
1230 |             fflush(stdout);
1231 |         }
1232 |     }
1233 | 
1234 |     terminar_todos(s);
1235 |     printf("Saliendo del modo fork. Simulacion finalizada sin fugas de memoria.\n");
1236 | }
1237 | 
1238 | void uso(const char *prog) {
1239 |     fprintf(stderr,
1240 |         "Uso: %s <opcion> [rutas...]\n\n"
1241 |         "Opciones:\n"
1242 |         "  1   Crear nuevo proceso (PID, nombre, bloques)\n"
1243 |         "  2   Finalizar proceso (PID)\n"
1244 |         "  3   Demostracion automatica\n"
1245 |         "  4   Menu interactivo\n"
1246 |         "  5   Cargar y ejecutar ELF reales (tick cada %d s)\n"
1247 |         "\n"
1248 |         "Ejemplo: %s 5 /bin/ls /bin/true\n"
1249 |         "Dentro del modo 5: ls, cd, bin ls, e /bin/sleep 5, mapa, v 0, t, q\n",
1250 |         prog, DURACION_TICK, prog);
1251 | }
1252 | 
1253 | int main(int argc, char **argv) {
1254 |     Sistema s;
1255 | 
1256 |     if (argc < 2) {
1257 |         uso(argv[0]);
1258 |         return 1;
1259 |     }
1260 | 
1261 |     sistema_init(&s);
1262 | 
1263 |     switch (atoi(argv[1])) {
1264 |         case 1:
1265 |             mostrar_estado(&s);
1266 |             modo_crear(&s);
1267 |             mostrar_estado(&s);
1268 |             break;
1269 |         case 2:
1270 |             mostrar_estado(&s);
1271 |             modo_liberar(&s);
1272 |             mostrar_estado(&s);
1273 |             break;
1274 |         case 3:
1275 |             modo_auto(&s);
1276 |             break;
1277 |         case 4:
1278 |             modo_menu(&s);
1279 |             break;
1280 |         case 5:
1281 |             modo_fork(&s, argc, argv);
1282 |             break;
1283 |         default:
1284 |             uso(argv[0]);
1285 |             sistema_destruir(&s);
1286 |             return 1;
1287 |     }
1288 | 
1289 |     sistema_destruir(&s);
1290 |     return 0;
1291 | }

```

## 2. Funciones propias

Las 47 funciones definidas en el archivo, en orden de aparicion. El numero entre parentesis es la linea de inicio en el bloque anterior.

### `static void manejador_sigint(int sig)` (linea 107)


- Proposito: Manejador de la señal SIGINT: marca la bandera global de terminación sin llamar a funciones inseguras desde el contexto de señal.
- Parametros: `sig`: número de señal recibido; se descarta con `(void)sig`.
- Retorno: `void`.
- Papel concreto: Asigna `terminar_simulacion = 1` (tipo `volatile sig_atomic_t`); el bucle de `select` de `modo_fork` observa la bandera y sale con limpieza.

### `static void configurar_senales(void)` (linea 112)


- Proposito: Instala el manejador de SIGINT con `sigaction`.
- Parametros: Sin parámetros.
- Retorno: `void`; termina con `exit(1)` si `sigaction` falla.
- Papel concreto: Rellena `struct sigaction` con `memset`, asigna `sa_handler = manejador_sigint`, vacía la máscara con `sigemptyset` y deja `sa_flags = 0` (sin `SA_RESTART`) para que `select` se interrumpa de inmediato.

### `static int catalogo_tiene(const Catalogo *cat, const char *nombre)` (linea 127)

- Proposito: Comprobar si un nombre ya fue indexado en el catalogo, conservando el primer `match` en orden de `$PATH` (la ruta que `execv` elegiria).
- Parametros: `cat`: puntero constante al catalogo; `nombre`: nombre del ejecutable buscado.
- Retorno: `int`: `1` si el nombre ya existe en el catalogo, `0` si no.
- Papel concreto: recorre `cat->entradas[0..total)` con `strcmp` y lo invoca `inicializar_catalogo` antes de aceptar cada entrada de `readdir`; por eso gana la primera aparicion del nombre en `$PATH`.


### `static int archivo_es_elf(const char *ruta)` (linea 138)

- Proposito: Leer los 4 bytes magicos de un archivo para evitar indexar scripts u otros ejecutables no ELF.
- Parametros: `ruta`: cadena con la ruta completa al archivo candidato.
- Retorno: `int`: `1` si los cuatro bytes son `ELFMAG0..ELFMAG3`, `0` si no se puede abrir, leer o no coincide.
- Papel concreto: abre con `open(O_RDONLY)`, lee 4 bytes con `read`, cierra con `close` y compara la magia; `inicializar_catalogo` lo usa junto a `S_ISREG` y `access(X_OK)` como filtro de entrada al catalogo.


### `static void inicializar_catalogo(Catalogo *cat)` (linea 154)

- Proposito: Construir el catalogo automatico de ejecutables ELF de los directorios de `$PATH`.
- Parametros: `cat`: puntero al catalogo global que se rellena (se ponen a cero `total` y `directorios`).
- Retorno: `void`; al terminar imprime `[+] Catalogo: N ejecutables ELF en M directorios de $PATH`.
- Papel concreto: lee `getenv("PATH")` (con respaldo `/bin:/usr/bin`), copia la cadena en `copia_path[4096]` y la recorre con `strtok_r(..., ":", &saveptr)`; por cada directorio usa `opendir`/`readdir`, omite `.` y `..`, descarta duplicados con `catalogo_tiene`, exige `S_ISREG`, `access(X_OK)` y magia ELF, y guarda `nombre -> ruta` con `snprintf` hasta `MAX_CATALOGO` entradas. Cierra cada directorio con `closedir`.


### `static const char *resolver_comando(const Catalogo *cat, const char *nombre)` (linea 209)

- Proposito: Resolver un nombre suelto a la primera ruta completa del catalogo.
- Parametros: `cat`: puntero constante al catalogo; `nombre`: nombre del comando tecleado.
- Retorno: `const char *`: puntero a la ruta del catalogo, o `NULL` si el nombre no esta indexado.
- Papel concreto: recorre el catalogo en orden y devuelve `cat->entradas[i].ruta` del primer `strcmp` igual; `lanzar_token` lo usa para convertir `ls` en `/usr/bin/ls` antes de llamar a `ejecutar_binario`.


### `static void listar_coincidencias(const Catalogo *cat, const char *nombre)` (linea 220)

- Proposito: Mostrar todas las rutas del catalogo asociadas a un nombre y su conteo.
- Parametros: `cat`: puntero constante al catalogo; `nombre`: nombre consultado por el comando `bin`.
- Retorno: `void`; imprime `[!] No encontrado en $PATH: ...` si no hay coincidencias o `  N ruta(s) encontrada(s).` si las hay.
- Papel concreto: implementa `bin <nombre>` en `modo_fork`; como el catalogo conserva solo el primer `match`, la corrida documentada muestra una sola ruta para `bin ls`.


### `static int es_builtin(const char *nombre)` (linea 236)

- Proposito: Reconocer comandos internos del shell que no tienen ejecutable en disco.
- Parametros: `nombre`: token tecleado por el usuario.
- Retorno: `int`: `1` si pertenece a la lista, `0` en caso contrario.
- Papel concreto: compara contra la tabla estatica `cd`, `alias`, `export`, `source`, `history`, `jobs`, `fg`, `bg`, `wait`, `read`, `set`, `shift`, `trap`, `umask`, `unset`, `times`, `exit`, `salir`; `lanzar_token` avisa `[!] 'cd' es un comando interno del shell, no tiene ejecutable en disco.` en vez de buscarlo en el catalogo.


### `static void sistema_init(Sistema *s)` (linea 251)


- Proposito: Inicializa por completo el estado del simulador y reserva la memoria física.
- Parametros: `s`: puntero al `Sistema` que se inicializa.
- Retorno: `void`; termina con `exit(1)` si `calloc` falla.
- Papel concreto: Marca los 256 marcos como libres (`-1`), `offset`/`bytes` en cero, `pagina_virtual` en `-1` y `etiqueta` en `'.'`; prepara las 26 ranuras (`'A'`..`'Z'`) con `tabla_paginas = NULL`; fija `num_procesos = 0`, reserva `256 * 4096` bytes (1 MiB) con `calloc` y reinicia `tick_global` y `terminar_simulacion`.

### `static void sistema_limpiar(Sistema *s)` (linea 278)


- Proposito: Reinicia marcos y procesos conservando el buffer físico ya reservado.
- Parametros: `s`: puntero al `Sistema` que se limpia.
- Retorno: `void`.
- Papel concreto: Llama a `liberar_slot` para las 26 ranuras (libera tablas de páginas), devuelve los arreglos de metadatos a su estado inicial y hace `memset` de todo el buffer a cero.

### `static void sistema_destruir(Sistema *s)` (linea 294)


- Proposito: Libera el buffer físico al finalizar el programa.
- Parametros: `s`: puntero al `Sistema` cuyo buffer se libera.
- Retorno: `void`.
- Papel concreto: Ejecuta `free(s->memoria)` y deja el puntero en `NULL`; lo invoca `main` tanto en la salida normal como en la opción inválida.

### `static int contar_marcos_libres(const Sistema *s)` (linea 300)


- Proposito: Cuenta los marcos disponibles antes de aceptar un binario.
- Parametros: `s`: puntero constante al `Sistema`.
- Retorno: `int`: cantidad de marcos con `marcos[i] == -1`.
- Papel concreto: Es la base de la carga atómica: `ejecutar_binario` compara este valor con las páginas requeridas y rechaza el proceso antes de hacer `fork` si no alcanzan.

### `static int buscar_marco_libre(const Sistema *s)` (linea 315)


- Proposito: Localiza el primer marco libre (política first-fit).
- Parametros: `s`: puntero constante al `Sistema`.
- Retorno: `int`: índice del primer marco libre, o `-1` si no hay ninguno.
- Papel concreto: Lo usan `asignar_marco_simulado`, `cargar_pendientes` y `agregar_proceso_real` para asignar páginas sucesivas.

### `static int insertar_entrada_pagina(Sistema *s, int idx, int pagina, int marco)` (linea 324)


- Proposito: Agrega una entrada página virtual → marco físico a la tabla de páginas del proceso.
- Parametros: `s`: sistema con los marcos; `idx`: ranura del proceso; `pagina`: número de página virtual; `marco`: marco físico asignado.
- Retorno: `int`: `0` al insertar, `-1` si falla `malloc`.
- Papel concreto: Recorre la lista enlazada hasta el final, reserva un `EntradaPagina` con `malloc`, registra `marcos[marco] = pid`, `pagina_virtual`, `etiqueta` del dueño e incrementa `bloques_cargados`.

### `static void liberar_tabla_paginas(Sistema *s, int idx)` (linea 348)


- Proposito: Destruye la tabla de páginas de un proceso y devuelve todos sus marcos.
- Parametros: `s`: sistema; `idx`: ranura cuyo mapa se libera.
- Retorno: `void`.
- Papel concreto: Para cada entrada, hace `memset` de los 4096 bytes del marco, restaura `-1`/`0`/`'.'` en los metadatos, libera el nodo con `free` y al final deja `tabla_paginas = NULL` y `bloques_cargados = 0`.

### `static int asignar_marco_simulado(Sistema *s, int idx)` (linea 372)


- Proposito: Asigna un marco a un proceso simulado sin archivo que copiar.
- Parametros: `s`: sistema; `idx`: ranura del proceso simulado.
- Retorno: `int`: `0` si se asignó, `-1` si no hay marcos libres o falla la inserción.
- Papel concreto: Toma el primer marco libre, lo pone a cero e inserta la entrada de página con número `bloques_cargados`.

### `static void asignar_memoria(Sistema *s)` (linea 383)


- Proposito: Aplica first-fit a los procesos simulados de los modos 1–4.
- Parametros: `s`: sistema con la cola de procesos.
- Retorno: `void`; modifica `marcos` y `bloques_cargados`.
- Papel concreto: Recorre las 26 ranuras, omite las que tienen `ruta[0] != '\0'` (procesos reales) y completa sus bloques llamando a `asignar_marco_simulado` hasta agotar los marcos.

### `static int buscar_proceso(const Sistema *s, int pid)` (linea 398)


- Proposito: Busca la ranura de un PID activo.
- Parametros: `s`: puntero constante al sistema; `pid`: identificador buscado.
- Retorno: `int`: índice de la ranura, o `-1` si no existe.
- Papel concreto: Se usa para detectar PID duplicados, localizar el proceso al liberarlo, registrar el hijo real y anotar su tiempo al reapearlo.

### `static int buscar_slot_libre(const Sistema *s)` (linea 408)


- Proposito: Busca una ranura libre entre las 26 disponibles.
- Parametros: `s`: puntero constante al sistema.
- Retorno: `int`: índice de la primera ranura inactiva, o `-1` si las 26 están ocupadas.
- Papel concreto: Predetermina el rechazo por límite de procesos tanto en `agregar_proceso` como en `ejecutar_binario`.

### `static void barra_progreso(int restantes, int iniciales, char *buf, size_t tam)` (linea 421)


- Proposito: Construye la barra visual de ticks restantes para el mapa.
- Parametros: `restantes`: ticks que quedan; `iniciales`: vida asignada; `buf`: destino; `tam`: tamaño del destino.
- Retorno: `void`; escribe una cadena terminada en NUL.
- Papel concreto: Genera 20 caracteres: `'#'` en proporción a `restantes / iniciales` y `'-'` para el resto; se muestra como `[##################--]`.

### `static void imprimir_mapa_memoria(const Sistema *s)` (linea 434)


- Proposito: Dibuja el mapa 16×16 de los 256 marcos y el estado de vida de los procesos.
- Parametros: `s`: puntero constante al sistema.
- Retorno: `void`.
- Papel concreto: Imprime el encabezado con `TICK #`, marcos ocupados y porcentaje, la cuadrícula con la etiqueta de cada marco y, para cada proceso activo, PID, páginas, barra de ticks, tiempo real, nombre y ruta.

### `static void mostrar_estado(const Sistema *s)` (linea 476)


- Proposito: Muestra la vista clásica de los modos 1–4.
- Parametros: `s`: puntero constante al sistema.
- Retorno: `void`.
- Papel concreto: Lista los 256 marcos en una línea con colores ANSI y una tabla `Slot | Etq | Nombre | Bloques | Cargados | Estado` con los estados EN MEMORIA, PARCIALMENTE CARGADO o EN ESPERA.

### `static void mostrar_marco(const Sistema *s, int marco)` (linea 516)


- Proposito: Vuelca por hexadecimal los primeros 64 bytes de un marco ocupado.
- Parametros: `s`: puntero constante al sistema; `marco`: índice del marco.
- Retorno: `void`.
- Papel concreto: Valida el rango y que esté ocupado; muestra PID, etiqueta, página virtual, offset y bytes, y cuatro filas de 16 bytes con su representación ASCII mediante `putchar`.

### `static int agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques)` (linea 547)


- Proposito: Registra un proceso simulado en una ranura libre.
- Parametros: `s`: sistema; `pid`: identificador; `nombre`: etiqueta textual; `bloques`: páginas solicitadas.
- Retorno: `int`: `0` correcto, `-1` cola llena, `-2` PID duplicado, `-3` bloques inválidos.
- Papel concreto: Inicializa todos los campos, fija la vida en `TICK_MIN` ticks, incrementa `num_procesos` y llama a `asignar_memoria`.

### `static void liberar_slot(Sistema *s, int idx)` (linea 579)


- Proposito: Libera una ranura, sus páginas y sus marcos.
- Parametros: `s`: sistema; `idx`: ranura a liberar.
- Retorno: `void`.
- Papel concreto: Llama a `liberar_tabla_paginas`, imprime el mensaje `termino: N marcos liberados`, restaura la etiqueta `'A' + idx`, pone `pid = -1`, `ticks_restantes = 0` y decrementa `num_procesos`.

### `static int liberar_proceso(Sistema *s, int pid)` (linea 599)


- Proposito: Finaliza un proceso por PID y reasigna la memoria liberada.
- Parametros: `s`: sistema; `pid`: proceso a finalizar.
- Retorno: `int`: `0` si se liberó, `-1` si el PID no existe.
- Papel concreto: Llama a `liberar_slot`, vuelve a ejecutar `asignar_memoria` y recarga con `cargar_pendientes` las páginas pendientes de los procesos reales que siguen activos.

### `void modo_crear(Sistema *s)` (linea 615)


- Proposito: Modo 1: creación interactiva de procesos simulados.
- Parametros: `s`: sistema donde se crean los procesos.
- Retorno: `void`.
- Papel concreto: Pide PID, nombre y bloques con `fgets`/`atoi`, valida duplicados y límites, llama a `agregar_proceso`, muestra el estado y repite mientras la respuesta sea `s`/`S`.

### `void modo_liberar(Sistema *s)` (linea 673)


- Proposito: Modo 2: finalización interactiva de un proceso simulado.
- Parametros: `s`: sistema del que se retira el proceso.
- Retorno: `void`.
- Papel concreto: Verifica que haya procesos activos, pide el PID por teclado y delega en `liberar_proceso`, informando si no existe.

### `static void menu_mostrar_opciones(void)` (linea 691)


- Proposito: Imprime las cuatro opciones del menú interactivo.
- Parametros: Sin parámetros.
- Retorno: `void`.
- Papel concreto: Escribe en `stdout` las opciones 1 a 4 y el prompt `Seleccione: `; lo invoca `modo_menu` en cada iteración.

### `void modo_menu(Sistema *s)` (linea 699)


- Proposito: Modo 4: menú interactivo con las operaciones clásicas.
- Parametros: `s`: sistema sobre el que opera el menú.
- Retorno: `void`.
- Papel concreto: Bucle con `mostrar_estado` y `menu_mostrar_opciones`; la opción 1 crea, la 2 libera, la 3 solo vuelve a mostrar y la 4 termina; todas las lecturas usan `fgets` + `atoi`.

### `void modo_auto(Sistema *s)` (linea 766)


- Proposito: Modo 3: demostración automática del ciclo de vida de la paginación.
- Parametros: `s`: sistema donde se ejecuta la demo.
- Retorno: `void`.
- Papel concreto: Crea seis procesos, libera `editor` y `terminal`, intenta un proceso `gigante` de 15 bloques, muestra el estado tras cada paso con pausas de `usleep` y libera todos al final.

### `static double ahora_segundos(void)` (linea 820)


- Proposito: Devuelve el instante actual del reloj monotónico en segundos.
- Parametros: Sin parámetros.
- Retorno: `double`: segundos desde un punto arbitrario, o `0.0` si `clock_gettime` falla.
- Papel concreto: Se usa para sellar `inicio_seg` al registrar un proceso real y para calcular `tiempo_real` al reapear el hijo.

### `static unsigned int duracion_aleatoria(void)` (linea 828)


- Proposito: Elige la vida del proceso real entre `TICK_MIN` y `TICK_MAX` ticks.
- Parametros: Sin parámetros.
- Retorno: `unsigned int`: valor aleatorio entre 10 y 24.
- Papel concreto: Calcula `TICK_MIN + rand() % (TICK_MAX - TICK_MIN + 1)`; ese valor se guarda en `ticks_iniciales` y `ticks_restantes`.

### `static int es_ejecutable(const char *ruta)` (linea 832)


- Proposito: Comprueba que una ruta corresponda a un archivo regular ejecutable.
- Parametros: `ruta`: cadena con la ruta al archivo.
- Retorno: `int`: `1` si es ejecutable, `0` en caso contrario.
- Papel concreto: Combina `stat` + `S_ISREG(st.st_mode)` + `access(ruta, X_OK)` antes de intentar abrir o ejecutar el binario.

### `static int validar_elf(const char *ruta, size_t *tamano)` (linea 843)


- Proposito: Valida que el archivo sea un ELF con cabecera completa y devuelve su descriptor.
- Parametros: `ruta`: archivo a validar; `tamano`: salida donde se escribe el tamaño en bytes.
- Retorno: `int`: descriptor abierto en lectura, o `-1` si falla cualquier comprobación (cerrando el fd).
- Papel concreto: Usa `open`, `fstat`, exige `st_size >= sizeof(Elf64_Ehdr)`, lee `EI_NIDENT` bytes con `read`, compara los cuatro bytes de `ELFMAG`, rebobina con `lseek` y devuelve el fd listo para `pread`.

### `static int cargar_pagina(Sistema *s, int idx, int fd, int pagina, int marco)` (linea 884)


- Proposito: Copia una página del ELF al marco físico y registra su entrada en la tabla.
- Parametros: `s`: sistema; `idx`: ranura; `fd`: descriptor validado; `pagina`: página virtual; `marco`: destino físico.
- Retorno: `int`: `0` al copiar, `-1` si falla `pread` o la inserción.
- Papel concreto: Hace `pread` de `PAGINA_BYTES` en el offset `pagina * PAGINA_BYTES`, rellena el resto con ceros, guarda `offset` y `bytes`, llama a `insertar_entrada_pagina` e imprime la línea `[+] marco ... <- nombre pagina ...`.

### `static int cargar_pendientes(Sistema *s, int idx)` (linea 904)


- Proposito: Carga las páginas que aún faltan de un proceso real.
- Parametros: `s`: sistema; `idx`: ranura del proceso real.
- Retorno: `int`: número de páginas cargadas, o `-1` si no se puede abrir la ruta.
- Papel concreto: Vuelve a abrir `p->ruta` y, mientras `bloques_cargados < bloques_total`, busca un marco libre y delega en `cargar_pagina`; cierra el descriptor al terminar.

### `static int agregar_proceso_real(Sistema *s, const char *ruta, int pid, int paginas, size_t tamano, int fd, int ticks)` (linea 926)


- Proposito: Registra en una ranura el proceso hijo real y copia todas sus páginas desde el fd ya validado.
- Parametros: `s`: sistema; `ruta`: binario; `pid`: PID del hijo; `paginas`: páginas calculadas; `tamano`: bytes del ELF; `fd`: descriptor abierto; `ticks`: vida aleatoria.
- Retorno: `int`: `0` al registrar, `-1` si no hay ranura libre.
- Papel concreto: Extrae el nombre base con `strrchr`, guarda ruta, tamaño y tiempos, activa la ranura y copia las páginas con `cargar_pagina` (una por marco).

### `static int dividir_comandos(char *linea, char **argv, int max)` (linea 966)


- Proposito: Divide una línea de comando en tokens separados por espacios o tabuladores.
- Parametros: `linea`: buffer modificable; `argv`: arreglo de salida; `max`: capacidad máxima.
- Retorno: `int`: cantidad de tokens obtenidos.
- Papel concreto: Escribe terminadores NUL sobre los separadores, respeta `max - 1` argumentos y termina `argv` con `NULL`; permite pasar rutas y argumentos en una sola línea.

### `static int ejecutar_binario(Sistema *s, int argc, char **argv, int start)` (linea 986)


- Proposito: Valida, reserva memoria y lanza un binario ELF real con `fork` + `execv`.
- Parametros: `s`: sistema; `argc`/`argv`: argumentos; `start`: índice del primero usado como ruta.
- Retorno: `int`: `0` si el proceso se lanzó y registró, `-1` ante cualquier error.
- Papel concreto: Comprueba `es_ejecutable` y `validar_elf`, calcula páginas, verifica que existan marcos libres y ranura (carga atómica: sin marcos no hay `fork`), prepara `args`, obtiene `ticks` aleatorios, hace `fork`; el hijo ejecuta `execv` y `_exit(127)`, el padre registra con `agregar_proceso_real` e imprime `[+] Proceso [X] (PID ...) cargado`.

### `static int reapear_hijos(Sistema *s)` (linea 1060)


- Proposito: Recolecta hijos terminados sin bloquear y anota su tiempo real.
- Parametros: `s`: sistema con los procesos reales.
- Retorno: `int`: `1` si hubo cambios, `0` en caso contrario.
- Papel concreto: Bucle con `waitpid(-1, &estado, WNOHANG)`; para cada PID conocido marca `terminado = 1` y calcula `tiempo_real = ahora_segundos() - inicio_seg`.

### `static void procesar_tick(Sistema *s)` (linea 1076)


- Proposito: Hace avanzar el reloj global un tick y descuenta la vida de los procesos.
- Parametros: `s`: sistema cuyos procesos se actualizan.
- Retorno: `void`.
- Papel concreto: Incrementa `tick_global`, imprime `[RELOJ] Tick #N completado (DURACION_TICK segundos transcurridos)`, decrementa `ticks_restantes` de cada ranura activa y, al llegar a cero, envía `SIGTERM`, espera al hijo si hace falta y llama a `liberar_slot`.

### `static void terminar_todos(Sistema *s)` (linea 1099)


- Proposito: Termina todos los hijos reales y limpia por completo las tablas y marcos.
- Parametros: `s`: sistema a vaciar.
- Retorno: `void`.
- Papel concreto: Para cada ranura activa con `pid > 0` envía `SIGTERM` y hace `waitpid`; luego invoca `sistema_limpiar` e imprime `[OK] Procesos terminados, tablas de paginas y marcos liberados.`

### `static void lanzar_token(Sistema *s, const char *token)` (linea 1113)

- Proposito: Resolver y lanzar un token tecleado en el modo 5, por nombre desde `$PATH` o por ruta directa.
- Parametros: `s`: sistema donde se carga el proceso; `token`: nombre o ruta del ejecutable.
- Retorno: `void`; no lanza nada si es builtin o si el nombre no se resuelve.
- Papel concreto: si `strchr(token, '/') == NULL` comprueba `es_builtin` y `resolver_comando` (avisando `No encontrado en $PATH` si hace falta); si el token contiene `/` lo usa tal cual. Prepara `args[0] = ruta`, `args[1] = NULL` y delega en `ejecutar_binario(s, 1, args, 0)`. Es el punto por el que pasan `ls`, `cd`, `noexiste` y las rutas absolutas.

### `void modo_fork(Sistema *s, int argc, char **argv)` (linea 1134)


- Proposito: Modo 5: carga real de ELF con interfaz no bloqueante y reloj de ticks.
- Parametros: `s`: sistema; `argc`/`argv`: binarios iniciales pasados por línea de comandos.
- Retorno: `void`.
- Papel concreto: Instala señales con `configurar_senales`, inicializa `srand`, carga las rutas iniciales, muestra el mapa y entra en un bucle con `select(STDIN_FILENO + 1, ..., DURACION_TICK)`: si expira llama a `procesar_tick`, si hay entrada atiende `e`, `v`, `l`/`mapa`, `t`, `q`/`salir`/`exit` o rutas directas, y al salir ejecuta `terminar_todos`.

### `void uso(const char *prog)` (linea 1238)


- Proposito: Imprime en stderr el uso y la lista de opciones del programa.
- Parametros: `prog`: nombre del ejecutable tal como se invocó.
- Retorno: `void`.
- Papel concreto: Usa `fprintf(stderr, ...)` para documentar las opciones 1–5, el ejemplo con dos binarios y los comandos internos del modo 5.

### `int main(int argc, char **argv)` (linea 1253)


- Proposito: Punto de entrada: valida argumentos, inicializa el sistema y despacha el modo solicitado.
- Parametros: `argc`: número de argumentos; `argv`: vector de argumentos (`argv[1]` es la opción).
- Retorno: `int`: `0` al terminar correctamente, `1` si faltan argumentos o la opción no existe.
- Papel concreto: Sin argumentos imprime `uso` y devuelve `1`; con argumentos llama a `sistema_init`, conmuta sobre `atoi(argv[1])` (1 crear, 2 liberar, 3 auto, 4 menú, 5 fork), muestra `uso` en el caso por defecto y siempre termina con `sistema_destruir`.

## 3. Funciones del sistema

Las 53 funciones, macros y tipos nativos que aparecen en el codigo, en orden alfabetico. Para cada uno se indica cabecera, proposito, parametros, retorno y uso concreto.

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
- Parametros: `TOTAL_FRAMES` elementos de `PAGINA_BYTES` bytes.
- Retorno: `void *`: puntero al bloque, o `NULL` si falla.
- Uso: En `sistema_init` reserva el buffer físico de 1 MiB (256 × 4096 bytes).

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
- Uso: Se usa en cada ruta de error de `validar_elf`, al terminar `cargar_pendientes`, en el hijo antes de `execv` y en `ejecutar_binario` tras la carga.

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


### `execv()`


- Cabecera: `<unistd.h>`.
- Proposito: Sustituye la imagen del proceso actual por el binario indicado.
- Parametros: `ruta`: binario; `args`: vector de argumentos terminado en `NULL`.
- Retorno: `int`: solo retorna `-1` si falla (en éxito no vuelve).
- Uso: El hijo de `ejecutar_binario` ejecuta de verdad el ELF solicitado; es la ejecución real conservada respecto de la referencia.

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
- Uso: En `validar_elf` y en `cargar_pendientes` para volver a leer las páginas pendientes.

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
