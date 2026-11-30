# Programa 12 — Código y referencia de funciones

Documento autónomo: contiene la copia exacta de `programs/program-12/nodo.c`, `programs/program-12/Dockerfile` y `programs/program-12/docker-compose.yml`, además de la referencia de todas las funciones propias y del sistema. Los bloques numerados se generaron con un script Python y las líneas conservan su contenido original; al quitar el prefijo `NNNN | ` se obtiene el archivo fuente.

## 1. Código completo

### 1.1 `nodo.c` (744 líneas)

```c
   1 | /*
   2 |  * Programa 12 - comunicacion en red con 4 nodos y tolerancia a fallos.
   3 |  *
   4 |  * Compilacion:
   5 |  *   gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
   6 |  *
   7 |  * Uso local (4 procesos en la misma maquina):
   8 |  *   NODE_ID=1 ./nodo --auto &
   9 |  *   NODE_ID=2 ./nodo --auto &
  10 |  *   NODE_ID=3 ./nodo --auto &
  11 |  *   NODE_ID=4 ./nodo --auto &
  12 |  *
  13 |  * Uso en Docker: cada contenedor recibe NODE_ID=1..4 y NODO_HOST="n%d".
  14 |  *
  15 |  * Topicos:
  16 |  *   TCP  PUERTO_BASE + ID  -> mensajes MSG / FWD / ACK
  17 |  *   UDP  PUERTO_BASE + ID  -> heartbeats "HB <id>" cada 2 s
  18 |  *   Servidor activo        -> menor ID vivo; con 6 s sin heartbeat se expulsa.
  19 |  */
  20 | 
  21 | #include <arpa/inet.h>
  22 | #include <errno.h>
  23 | #include <fcntl.h>
  24 | #include <netdb.h>
  25 | #include <netinet/in.h>
  26 | #include <pthread.h>
  27 | #include <signal.h>
  28 | #include <stdio.h>
  29 | #include <stdlib.h>
  30 | #include <string.h>
  31 | #include <sys/select.h>
  32 | #include <sys/socket.h>
  33 | #include <sys/types.h>
  34 | #include <time.h>
  35 | #include <unistd.h>
  36 | 
  37 | #define NUM_NODOS        4
  38 | #define PUERTO_BASE_DEF  7100
  39 | #define INTERVALO_HB     2.0
  40 | #define TIMEOUT_HB       6.0
  41 | #define INTERVALO_AUTO   5.0
  42 | #define MAX_LINEA        1024
  43 | #define MAX_TEXTO        512
  44 | 
  45 | typedef struct {
  46 |     int id;
  47 |     int activo;
  48 |     double ultimo;
  49 | } Nodo;
  50 | 
  51 | typedef struct {
  52 |     int fd;
  53 |     struct sockaddr_in dir;
  54 | } Conexion;
  55 | 
  56 | /* Declaraciones adelantadas (orden de definicion mas abajo). */
  57 | static void procesar_linea(int fd, char *linea);
  58 | static void imprimir_estado(void);
  59 | 
  60 | static Nodo nodos[NUM_NODOS + 1];
  61 | static struct sockaddr_in dirs[NUM_NODOS + 1];
  62 | static pthread_mutex_t tabla_mtx = PTHREAD_MUTEX_INITIALIZER;
  63 | static volatile sig_atomic_t fin = 0;
  64 | static volatile sig_atomic_t escucha_fd = -1;
  65 | static int id_local = 0;
  66 | static int puerto_base = PUERTO_BASE_DEF;
  67 | static int modo_auto = 0;
  68 | static int servidor = 1;
  69 | 
  70 | /* Instante actual en segundos, reloj monotónico. */
  71 | static double ahora(void) {
  72 |     struct timespec ts;
  73 | 
  74 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
  75 |         return 0.0;
  76 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
  77 | }
  78 | 
  79 | static void uso(const char *prog) {
  80 |     fprintf(stderr,
  81 |             "Uso: %s [ID] [--auto]\n"
  82 |             "  ID       1..4 (o variable de entorno NODE_ID)\n"
  83 |             "  --auto   enviar 'HOLA desde N#<id>' al servidor cada 5 s\n"
  84 |             "Variables de entorno:\n"
  85 |             "  NODE_ID      1..4\n"
  86 |             "  PUERTO_BASE  por defecto 7100; el nodo usa PUERTO_BASE + ID\n"
  87 |             "  NODO_HOST    plantilla del peer, por defecto 127.0.0.1; "
  88 |             "en Docker usar 'n%%d'\n",
  89 |             prog);
  90 | }
  91 | 
  92 | /* Lee ID, puerto y plantilla de host. Devuelve 0 o -1. */
  93 | static int leer_config(int argc, char **argv, char *plantilla, size_t cap) {
  94 |     int id = 0;
  95 |     int automatico = 0;
  96 |     long valor;
  97 |     char *sobrante;
  98 |     const char *entorno;
  99 |     int i;
 100 | 
 101 |     for (i = 1; i < argc; i++) {
 102 |         if (strcmp(argv[i], "--auto") == 0) {
 103 |             automatico = 1;
 104 |             continue;
 105 |         }
 106 |         if (strcmp(argv[i], "--help") == 0) {
 107 |             uso(argv[0]);
 108 |             exit(0);
 109 |         }
 110 |         valor = strtol(argv[i], &sobrante, 10);
 111 |         if (*sobrante != '\0' || valor < 1 || valor > NUM_NODOS)
 112 |             return -1;
 113 |         id = (int)valor;
 114 |     }
 115 | 
 116 |     if (id == 0) {
 117 |         entorno = getenv("NODE_ID");
 118 |         if (entorno != NULL) {
 119 |             valor = strtol(entorno, &sobrante, 10);
 120 |             if (*sobrante != '\0' || valor < 1 || valor > NUM_NODOS)
 121 |                 return -1;
 122 |             id = (int)valor;
 123 |         }
 124 |     }
 125 |     if (id == 0)
 126 |         return -1;
 127 | 
 128 |     entorno = getenv("PUERTO_BASE");
 129 |     if (entorno != NULL) {
 130 |         valor = strtol(entorno, &sobrante, 10);
 131 |         if (*sobrante != '\0' || valor < 1024 || valor > 60000 - NUM_NODOS)
 132 |             return -1;
 133 |         puerto_base = (int)valor;
 134 |     }
 135 | 
 136 |     entorno = getenv("NODO_HOST");
 137 |     if (entorno == NULL)
 138 |         entorno = "127.0.0.1";
 139 |     snprintf(plantilla, cap, "%s", entorno);
 140 | 
 141 |     id_local = id;
 142 |     modo_auto = automatico;
 143 |     return 0;
 144 | }
 145 | 
 146 | /* Todos los nodos empiezan como "vivos" para no elecciones falsas al arrancar. */
 147 | static void inicializar_tabla(void) {
 148 |     double ahora_s = ahora();
 149 |     int i;
 150 | 
 151 |     for (i = 1; i <= NUM_NODOS; i++) {
 152 |         nodos[i].id = i;
 153 |         nodos[i].activo = 1;
 154 |         nodos[i].ultimo = ahora_s;
 155 |     }
 156 |     servidor = 1;
 157 | }
 158 | 
 159 | /* Resuelve n1..n4 (o la IP indicada) y guarda las direcciones en dirs[]. */
 160 | static int preparar_direcciones(const char *plantilla) {
 161 |     struct addrinfo indicaciones;
 162 |     struct addrinfo *resultado;
 163 |     char host[128];
 164 |     char puerto[16];
 165 |     int i;
 166 | 
 167 |     memset(&indicaciones, 0, sizeof(indicaciones));
 168 |     indicaciones.ai_family = AF_INET;
 169 |     indicaciones.ai_socktype = SOCK_STREAM;
 170 |     indicaciones.ai_flags = AI_NUMERICSERV;
 171 | 
 172 |     for (i = 1; i <= NUM_NODOS; i++) {
 173 |         if (strstr(plantilla, "%d") != NULL)
 174 |             snprintf(host, sizeof(host), plantilla, i);
 175 |         else
 176 |             snprintf(host, sizeof(host), "%s", plantilla);
 177 |         snprintf(puerto, sizeof(puerto), "%d", puerto_base + i);
 178 | 
 179 |         resultado = NULL;
 180 |         if (getaddrinfo(host, puerto, &indicaciones, &resultado) != 0 ||
 181 |             resultado == NULL) {
 182 |             fprintf(stderr, "N#%d: no se pudo resolver %s:%s\n",
 183 |                     id_local, host, puerto);
 184 |             return -1;
 185 |         }
 186 |         memcpy(&dirs[i], resultado->ai_addr, sizeof(dirs[i]));
 187 |         freeaddrinfo(resultado);
 188 |     }
 189 |     return 0;
 190 | }
 191 | 
 192 | /* Conexion TCP no bloqueante con plazo de 500 ms; devuelve -1 si falla. */
 193 | static int conectar_tcp(int id) {
 194 |     int fd;
 195 |     int banderas;
 196 |     int rc;
 197 |     struct sockaddr_in dir;
 198 |     struct timeval espera;
 199 |     fd_set escritura;
 200 |     int error;
 201 |     socklen_t tam = sizeof(error);
 202 | 
 203 |     fd = socket(AF_INET, SOCK_STREAM, 0);
 204 |     if (fd < 0) {
 205 |         perror("socket");
 206 |         return -1;
 207 |     }
 208 |     dir = dirs[id];
 209 |     banderas = fcntl(fd, F_GETFL, 0);
 210 |     if (banderas < 0 || fcntl(fd, F_SETFL, banderas | O_NONBLOCK) < 0) {
 211 |         close(fd);
 212 |         return -1;
 213 |     }
 214 |     rc = connect(fd, (struct sockaddr *)&dir, sizeof(dir));
 215 |     if (rc < 0 && errno == EINPROGRESS) {
 216 |         FD_ZERO(&escritura);
 217 |         FD_SET(fd, &escritura);
 218 |         espera.tv_sec = 0;
 219 |         espera.tv_usec = 500000;
 220 |         rc = select(fd + 1, NULL, &escritura, NULL, &espera);
 221 |         if (rc > 0)
 222 |             getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &tam);
 223 |         else
 224 |             error = ETIMEDOUT;
 225 |     } else {
 226 |         error = (rc == 0) ? 0 : errno;
 227 |     }
 228 |     if (error != 0) {
 229 |         close(fd);
 230 |         return -1;
 231 |     }
 232 |     fcntl(fd, F_SETFL, banderas);
 233 |     espera.tv_sec = 2;
 234 |     espera.tv_usec = 0;
 235 |     setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &espera, sizeof(espera));
 236 |     setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &espera, sizeof(espera));
 237 |     return fd;
 238 | }
 239 | 
 240 | /* Envia todas las bytes de una linea; devuelve 0 o -1. */
 241 | static int enviar_texto(int fd, const char *linea) {
 242 |     size_t total = strlen(linea);
 243 |     size_t enviado = 0;
 244 | 
 245 |     while (enviado < total) {
 246 |         ssize_t n = send(fd, linea + enviado, total - enviado, 0);
 247 |         if (n < 0) {
 248 |             if (errno == EINTR)
 249 |                 continue;
 250 |             return -1;
 251 |         }
 252 |         if (n == 0)
 253 |             return -1;
 254 |         enviado += (size_t)n;
 255 |     }
 256 |     return 0;
 257 | }
 258 | 
 259 | /* Cliente temporal: conecta, envia una linea y procesa las respuestas. */
 260 | static void enviar_tcp(int id, const char *linea) {
 261 |     int fd = conectar_tcp(id);
 262 |     char buf[MAX_LINEA];
 263 |     ssize_t n;
 264 | 
 265 |     if (fd < 0) {
 266 |         fprintf(stderr, "N#%d: N#%d no esta disponible\n", id_local, id);
 267 |         return;
 268 |     }
 269 |     if (enviar_texto(fd, linea) < 0) {
 270 |         close(fd);
 271 |         return;
 272 |     }
 273 |     shutdown(fd, SHUT_WR);
 274 |     while ((n = recv(fd, buf, sizeof(buf) - 1, 0)) > 0) {
 275 |         char *p;
 276 |         char *salto;
 277 |         buf[n] = '\0';
 278 |         p = buf;
 279 |         while ((salto = strchr(p, '\n')) != NULL) {
 280 |             *salto = '\0';
 281 |             if (*p != '\0')
 282 |                 procesar_linea(fd, p);
 283 |             p = salto + 1;
 284 |         }
 285 |     }
 286 |     close(fd);
 287 | }
 288 | 
 289 | /* Envia "MSG <origen> <texto>" al nodo destino. */
 290 | static void enviar_mensaje(int destino, int origen, const char *texto) {
 291 |     char linea[MAX_LINEA];
 292 | 
 293 |     if (destino < 1 || destino > NUM_NODOS)
 294 |         return;
 295 |     snprintf(linea, sizeof(linea), "MSG %d %s\n", origen, texto);
 296 |     enviar_tcp(destino, linea);
 297 | }
 298 | 
 299 | /* El servidor reenvia el mensaje a los otros clientes como FWD. */
 300 | static void reenviar_mensaje(int origen, const char *texto) {
 301 |     char linea[MAX_LINEA];
 302 |     int destinos[NUM_NODOS];
 303 |     int cantidad = 0;
 304 |     int i;
 305 | 
 306 |     snprintf(linea, sizeof(linea), "FWD %d %s\n", origen, texto);
 307 |     pthread_mutex_lock(&tabla_mtx);
 308 |     for (i = 1; i <= NUM_NODOS; i++) {
 309 |         if (i != id_local && i != origen && nodos[i].activo)
 310 |             destinos[cantidad++] = i;
 311 |     }
 312 |     pthread_mutex_unlock(&tabla_mtx);
 313 | 
 314 |     for (i = 0; i < cantidad; i++) {
 315 |         printf("[SERVIDOR N#%d] reenviando a N#%d: %s\n",
 316 |                id_local, destinos[i], texto);
 317 |         enviar_tcp(destinos[i], linea);
 318 |     }
 319 |     fflush(stdout);
 320 | }
 321 | 
 322 | /* Lee una linea terminada en '\n' de un socket. Devuelve 1 si hay datos. */
 323 | static int leer_linea(int fd, char *buf, size_t cap) {
 324 |     size_t usado = 0;
 325 |     ssize_t n;
 326 |     size_t i;
 327 | 
 328 |     while (usado < cap - 1) {
 329 |         n = recv(fd, buf + usado, cap - 1 - usado, 0);
 330 |         if (n <= 0)
 331 |             break;
 332 |         for (i = 0; i < (size_t)n; i++) {
 333 |             if (buf[usado + i] == '\n') {
 334 |                 buf[usado + i] = '\0';
 335 |                 return (usado + i > 0);
 336 |             }
 337 |         }
 338 |         usado += (size_t)n;
 339 |     }
 340 |     buf[usado] = '\0';
 341 |     return (usado > 0);
 342 | }
 343 | 
 344 | /* Interpreta HB, MSG, FWD y ACK. */
 345 | static void procesar_linea(int fd, char *linea) {
 346 |     int quien;
 347 |     int servidor_actual;
 348 |     char texto[MAX_TEXTO];
 349 |     char ack[MAX_LINEA];
 350 | 
 351 |     if (strncmp(linea, "HB ", 3) == 0) {
 352 |         quien = atoi(linea + 3);
 353 |         if (quien >= 1 && quien <= NUM_NODOS && quien != id_local) {
 354 |             pthread_mutex_lock(&tabla_mtx);
 355 |             nodos[quien].ultimo = ahora();
 356 |             nodos[quien].activo = 1;
 357 |             pthread_mutex_unlock(&tabla_mtx);
 358 |         }
 359 |         return;
 360 |     }
 361 |     if (strncmp(linea, "MSG ", 4) == 0) {
 362 |         if (sscanf(linea, "MSG %d %511[^\n]", &quien, texto) != 2)
 363 |             return;
 364 |         pthread_mutex_lock(&tabla_mtx);
 365 |         servidor_actual = servidor;
 366 |         pthread_mutex_unlock(&tabla_mtx);
 367 |         if (servidor_actual == id_local) {
 368 |             printf("[SERVIDOR N#%d] recibido de N#%d: %s\n",
 369 |                    id_local, quien, texto);
 370 |             snprintf(ack, sizeof(ack), "ACK %d %s\n", id_local, texto);
 371 |             enviar_texto(fd, ack);
 372 |             reenviar_mensaje(quien, texto);
 373 |         } else {
 374 |             printf("N#%d: mensaje directo de N#%d: %s (servidor N#%d)\n",
 375 |                    id_local, quien, texto, servidor_actual);
 376 |         }
 377 |         fflush(stdout);
 378 |         return;
 379 |     }
 380 |     if (strncmp(linea, "FWD ", 4) == 0) {
 381 |         if (sscanf(linea, "FWD %d %511[^\n]", &quien, texto) == 2) {
 382 |             printf("N#%d: reenvio de N#%d: %s\n", id_local, quien, texto);
 383 |             fflush(stdout);
 384 |         }
 385 |         return;
 386 |     }
 387 |     if (strncmp(linea, "ACK ", 4) == 0) {
 388 |         if (sscanf(linea, "ACK %d %511[^\n]", &quien, texto) == 2) {
 389 |             printf("N#%d: ACK de servidor N#%d: %s\n",
 390 |                    id_local, quien, texto);
 391 |             fflush(stdout);
 392 |         }
 393 |     }
 394 | }
 395 | 
 396 | /* Hilo dedicado a una conexion TCP entrante. */
 397 | static void *atender_conexion(void *arg) {
 398 |     Conexion *con = (Conexion *)arg;
 399 |     char linea[MAX_LINEA];
 400 | 
 401 |     if (leer_linea(con->fd, linea, sizeof(linea)) > 0)
 402 |         procesar_linea(con->fd, linea);
 403 |     close(con->fd);
 404 |     free(con);
 405 |     return NULL;
 406 | }
 407 | 
 408 | /* Hilo que acepta conexiones TCP y lanza un hilo por cada una. */
 409 | static void *hilo_aceptar(void *arg) {
 410 |     struct sockaddr_in cliente;
 411 |     socklen_t tam;
 412 |     pthread_t trabajador;
 413 |     Conexion *con;
 414 |     int fd;
 415 | 
 416 |     (void)arg;
 417 |     while (!fin) {
 418 |         tam = sizeof(cliente);
 419 |         fd = accept((int)escucha_fd, (struct sockaddr *)&cliente, &tam);
 420 |         if (fd < 0) {
 421 |             if (fin || errno == EBADF || errno == EINVAL)
 422 |                 break;
 423 |             if (errno == EINTR)
 424 |                 continue;
 425 |             perror("accept");
 426 |             continue;
 427 |         }
 428 |         con = malloc(sizeof(*con));
 429 |         if (con == NULL) {
 430 |             close(fd);
 431 |             continue;
 432 |         }
 433 |         con->fd = fd;
 434 |         con->dir = cliente;
 435 |         if (pthread_create(&trabajador, NULL, atender_conexion, con) != 0) {
 436 |             close(fd);
 437 |             free(con);
 438 |             continue;
 439 |         }
 440 |         pthread_detach(trabajador);
 441 |     }
 442 |     return NULL;
 443 | }
 444 | 
 445 | /* Expulsa nodos con mas de 6 s sin heartbeat y elige al menor vivo. */
 446 | static int reeleccion(void) {
 447 |     char avisos[MAX_LINEA];
 448 |     size_t usado = 0;
 449 |     double ahora_s;
 450 |     int mejor;
 451 |     int cambio;
 452 |     int i;
 453 | 
 454 |     pthread_mutex_lock(&tabla_mtx);
 455 |     ahora_s = ahora();
 456 |     for (i = 1; i <= NUM_NODOS; i++) {
 457 |         if (i == id_local || !nodos[i].activo)
 458 |             continue;
 459 |         if (ahora_s - nodos[i].ultimo > TIMEOUT_HB) {
 460 |             nodos[i].activo = 0;
 461 |             usado += (size_t)snprintf(avisos + usado, sizeof(avisos) - usado,
 462 |                                       "N#%d: N#%d sin heartbeat por 6 s, "
 463 |                                       "marcado como caido\n", id_local, i);
 464 |         }
 465 |     }
 466 |     mejor = id_local;
 467 |     for (i = 1; i <= NUM_NODOS; i++) {
 468 |         if (nodos[i].activo && i < mejor)
 469 |             mejor = i;
 470 |     }
 471 |     cambio = (mejor != servidor);
 472 |     servidor = mejor;
 473 |     pthread_mutex_unlock(&tabla_mtx);
 474 | 
 475 |     if (usado > 0) {
 476 |         printf("%s", avisos);
 477 |         fflush(stdout);
 478 |     }
 479 |     return cambio;
 480 | }
 481 | 
 482 | /* Envia y recibe heartbeats UDP cada 2 s y ejecuta la reeleccion. */
 483 | static void *hilo_heartbeat(void *arg) {
 484 |     struct sockaddr_in local;
 485 |     struct sockaddr_in remoto;
 486 |     struct timeval espera;
 487 |     fd_set lectura;
 488 |     char paquete[32];
 489 |     char buf[64];
 490 |     socklen_t tam;
 491 |     double limite;
 492 |     double restante;
 493 |     ssize_t n;
 494 |     int udp;
 495 |     int listo;
 496 |     int quien;
 497 |     int i;
 498 | 
 499 |     (void)arg;
 500 |     udp = socket(AF_INET, SOCK_DGRAM, 0);
 501 |     if (udp < 0) {
 502 |         perror("socket UDP");
 503 |         return NULL;
 504 |     }
 505 |     i = 1;
 506 |     setsockopt(udp, SOL_SOCKET, SO_REUSEADDR, &i, sizeof(i));
 507 |     memset(&local, 0, sizeof(local));
 508 |     local.sin_family = AF_INET;
 509 |     local.sin_addr.s_addr = htonl(INADDR_ANY);
 510 |     local.sin_port = htons((uint16_t)(puerto_base + id_local));
 511 |     if (bind(udp, (struct sockaddr *)&local, sizeof(local)) < 0) {
 512 |         perror("bind UDP");
 513 |         close(udp);
 514 |         return NULL;
 515 |     }
 516 |     snprintf(paquete, sizeof(paquete), "HB %d\n", id_local);
 517 |     printf("N#%d: heartbeats UDP cada %.0f s en puerto %d\n",
 518 |            id_local, INTERVALO_HB, puerto_base + id_local);
 519 |     fflush(stdout);
 520 | 
 521 |     while (!fin) {
 522 |         for (i = 1; i <= NUM_NODOS; i++) {
 523 |             if (i == id_local)
 524 |                 continue;
 525 |             sendto(udp, paquete, strlen(paquete), 0,
 526 |                    (struct sockaddr *)&dirs[i], (socklen_t)sizeof(dirs[i]));
 527 |         }
 528 |         limite = ahora() + INTERVALO_HB;
 529 |         while (!fin && ahora() < limite) {
 530 |             restante = limite - ahora();
 531 |             if (restante > 0.25)
 532 |                 restante = 0.25;
 533 |             espera.tv_sec = (long)restante;
 534 |             espera.tv_usec = (long)((restante - (double)espera.tv_sec) * 1000000.0);
 535 |             FD_ZERO(&lectura);
 536 |             FD_SET(udp, &lectura);
 537 |             listo = select(udp + 1, &lectura, NULL, NULL, &espera);
 538 |             if (listo > 0) {
 539 |                 tam = sizeof(remoto);
 540 |                 n = recvfrom(udp, buf, sizeof(buf) - 1, 0,
 541 |                              (struct sockaddr *)&remoto, &tam);
 542 |                 if (n > 0) {
 543 |                     buf[n] = '\0';
 544 |                     if (sscanf(buf, "HB %d", &quien) == 1 &&
 545 |                         quien >= 1 && quien <= NUM_NODOS && quien != id_local) {
 546 |                         pthread_mutex_lock(&tabla_mtx);
 547 |                         nodos[quien].ultimo = ahora();
 548 |                         nodos[quien].activo = 1;
 549 |                         pthread_mutex_unlock(&tabla_mtx);
 550 |                     }
 551 |                 }
 552 |             } else if (listo < 0 && errno != EINTR) {
 553 |                 perror("select UDP");
 554 |                 break;
 555 |             }
 556 |         }
 557 |         if (reeleccion()) {
 558 |             int srv;
 559 |             pthread_mutex_lock(&tabla_mtx);
 560 |             srv = servidor;
 561 |             pthread_mutex_unlock(&tabla_mtx);
 562 |             if (srv == id_local)
 563 |                 printf("ASUMIENDO ROL DE SERVIDOR\n");
 564 |             else
 565 |                 printf("N#%d: servidor activo N#%d\n", id_local, srv);
 566 |             fflush(stdout);
 567 |         }
 568 |     }
 569 |     close(udp);
 570 |     return NULL;
 571 | }
 572 | 
 573 | /* Cliente automatico: HOLA cada 5 s al servidor activo. */
 574 | static void *hilo_auto(void *arg) {
 575 |     struct timespec pausa;
 576 |     char texto[64];
 577 |     int srv;
 578 |     int i;
 579 | 
 580 |     (void)arg;
 581 |     pausa.tv_sec = 0;
 582 |     pausa.tv_nsec = 100000000L;
 583 |     while (!fin) {
 584 |         pthread_mutex_lock(&tabla_mtx);
 585 |         srv = servidor;
 586 |         pthread_mutex_unlock(&tabla_mtx);
 587 |         if (srv != id_local) {
 588 |             snprintf(texto, sizeof(texto), "HOLA desde N#%d", id_local);
 589 |             printf("N#%d -> servidor N#%d: %s\n", id_local, srv, texto);
 590 |             fflush(stdout);
 591 |             enviar_mensaje(srv, id_local, texto);
 592 |         } else {
 593 |             printf("[SERVIDOR N#%d] esperando mensajes de clientes\n", id_local);
 594 |             fflush(stdout);
 595 |         }
 596 |         for (i = 0; i < (int)(INTERVALO_AUTO * 10) && !fin; i++)
 597 |             nanosleep(&pausa, NULL);
 598 |     }
 599 |     return NULL;
 600 | }
 601 | 
 602 | /* Hilo interactivo: 'estado', 'salir' o cualquier texto como mensaje. */
 603 | static void *hilo_usuario(void *arg) {
 604 |     char linea[MAX_LINEA];
 605 |     size_t largo;
 606 |     int srv;
 607 | 
 608 |     (void)arg;
 609 |     printf("N#%d: escriba 'estado', 'salir' o un mensaje:\n", id_local);
 610 |     fflush(stdout);
 611 |     while (!fin) {
 612 |         if (fgets(linea, sizeof(linea), stdin) == NULL) {
 613 |             printf("N#%d: stdin cerrado, termina el modo interactivo\n", id_local);
 614 |             fflush(stdout);
 615 |             break;
 616 |         }
 617 |         largo = strlen(linea);
 618 |         if (largo > 0 && linea[largo - 1] == '\n')
 619 |             linea[--largo] = '\0';
 620 |         if (largo == 0)
 621 |             continue;
 622 |         if (strcmp(linea, "salir") == 0 || strcmp(linea, "quit") == 0) {
 623 |             fin = 1;
 624 |             shutdown((int)escucha_fd, SHUT_RDWR);
 625 |             break;
 626 |         }
 627 |         if (strcmp(linea, "estado") == 0) {
 628 |             imprimir_estado();
 629 |             continue;
 630 |         }
 631 |         pthread_mutex_lock(&tabla_mtx);
 632 |         srv = servidor;
 633 |         pthread_mutex_unlock(&tabla_mtx);
 634 |         printf("N#%d -> servidor N#%d: %s\n", id_local, srv, linea);
 635 |         fflush(stdout);
 636 |         enviar_mensaje(srv, id_local, linea);
 637 |     }
 638 |     return NULL;
 639 | }
 640 | 
 641 | /* Muestra la tabla de nodos vivos y el servidor electo. */
 642 | static void imprimir_estado(void) {
 643 |     double ahora_s = ahora();
 644 |     int i;
 645 | 
 646 |     pthread_mutex_lock(&tabla_mtx);
 647 |     printf("N#%d: tabla de nodos (servidor N#%d)\n", id_local, servidor);
 648 |     for (i = 1; i <= NUM_NODOS; i++) {
 649 |         printf("  N#%d %-4s ultimo heartbeat hace %5.1f s\n", i,
 650 |                nodos[i].activo ? "VIVO" : "CAIDO",
 651 |                ahora_s - nodos[i].ultimo);
 652 |     }
 653 |     pthread_mutex_unlock(&tabla_mtx);
 654 |     fflush(stdout);
 655 | }
 656 | 
 657 | static void manejador_senal(int senal) {
 658 |     (void)senal;
 659 |     fin = 1;
 660 |     if (escucha_fd >= 0)
 661 |         shutdown((int)escucha_fd, SHUT_RDWR);
 662 | }
 663 | 
 664 | /* Ctrl-C y docker stop => salida ordenada; ignora SIGPIPE. */
 665 | static void instalar_senales(void) {
 666 |     struct sigaction accion;
 667 | 
 668 |     memset(&accion, 0, sizeof(accion));
 669 |     accion.sa_handler = manejador_senal;
 670 |     sigemptyset(&accion.sa_mask);
 671 |     accion.sa_flags = 0;
 672 |     sigaction(SIGINT, &accion, NULL);
 673 |     sigaction(SIGTERM, &accion, NULL);
 674 |     signal(SIGPIPE, SIG_IGN);
 675 | }
 676 | 
 677 | int main(int argc, char **argv) {
 678 |     char plantilla[128];
 679 |     pthread_t h_aceptar;
 680 |     pthread_t h_heartbeat;
 681 |     pthread_t h_auto;
 682 |     pthread_t h_usuario;
 683 |     struct sockaddr_in local;
 684 |     int tcp;
 685 |     int reusar = 1;
 686 | 
 687 |     if (leer_config(argc, argv, plantilla, sizeof(plantilla)) != 0) {
 688 |         uso(argv[0]);
 689 |         return 1;
 690 |     }
 691 |     if (preparar_direcciones(plantilla) != 0)
 692 |         return 1;
 693 |     inicializar_tabla();
 694 |     instalar_senales();
 695 | 
 696 |     tcp = socket(AF_INET, SOCK_STREAM, 0);
 697 |     if (tcp < 0) {
 698 |         perror("socket TCP");
 699 |         return 1;
 700 |     }
 701 |     setsockopt(tcp, SOL_SOCKET, SO_REUSEADDR, &reusar, sizeof(reusar));
 702 |     memset(&local, 0, sizeof(local));
 703 |     local.sin_family = AF_INET;
 704 |     local.sin_addr.s_addr = htonl(INADDR_ANY);
 705 |     local.sin_port = htons((uint16_t)(puerto_base + id_local));
 706 |     if (bind(tcp, (struct sockaddr *)&local, sizeof(local)) < 0 ||
 707 |         listen(tcp, 16) < 0) {
 708 |         perror("bind/listen TCP");
 709 |         close(tcp);
 710 |         return 1;
 711 |     }
 712 |     escucha_fd = tcp;
 713 |     printf("N#%d: TCP en puerto %d, servidor inicial N#1, modo %s\n",
 714 |            id_local, puerto_base + id_local, modo_auto ? "auto" : "interactivo");
 715 |     fflush(stdout);
 716 | 
 717 |     if (pthread_create(&h_aceptar, NULL, hilo_aceptar, NULL) != 0 ||
 718 |         pthread_create(&h_heartbeat, NULL, hilo_heartbeat, NULL) != 0) {
 719 |         fprintf(stderr, "N#%d: no se pudieron crear los hilos basicos\n", id_local);
 720 |         close(tcp);
 721 |         return 1;
 722 |     }
 723 |     if (modo_auto) {
 724 |         if (pthread_create(&h_auto, NULL, hilo_auto, NULL) != 0) {
 725 |             fprintf(stderr, "N#%d: no se pudo crear el hilo automatico\n", id_local);
 726 |             fin = 1;
 727 |         }
 728 |     } else if (pthread_create(&h_usuario, NULL, hilo_usuario, NULL) != 0) {
 729 |         fprintf(stderr, "N#%d: no se pudo crear el hilo de usuario\n", id_local);
 730 |         fin = 1;
 731 |     }
 732 | 
 733 |     pthread_join(h_heartbeat, NULL);
 734 |     pthread_join(h_aceptar, NULL);
 735 |     if (modo_auto)
 736 |         pthread_join(h_auto, NULL);
 737 |     else
 738 |         pthread_join(h_usuario, NULL);
 739 | 
 740 |     close(tcp);
 741 |     pthread_mutex_destroy(&tabla_mtx);
 742 |     printf("N#%d: terminado\n", id_local);
 743 |     return 0;
 744 | }
```

