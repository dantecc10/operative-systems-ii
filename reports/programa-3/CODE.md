# Programa 3 - Codigo completo y funciones

Copia exacta de `programs/program-3.c` (1013 líneas): el bloque siguiente reproduce el archivo completo, sin recortes ni texto añadido.

## 1. Codigo completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <string.h>
   4 | #include <unistd.h>
   5 | #include <errno.h>
   6 | #include <signal.h>
   7 | #include <fcntl.h>
   8 | #include <sys/select.h>
   9 | #include <sys/stat.h>
  10 | #include <sys/types.h>
  11 | #include <sys/wait.h>
  12 | #include <time.h>
  13 | 
  14 | #define TOTAL_FRAMES 256
  15 | #define MAX_PROCESOS 10
  16 | #define MAX_NOMBRE 30
  17 | #define MAX_RUTA 256
  18 | #define MAX_ARGS 16
  19 | #define PAGINA_BYTES 4096
  20 | #define DURACION_MIN_MS 200
  21 | #define DURACION_MAX_MS 3000
  22 | #define ESPERA_SELECT_US 200000
  23 | 
  24 | /* Colores ANSI */
  25 | #define RESET   "\033[0m"
  26 | #define ROJO    "\033[31m"
  27 | #define VERDE   "\033[32m"
  28 | #define AMARILLO "\033[33m"
  29 | #define GRIS    "\033[90m"
  30 | 
  31 | /* Estructura que representa un proceso */
  32 | typedef struct {
  33 |     int pid;
  34 |     char nombre[MAX_NOMBRE];
  35 |     int bloques_total;
  36 |     int bloques_cargados;
  37 |     char ruta[MAX_RUTA];       /* vacia en los modos simulados */
  38 |     double inicio_seg;         /* instante de lanzamiento (CLOCK_MONOTONIC) */
  39 |     long duracion_sim_ms;      /* tiempo simulado asignado */
  40 |     double tiempo_real;        /* tiempo real medido hasta waitpid */
  41 |     int terminado;             /* el hijo real ya fue recolectado */
  42 | } Proceso;
  43 | 
  44 | /* Estado completo del sistema de paginacion */
  45 | typedef struct {
  46 |     int marcos[TOTAL_FRAMES];          /* -1 = libre, si no = PID */
  47 |     unsigned char *memoria;            /* buffer fisico real de marcos */
  48 |     size_t offset[TOTAL_FRAMES];       /* offset del archivo en cada marco */
  49 |     size_t bytes[TOTAL_FRAMES];        /* bytes copiados en cada marco */
  50 |     Proceso procesos[MAX_PROCESOS];
  51 |     int num_procesos;
  52 | } Sistema;
  53 | 
  54 | /* Declaraciones adelantadas de las funciones de carga real */
  55 | static int cargar_pendientes(Sistema *s, int idx);
  56 | 
  57 | /* ----------------------------------------------------------------
  58 |  *  Inicializacion
  59 |  * ---------------------------------------------------------------- */
  60 | void sistema_init(Sistema *s) {
  61 |     int i;
  62 |     for (i = 0; i < TOTAL_FRAMES; i++) {
  63 |         s->marcos[i] = -1;
  64 |         s->offset[i] = 0;
  65 |         s->bytes[i] = 0;
  66 |     }
  67 |     s->num_procesos = 0;
  68 |     s->memoria = (unsigned char *)calloc((size_t)TOTAL_FRAMES, PAGINA_BYTES);
  69 |     if (s->memoria == NULL) {
  70 |         perror("calloc");
  71 |         exit(1);
  72 |     }
  73 | }
  74 | 
  75 | /* Limpia marcos y procesos sin liberar el buffer (lo reutiliza) */
  76 | static void sistema_limpiar(Sistema *s) {
  77 |     int i;
  78 |     for (i = 0; i < TOTAL_FRAMES; i++) {
  79 |         s->marcos[i] = -1;
  80 |         s->offset[i] = 0;
  81 |         s->bytes[i] = 0;
  82 |     }
  83 |     if (s->memoria != NULL)
  84 |         memset(s->memoria, 0, (size_t)TOTAL_FRAMES * PAGINA_BYTES);
  85 |     s->num_procesos = 0;
  86 | }
  87 | 
  88 | /* Libera el buffer fisico al terminar el programa */
  89 | static void sistema_destruir(Sistema *s) {
  90 |     free(s->memoria);
  91 |     s->memoria = NULL;
  92 | }
  93 | 
  94 | /* ----------------------------------------------------------------
  95 |  *  Asignacion de memoria (first-fit)
  96 |  *  Los procesos reales se cargan con cargar_pendientes(), no aqui.
  97 |  * ---------------------------------------------------------------- */
  98 | void asignar_memoria(Sistema *s) {
  99 |     int j, i;
 100 |     for (j = 0; j < s->num_procesos; j++) {
 101 |         Proceso *p = &s->procesos[j];
 102 |         if (p->ruta[0] != '\0')
 103 |             continue;
 104 |         while (p->bloques_cargados < p->bloques_total) {
 105 |             int libre = -1;
 106 |             for (i = 0; i < TOTAL_FRAMES; i++) {
 107 |                 if (s->marcos[i] == -1) {
 108 |                     libre = i;
 109 |                     break;
 110 |                 }
 111 |             }
 112 |             if (libre == -1)
 113 |                 break; /* memoria fisica llena */
 114 |             s->marcos[libre] = p->pid;
 115 |             p->bloques_cargados++;
 116 |         }
 117 |     }
 118 | }
 119 | 
 120 | /* ----------------------------------------------------------------
 121 |  *  Buscar proceso por PID ( retorna indice o -1 )
 122 |  * ---------------------------------------------------------------- */
 123 | int buscar_proceso(const Sistema *s, int pid) {
 124 |     int i;
 125 |     for (i = 0; i < s->num_procesos; i++) {
 126 |         if (s->procesos[i].pid == pid)
 127 |             return i;
 128 |     }
 129 |     return -1;
 130 | }
 131 | 
 132 | /* ----------------------------------------------------------------
 133 |  *  Mostrar estado del sistema (modos simulados)
 134 |  * ---------------------------------------------------------------- */
 135 | void mostrar_estado(const Sistema *s) {
 136 |     int i;
 137 |     printf("\n");
 138 |     printf("============================================================\n");
 139 |     printf("  SIMULADOR DE ADMINISTRACION DE MEMORIA Y PAGINACION\n");
 140 |     printf("============================================================\n\n");
 141 | 
 142 |     /* Memoria fisica */
 143 |     printf("Memoria Fisica (Marcos de Pagina: %d):\n[ ", TOTAL_FRAMES);
 144 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 145 |         if (s->marcos[i] == -1)
 146 |             printf(GRIS "." RESET " ");
 147 |         else
 148 |             printf(VERDE "P%d" RESET " ", s->marcos[i]);
 149 |     }
 150 |     printf("]\n\n");
 151 | 
 152 |     /* Tabla de procesos */
 153 |     printf("Cola de Procesos Activos:\n");
 154 |     printf("---------------------------------------------------------------------------\n");
 155 |     printf("%-5s | %-15s | %-8s | %-8s | %s\n",
 156 |            "PID", "Nombre", "Bloques", "Cargados", "Estado");
 157 |     printf("---------------------------------------------------------------------------\n");
 158 | 
 159 |     if (s->num_procesos == 0) {
 160 |         printf("                     (No hay procesos activos)                     \n");
 161 |     } else {
 162 |         for (i = 0; i < s->num_procesos; i++) {
 163 |             const Proceso *p = &s->procesos[i];
 164 |             const char *estado;
 165 | 
 166 |             if (p->bloques_cargados >= p->bloques_total)
 167 |                 estado = VERDE "EN MEMORIA (COMPLETO)" RESET;
 168 |             else if (p->bloques_cargados > 0)
 169 |                 estado = AMARILLO "PARCIALMENTE CARGADO" RESET;
 170 |             else
 171 |                 estado = ROJO "EN ESPERA (SWAP)" RESET;
 172 | 
 173 |             printf("%-5d | %-15s | %-8d | %-8d | %s\n",
 174 |                    p->pid, p->nombre, p->bloques_total,
 175 |                    p->bloques_cargados, estado);
 176 |         }
 177 |     }
 178 |     printf("---------------------------------------------------------------------------\n\n");
 179 | }
 180 | 
 181 | /* ----------------------------------------------------------------
 182 |  *  Agregar proceso al sistema (modos simulados)
 183 |  * ---------------------------------------------------------------- */
 184 | int agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques) {
 185 |     Proceso *p;
 186 | 
 187 |     if (s->num_procesos >= MAX_PROCESOS)
 188 |         return -1; /* cola llena */
 189 | 
 190 |     if (buscar_proceso(s, pid) != -1)
 191 |         return -2; /* PID duplicado */
 192 | 
 193 |     if (bloques <= 0)
 194 |         return -3; /* bloques invalidos */
 195 | 
 196 |     p = &s->procesos[s->num_procesos];
 197 |     p->pid = pid;
 198 |     strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
 199 |     p->nombre[MAX_NOMBRE - 1] = '\0';
 200 |     p->bloques_total = bloques;
 201 |     p->bloques_cargados = 0;
 202 |     p->ruta[0] = '\0';
 203 |     p->inicio_seg = 0.0;
 204 |     p->duracion_sim_ms = 0;
 205 |     p->tiempo_real = 0.0;
 206 |     p->terminado = 0;
 207 |     s->num_procesos++;
 208 | 
 209 |     asignar_memoria(s);
 210 |     return 0; /* exito */
 211 | }
 212 | 
 213 | /* ----------------------------------------------------------------
 214 |  *  Liberar proceso (libera marcos y reasigna)
 215 |  * ---------------------------------------------------------------- */
 216 | int liberar_proceso(Sistema *s, int pid) {
 217 |     int idx, i, j;
 218 |     char nombre_eliminado[MAX_NOMBRE];
 219 | 
 220 |     idx = buscar_proceso(s, pid);
 221 |     if (idx == -1)
 222 |         return -1; /* no encontrado */
 223 | 
 224 |     /* Copiar nombre antes de eliminar */
 225 |     strncpy(nombre_eliminado, s->procesos[idx].nombre, MAX_NOMBRE - 1);
 226 |     nombre_eliminado[MAX_NOMBRE - 1] = '\0';
 227 | 
 228 |     /* Liberar marcos en memoria fisica y borrar su contenido */
 229 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 230 |         if (s->marcos[i] == pid) {
 231 |             s->marcos[i] = -1;
 232 |             s->offset[i] = 0;
 233 |             s->bytes[i] = 0;
 234 |             if (s->memoria != NULL)
 235 |                 memset(s->memoria + (size_t)i * PAGINA_BYTES, 0, PAGINA_BYTES);
 236 |         }
 237 |     }
 238 | 
 239 |     /* Eliminar de la cola (desplazar) */
 240 |     for (j = idx; j < s->num_procesos - 1; j++)
 241 |         s->procesos[j] = s->procesos[j + 1];
 242 |     s->num_procesos--;
 243 | 
 244 |     /* Reasignar bloques pendientes: simulados y reales */
 245 |     asignar_memoria(s);
 246 |     for (j = 0; j < s->num_procesos; j++) {
 247 |         if (s->procesos[j].ruta[0] != '\0')
 248 |             cargar_pendientes(s, j);
 249 |     }
 250 | 
 251 |     printf("\n[-] Proceso '%s' (PID %d) finalizado y memoria liberada.\n",
 252 |            nombre_eliminado, pid);
 253 |     return 0;
 254 | }
 255 | 
 256 | /* ----------------------------------------------------------------
 257 |  *  Modo interactivo: crear proceso(s)
 258 |  * ---------------------------------------------------------------- */
 259 | void modo_crear(Sistema *s) {
 260 |     int pid, bloques;
 261 |     char nombre[MAX_NOMBRE];
 262 |     char linea[128];
 263 |     char respuesta;
 264 | 
 265 |     do {
 266 |         if (s->num_procesos >= MAX_PROCESOS) {
 267 |             printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 268 |             return;
 269 |         }
 270 | 
 271 |         printf("\n--- CREAR NUEVO PROCESO ---\n");
 272 | 
 273 |         printf("PID: ");
 274 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 275 |         pid = atoi(linea);
 276 |         if (pid <= 0) {
 277 |             printf("[!] PID invalido.\n");
 278 |             continue;
 279 |         }
 280 | 
 281 |         if (buscar_proceso(s, pid) != -1) {
 282 |             printf("[!] Ya existe un proceso con PID %d.\n", pid);
 283 |             continue;
 284 |         }
 285 | 
 286 |         printf("Nombre: ");
 287 |         if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
 288 |         nombre[strcspn(nombre, "\n")] = '\0';
 289 | 
 290 |         printf("Bloques (>=1): ");
 291 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 292 |         bloques = atoi(linea);
 293 | 
 294 |         switch (agregar_proceso(s, pid, nombre, bloques)) {
 295 |             case -1: printf("[!] Cola llena.\n"); break;
 296 |             case -2: printf("[!] PID duplicado.\n"); break;
 297 |             case -3: printf("[!] Bloques invalidos.\n"); break;
 298 |             default:
 299 |                 printf("[+] Proceso '%s' agregado.\n", nombre);
 300 |                 mostrar_estado(s);
 301 |                 break;
 302 |         }
 303 | 
 304 |         if (s->num_procesos >= MAX_PROCESOS) {
 305 |             printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 306 |             return;
 307 |         }
 308 | 
 309 |         printf("\nAgregar otro proceso? (s/n): ");
 310 |         if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 311 |         respuesta = linea[0];
 312 | 
 313 |     } while (respuesta == 's' || respuesta == 'S');
 314 | }
 315 | 
 316 | /* ----------------------------------------------------------------
 317 |  *  Modo interactivo: liberar proceso
 318 |  * ---------------------------------------------------------------- */
 319 | void modo_liberar(Sistema *s) {
 320 |     int pid;
 321 |     char linea[128];
 322 | 
 323 |     if (s->num_procesos == 0) {
 324 |         printf("\n[!] No hay procesos activos.\n");
 325 |         return;
 326 |     }
 327 | 
 328 |     printf("\n--- FINALIZAR PROCESO ---\n");
 329 |     printf("PID a finalizar: ");
 330 |     if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 331 |     pid = atoi(linea);
 332 | 
 333 |     if (liberar_proceso(s, pid) == -1)
 334 |         printf("[!] No se encontro proceso con PID %d.\n", pid);
 335 | }
 336 | 
 337 | /* ----------------------------------------------------------------
 338 |  *  Modo menu interactivo: agregar + liberar + ver estado
 339 |  * ---------------------------------------------------------------- */
 340 | static void menu_mostrar_opciones(void) {
 341 |     printf("\n1. Agregar proceso\n");
 342 |     printf("2. Liberar proceso\n");
 343 |     printf("3. Ver estado\n");
 344 |     printf("4. Salir\n");
 345 |     printf("Seleccione: ");
 346 | }
 347 | 
 348 | void modo_menu(Sistema *s) {
 349 |     int opcion;
 350 |     char linea[128];
 351 |     int pid, bloques;
 352 |     char nombre[MAX_NOMBRE];
 353 | 
 354 |     do {
 355 |         mostrar_estado(s);
 356 |         menu_mostrar_opciones();
 357 | 
 358 |         if (fgets(linea, sizeof(linea), stdin) == NULL) break;
 359 |         opcion = atoi(linea);
 360 | 
 361 |         switch (opcion) {
 362 |             case 1:
 363 |                 /* Agregar proceso */
 364 |                 if (s->num_procesos >= MAX_PROCESOS) {
 365 |                     printf("[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
 366 |                     break;
 367 |                 }
 368 | 
 369 |                 printf("PID: ");
 370 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 371 |                 pid = atoi(linea);
 372 |                 if (pid <= 0) {
 373 |                     printf("[!] PID invalido.\n");
 374 |                     break;
 375 |                 }
 376 | 
 377 |                 if (buscar_proceso(s, pid) != -1) {
 378 |                     printf("[!] Ya existe un proceso con PID %d.\n", pid);
 379 |                     break;
 380 |                 }
 381 | 
 382 |                 printf("Nombre: ");
 383 |                 if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
 384 |                 nombre[strcspn(nombre, "\n")] = '\0';
 385 | 
 386 |                 printf("Bloques (>=1): ");
 387 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 388 |                 bloques = atoi(linea);
 389 | 
 390 |                 switch (agregar_proceso(s, pid, nombre, bloques)) {
 391 |                     case -1: printf("[!] Cola llena.\n"); break;
 392 |                     case -2: printf("[!] PID duplicado.\n"); break;
 393 |                     case -3: printf("[!] Bloques invalidos.\n"); break;
 394 |                     default: printf("[+] Proceso '%s' agregado.\n", nombre); break;
 395 |                 }
 396 |                 break;
 397 | 
 398 |             case 2:
 399 |                 /* Liberar proceso */
 400 |                 if (s->num_procesos == 0) {
 401 |                     printf("[!] No hay procesos activos.\n");
 402 |                     break;
 403 |                 }
 404 | 
 405 |                 printf("PID a finalizar: ");
 406 |                 if (fgets(linea, sizeof(linea), stdin) == NULL) return;
 407 |                 pid = atoi(linea);
 408 | 
 409 |                 if (liberar_proceso(s, pid) == -1)
 410 |                     printf("[!] No se encontro proceso con PID %d.\n", pid);
 411 |                 break;
 412 | 
 413 |             case 3:
 414 |                 /* Ver estado (ya se muestra al inicio del ciclo) */
 415 |                 break;
 416 | 
 417 |             case 4:
 418 |                 printf("Saliendo del menu...\n");
 419 |                 break;
 420 | 
 421 |             default:
 422 |                 printf("[!] Opcion invalida.\n");
 423 |                 break;
 424 |         }
 425 |     } while (opcion != 4);
 426 | }
 427 | 
 428 | /* ----------------------------------------------------------------
 429 |  *  Modo automatico (demostracion)
 430 |  * ---------------------------------------------------------------- */
 431 | void modo_auto(Sistema *s) {
 432 |     printf("\n>>> MODO AUTOMATICO - Demostracion de paginacion <<<\n");
 433 |     usleep(800000);
 434 | 
 435 |     /* Paso 1: crear procesos */
 436 |     printf("\n[1] Creando procesos...\n");
 437 |     agregar_proceso(s, 100, "navegador", 5);
 438 |     mostrar_estado(s);
 439 |     usleep(1200000);
 440 | 
 441 |     agregar_proceso(s, 200, "editor", 3);
 442 |     mostrar_estado(s);
 443 |     usleep(1200000);
 444 | 
 445 |     agregar_proceso(s, 300, "terminal", 4);
 446 |     mostrar_estado(s);
 447 |     usleep(1200000);
 448 | 
 449 |     /* Paso 2: crear mas procesos para llenar memoria */
 450 |     printf("\n[2] Agregando mas procesos...\n");
 451 |     agregar_proceso(s, 400, "servidor", 3);
 452 |     mostrar_estado(s);
 453 |     usleep(1200000);
 454 | 
 455 |     agregar_proceso(s, 500, "compilador", 2);
 456 |     mostrar_estado(s);
 457 |     usleep(1200000);
 458 | 
 459 |     /* Paso 3: liberar un proceso y ver reasignacion */
 460 |     printf("\n[3] Liberando proceso 'editor' (PID 200)...\n");
 461 |     liberar_proceso(s, 200);
 462 |     mostrar_estado(s);
 463 |     usleep(1200000);
 464 | 
 465 |     /* Paso 4: liberar otro y crear uno nuevo */
 466 |     printf("\n[4] Liberando 'terminal' (PID 300) y creando 'juego' (PID 600)...\n");
 467 |     liberar_proceso(s, 300);
 468 |     agregar_proceso(s, 600, "juego", 6);
 469 |     mostrar_estado(s);
 470 |     usleep(1200000);
 471 | 
 472 |     /* Paso 5: intentar crear mas de los que caben */
 473 |     printf("\n[5] Intentando crear proceso que excede la memoria disponible...\n");
 474 |     agregar_proceso(s, 700, "gigante", 15);
 475 |     mostrar_estado(s);
 476 |     usleep(1200000);
 477 | 
 478 |     /* Paso 6: limpiar todo */
 479 |     printf("\n[6] Liberando todos los procesos...\n");
 480 |     liberar_proceso(s, 100);
 481 |     liberar_proceso(s, 400);
 482 |     liberar_proceso(s, 500);
 483 |     liberar_proceso(s, 600);
 484 |     liberar_proceso(s, 700);
 485 |     mostrar_estado(s);
 486 | 
 487 |     printf(">>> DEMO COMPLETADA <<<\n");
 488 | }
 489 | 
 490 | /* ----------------------------------------------------------------
 491 |  *  Utilidades para el modo de carga real
 492 |  * ---------------------------------------------------------------- */
 493 | 
 494 | /* Instante actual en segundos usando un reloj monotonic */
 495 | static double ahora_segundos(void) {
 496 |     struct timespec ts;
 497 | 
 498 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
 499 |         return 0.0;
 500 | 
 501 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
 502 | }
 503 | 
 504 | /* Duracion aleatoria entre DURACION_MIN_MS y DURACION_MAX_MS */
 505 | static unsigned int duracion_aleatoria(void) {
 506 |     return DURACION_MIN_MS +
 507 |            (unsigned int)(rand() % (DURACION_MAX_MS - DURACION_MIN_MS + 1));
 508 | }
 509 | 
 510 | /* Verifica que la ruta sea un archivo regular ejecutable */
 511 | static int es_ejecutable(const char *ruta) {
 512 |     struct stat st;
 513 | 
 514 |     if (stat(ruta, &st) != 0)
 515 |         return 0;
 516 |     if (!S_ISREG(st.st_mode))
 517 |         return 0;
 518 |     if (access(ruta, X_OK) != 0)
 519 |         return 0;
 520 |     return 1;
 521 | }
 522 | 
 523 | /* Busca el primer marco libre; devuelve -1 si no hay espacio */
 524 | static int buscar_marco_libre(const Sistema *s) {
 525 |     int i;
 526 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 527 |         if (s->marcos[i] == -1)
 528 |             return i;
 529 |     }
 530 |     return -1;
 531 | }
 532 | 
 533 | /*
 534 |  * Copia fisicamente un bloque del archivo a un marco real.
 535 |  * El bloque se lee con pread desde (bloque * PAGINA_BYTES) y se guarda
 536 |  * en memoria[marco * PAGINA_BYTES]. El resto del marco se rellena con ceros.
 537 |  */
 538 | static int cargar_bloque_desde_archivo(Sistema *s, int idx, int marco, int bloque) {
 539 |     Proceso *p = &s->procesos[idx];
 540 |     unsigned char *destino;
 541 |     off_t offset;
 542 |     ssize_t leidos;
 543 |     int fd;
 544 | 
 545 |     fd = open(p->ruta, O_RDONLY);
 546 |     if (fd < 0) {
 547 |         perror("open");
 548 |         return -1;
 549 |     }
 550 | 
 551 |     offset = (off_t)bloque * PAGINA_BYTES;
 552 |     destino = s->memoria + (size_t)marco * PAGINA_BYTES;
 553 |     leidos = pread(fd, destino, PAGINA_BYTES, offset);
 554 |     close(fd);
 555 | 
 556 |     if (leidos < 0) {
 557 |         perror("pread");
 558 |         return -1;
 559 |     }
 560 | 
 561 |     memset(destino + leidos, 0, (size_t)(PAGINA_BYTES - leidos));
 562 |     s->marcos[marco] = p->pid;
 563 |     s->offset[marco] = (size_t)offset;
 564 |     s->bytes[marco] = (size_t)leidos;
 565 |     p->bloques_cargados++;
 566 | 
 567 |     printf("  [+] marco %3d  <- %s  bloque %d  offset %8zu  %zu bytes\n",
 568 |            marco, p->nombre, bloque, (size_t)offset, (size_t)leidos);
 569 |     return 0;
 570 | }
 571 | 
 572 | /* Copia al buffer real todos los bloques pendientes de un proceso real */
 573 | static int cargar_pendientes(Sistema *s, int idx) {
 574 |     Proceso *p = &s->procesos[idx];
 575 |     int cargados = 0;
 576 | 
 577 |     if (p->ruta[0] == '\0')
 578 |         return 0;
 579 | 
 580 |     while (p->bloques_cargados < p->bloques_total) {
 581 |         int libre = buscar_marco_libre(s);
 582 |         if (libre < 0)
 583 |             break; /* memoria fisica llena */
 584 |         if (cargar_bloque_desde_archivo(s, idx, libre, p->bloques_cargados) != 0)
 585 |             break;
 586 |         cargados++;
 587 |     }
 588 |     return cargados;
 589 | }
 590 | 
 591 | /* Registra un proceso real y copia sus bloques al buffer fisico */
 592 | static int agregar_proceso_real(Sistema *s, const char *ruta, int pid,
 593 |                                 int bloques, long duracion_ms) {
 594 |     Proceso *p;
 595 |     const char *nombre;
 596 | 
 597 |     if (s->num_procesos >= MAX_PROCESOS)
 598 |         return -1;
 599 | 
 600 |     if (buscar_proceso(s, pid) != -1)
 601 |         return -2;
 602 | 
 603 |     nombre = strrchr(ruta, '/');
 604 |     nombre = (nombre != NULL) ? nombre + 1 : ruta;
 605 | 
 606 |     p = &s->procesos[s->num_procesos];
 607 |     p->pid = pid;
 608 |     strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
 609 |     p->nombre[MAX_NOMBRE - 1] = '\0';
 610 |     p->bloques_total = bloques;
 611 |     p->bloques_cargados = 0;
 612 |     strncpy(p->ruta, ruta, MAX_RUTA - 1);
 613 |     p->ruta[MAX_RUTA - 1] = '\0';
 614 |     p->inicio_seg = ahora_segundos();
 615 |     p->duracion_sim_ms = duracion_ms;
 616 |     p->tiempo_real = 0.0;
 617 |     p->terminado = 0;
 618 |     s->num_procesos++;
 619 | 
 620 |     cargar_pendientes(s, s->num_procesos - 1);
 621 |     return 0;
 622 | }
 623 | 
 624 | /* Estado del modo de carga real: marcos, tiempos y bytes copiados */
 625 | static void mostrar_estado_carga(const Sistema *s) {
 626 |     int i;
 627 |     size_t ocupados = 0;
 628 | 
 629 |     printf("\n============================================================\n");
 630 |     printf("  CARGA REAL DE BINARIOS EN MEMORIA FISICA\n");
 631 |     printf("============================================================\n");
 632 |     printf("Marcos: %d x %d bytes = %.2f MiB\n\n", TOTAL_FRAMES, PAGINA_BYTES,
 633 |            (double)TOTAL_FRAMES * PAGINA_BYTES / (1024.0 * 1024.0));
 634 | 
 635 |     for (i = 0; i < TOTAL_FRAMES; i++) {
 636 |         if (i % 16 == 0)
 637 |             printf("%3d: ", i);
 638 |         if (s->marcos[i] == -1)
 639 |             printf(GRIS " .   " RESET);
 640 |         else {
 641 |             printf(VERDE "%6d" RESET, s->marcos[i]);
 642 |             ocupados++;
 643 |         }
 644 |         if (i % 16 == 15)
 645 |             printf("\n");
 646 |     }
 647 |     printf("\nMarcos ocupados: %zu de %d\n\n", ocupados, TOTAL_FRAMES);
 648 | 
 649 |     printf("%-8s | %-24s | %5s | %5s | %9s | %9s | %s\n",
 650 |            "PID", "Archivo", "Blq", "Carg", "Real(s)", "+Sim(s)", "Estado");
 651 |     printf("--------------------------------------------------------------------------------\n");
 652 | 
 653 |     if (s->num_procesos == 0) {
 654 |         printf("(sin procesos)\n");
 655 |     } else {
 656 |         for (i = 0; i < s->num_procesos; i++) {
 657 |             const Proceso *p = &s->procesos[i];
 658 |             const char *estado;
 659 |             double simulado = p->duracion_sim_ms / 1000.0 - p->tiempo_real;
 660 | 
 661 |             if (simulado < 0.0)
 662 |                 simulado = 0.0;
 663 | 
 664 |             if (p->terminado)
 665 |                 estado = AMARILLO "TERMINADO (esperando descarga)" RESET;
 666 |             else if (p->bloques_cargados >= p->bloques_total)
 667 |                 estado = VERDE "EN MEMORIA" RESET;
 668 |             else
 669 |                 estado = ROJO "PARCIAL" RESET;
 670 | 
 671 |             printf("%-8d | %-24.24s | %5d | %5d | %9.3f | %9.3f | %s\n",
 672 |                    p->pid, p->nombre, p->bloques_total, p->bloques_cargados,
 673 |                    p->tiempo_real, simulado, estado);
 674 |         }
 675 |     }
 676 |     printf("--------------------------------------------------------------------------------\n");
 677 | 
 678 |     printf("Detalle de marcos ocupados (maximo 24):\n");
 679 |     ocupados = 0;
 680 |     for (i = 0; i < TOTAL_FRAMES && ocupados < 24; i++) {
 681 |         if (s->marcos[i] != -1) {
 682 |             printf("  marco %3d: PID %d, offset %8zu, %4zu bytes\n",
 683 |                    i, s->marcos[i], s->offset[i], s->bytes[i]);
 684 |             ocupados++;
 685 |         }
 686 |     }
 687 |     printf("\n");
 688 | }
 689 | 
 690 | /* Volcado hexadecimal de un marco para verificar los bytes copiados */
 691 | static void mostrar_marco(const Sistema *s, int marco) {
 692 |     const unsigned char *datos;
 693 |     size_t i, j;
 694 | 
 695 |     if (marco < 0 || marco >= TOTAL_FRAMES || s->marcos[marco] == -1) {
 696 |         printf("[!] El marco %d no esta ocupado.\n", marco);
 697 |         return;
 698 |     }
 699 | 
 700 |     datos = s->memoria + (size_t)marco * PAGINA_BYTES;
 701 |     printf("\nMarco %d (PID %d, offset %zu, %zu bytes):\n",
 702 |            marco, s->marcos[marco], s->offset[marco], s->bytes[marco]);
 703 | 
 704 |     for (i = 0; i < 64; i += 16) {
 705 |         printf("  %04zx  ", i);
 706 |         for (j = 0; j < 16; j++)
 707 |             printf("%02x ", datos[i + j]);
 708 |         printf(" |");
 709 |         for (j = 0; j < 16; j++) {
 710 |             unsigned char c = datos[i + j];
 711 |             putchar((c >= 32 && c < 127) ? c : '.');
 712 |         }
 713 |         printf("|\n");
 714 |     }
 715 | }
 716 | 
 717 | /*
 718 |  * Lanza un binario real: valida la ruta, crea un hijo que ejecuta
 719 |  * execv con los argumentos dados y copia byte a byte cada bloque
 720 |  * del archivo al buffer fisico del simulador.
 721 |  */
 722 | static int ejecutar_binario(Sistema *s, int argc, char **argv, int start) {
 723 |     struct stat st;
 724 |     char *args[MAX_ARGS];
 725 |     char *ruta;
 726 |     int nargs = 0;
 727 |     int bloques;
 728 |     long duracion;
 729 |     pid_t hijo;
 730 | 
 731 |     if (start >= argc) {
 732 |         printf("[!] Uso: e <ruta_del_ejecutable> [argumentos...]\n");
 733 |         return -1;
 734 |     }
 735 |     ruta = argv[start];
 736 | 
 737 |     if (!es_ejecutable(ruta)) {
 738 |         printf("[!] '%s' no es un archivo ejecutable valido.\n", ruta);
 739 |         return -1;
 740 |     }
 741 | 
 742 |     if (stat(ruta, &st) != 0) {
 743 |         perror("stat");
 744 |         return -1;
 745 |     }
 746 | 
 747 |     bloques = (int)((st.st_size + PAGINA_BYTES - 1) / PAGINA_BYTES);
 748 |     if (bloques < 1)
 749 |         bloques = 1;
 750 | 
 751 |     while (start + nargs < argc && nargs < MAX_ARGS - 1) {
 752 |         args[nargs] = argv[start + nargs];
 753 |         nargs++;
 754 |     }
 755 |     args[nargs] = NULL;
 756 | 
 757 |     duracion = (long)duracion_aleatoria();
 758 | 
 759 |     hijo = fork();
 760 |     if (hijo < 0) {
 761 |         perror("fork");
 762 |         return -1;
 763 |     }
 764 | 
 765 |     if (hijo == 0) {
 766 |         execv(ruta, args);
 767 |         perror("execv");
 768 |         _exit(127);
 769 |     }
 770 | 
 771 |     if (agregar_proceso_real(s, ruta, (int)hijo, bloques, duracion) != 0) {
 772 |         kill(hijo, SIGTERM);
 773 |         waitpid(hijo, NULL, 0);
 774 |         printf("[!] No se pudo registrar '%s' (cola llena o PID duplicado).\n", ruta);
 775 |         return -1;
 776 |     }
 777 | 
 778 |     printf("[+] Ejecutando '%s': PID %d, %d bloques, t simulado %ld ms\n",
 779 |            ruta, (int)hijo, bloques, duracion);
 780 |     return 0;
 781 | }
 782 | 
 783 | /* Recolecta hijos terminados; anota el tiempo real, aun sin descargar */
 784 | static int reapear_hijos(Sistema *s) {
 785 |     int cambios = 0;
 786 |     int estado;
 787 |     int idx;
 788 |     pid_t pid;
 789 | 
 790 |     while ((pid = waitpid(-1, &estado, WNOHANG)) > 0) {
 791 |         idx = buscar_proceso(s, (int)pid);
 792 |         if (idx != -1) {
 793 |             s->procesos[idx].terminado = 1;
 794 |             s->procesos[idx].tiempo_real =
 795 |                 ahora_segundos() - s->procesos[idx].inicio_seg;
 796 |             cambios = 1;
 797 |         }
 798 |     }
 799 |     return cambios;
 800 | }
 801 | 
 802 | /* Descarga los procesos cuyo tiempo real + simulado ya se cumplio */
 803 | static int descargar_procesos(Sistema *s) {
 804 |     double ahora = ahora_segundos();
 805 |     double transcurrido;
 806 |     double simulado;
 807 |     int cambios = 0;
 808 |     int i = 0;
 809 | 
 810 |     while (i < s->num_procesos) {
 811 |         Proceso *p = &s->procesos[i];
 812 | 
 813 |         transcurrido = ahora - p->inicio_seg;
 814 |         if (p->terminado && transcurrido * 1000.0 >= (double)p->duracion_sim_ms) {
 815 |             simulado = p->duracion_sim_ms / 1000.0 - p->tiempo_real;
 816 |             if (simulado < 0.0)
 817 |                 simulado = 0.0;
 818 | 
 819 |             printf("\n[-] Descargando '%s' (PID %d): real %.3f s + %.3f s (simulado)\n",
 820 |                    p->nombre, p->pid, p->tiempo_real, simulado);
 821 |             liberar_proceso(s, p->pid);
 822 |             cambios = 1;
 823 |         } else {
 824 |             i++;
 825 |         }
 826 |     }
 827 |     return cambios;
 828 | }
 829 | 
 830 | /* Termina los hijos reales y deja el sistema listo para reutilizarlo */
 831 | static void terminar_todos(Sistema *s) {
 832 |     int i;
 833 | 
 834 |     for (i = 0; i < s->num_procesos; i++)
 835 |         kill((pid_t)s->procesos[i].pid, SIGTERM);
 836 | 
 837 |     for (i = 0; i < s->num_procesos; i++)
 838 |         waitpid((pid_t)s->procesos[i].pid, NULL, 0);
 839 | 
 840 |     sistema_limpiar(s);
 841 |     printf("[+] Todos los procesos terminados y la memoria fue liberada.\n");
 842 | }
 843 | 
 844 | /* Divide una linea en argumentos separados por espacios */
 845 | static int dividir_comandos(char *linea, char **argv, int max) {
 846 |     int n = 0;
 847 |     char *p = linea;
 848 | 
 849 |     while (*p != '\0' && n < max - 1) {
 850 |         while (*p == ' ' || *p == '\t')
 851 |             p++;
 852 |         if (*p == '\0')
 853 |             break;
 854 |         argv[n++] = p;
 855 |         while (*p != '\0' && *p != ' ' && *p != '\t')
 856 |             p++;
 857 |         if (*p != '\0')
 858 |             *p++ = '\0';
 859 |     }
 860 |     argv[n] = NULL;
 861 |     return n;
 862 | }
 863 | 
 864 | /*
 865 |  * Modo 5: carga efectiva de binarios. Mantiene la interfaz no bloqueante
 866 |  * para lanzar mas ejecutables mientras los anteriores siguen cargados.
 867 |  */
 868 | void modo_fork(Sistema *s, int argc, char **argv) {
 869 |     char linea[512];
 870 |     char *args[MAX_ARGS];
 871 |     fd_set rfds;
 872 |     struct timeval tv;
 873 |     int listo;
 874 |     int mostrar_prompt = 1;
 875 |     int i;
 876 | 
 877 |     srand((unsigned int)time(NULL) ^ (unsigned int)getpid());
 878 | 
 879 |     for (i = 2; i < argc; i++)
 880 |         ejecutar_binario(s, argc, argv, i);
 881 | 
 882 |     printf("\n=== MODO 5: CARGA REAL DE BINARIOS ===\n");
 883 |     printf("Comandos:\n");
 884 |     printf("  e <ruta> [args]  ejecutar un binario real (con argumentos)\n");
 885 |     printf("  v <marco>        volcar 64 bytes de un marco ocupado\n");
 886 |     printf("  l                mostrar el estado\n");
 887 |     printf("  t                terminar todos los procesos\n");
 888 |     printf("  q                salir\n\n");
 889 | 
 890 |     mostrar_estado_carga(s);
 891 | 
 892 |     while (1) {
 893 |         if (reapear_hijos(s) || descargar_procesos(s)) {
 894 |             mostrar_estado_carga(s);
 895 |             mostrar_prompt = 1;
 896 |         }
 897 | 
 898 |         if (mostrar_prompt) {
 899 |             printf("fork> ");
 900 |             fflush(stdout);
 901 |             mostrar_prompt = 0;
 902 |         }
 903 | 
 904 |         FD_ZERO(&rfds);
 905 |         FD_SET(STDIN_FILENO, &rfds);
 906 |         tv.tv_sec = 0;
 907 |         tv.tv_usec = ESPERA_SELECT_US;
 908 | 
 909 |         listo = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
 910 | 
 911 |         if (listo < 0) {
 912 |             if (errno == EINTR)
 913 |                 continue;
 914 |             perror("select");
 915 |             break;
 916 |         }
 917 | 
 918 |         if (listo == 0)
 919 |             continue;
 920 | 
 921 |         if (fgets(linea, sizeof(linea), stdin) == NULL)
 922 |             break;
 923 | 
 924 |         linea[strcspn(linea, "\n")] = '\0';
 925 | 
 926 |         if (linea[0] == 'q' || linea[0] == 'Q') {
 927 |             break;
 928 |         } else if (linea[0] == 't' || linea[0] == 'T') {
 929 |             terminar_todos(s);
 930 |             mostrar_estado_carga(s);
 931 |         } else if (linea[0] == 'l' || linea[0] == 'L' || linea[0] == '\0') {
 932 |             mostrar_estado_carga(s);
 933 |         } else if (linea[0] == 'e' || linea[0] == 'E') {
 934 |             int n = dividir_comandos(linea + 1, args, MAX_ARGS);
 935 |             if (n < 1)
 936 |                 printf("[!] Uso: e <ruta_del_ejecutable> [argumentos...]\n");
 937 |             else
 938 |                 ejecutar_binario(s, n, args, 0);
 939 |             mostrar_estado_carga(s);
 940 |         } else if (linea[0] == 'v' || linea[0] == 'V') {
 941 |             mostrar_marco(s, atoi(linea + 1));
 942 |         } else {
 943 |             printf("[!] Comando no reconocido.\n");
 944 |         }
 945 | 
 946 |         mostrar_prompt = 1;
 947 |     }
 948 | 
 949 |     terminar_todos(s);
 950 |     printf("Saliendo del modo fork.\n");
 951 | }
 952 | 
 953 | /* ----------------------------------------------------------------
 954 |  *  Uso del programa
 955 |  * ---------------------------------------------------------------- */
 956 | void uso(const char *prog) {
 957 |     fprintf(stderr,
 958 |         "Uso: %s <opcion>\n\n"
 959 |         "Opciones:\n"
 960 |         "  1   Crear nuevo proceso (solicita PID, nombre, bloques)\n"
 961 |         "  2   Finalizar proceso (solicita PID)\n"
 962 |         "  3   Ejecutar demostracion automatica\n"
 963 |         "  4   Menu interactivo (agregar, liberar, ver estado)\n"
 964 |         "  5   Cargar y ejecutar binarios reales desde rutas\n"
 965 |         "\n"
 966 |         "Ejemplo: %s 3\n"
 967 |         "Ejemplo carga real: %s 5 /bin/ls /bin/true\n"
 968 |         "Dentro del modo 5: e /bin/sleep 5 (ruta con argumentos)\n",
 969 |         prog, prog, prog);
 970 | }
 971 | 
 972 | /* ----------------------------------------------------------------
 973 |  *  Main
 974 |  * ---------------------------------------------------------------- */
 975 | int main(int argc, char **argv) {
 976 |     Sistema s;
 977 | 
 978 |     if (argc < 2) {
 979 |         uso(argv[0]);
 980 |         return 1;
 981 |     }
 982 | 
 983 |     sistema_init(&s);
 984 | 
 985 |     switch (atoi(argv[1])) {
 986 |         case 1:
 987 |             mostrar_estado(&s);
 988 |             modo_crear(&s);
 989 |             mostrar_estado(&s);
 990 |             break;
 991 |         case 2:
 992 |             mostrar_estado(&s);
 993 |             modo_liberar(&s);
 994 |             mostrar_estado(&s);
 995 |             break;
 996 |         case 3:
 997 |             modo_auto(&s);
 998 |             break;
 999 |         case 4:
1000 |             modo_menu(&s);
1001 |             break;
1002 |         case 5:
1003 |             modo_fork(&s, argc, argv);
1004 |             break;
1005 |         default:
1006 |             uso(argv[0]);
1007 |             sistema_destruir(&s);
1008 |             return 1;
1009 |     }
1010 | 
1011 |     sistema_destruir(&s);
1012 |     return 0;
1013 | }
```

## 2. Funciones propias


Las 30 funciones definidas en el archivo, en orden de aparicion. El numero entre parentesis es la linea de inicio en el bloque anterior.


### `sistema_init(Sistema *s)` (linea 60)

- Proposito: Inicializa el estado completo del simulador y reserva el buffer fisico.
- Parametros: `s`: puntero al `Sistema` a inicializar.
- Retorno: `void`; termina el programa con `exit(1)` si `calloc` falla.
- Papel concreto: Marca los 256 marcos como libres (`-1`), pone `offset` y `bytes` en cero, fija `num_procesos = 0` y reserva 256*4096 = 1 MiB con `calloc`.

### `sistema_limpiar(Sistema *s)` (linea 76)

- Proposito: Reinicia marcos y procesos conservando el buffer fisico ya reservado.
- Parametros: `s`: puntero al `Sistema` a limpiar.
- Retorno: `void`.
- Papel concreto: Vuelve a `-1`/`0` los arreglos de marcos, offsets y bytes; hace `memset` de todo el buffer a cero y pone `num_procesos = 0`. Permite reutilizar el modo 5 sin recorrer el heap.

### `sistema_destruir(Sistema *s)` (linea 89)

- Proposito: Libera el buffer fisico al terminar el programa.
- Parametros: `s`: puntero al `Sistema` cuyo buffer se libera.
- Retorno: `void`.
- Papel concreto: Llama a `free(s->memoria)` y deja el puntero en `NULL`; se invoca al salir de `main`, tambien en la opcion invalida.

### `asignar_memoria(Sistema *s)` (linea 98)

- Proposito: Asigna marcos libres a los procesos simulados con first-fit.
- Parametros: `s`: puntero al `Sistema` con marcos y cola de procesos.
- Retorno: `void`; modifica `s->marcos` y `bloques_cargados`.
- Papel concreto: Recorre la cola, omite los procesos reales (`ruta[0] != '\0'`) y, mientras falten bloques, toma el primer marco con `-1`, le asigna el PID e incrementa `bloques_cargados`; se detiene si la memoria se llena.

### `buscar_proceso(const Sistema *s, int pid)` (linea 123)

- Proposito: Busca un proceso por su PID dentro de la cola.
- Parametros: `s`: puntero const al `Sistema`; `pid`: identificador buscado.
- Retorno: `int`: indice del proceso en `s->procesos`, o `-1` si no existe.
- Papel concreto: Es la base de las validaciones de PID duplicado en `agregar_proceso`/`agregar_proceso_real` y de la busqueda al liberar o reapear.

### `mostrar_estado(const Sistema *s)` (linea 135)

- Proposito: Imprime el estado de los modos simulados (1 a 4).
- Parametros: `s`: puntero const al `Sistema`.
- Retorno: `void`; escribe en `stdout`.
- Papel concreto: Dibuja los 256 marcos (`.` gris si libres, `P<pid>` verde si ocupados) y una tabla con PID, nombre, bloques, cargados y estado coloreado segun este complete, parcial o en espera.

### `agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques)` (linea 184)

- Proposito: Agrega un proceso simulado a la cola.
- Parametros: `s`: puntero al `Sistema`; `pid`: identificador; `nombre`: etiqueta legible; `bloques`: paginas solicitadas.
- Retorno: `int`: `0` exito, `-1` cola llena, `-2` PID duplicado, `-3` bloques invalidos.
- Papel concreto: Valida las tres condiciones, copia el nombre con terminador explicitamente nulo, deja `ruta` vacia y los campos de tiempo a cero, incrementa `num_procesos` y llama a `asignar_memoria`. Ya no rechaza bloques mayores que `TOTAL_FRAMES`.

### `liberar_proceso(Sistema *s, int pid)` (linea 216)

- Proposito: Finaliza un proceso y devuelve sus marcos al sistema.
- Parametros: `s`: puntero al `Sistema`; `pid`: proceso a finalizar.
- Retorno: `int`: `0` exito o `-1` si el PID no existe.
- Papel concreto: Copia el nombre para el mensaje, libera y pone a cero (`memset`) cada marco del PID, desplaza la cola, reasigna los bloques simulados pendientes y recarga con `cargar_pendientes` los bloques que faltaban a los procesos reales.

### `modo_crear(Sistema *s)` (linea 259)

- Proposito: Interfaz interactiva del modo 1 para crear procesos simulados.
- Parametros: `s`: puntero al `Sistema`.
- Retorno: `void`; lee `stdin` y escribe `stdout`.
- Papel concreto: Bucle `do...while`: valida capacidad, pide PID con `atoi`, nombre con `fgets`/`strcspn` y bloques, traduce el codigo de `agregar_proceso` a mensajes y repite mientras la respuesta sea `s` o `S`.

### `modo_liberar(Sistema *s)` (linea 319)

- Proposito: Interfaz interactiva del modo 2 para finalizar un proceso.
- Parametros: `s`: puntero al `Sistema`.
- Retorno: `void`; lee `stdin` y escribe `stdout`.
- Papel concreto: Verifica que haya procesos, lee el PID con `fgets` + `atoi`, invoca `liberar_proceso` e informa si no se encontro.

### `menu_mostrar_opciones(void)` (linea 340)

- Proposito: Imprime las cuatro opciones del menu interactivo.
- Parametros: Ninguno.
- Retorno: `void`.
- Papel concreto: Funcion `static` auxiliar que separa la presentacion del menu de la logica de `modo_menu`.

### `modo_menu(Sistema *s)` (linea 348)

- Proposito: Menu continuo del modo 4: agregar, liberar y ver estado.
- Parametros: `s`: puntero al `Sistema`.
- Retorno: `void`; termina cuando se elige la opcion 4 o llega EOF.
- Papel concreto: En cada ciclo muestra el estado y el menu, lee una opcion con `atoi` y despacha 1 (agregar con las mismas validaciones del modo 1), 2 (liberar), 3 (no hace nada porque el estado ya se mostro), 4 (salir) o mensaje de opcion invalida.

### `modo_auto(Sistema *s)` (linea 431)

- Proposito: Demostracion automatica del modo 3.
- Parametros: `s`: puntero al `Sistema`.
- Retorno: `void`.
- Papel concreto: Secuencia de seis pasos con pausas de `usleep`: crear tres procesos, agregar dos mas, liberar el editor, liberar terminal y crear juego, intentar el gigante de 15 bloques y liberar todos, imprimiendo el estado tras cada paso.

### `ahora_segundos(void)` (linea 495)

- Proposito: Obtiene el instante actual del reloj monotonico en segundos.
- Parametros: Ninguno.
- Retorno: `double`: segundos desde un punto arbitrario, o `0.0` si falla `clock_gettime`.
- Papel concreto: Usa `clock_gettime(CLOCK_MONOTONIC, &ts)` y suma `tv_sec + tv_nsec/1e9`. Es la base de la medicion de tiempo real del modo 5 y del plazo simulado.

### `duracion_aleatoria(void)` (linea 505)

- Proposito: Genera la duracion simulada de un proceso real.
- Parametros: Ninguno.
- Retorno: `unsigned int`: milisegundos entre 200 y 3000.
- Papel concreto: Calcula `DURACION_MIN_MS + rand() % (DURACION_MAX_MS - DURACION_MIN_MS + 1)`; ya no duerme al hijo, solo fija el plazo `+t` que se anota al ejecutar.

### `es_ejecutable(const char *ruta)` (linea 511)

- Proposito: Valida que una ruta corresponda a un archivo ejecutable.
- Parametros: `ruta`: cadena con la ruta al archivo.
- Retorno: `int`: `1` si es regular y ejecutable, `0` en caso contrario.
- Papel concreto: Encadena `stat`, la macro `S_ISREG` y `access(ruta, X_OK)`; se usa antes de abrir, copiar o ejecutar cualquier binario.

### `buscar_marco_libre(const Sistema *s)` (linea 524)

- Proposito: Localiza el primer marco disponible.
- Parametros: `s`: puntero const al `Sistema`.
- Retorno: `int`: indice del primer marco `-1`, o `-1` si los 256 estan ocupados.
- Papel concreto: Factoriza la busqueda de hueco para la carga real, equivalente al `first-fit` de `asignar_memoria` pero reutilizable por `cargar_pendientes`.

### `cargar_bloque_desde_archivo(Sistema *s, int idx, int marco, int bloque)` (linea 538)

- Proposito: Copia fisicamente una pagina del binario a un marco del buffer.
- Parametros: `s`: sistema; `idx`: indice del proceso real; `marco`: destino; `bloque`: pagina de origen.
- Retorno: `int`: `0` si la copia termino, `-1` si fallo `open` o `pread`.
- Papel concreto: Abre con `open(O_RDONLY)`, calcula `offset = bloque * 4096`, lee con `pread` directamente en `memoria + marco*4096`, cierra, rellena el resto del marco con `memset`, registra PID/offset/bytes, incrementa `bloques_cargados` e imprime la linea de carga.

### `cargar_pendientes(Sistema *s, int idx)` (linea 573)

- Proposito: Copia al buffer todos los bloques que le faltan a un proceso real.
- Parametros: `s`: sistema; `idx`: indice del proceso en la cola.
- Retorno: `int`: numero de bloques copiados en esta llamada (0 si no es real o no hay huecos).
- Papel concreto: Mientras `bloques_cargados < bloques_total`, pide un marco libre con `buscar_marco_libre` y delega en `cargar_bloque_desde_archivo`; se usa al registrar y de nuevo despues de liberar otro proceso.

### `agregar_proceso_real(Sistema *s, const char *ruta, int pid, int bloques, long duracion_ms)` (linea 592)

- Proposito: Registra un binario real y dispara su carga fisica.
- Parametros: `s`: sistema; `ruta`: ruta del ejecutable; `pid`: PID del hijo; `bloques`: paginas; `duracion_ms`: plazo simulado.
- Retorno: `int`: `0` exito, `-1` cola llena, `-2` PID duplicado.
- Papel concreto: Extrae el nombre base con `strrchr`, guarda la ruta, anota `inicio_seg = ahora_segundos()` y `duracion_sim_ms`, deja `tiempo_real = 0` y `terminado = 0`, incrementa `num_procesos` y llama a `cargar_pendientes` sobre el nuevo indice.

### `mostrar_estado_carga(const Sistema *s)` (linea 625)

- Proposito: Muestra el estado del modo 5 con tiempos y bytes reales.
- Parametros: `s`: puntero const al `Sistema`.
- Retorno: `void`.
- Papel concreto: Imprime el tamano del buffer (256 x 4096 = 1.00 MiB), el mapa de 256 marcos en filas de 16, el contador de ocupados, la tabla PID/archivo/bloques/cargados/tiempo real/+simulado/estado y el detalle de hasta 24 marcos con offset y bytes.

### `mostrar_marco(const Sistema *s, int marco)` (linea 691)

- Proposito: Vuelca los primeros 64 bytes de un marco en hexadecimal y ASCII.
- Parametros: `s`: puntero const al `Sistema`; `marco`: indice a volcar.
- Retorno: `void`; avisa si el marco esta fuera de rango o libre.
- Papel concreto: Apunta a `memoria + marco*4096`, imprime cuatro filas de 16 bytes con offsets `0000`, `0010`, `0020`, `0030`, la columna ASCII con `putchar` y puntos para los no imprimibles. Permite comprobar la cabecera `.ELF` de los binarios copiados.

### `ejecutar_binario(Sistema *s, int argc, char **argv, int start)` (linea 722)

- Proposito: Valida, lanza y registra un binario real con argumentos.
- Parametros: `s`: sistema; `argc`/`argv`: argumentos; `start`: indice de la ruta dentro de `argv`.
- Retorno: `int`: `0` si se lanzo y registro, `-1` si faltan argumentos, la ruta no es valida, falla `fork` o no se pudo registrar.
- Papel concreto: Verifica con `es_ejecutable`, calcula bloques por `st_size` redondeado, copia hasta 15 argumentos a `args[]` terminados en `NULL`, elige `duracion_aleatoria`, hace `fork`; el hijo llama a `execv(ruta, args)` y `_exit(127)` si falla; el padre registra el proceso con `agregar_proceso_real` (matando al hijo si no cabe) e imprime `t simulado`.

### `reapear_hijos(Sistema *s)` (linea 784)

- Proposito: Recolecta los hijos reales que ya terminaron sin bloquear.
- Parametros: `s`: puntero al `Sistema`.
- Retorno: `int`: `1` si hubo cambios, `0` si no.
- Papel concreto: Usa `waitpid(-1, &estado, WNOHANG)` en bucle; para cada PID registrado marca `terminado = 1` y calcula `tiempo_real = ahora_segundos() - inicio_seg`. No libera marcos: eso lo hace la descarga.

### `descargar_procesos(Sistema *s)` (linea 803)

- Proposito: Descarga los marcos cuando se cumple real + simulado.
- Parametros: `s`: puntero al `Sistema`.
- Retorno: `int`: `1` si descargo al menos un proceso, `0` si no.
- Papel concreto: Para cada proceso terminado cuyo transcurrido supera `duracion_sim_ms`, calcula `simulado = duracion_sim_ms/1000 - tiempo_real` (nunca negativo), imprime `Descargando ... real X s + Y s (simulado)` y llama a `liberar_proceso`, que limpia y reasigna los marcos.

### `terminar_todos(Sistema *s)` (linea 831)

- Proposito: Termina los hijos reales y deja el sistema reutilizable.
- Parametros: `s`: puntero al `Sistema`.
- Retorno: `void`.
- Papel concreto: Envia `SIGTERM` a cada PID registrado, los recolecta con `waitpid` y llama a `sistema_limpiar` (no a `sistema_init`) para conservar el buffer de 1 MiB.

### `dividir_comandos(char *linea, char **argv, int max)` (linea 845)

- Proposito: Divide una linea de comando en tokens separados por espacios o tabuladores.
- Parametros: `linea`: buffer modificable; `argv`: arreglo de punteros; `max`: capacidad maxima.
- Retorno: `int`: cantidad de argumentos obtenidos.
- Papel concreto: Coloca `\0` en los separadores, guarda punteros a cada token en `argv`, anade el `NULL` final y se usa para `e <ruta> [args...]`.

### `modo_fork(Sistema *s, int argc, char **argv)` (linea 868)

- Proposito: Modo 5: carga real de binarios con interfaz no bloqueante.
- Parametros: `s`: sistema; `argc` y `argv`: argumentos del programa (rutas iniciales desde `argv[2]`).
- Retorno: `void`; sale con `q`, EOF o error de `select`.
- Papel concreto: Siembra `srand(time(NULL) ^ getpid())`, lanza los binarios iniciales, muestra comandos `e`, `v`, `l`, `t`, `q` y entra en un bucle que llama a `reapear_hijos` y `descargar_procesos`, espera 200 ms con `select`, lee la linea y ejecuta el comando; al salir invoca `terminar_todos`.

### `uso(const char *prog)` (linea 956)

- Proposito: Imprime la ayuda del programa en stderr.
- Parametros: `prog`: nombre del ejecutable (`argv[0]`).
- Retorno: `void`.
- Papel concreto: Enumera las cinco opciones y muestra ejemplos, incluido `5 /bin/ls /bin/true` y `e /bin/sleep 5` con argumentos.

### `main(int argc, char **argv)` (linea 975)

- Proposito: Punto de entrada: valida la opcion y coordina todos los modos.
- Parametros: `argc` y `argv`: argumentos de la linea de comandos.
- Retorno: `int`: `0` en salida normal, `1` si faltan argumentos o la opcion no existe.
- Papel concreto: Sin argumentos muestra `uso` y termina; con argumentos reserva el sistema con `sistema_init`, despacha 1 a 5 (el 5 recibe `argc`/`argv` enteros), muestra `uso` en `default` y siempre libera el buffer con `sistema_destruir` antes de retornar.

## 3. Funciones del sistema


Funciones y macros nativas que aparecen en el codigo (lista extraida del archivo, sin comentarios ni cadenas).


### `atoi()`

- Cabecera: `<stdlib.h>`
- Proposito: Convierte una cadena a entero.
- Parametros: Un puntero a la cadena terminada en nulo.
- Retorno: `int`: el valor convertido, o `0` si no hay conversion valida.
- Uso concreto: Lee PID, bloques, la opcion de `main`, el numero de marco de `v` y los tokens de `dividir_comandos`.

### `strncpy()`

- Cabecera: `<string.h>`
- Proposito: Copia a lo sumo n caracteres de una cadena a otro buffer.
- Parametros: Destino, origen y numero maximo de caracteres.
- Retorno: `char *`: el destino. No garantiza el terminador si el origen es mas largo.
- Uso concreto: Copia `nombre`, `nombre_eliminado`, `p->ruta` y el nombre base, anadiendo siempre `\0` manualmente.

### `strcspn()`

- Cabecera: `<string.h>`
- Proposito: Mide el prefijo que no contiene ningun caracter del conjunto dado.
- Parametros: La cadena y el conjunto de caracteres a rechazar.
- Retorno: `size_t`: indice del primer caracter del conjunto.
- Uso concreto: Con `nombre[strcspn(nombre, "\n")] = '\0'` quita el salto de linea dejado por `fgets`.

### `strrchr()`

- Cabecera: `<string.h>`
- Proposito: Busca la ultima aparicion de un caracter en una cadena.
- Parametros: La cadena y el caracter buscado (`'/'`).
- Retorno: `char *`: puntero a esa aparicion o `NULL` si no existe.
- Uso concreto: En `agregar_proceso_real` extrae el nombre base de la ruta (`/bin/true` -> `true`).

### `fgets()`

- Cabecera: `<stdio.h>`
- Proposito: Lee como maximo una linea de un flujo.
- Parametros: Buffer destino, tamano del buffer y flujo `FILE *` (aqui `stdin`).
- Retorno: `char *`: el buffer, o `NULL` en EOF/error.
- Uso concreto: Lee todas las respuestas interactivas de los modos 1, 2, 4 y 5 sin los problemas de `scanf`.

### `printf()`

- Cabecera: `<stdio.h>`
- Proposito: Escribe texto formateado en `stdout`.
- Parametros: Cadena de formato y argumentos variables.
- Retorno: `int`: numero de caracteres escritos, o negativo si hay error.
- Uso concreto: Imprime estados, tablas, lineas de carga con offsets/bytes, el volcado hex y los mensajes de descarga.

### `fprintf()`

- Cabecera: `<stdio.h>`
- Proposito: Escribe texto formateado en un flujo cualquiera.
- Parametros: Flujo `FILE *`, cadena de formato y argumentos.
- Retorno: `int`: numero de caracteres escritos, o negativo si hay error.
- Uso concreto: `uso()` escribe la ayuda en `stderr` con `fprintf(stderr, ...)`.

### `putchar()`

- Cabecera: `<stdio.h>`
- Proposito: Escribe un caracter en `stdout`.
- Parametros: El caracter a escribir (un `int` convertible a `unsigned char`).
- Retorno: `int`: el caracter escrito o `EOF` si hay error.
- Uso concreto: En `mostrar_marco` dibuja la columna ASCII del volcado, sustituyendo los no imprimibles por `.`.

### `fflush()`

- Cabecera: `<stdio.h>`
- Proposito: Fuerza la escritura de los datos pendientes de un flujo.
- Parametros: El flujo `FILE *` (aqui `stdout`).
- Retorno: `int`: `0` si tuvo exito o `EOF` si hay error.
- Uso concreto: Se llama tras imprimir `fork> ` para que el prompt aparezca antes del `select`.

### `perror()`

- Cabecera: `<stdio.h>`
- Proposito: Imprime en `stderr` un mensaje seguido de la descripcion de `errno`.
- Parametros: Cadena de contexto que identifica la operacion fallida.
- Retorno: `void`.
- Uso concreto: Informa de fallos de `calloc`, `open`, `pread`, `stat`, `fork`, `execv` y `select`.

### `usleep()`

- Cabecera: `<unistd.h>`
- Proposito: Suspende la ejecucion durante microsegundos.
- Parametros: Microsegundos a dormir (800000 o 1200000).
- Retorno: `int`: `0` si tuvo exito o `-1` si fallo.
- Uso concreto: Solo se usa en `modo_auto` para pausar entre pasos de la demostracion.

### `rand()`

- Cabecera: `<stdlib.h>`
- Proposito: Devuelve un numero pseudoaleatorio entero.
- Parametros: Ninguno.
- Retorno: `int`: valor entre `0` y `RAND_MAX`.
- Uso concreto: Con el modulo del rango produce la duracion simulada de 200 a 3000 ms.

### `srand()`

- Cabecera: `<stdlib.h>`
- Proposito: Inicializa la semilla del generador pseudoaleatorio.
- Parametros: Un `unsigned int` con la semilla.
- Retorno: `void`.
- Uso concreto: `modo_fork` la siembra con `time(NULL) ^ getpid()` para variar las duraciones entre ejecuciones.

### `time()`

- Cabecera: `<time.h>`
- Proposito: Devuelve el tiempo actual de calendario en segundos.
- Parametros: Puntero a `time_t` donde guardar el valor, o `NULL`.
- Retorno: `time_t`: segundos desde la epoca.
- Uso concreto: Aporta la mitad de la semilla aleatoria del modo 5; el tiempo de medicion usa `clock_gettime`, no `time`.

### `getpid()`

- Cabecera: `<unistd.h>`
- Proposito: Devuelve el PID del proceso llamante.
- Parametros: Ninguno.
- Retorno: `pid_t`: identificador del proceso actual.
- Uso concreto: Completa la semilla de `srand` para que cada ejecucion tenga duraciones distintas.

### `fork()`

- Cabecera: `<unistd.h>`
- Proposito: Crea un proceso hijo copiando el actual.
- Parametros: Ninguno.
- Retorno: `pid_t`: `0` en el hijo, PID del hijo en el padre, `-1` si falla.
- Uso concreto: En `ejecutar_binario` separa al hijo real (que ejecuta `execv`) del padre que registra y supervisa el proceso.

### `exit()`

- Cabecera: `<stdlib.h>`
- Proposito: Termina el proceso y vacia los buffers de `stdio`.
- Parametros: Codigo de salida (`1` en este programa).
- Retorno: No retorna.
- Uso concreto: Se usa cuando `calloc` no puede reservar el buffer fisico en `sistema_init`.

### `_exit()`

- Cabecera: `<unistd.h>`
- Proposito: Termina el proceso inmediatamente sin limpieza de `stdio`.
- Parametros: Codigo de salida (`127`).
- Retorno: No retorna.
- Uso concreto: Lo usa el hijo si `execv` falla, evitando duplicar los buffers heredados del padre.

### `calloc()`

- Cabecera: `<stdlib.h>`
- Proposito: Reserva y pone a cero un bloque de memoria.
- Parametros: Numero de elementos y tamano de cada elemento (`TOTAL_FRAMES`, `PAGINA_BYTES`).
- Retorno: `void *`: puntero al bloque, o `NULL` si falla.
- Uso concreto: Reserva en `sistema_init` los 256*4096 bytes (1 MiB) que simulan la memoria fisica.

### `free()`

- Cabecera: `<stdlib.h>`
- Proposito: Devuelve al heap un bloque reservado dinamicamente.
- Parametros: Puntero devuelto por `calloc`.
- Retorno: `void`.
- Uso concreto: `sistema_destruir` libera `s->memoria` al terminar `main` y lo deja en `NULL`.

### `memset()`

- Cabecera: `<string.h>`
- Proposito: Rellena un area de memoria con un byte concreto.
- Parametros: Destino, byte de relleno y cantidad de bytes.
- Retorno: `void *`: el destino.
- Uso concreto: Limpia el buffer entero en `sistema_limpiar`, un marco en `liberar_proceso` y el resto del marco tras `pread` en `cargar_bloque_desde_archivo`.

### `open()`

- Cabecera: `<fcntl.h>`
- Proposito: Abre un archivo y devuelve un descriptor.
- Parametros: Ruta y banderas (`O_RDONLY`).
- Retorno: `int`: descriptor, o `-1` si falla.
- Uso concreto: `cargar_bloque_desde_archivo` abre el binario en solo lectura antes de copiar cada bloque.

### `pread()`

- Cabecera: `<unistd.h>`
- Proposito: Lee desde un descriptor en un offset absoluto sin mover el cursor.
- Parametros: Descriptor, buffer destino, cantidad de bytes y `off_t` de origen.
- Retorno: `ssize_t`: bytes leidos, `0` en fin de archivo, `-1` si hay error.
- Uso concreto: Copia exactamente 4096 bytes de cada bloque del archivo a `memoria + marco*4096`; es la carga fisica real del modo 5.

### `close()`

- Cabecera: `<unistd.h>`
- Proposito: Cierra un descriptor de archivo.
- Parametros: Descriptor devuelto por `open`.
- Retorno: `int`: `0` si tuvo exito o `-1` si fallo.
- Uso concreto: Se invoca nada mas terminar cada `pread`, de modo que no queden descriptores abiertos.

### `clock_gettime()`

- Cabecera: `<time.h>`
- Proposito: Lee un reloj del sistema con resolucion de nanosegundos.
- Parametros: Identificador del reloj (`CLOCK_MONOTONIC`) y puntero a `struct timespec`.
- Retorno: `int`: `0` si tuvo exito o `-1` si fallo.
- Uso concreto: `ahora_segundos` lo usa para medir el instante de inicio, la duracion real hasta `waitpid` y el plazo total del proceso.

### `stat()`

- Cabecera: `<sys/stat.h>`
- Proposito: Obtiene metadatos de un archivo.
- Parametros: Ruta y puntero a `struct stat`.
- Retorno: `int`: `0` si tuvo exito o `-1` si fallo.
- Uso concreto: `es_ejecutable` comprueba el tipo y `ejecutar_binario` usa `st_size` para calcular los bloques.

### `S_ISREG()`

- Cabecera: `<sys/stat.h>`
- Proposito: Macro que comprueba si el modo de un `stat` corresponde a archivo regular.
- Parametros: El campo `st_mode` de `struct stat`.
- Retorno: `int`: distinto de cero si es archivo regular.
- Uso concreto: Evita aceptar directorios, dispositivos o enlaces como binarios en `es_ejecutable`.

### `access()`

- Cabecera: `<unistd.h>`
- Proposito: Comprueba permisos de acceso a una ruta.
- Parametros: Ruta y modo de acceso (`X_OK`).
- Retorno: `int`: `0` si el permiso se concede o `-1` si no.
- Uso concreto: Confirma que el usuario pueda ejecutar el binario antes de abrirlo y lanzarlo.

### `kill()`

- Cabecera: `<signal.h>`
- Proposito: Envia una señal a un proceso.
- Parametros: PID destino y señal (`SIGTERM`).
- Retorno: `int`: `0` si tuvo exito o `-1` si fallo.
- Uso concreto: Termina al hijo si no se pudo registrar y a todos los hijos vivos en `terminar_todos`.

### `waitpid()`

- Cabecera: `<sys/wait.h>`
- Proposito: Recolecta el estado de un hijo terminado.
- Parametros: PID (`-1` cualquiera), puntero al estado y opciones (`WNOHANG` o `0`).
- Retorno: `pid_t`: PID recolectado, `0` con `WNOHANG` si ninguno termino, `-1` si hay error.
- Uso concreto: `reapear_hijos` sondea sin bloquear y anota el tiempo real; `terminar_todos` espera de forma bloqueante.

### `select()`

- Cabecera: `<sys/select.h>`
- Proposito: Espera a que descriptores esten listos, con tiempo limite.
- Parametros: Maximo descriptor + 1, conjuntos de lectura/escritura/error y `struct timeval`.
- Retorno: `int`: descriptores listos, `0` si expiro el plazo, `-1` si hay error.
- Uso concreto: Con 200 ms permite atender comandos y, entre tanto, recolectar y descargar procesos.

### `FD_ZERO()`

- Cabecera: `<sys/select.h>`
- Proposito: Macro que inicializa un conjunto de descriptores vacio.
- Parametros: Un `fd_set *`.
- Retorno: `void` (macro).
- Uso concreto: Prepara `rfds` en cada iteracion del bucle de `modo_fork`.

### `FD_SET()`

- Cabecera: `<sys/select.h>`
- Proposito: Macro que anade un descriptor al conjunto.
- Parametros: Descriptor (`STDIN_FILENO`) y `fd_set *`.
- Retorno: `void` (macro).
- Uso concreto: Anade la entrada estandar para que `select` avise cuando el usuario escriba un comando.

### `execv()`

- Cabecera: `<unistd.h>`
- Proposito: Sustituye el proceso actual por el ejecutable indicado.
- Parametros: Ruta del binario y arreglo de argumentos terminado en `NULL`.
- Retorno: `int`: solo retorna `-1` si falla; en exito no regresa.
- Uso concreto: El hijo ejecuta de verdad el binario solicitado con sus argumentos (`e /bin/sleep 5`).

### `sizeof()`

- Cabecera: `operador del lenguaje C`
- Proposito: Devuelve el tamano en bytes de un tipo u objeto.
- Parametros: Un tipo o una expresion; no se evalúa la expresion.
- Retorno: `size_t`: tamano en bytes.
- Uso concreto: Fija los tamanos de los buffers de lectura (`linea`, `nombre`) y el número de elementos en las reservas.