### 1.2 `Dockerfile` (20 líneas)

```dockerfile
   1 | # Programa 12 - nodo de red con tolerancia a fallos
   2 | # La imagen de gcc ya trae gcc, libc6-dev, make y las cabeceras POSIX,
   3 | # asi que el binario se compila dentro del build y no hace falta instalar nada.
   4 | FROM gcc:13-bookworm
   5 | 
   6 | WORKDIR /app
   7 | 
   8 | COPY nodo.c .
   9 | 
  10 | RUN gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
  11 | 
  12 | # NODE_ID (1..4) se define por servicio en docker-compose.yml.
  13 | # NODO_HOST usa la plantilla "n%d" para resolver n1, n2, n3 y n4.
  14 | ENV NODE_ID=1
  15 | ENV PUERTO_BASE=7100
  16 | ENV NODO_HOST=n%d
  17 | 
  18 | EXPOSE 7101 7102 7103 7104
  19 | 
  20 | CMD exec ./nodo --auto
```

### 1.3 `docker-compose.yml` (84 líneas)

```yaml
   1 | # Programa 12 - cuatro nodos en una red bridge interna.
   2 | # Servidor electo: menor ID vivo (n1 al arrancar). Si n1 se detiene, n2 asume.
   3 | # Validar sin daemon con: docker compose config
   4 | 
   5 | services:
   6 |   n1:
   7 |     build: .
   8 |     image: programa12-nodo:latest
   9 |     container_name: n1
  10 |     environment:
  11 |       NODE_ID: "1"
  12 |       PUERTO_BASE: "7100"
  13 |       NODO_HOST: "n%d"
  14 |     ports:
  15 |       - "7101:7101"
  16 |     networks:
  17 |       - red_programa12
  18 |     restart: unless-stopped
  19 |     healthcheck:
  20 |       test: ["CMD-SHELL", "bash -c 'echo > /dev/tcp/127.0.0.1/7101'"]
  21 |       interval: 10s
  22 |       timeout: 3s
  23 |       retries: 3
  24 | 
  25 |   n2:
  26 |     build: .
  27 |     image: programa12-nodo:latest
  28 |     container_name: n2
  29 |     environment:
  30 |       NODE_ID: "2"
  31 |       PUERTO_BASE: "7100"
  32 |       NODO_HOST: "n%d"
  33 |     ports:
  34 |       - "7102:7102"
  35 |     networks:
  36 |       - red_programa12
  37 |     restart: unless-stopped
  38 |     healthcheck:
  39 |       test: ["CMD-SHELL", "bash -c 'echo > /dev/tcp/127.0.0.1/7102'"]
  40 |       interval: 10s
  41 |       timeout: 3s
  42 |       retries: 3
  43 | 
  44 |   n3:
  45 |     build: .
  46 |     image: programa12-nodo:latest
  47 |     container_name: n3
  48 |     environment:
  49 |       NODE_ID: "3"
  50 |       PUERTO_BASE: "7100"
  51 |       NODO_HOST: "n%d"
  52 |     ports:
  53 |       - "7103:7103"
  54 |     networks:
  55 |       - red_programa12
  56 |     restart: unless-stopped
  57 |     healthcheck:
  58 |       test: ["CMD-SHELL", "bash -c 'echo > /dev/tcp/127.0.0.1/7103'"]
  59 |       interval: 10s
  60 |       timeout: 3s
  61 |       retries: 3
  62 | 
  63 |   n4:
  64 |     build: .
  65 |     image: programa12-nodo:latest
  66 |     container_name: n4
  67 |     environment:
  68 |       NODE_ID: "4"
  69 |       PUERTO_BASE: "7100"
  70 |       NODO_HOST: "n%d"
  71 |     ports:
  72 |       - "7104:7104"
  73 |     networks:
  74 |       - red_programa12
  75 |     restart: unless-stopped
  76 |     healthcheck:
  77 |       test: ["CMD-SHELL", "bash -c 'echo > /dev/tcp/127.0.0.1/7104'"]
  78 |       interval: 10s
  79 |       timeout: 3s
  80 |       retries: 3
  81 | 
  82 | networks:
  83 |   red_programa12:
  84 |     driver: bridge
```

## 2. Funciones propias

#### `ahora()`

- **Propósito:** obtener el instante actual del reloj monotónico en segundos como double.

- **Parámetros:** void — no recibe parámetros.

- **Valor de retorno:** double — segundos desde un origen estable; 0.0 si clock_gettime falla.

- **Papel concreto en el programa:** base de la ventana de heartbeats de 2 s, del timeout de 6 s y de la tabla de ultimo heartbeat.

#### `uso()`

- **Propósito:** imprimir en stderr la ayuda de invocación del nodo.

- **Parámetros:** const char *prog — nombre del ejecutable.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** se llama desde main cuando la configuración es inválida; documenta ID, --auto y las variables de entorno.

#### `leer_config()`

- **Propósito:** leer ID, puerto base, plantilla de host y modo de operación.

- **Parámetros:** int argc, char **argv, char *plantilla, size_t cap — argumentos y destino de la plantilla.

- **Valor de retorno:** int — 0 si la configuración es válida, -1 en caso contrario.

- **Papel concreto en el programa:** acepta el ID posicional o NODE_ID, valida el rango 1..4, aplica PUERTO_BASE y fija NODO_HOST.

#### `inicializar_tabla()`

- **Propósito:** marcar los cuatro nodos como vivos al arrancar.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** evita una elección falsa durante el arranque; el servidor inicial es el menor ID, N#1.

#### `preparar_direcciones()`

- **Propósito:** resolver las direcciones de N#1..N#4 con getaddrinfo.

- **Parámetros:** const char *plantilla — 'n%d' en Docker o una IP en local.

- **Valor de retorno:** int — 0 si las cuatro resoluciones funcionan, -1 si falla alguna.

- **Papel concreto en el programa:** llena dirs[i] con la IP y el puerto PUERTO_BASE + i usados por UDP y por los clientes TCP.

#### `conectar_tcp()`

- **Propósito:** abrir una conexión TCP no bloqueante con plazo de 500 ms.

- **Parámetros:** int id — nodo destino.

- **Valor de retorno:** int — descriptor listo para lectura y escritura, o -1 si el nodo no responde.

- **Papel concreto en el programa:** permite que un cliente intente hablar con el servidor caído sin bloquear sus propios hilos.

#### `enviar_texto()`

- **Propósito:** enviar una línea completa por TCP con reintentos sobre EINTR.

- **Parámetros:** int fd, const char *linea — descriptor y texto terminado en salto de línea.

- **Valor de retorno:** int — 0 si se enviaron todos los bytes, -1 ante un error.

- **Papel concreto en el programa:** utilizada para ACK, FWD y mensajes; garantiza que no se truncquen las líneas del protocolo.

#### `enviar_tcp()`

- **Propósito:** conectar, enviar una línea y procesar todas las respuestas del peer.

- **Parámetros:** int id, const char *linea — destino y línea a enviar.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** cierra la escritura con shutdown, lee ACK o FWD y delega en procesar_linea; cierra el descriptor al terminar.

#### `enviar_mensaje()`

- **Propósito:** construir la línea 'MSG <origen> <texto>' y enviarla.

- **Parámetros:** int destino, int origen, const char *texto — servidor, remitente y contenido.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** la usan tanto el hilo automático como el interactivo; ignora destinos fuera de 1..4.

#### `reenviar_mensaje()`

- **Propósito:** distribuir un mensaje del servidor a los demás clientes vivos.

- **Parámetros:** int origen, const char *texto — remitente y contenido.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** construye 'FWD', consulta la tabla protegida por mutex, excluye al servidor y al origen, e imprime cada reenvío.

#### `leer_linea()`

- **Propósito:** leer de un socket TCP hasta encontrar un salto de línea.

- **Parámetros:** int fd, char *buf, size_t cap — descriptor, buffer y capacidad.

- **Valor de retorno:** int — 1 si se leyó una línea, 0 si solo llegaron bytes sin terminar.

- **Papel concreto en el programa:** normaliza el final de línea a '\0' para que procesar_linea reciba una cadena C.

#### `procesar_linea()`

- **Propósito:** interpretar los cuatro tipos de línea del protocolo.

- **Parámetros:** int fd, char *linea — descriptor de la conexión y línea recibida.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** actualiza heartbeat en 'HB', atiende 'MSG' como servidor con ACK y FWD, imprime 'FWD' e 'ACK' en los clientes.

#### `atender_conexion()`

- **Propósito:** atender una conexión TCP entrante en su propio hilo.

- **Parámetros:** void *arg — puntero a Conexion con el fd y la dirección del cliente.

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** lee una línea, la pasa a procesar_linea, cierra el socket y libera la estructura Conexion.

#### `hilo_aceptar()`

- **Propósito:** aceptar conexiones TCP entrantes de forma indefinida.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL cuando se activa fin o se cierra el socket de escucha.

- **Papel concreto en el programa:** por cada accept crea un hilo trabajador desasociado con pthread_detach para manejar la conexión.

#### `reeleccion()`

- **Propósito:** expulsar nodos silenciosos y elegir al menor ID vivo.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** int — 1 si el servidor cambió, 0 si permaneció igual.

- **Papel concreto en el programa:** usa el umbral de 6 s, actualiza la tabla bajo mutex e imprime los avisos de nodo caído.

#### `hilo_heartbeat()`

- **Propósito:** enviar y recibir heartbeats UDP cada 2 s y ejecutar la reelección.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** envía 'HB <id>' a los otros tres, escucha con select en ventanas de 0.25 s y al detectar cambio electo imprime ASUMIENDO ROL DE SERVIDOR si le toca.

#### `hilo_auto()`

- **Propósito:** enviar 'HOLA desde N#<id>' al servidor activo cada 5 s.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** consulta el servidor electo bajo mutex; si el nodo es el servidor, solo imprime que espera mensajes.

#### `hilo_usuario()`

- **Propósito:** leer órdenes del usuario desde stdin en modo interactivo.

- **Parámetros:** void *arg — sin uso (NULL).

- **Valor de retorno:** void * — NULL al terminar.

- **Papel concreto en el programa:** 'estado' muestra la tabla, 'salir' o 'quit' activan el apagado y cualquier otro texto se envía como mensaje.

#### `imprimir_estado()`

- **Propósito:** mostrar la tabla de nodos vivos y el servidor electo.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** imprime para cada ID si está VIVO o CAIDO y cuántos segundos han pasado desde su último heartbeat.

#### `manejador_senal()`

- **Propósito:** atender SIGINT y SIGTERM para apagar el nodo limpiamente.

- **Parámetros:** int senal — señal recibida (se ignora su valor).

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** fija fin = 1 y aplica shutdown al socket de escucha para despertar accept.

#### `instalar_senales()`

- **Propósito:** registrar los manejadores de señales e ignorar SIGPIPE.

- **Parámetros:** void — sin parámetros.

- **Valor de retorno:** void — sin valor de retorno.

- **Papel concreto en el programa:** usa sigaction para SIGINT y SIGTERM y signal(SIGPIPE, SIG_IGN) para que un peer caído no mate al proceso.

#### `main()`

- **Propósito:** arrancar el nodo y coordinar los hilos hasta el apagado.

- **Parámetros:** int argc, char **argv — argumentos de la línea de comandos.

- **Valor de retorno:** int — 0 al terminar con normalidad, 1 si falla la configuración o el socket.

- **Papel concreto en el programa:** configura, resuelve peers, crea el socket TCP, lanza los hilos, los une con pthread_join y cierra los recursos.


## 3. Funciones del sistema

#### `accept()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** acepta una conexión pendiente en el socket de escucha; hilo_aceptar la atiende en un trabajador propio.

#### `atoi()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** convierte el ID de un heartbeat 'HB 3' a entero para validar el rango 1..4.

#### `bind()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** asocia el socket TCP y el UDP al puerto PUERTO_BASE + ID en el arranque.

#### `clock_gettime()`

- **Cabecera:** `time.h`

- **Uso en el programa:** lee CLOCK_MONOTONIC para ahora(); inmune a cambios de hora del sistema.

#### `close()`

- **Cabecera:** `unistd.h`

- **Uso en el programa:** cierra descriptores TCP y UDP al terminar una conexión o al apagar el nodo.

#### `connect()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** establece la conexión TCP hacia el servidor; con O_NONBLOCK devuelve EINPROGRESS.

#### `exit()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** termina el proceso cuando se pide --help desde leer_config.

#### `fcntl()`

- **Cabecera:** `fcntl.h`

- **Uso en el programa:** consulta y reactiva las banderas del socket: O_NONBLOCK durante connect y modo bloqueante después.

#### `fflush()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** fuerza la salida de printf para que los logs de Docker se vean inmediatamente.

#### `fgets()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** lee una línea de stdin en el hilo interactivo sin desbordar el buffer.

#### `fprintf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** escribe la ayuda y los mensajes de error en stderr.

#### `free()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** libera la estructura Conexion al terminar el hilo que atiende una conexión.

#### `freeaddrinfo()`

- **Cabecera:** `netdb.h`

- **Uso en el programa:** libera la lista devuelta por getaddrinfo en cuanto se copia la dirección.

#### `getaddrinfo()`

- **Cabecera:** `netdb.h`

- **Uso en el programa:** resuelve 'n1'..'n4' o la IP local junto con el puerto de cada nodo.

#### `getenv()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** lee NODE_ID, PUERTO_BASE y NODO_HOST.

#### `getsockopt()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** recupera SO_ERROR después de select para saber si connect terminó bien.

#### `htonl()`

- **Cabecera:** `arpa/inet.h`

- **Uso en el programa:** convierte INADDR_ANY a orden de bytes de red para bind.

#### `htons()`

- **Cabecera:** `arpa/inet.h`

- **Uso en el programa:** convierte el puerto PUERTO_BASE + ID a orden de bytes de red.

#### `malloc()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** reserva una estructura Conexion por cada aceptación TCP.

#### `memcpy()`

- **Cabecera:** `string.h`

- **Uso en el programa:** copia la dirección devuelta por getaddrinfo a dirs[i].

#### `memset()`

- **Cabecera:** `string.h`

- **Uso en el programa:** inicializa a cero sockaddr_in, addrinfo, sigaction y el buffer de lectura.

#### `nanosleep()`

- **Cabecera:** `time.h`

- **Uso en el programa:** duerme 0.1 s por ciclo en hilo_auto para espaciar los HOLA de 5 s sin bloquear a los demás.

#### `perror()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** informa de errores de socket, bind, listen, accept, select y recvfrom con errno.

#### `pthread_create()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** lanza los hilos de aceptación, heartbeat, automático e interactivo.

#### `pthread_detach()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** libera automáticamente los recursos de los hilos trabajadores de conexión.

#### `pthread_join()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** espera a los hilos principales antes de cerrar el socket y terminar main.

#### `pthread_mutex_destroy()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** destruye tabla_mtx al finalizar main.

#### `pthread_mutex_lock()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** protege la tabla de nodos en cada lectura o escritura compartida.

#### `pthread_mutex_unlock()`

- **Cabecera:** `pthread.h`

- **Uso en el programa:** libera la tabla después de actualizar o consultar heartbeats y servidor electo.

#### `printf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** imprime la tabla, los ACK, los reenvíos, los avisos de caída y ASUMIENDO ROL DE SERVIDOR.

#### `recv()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** lee líneas y respuestas de las conexiones TCP entrantes y salientes.

#### `recvfrom()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** recibe el datagrama UDP 'HB <id>' junto con la dirección del emisor.

#### `select()`

- **Cabecera:** `sys/select.h`

- **Uso en el programa:** espera hasta 0.25 s por actividad UDP en hilo_heartbeat y por la fase de connect en conectar_tcp.

#### `send()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** envía los fragmentos restantes de una línea en enviar_texto.

#### `sendto()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** envía 'HB <id>' por UDP a los otros tres nodos cada 2 s.

#### `setsockopt()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** configura SO_REUSEADDR, los tiempos de espera SO_RCVTIMEO y SO_SNDTIMEO.

#### `shutdown()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** cierra la escritura tras enviar una línea y despierta accept al apagar el nodo.

#### `sigaction()`

- **Cabecera:** `signal.h`

- **Uso en el programa:** instala manejadores confiables para SIGINT y SIGTERM.

#### `sigemptyset()`

- **Cabecera:** `signal.h`

- **Uso en el programa:** prepara la máscara vacía de señales usada en sigaction.

#### `signal()`

- **Cabecera:** `signal.h`

- **Uso en el programa:** ignora SIGPIPE para que escribir en un socket cerrado no termine el proceso.

#### `snprintf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** compone las líneas HB, MSG, FWD, ACK y los mensajes de estado sin desbordar buffers.

#### `socket()`

- **Cabecera:** `sys/socket.h`

- **Uso en el programa:** crea los descriptores TCP (SOCK_STREAM) y UDP (SOCK_DGRAM).

#### `sscanf()`

- **Cabecera:** `stdio.h`

- **Uso en el programa:** extrae ID y texto de las líneas del protocolo con límite de 511 caracteres.

#### `strchr()`

- **Cabecera:** `string.h`

- **Uso en el programa:** localiza el salto de línea al interpretar respuestas TCP en enviar_tcp.

#### `strcmp()`

- **Cabecera:** `string.h`

- **Uso en el programa:** reconoce los comandos interactivos 'salir' y 'quit' y la opción --auto.

#### `strlen()`

- **Cabecera:** `string.h`

- **Uso en el programa:** calcula longitudes para enviar_texto y sendto.

#### `strncmp()`

- **Cabecera:** `string.h`

- **Uso en el programa:** clasifica la línea recibida como HB, MSG, FWD o ACK.

#### `strstr()`

- **Cabecera:** `string.h`

- **Uso en el programa:** detecta el marcador '%d' en NODO_HOST para expandir n1, n2, n3 y n4.

#### `strtol()`

- **Cabecera:** `stdlib.h`

- **Uso en el programa:** convierte y valida ID y PUERTO_BASE controlando caracteres sobrantes y rango.

