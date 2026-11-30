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
  62 | static int resuelto[NUM_NODOS + 1];   /* 1 si el par ya tiene direccion */
  63 | static int avisado[NUM_NODOS + 1];   /* 1 si ya se avisó del fallo de DNS */
  64 | static char plantilla_global[128];    /* plantilla de nombres de los pares */
  65 | static pthread_mutex_t tabla_mtx = PTHREAD_MUTEX_INITIALIZER;
  66 | static volatile sig_atomic_t fin = 0;
  67 | static volatile sig_atomic_t escucha_fd = -1;
  68 | static int id_local = 0;
  69 | static int puerto_base = PUERTO_BASE_DEF;
  70 | static int modo_auto = 0;
  71 | static int servidor = 1;
  72 | 
  73 | /* Instante actual en segundos, reloj monotónico. */
  74 | static double ahora(void) {
  75 |     struct timespec ts;
  76 | 
  77 |     if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
  78 |         return 0.0;
  79 |     return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
  80 | }
  81 | 
  82 | static void uso(const char *prog) {
  83 |     fprintf(stderr,
  84 |             "Uso: %s [ID] [--auto]\n"
  85 |             "  ID       1..4 (o variable de entorno NODE_ID)\n"
  86 |             "  --auto   enviar 'HOLA desde N#<id>' al servidor cada 5 s\n"
  87 |             "Variables de entorno:\n"
  88 |             "  NODE_ID      1..4\n"
  89 |             "  PUERTO_BASE  por defecto 7100; el nodo usa PUERTO_BASE + ID\n"
  90 |             "  NODO_HOST    plantilla del peer, por defecto 127.0.0.1; "
  91 |             "en Docker usar 'n%%d'\n",
  92 |             prog);
  93 | }
  94 | 
  95 | /* Lee ID, puerto y plantilla de host. Devuelve 0 o -1. */
  96 | static int leer_config(int argc, char **argv, char *plantilla, size_t cap) {
  97 |     int id = 0;
  98 |     int automatico = 0;
  99 |     long valor;
 100 |     char *sobrante;
 101 |     const char *entorno;
 102 |     int i;
 103 | 
 104 |     for (i = 1; i < argc; i++) {
 105 |         if (strcmp(argv[i], "--auto") == 0) {
 106 |             automatico = 1;
 107 |             continue;
 108 |         }
 109 |         if (strcmp(argv[i], "--help") == 0) {
 110 |             uso(argv[0]);
 111 |             exit(0);
 112 |         }
 113 |         valor = strtol(argv[i], &sobrante, 10);
 114 |         if (*sobrante != '\0' || valor < 1 || valor > NUM_NODOS)
 115 |             return -1;
 116 |         id = (int)valor;
 117 |     }
 118 | 
 119 |     if (id == 0) {
 120 |         entorno = getenv("NODE_ID");
 121 |         if (entorno != NULL) {
 122 |             valor = strtol(entorno, &sobrante, 10);
 123 |             if (*sobrante != '\0' || valor < 1 || valor > NUM_NODOS)
 124 |                 return -1;
 125 |             id = (int)valor;
 126 |         }
 127 |     }
 128 |     if (id == 0)
 129 |         return -1;
 130 | 
 131 |     entorno = getenv("PUERTO_BASE");
 132 |     if (entorno != NULL) {
 133 |         valor = strtol(entorno, &sobrante, 10);
 134 |         if (*sobrante != '\0' || valor < 1024 || valor > 60000 - NUM_NODOS)
 135 |             return -1;
 136 |         puerto_base = (int)valor;
 137 |     }
 138 | 
 139 |     entorno = getenv("NODO_HOST");
 140 |     if (entorno == NULL)
 141 |         entorno = "127.0.0.1";
 142 |     snprintf(plantilla, cap, "%s", entorno);
 143 | 
 144 |     id_local = id;
 145 |     modo_auto = automatico;
 146 |     return 0;
 147 | }
 148 | 
 149 | /* Todos los nodos empiezan como "vivos" para no elecciones falsas al arrancar. */
 150 | static void inicializar_tabla(void) {
 151 |     double ahora_s = ahora();
 152 |     int i;
 153 | 
 154 |     for (i = 1; i <= NUM_NODOS; i++) {
 155 |         nodos[i].id = i;
 156 |         nodos[i].activo = 1;
 157 |         nodos[i].ultimo = ahora_s;
 158 |     }
 159 |     servidor = 1;
 160 | }
 161 | 
 162 | /* Resuelve un par (n1..n4 o la IP indicada) y guarda su direccion.
 163 |  * NO es fatal: si el par no existe todavia (por ejemplo, porque su contenedor
 164 |  * esta detenido) el nodo sigue vivo y lo reintentara en el siguiente ciclo.
 165 |  * Devuelve 0 si se resolvio y -1 si no. */
 166 | static int resolver_uno(int i, int silencioso) {
 167 |     struct addrinfo indicaciones;
 168 |     struct addrinfo *resultado;
 169 |     char host[128];
 170 |     char puerto[16];
 171 | 
 172 |     if (strstr(plantilla_global, "%d") != NULL)
 173 |         snprintf(host, sizeof(host), plantilla_global, i);
 174 |     else
 175 |         snprintf(host, sizeof(host), "%s", plantilla_global);
 176 |     snprintf(puerto, sizeof(puerto), "%d", puerto_base + i);
 177 | 
 178 |     memset(&indicaciones, 0, sizeof(indicaciones));
 179 |     indicaciones.ai_family = AF_INET;
 180 |     indicaciones.ai_socktype = SOCK_STREAM;
 181 |     indicaciones.ai_flags = AI_NUMERICSERV;
 182 | 
 183 |     resultado = NULL;
 184 |     if (getaddrinfo(host, puerto, &indicaciones, &resultado) != 0 || resultado == NULL) {
 185 |         if (resuelto[i]) {
 186 |             fprintf(stderr, "N#%d: el par %s:%s dejo de resolverse\n",
 187 |                     id_local, host, puerto);
 188 |         } else if (!silencioso && !avisado[i]) {
 189 |             fprintf(stderr, "N#%d: no se pudo resolver %s:%s (se reintentara)\n",
 190 |                     id_local, host, puerto);
 191 |         }
 192 |         avisado[i] = 1;
 193 |         resuelto[i] = 0;
 194 |         return -1;
 195 |     }
 196 | 
 197 |     memcpy(&dirs[i], resultado->ai_addr, sizeof(dirs[i]));
 198 |     freeaddrinfo(resultado);
 199 |     if (!resuelto[i] && avisado[i])
 200 |         printf("N#%d: par %s resuelto de nuevo\n", id_local, host);
 201 |     resuelto[i] = 1;
 202 |     avisado[i] = 0;
 203 |     return 0;
 204 | }
 205 | 
 206 | /* Resuelve n1..n4 (o la IP indicada) y guarda las direcciones en dirs[].
 207 |  * Un par que no se puede resolver no es un error fatal: el nodo continua
 208 |  * vivo, lo marca como inalcanzable y lo reintentara mas tarde. */
 209 | static int preparar_direcciones(const char *plantilla) {
 210 |     int i;
 211 |     int fallos = 0;
 212 | 
 213 |     snprintf(plantilla_global, sizeof(plantilla_global), "%s", plantilla);
 214 | 
 215 |     for (i = 1; i <= NUM_NODOS; i++) {
 216 |         if (resolver_uno(i, 0) != 0)
 217 |             fallos++;
 218 |     }
 219 |     if (fallos > 0)
 220 |         printf("N#%d: %d par(es) sin resolver al inicio; se reintentara\n",
 221 |                id_local, fallos);
 222 |     return 0;
 223 | }
 224 | 
 225 | /* Conexion TCP no bloqueante con plazo de 500 ms; devuelve -1 si falla.
 226 |  * Si la direccion guardada no funciona (por ejemplo, porque el contenedor del
 227 |  * par se recreo y cambio de IP) se re-resuelve el nombre y se reintenta una
 228 |  * vez. */
 229 | static int conectar_tcp(int id) {
 230 |     int intento;
 231 | 
 232 |     for (intento = 0; intento < 2; intento++) {
 233 |         int fd;
 234 |         int banderas;
 235 |         int rc;
 236 |         struct sockaddr_in dir;
 237 |         struct timeval espera;
 238 |         fd_set escritura;
 239 |         int error;
 240 |         socklen_t tam = sizeof(error);
 241 | 
 242 |         if (intento == 1) {
 243 |             /* Segundo intento: nombre re-resuelto (IP puede haber cambiado). */
 244 |             resolver_uno(id, 1);
 245 |             if (!resuelto[id])
 246 |                 return -1;
 247 |         } else if (!resuelto[id]) {
 248 |             resolver_uno(id, 1);
 249 |             if (!resuelto[id])
 250 |                 return -1;
 251 |         }
 252 | 
 253 |         fd = socket(AF_INET, SOCK_STREAM, 0);
 254 |         if (fd < 0) {
 255 |             perror("socket");
 256 |             return -1;
 257 |         }
 258 |         dir = dirs[id];
 259 |         banderas = fcntl(fd, F_GETFL, 0);
 260 |         if (banderas < 0 || fcntl(fd, F_SETFL, banderas | O_NONBLOCK) < 0) {
 261 |             close(fd);
 262 |             return -1;
 263 |         }
 264 |         rc = connect(fd, (struct sockaddr *)&dir, sizeof(dir));
 265 |         if (rc < 0 && errno == EINPROGRESS) {
 266 |             FD_ZERO(&escritura);
 267 |             FD_SET(fd, &escritura);
 268 |             espera.tv_sec = 0;
 269 |             espera.tv_usec = 500000;
 270 |             rc = select(fd + 1, NULL, &escritura, NULL, &espera);
 271 |             if (rc > 0)
 272 |                 getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &tam);
 273 |             else
 274 |                 error = ETIMEDOUT;
 275 |         } else {
 276 |             error = (rc == 0) ? 0 : errno;
 277 |         }
 278 |         if (error != 0) {
 279 |             close(fd);
 280 |             continue; /* se reintenta con la direccion re-resuelta */
 281 |         }
 282 |         fcntl(fd, F_SETFL, banderas);
 283 |         espera.tv_sec = 2;
 284 |         espera.tv_usec = 0;
 285 |         setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &espera, sizeof(espera));
 286 |         setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &espera, sizeof(espera));
 287 |         return fd;
 288 |     }
 289 |     return -1;
 290 | }
 291 | 
 292 | /* Envia todas las bytes de una linea; devuelve 0 o -1. */
 293 | static int enviar_texto(int fd, const char *linea) {
 294 |     size_t total = strlen(linea);
 295 |     size_t enviado = 0;
 296 | 
 297 |     while (enviado < total) {
 298 |         ssize_t n = send(fd, linea + enviado, total - enviado, 0);
 299 |         if (n < 0) {
 300 |             if (errno == EINTR)
 301 |                 continue;
 302 |             return -1;
 303 |         }
 304 |         if (n == 0)
 305 |             return -1;
 306 |         enviado += (size_t)n;
 307 |     }
 308 |     return 0;
 309 | }
 310 | 
 311 | /* Cliente temporal: conecta, envia una linea y procesa las respuestas. */
 312 | static void enviar_tcp(int id, const char *linea) {
 313 |     int fd = conectar_tcp(id);
 314 |     char buf[MAX_LINEA];
 315 |     ssize_t n;
 316 | 
 317 |     if (fd < 0) {
 318 |         fprintf(stderr, "N#%d: N#%d no esta disponible\n", id_local, id);
 319 |         return;
 320 |     }
 321 |     if (enviar_texto(fd, linea) < 0) {
 322 |         close(fd);
 323 |         return;
 324 |     }
 325 |     shutdown(fd, SHUT_WR);
 326 |     while ((n = recv(fd, buf, sizeof(buf) - 1, 0)) > 0) {
 327 |         char *p;
 328 |         char *salto;
 329 |         buf[n] = '\0';
 330 |         p = buf;
 331 |         while ((salto = strchr(p, '\n')) != NULL) {
 332 |             *salto = '\0';
 333 |             if (*p != '\0')
 334 |                 procesar_linea(fd, p);
 335 |             p = salto + 1;
 336 |         }
 337 |     }
 338 |     close(fd);
 339 | }
 340 | 
 341 | /* Envia "MSG <origen> <texto>" al nodo destino. */
 342 | static void enviar_mensaje(int destino, int origen, const char *texto) {
 343 |     char linea[MAX_LINEA];
 344 | 
 345 |     if (destino < 1 || destino > NUM_NODOS)
 346 |         return;
 347 |     snprintf(linea, sizeof(linea), "MSG %d %s\n", origen, texto);
 348 |     enviar_tcp(destino, linea);
 349 | }
 350 | 
 351 | /* El servidor reenvia el mensaje a los otros clientes como FWD. */
 352 | static void reenviar_mensaje(int origen, const char *texto) {
 353 |     char linea[MAX_LINEA];
 354 |     int destinos[NUM_NODOS];
 355 |     int cantidad = 0;
 356 |     int i;
 357 | 
 358 |     snprintf(linea, sizeof(linea), "FWD %d %s\n", origen, texto);
 359 |     pthread_mutex_lock(&tabla_mtx);
 360 |     for (i = 1; i <= NUM_NODOS; i++) {
 361 |         if (i != id_local && i != origen && nodos[i].activo)
 362 |             destinos[cantidad++] = i;
 363 |     }
 364 |     pthread_mutex_unlock(&tabla_mtx);
 365 | 
 366 |     for (i = 0; i < cantidad; i++) {
 367 |         printf("[SERVIDOR N#%d] reenviando a N#%d: %s\n",
 368 |                id_local, destinos[i], texto);
 369 |         enviar_tcp(destinos[i], linea);
 370 |     }
 371 |     fflush(stdout);
 372 | }
 373 | 
 374 | /* Lee una linea terminada en '\n' de un socket. Devuelve 1 si hay datos. */
 375 | static int leer_linea(int fd, char *buf, size_t cap) {
 376 |     size_t usado = 0;
 377 |     ssize_t n;
 378 |     size_t i;
 379 | 
 380 |     while (usado < cap - 1) {
 381 |         n = recv(fd, buf + usado, cap - 1 - usado, 0);
 382 |         if (n <= 0)
 383 |             break;
 384 |         for (i = 0; i < (size_t)n; i++) {
 385 |             if (buf[usado + i] == '\n') {
 386 |                 buf[usado + i] = '\0';
 387 |                 return (usado + i > 0);
 388 |             }
 389 |         }
 390 |         usado += (size_t)n;
 391 |     }
 392 |     buf[usado] = '\0';
 393 |     return (usado > 0);
 394 | }
 395 | 
 396 | /* Interpreta HB, MSG, FWD y ACK. */
 397 | static void procesar_linea(int fd, char *linea) {
 398 |     int quien;
 399 |     int servidor_actual;
 400 |     char texto[MAX_TEXTO];
 401 |     char ack[MAX_LINEA];
 402 | 
 403 |     if (strncmp(linea, "HB ", 3) == 0) {
 404 |         quien = atoi(linea + 3);
 405 |         if (quien >= 1 && quien <= NUM_NODOS && quien != id_local) {
 406 |             pthread_mutex_lock(&tabla_mtx);
 407 |             nodos[quien].ultimo = ahora();
 408 |             nodos[quien].activo = 1;
 409 |             pthread_mutex_unlock(&tabla_mtx);
 410 |         }
 411 |         return;
 412 |     }
 413 |     if (strncmp(linea, "MSG ", 4) == 0) {
 414 |         if (sscanf(linea, "MSG %d %511[^\n]", &quien, texto) != 2)
 415 |             return;
 416 |         pthread_mutex_lock(&tabla_mtx);
 417 |         servidor_actual = servidor;
 418 |         pthread_mutex_unlock(&tabla_mtx);
 419 |         if (servidor_actual == id_local) {
 420 |             printf("[SERVIDOR N#%d] recibido de N#%d: %s\n",
 421 |                    id_local, quien, texto);
 422 |             snprintf(ack, sizeof(ack), "ACK %d %s\n", id_local, texto);
 423 |             enviar_texto(fd, ack);
 424 |             reenviar_mensaje(quien, texto);
 425 |         } else {
 426 |             printf("N#%d: mensaje directo de N#%d: %s (servidor N#%d)\n",
 427 |                    id_local, quien, texto, servidor_actual);
 428 |         }
 429 |         fflush(stdout);
 430 |         return;
 431 |     }
 432 |     if (strncmp(linea, "FWD ", 4) == 0) {
 433 |         if (sscanf(linea, "FWD %d %511[^\n]", &quien, texto) == 2) {
 434 |             printf("N#%d: reenvio de N#%d: %s\n", id_local, quien, texto);
 435 |             fflush(stdout);
 436 |         }
 437 |         return;
 438 |     }
 439 |     if (strncmp(linea, "ACK ", 4) == 0) {
 440 |         if (sscanf(linea, "ACK %d %511[^\n]", &quien, texto) == 2) {
 441 |             printf("N#%d: ACK de servidor N#%d: %s\n",
 442 |                    id_local, quien, texto);
 443 |             fflush(stdout);
 444 |         }
 445 |     }
 446 | }
 447 | 
 448 | /* Hilo dedicado a una conexion TCP entrante. */
 449 | static void *atender_conexion(void *arg) {
 450 |     Conexion *con = (Conexion *)arg;
 451 |     char linea[MAX_LINEA];
 452 | 
 453 |     if (leer_linea(con->fd, linea, sizeof(linea)) > 0)
 454 |         procesar_linea(con->fd, linea);
 455 |     close(con->fd);
 456 |     free(con);
 457 |     return NULL;
 458 | }
 459 | 
 460 | /* Hilo que acepta conexiones TCP y lanza un hilo por cada una. */
 461 | static void *hilo_aceptar(void *arg) {
 462 |     struct sockaddr_in cliente;
 463 |     socklen_t tam;
 464 |     pthread_t trabajador;
 465 |     Conexion *con;
 466 |     int fd;
 467 | 
 468 |     (void)arg;
 469 |     while (!fin) {
 470 |         tam = sizeof(cliente);
 471 |         fd = accept((int)escucha_fd, (struct sockaddr *)&cliente, &tam);
 472 |         if (fd < 0) {
 473 |             if (fin || errno == EBADF || errno == EINVAL)
 474 |                 break;
 475 |             if (errno == EINTR)
 476 |                 continue;
 477 |             perror("accept");
 478 |             continue;
 479 |         }
 480 |         con = malloc(sizeof(*con));
 481 |         if (con == NULL) {
 482 |             close(fd);
 483 |             continue;
 484 |         }
 485 |         con->fd = fd;
 486 |         con->dir = cliente;
 487 |         if (pthread_create(&trabajador, NULL, atender_conexion, con) != 0) {
 488 |             close(fd);
 489 |             free(con);
 490 |             continue;
 491 |         }
 492 |         pthread_detach(trabajador);
 493 |     }
 494 |     return NULL;
 495 | }
 496 | 
 497 | /* Expulsa nodos con mas de 6 s sin heartbeat y elige al menor vivo. */
 498 | static int reeleccion(void) {
 499 |     char avisos[MAX_LINEA];
 500 |     size_t usado = 0;
 501 |     double ahora_s;
 502 |     int mejor;
 503 |     int cambio;
 504 |     int i;
 505 | 
 506 |     pthread_mutex_lock(&tabla_mtx);
 507 |     ahora_s = ahora();
 508 |     for (i = 1; i <= NUM_NODOS; i++) {
 509 |         if (i == id_local || !nodos[i].activo)
 510 |             continue;
 511 |         if (ahora_s - nodos[i].ultimo > TIMEOUT_HB) {
 512 |             nodos[i].activo = 0;
 513 |             usado += (size_t)snprintf(avisos + usado, sizeof(avisos) - usado,
 514 |                                       "N#%d: N#%d sin heartbeat por 6 s, "
 515 |                                       "marcado como caido\n", id_local, i);
 516 |         }
 517 |     }
 518 |     mejor = id_local;
 519 |     for (i = 1; i <= NUM_NODOS; i++) {
 520 |         if (nodos[i].activo && i < mejor)
 521 |             mejor = i;
 522 |     }
 523 |     cambio = (mejor != servidor);
 524 |     servidor = mejor;
 525 |     pthread_mutex_unlock(&tabla_mtx);
 526 | 
 527 |     if (usado > 0) {
 528 |         printf("%s", avisos);
 529 |         fflush(stdout);
 530 |     }
 531 |     return cambio;
 532 | }
 533 | 
 534 | /* Envia y recibe heartbeats UDP cada 2 s y ejecuta la reeleccion. */
 535 | static void *hilo_heartbeat(void *arg) {
 536 |     struct sockaddr_in local;
 537 |     struct sockaddr_in remoto;
 538 |     struct timeval espera;
 539 |     fd_set lectura;
 540 |     char paquete[32];
 541 |     char buf[64];
 542 |     socklen_t tam;
 543 |     double limite;
 544 |     double restante;
 545 |     ssize_t n;
 546 |     int udp;
 547 |     int listo;
 548 |     int quien;
 549 |     int i;
 550 | 
 551 |     (void)arg;
 552 |     udp = socket(AF_INET, SOCK_DGRAM, 0);
 553 |     if (udp < 0) {
 554 |         perror("socket UDP");
 555 |         return NULL;
 556 |     }
 557 |     i = 1;
 558 |     setsockopt(udp, SOL_SOCKET, SO_REUSEADDR, &i, sizeof(i));
 559 |     memset(&local, 0, sizeof(local));
 560 |     local.sin_family = AF_INET;
 561 |     local.sin_addr.s_addr = htonl(INADDR_ANY);
 562 |     local.sin_port = htons((uint16_t)(puerto_base + id_local));
 563 |     if (bind(udp, (struct sockaddr *)&local, sizeof(local)) < 0) {
 564 |         perror("bind UDP");
 565 |         close(udp);
 566 |         return NULL;
 567 |     }
 568 |     snprintf(paquete, sizeof(paquete), "HB %d\n", id_local);
 569 |     printf("N#%d: heartbeats UDP cada %.0f s en puerto %d\n",
 570 |            id_local, INTERVALO_HB, puerto_base + id_local);
 571 |     fflush(stdout);
 572 | 
 573 |     while (!fin) {
 574 |         for (i = 1; i <= NUM_NODOS; i++) {
 575 |             if (i == id_local)
 576 |                 continue;
 577 |             /* Se re-resuelve en cada ronda: un contenedor que se reinicia puede
 578 |              * cambiar de IP y un par detenido deja de existir en el DNS. */
 579 |             resolver_uno(i, 1);
 580 |             if (!resuelto[i])
 581 |                 continue;
 582 |             sendto(udp, paquete, strlen(paquete), 0,
 583 |                    (struct sockaddr *)&dirs[i], (socklen_t)sizeof(dirs[i]));
 584 |         }
 585 |         limite = ahora() + INTERVALO_HB;
 586 |         while (!fin && ahora() < limite) {
 587 |             restante = limite - ahora();
 588 |             if (restante > 0.25)
 589 |                 restante = 0.25;
 590 |             espera.tv_sec = (long)restante;
 591 |             espera.tv_usec = (long)((restante - (double)espera.tv_sec) * 1000000.0);
 592 |             FD_ZERO(&lectura);
 593 |             FD_SET(udp, &lectura);
 594 |             listo = select(udp + 1, &lectura, NULL, NULL, &espera);
 595 |             if (listo > 0) {
 596 |                 tam = sizeof(remoto);
 597 |                 n = recvfrom(udp, buf, sizeof(buf) - 1, 0,
 598 |                              (struct sockaddr *)&remoto, &tam);
 599 |                 if (n > 0) {
 600 |                     buf[n] = '\0';
 601 |                     if (sscanf(buf, "HB %d", &quien) == 1 &&
 602 |                         quien >= 1 && quien <= NUM_NODOS && quien != id_local) {
 603 |                         pthread_mutex_lock(&tabla_mtx);
 604 |                         nodos[quien].ultimo = ahora();
 605 |                         nodos[quien].activo = 1;
 606 |                         pthread_mutex_unlock(&tabla_mtx);
 607 |                     }
 608 |                 }
 609 |             } else if (listo < 0 && errno != EINTR) {
 610 |                 perror("select UDP");
 611 |                 break;
 612 |             }
 613 |         }
 614 |         if (reeleccion()) {
 615 |             int srv;
 616 |             pthread_mutex_lock(&tabla_mtx);
 617 |             srv = servidor;
 618 |             pthread_mutex_unlock(&tabla_mtx);
 619 |             if (srv == id_local)
 620 |                 printf("ASUMIENDO ROL DE SERVIDOR\n");
 621 |             else
 622 |                 printf("N#%d: servidor activo N#%d\n", id_local, srv);
 623 |             fflush(stdout);
 624 |         }
 625 |     }
 626 |     close(udp);
 627 |     return NULL;
 628 | }
 629 | 
 630 | /* Cliente automatico: HOLA cada 5 s al servidor activo. */
 631 | static void *hilo_auto(void *arg) {
 632 |     struct timespec pausa;
 633 |     char texto[64];
 634 |     int srv;
 635 |     int i;
 636 | 
 637 |     (void)arg;
 638 |     pausa.tv_sec = 0;
 639 |     pausa.tv_nsec = 100000000L;
 640 |     while (!fin) {
 641 |         pthread_mutex_lock(&tabla_mtx);
 642 |         srv = servidor;
 643 |         pthread_mutex_unlock(&tabla_mtx);
 644 |         if (srv != id_local) {
 645 |             snprintf(texto, sizeof(texto), "HOLA desde N#%d", id_local);
 646 |             printf("N#%d -> servidor N#%d: %s\n", id_local, srv, texto);
 647 |             fflush(stdout);
 648 |             enviar_mensaje(srv, id_local, texto);
 649 |         } else {
 650 |             printf("[SERVIDOR N#%d] esperando mensajes de clientes\n", id_local);
 651 |             fflush(stdout);
 652 |         }
 653 |         for (i = 0; i < (int)(INTERVALO_AUTO * 10) && !fin; i++)
 654 |             nanosleep(&pausa, NULL);
 655 |     }
 656 |     return NULL;
 657 | }
 658 | 
 659 | /* Hilo interactivo: 'estado', 'salir' o cualquier texto como mensaje. */
 660 | static void *hilo_usuario(void *arg) {
 661 |     char linea[MAX_LINEA];
 662 |     size_t largo;
 663 |     int srv;
 664 | 
 665 |     (void)arg;
 666 |     printf("N#%d: escriba 'estado', 'salir' o un mensaje:\n", id_local);
 667 |     fflush(stdout);
 668 |     while (!fin) {
 669 |         if (fgets(linea, sizeof(linea), stdin) == NULL) {
 670 |             printf("N#%d: stdin cerrado, termina el modo interactivo\n", id_local);
 671 |             fflush(stdout);
 672 |             break;
 673 |         }
 674 |         largo = strlen(linea);
 675 |         if (largo > 0 && linea[largo - 1] == '\n')
 676 |             linea[--largo] = '\0';
 677 |         if (largo == 0)
 678 |             continue;
 679 |         if (strcmp(linea, "salir") == 0 || strcmp(linea, "quit") == 0) {
 680 |             fin = 1;
 681 |             shutdown((int)escucha_fd, SHUT_RDWR);
 682 |             break;
 683 |         }
 684 |         if (strcmp(linea, "estado") == 0) {
 685 |             imprimir_estado();
 686 |             continue;
 687 |         }
 688 |         pthread_mutex_lock(&tabla_mtx);
 689 |         srv = servidor;
 690 |         pthread_mutex_unlock(&tabla_mtx);
 691 |         printf("N#%d -> servidor N#%d: %s\n", id_local, srv, linea);
 692 |         fflush(stdout);
 693 |         enviar_mensaje(srv, id_local, linea);
 694 |     }
 695 |     return NULL;
 696 | }
 697 | 
 698 | /* Muestra la tabla de nodos vivos y el servidor electo. */
 699 | static void imprimir_estado(void) {
 700 |     double ahora_s = ahora();
 701 |     int i;
 702 | 
 703 |     pthread_mutex_lock(&tabla_mtx);
 704 |     printf("N#%d: tabla de nodos (servidor N#%d)\n", id_local, servidor);
 705 |     for (i = 1; i <= NUM_NODOS; i++) {
 706 |         printf("  N#%d %-4s ultimo heartbeat hace %5.1f s\n", i,
 707 |                nodos[i].activo ? "VIVO" : "CAIDO",
 708 |                ahora_s - nodos[i].ultimo);
 709 |     }
 710 |     pthread_mutex_unlock(&tabla_mtx);
 711 |     fflush(stdout);
 712 | }
 713 | 
 714 | static void manejador_senal(int senal) {
 715 |     (void)senal;
 716 |     fin = 1;
 717 |     if (escucha_fd >= 0)
 718 |         shutdown((int)escucha_fd, SHUT_RDWR);
 719 | }
 720 | 
 721 | /* Ctrl-C y docker stop => salida ordenada; ignora SIGPIPE. */
 722 | static void instalar_senales(void) {
 723 |     struct sigaction accion;
 724 | 
 725 |     memset(&accion, 0, sizeof(accion));
 726 |     accion.sa_handler = manejador_senal;
 727 |     sigemptyset(&accion.sa_mask);
 728 |     accion.sa_flags = 0;
 729 |     sigaction(SIGINT, &accion, NULL);
 730 |     sigaction(SIGTERM, &accion, NULL);
 731 |     signal(SIGPIPE, SIG_IGN);
 732 | }
 733 | 
 734 | int main(int argc, char **argv) {
 735 |     char plantilla[128];
 736 |     pthread_t h_aceptar;
 737 |     pthread_t h_heartbeat;
 738 |     pthread_t h_auto;
 739 |     pthread_t h_usuario;
 740 |     struct sockaddr_in local;
 741 |     int tcp;
 742 |     int reusar = 1;
 743 | 
 744 |     if (leer_config(argc, argv, plantilla, sizeof(plantilla)) != 0) {
 745 |         uso(argv[0]);
 746 |         return 1;
 747 |     }
 748 |     if (preparar_direcciones(plantilla) != 0)
 749 |         return 1;
 750 |     inicializar_tabla();
 751 |     instalar_senales();
 752 | 
 753 |     tcp = socket(AF_INET, SOCK_STREAM, 0);
 754 |     if (tcp < 0) {
 755 |         perror("socket TCP");
 756 |         return 1;
 757 |     }
 758 |     setsockopt(tcp, SOL_SOCKET, SO_REUSEADDR, &reusar, sizeof(reusar));
 759 |     memset(&local, 0, sizeof(local));
 760 |     local.sin_family = AF_INET;
 761 |     local.sin_addr.s_addr = htonl(INADDR_ANY);
 762 |     local.sin_port = htons((uint16_t)(puerto_base + id_local));
 763 |     if (bind(tcp, (struct sockaddr *)&local, sizeof(local)) < 0 ||
 764 |         listen(tcp, 16) < 0) {
 765 |         perror("bind/listen TCP");
 766 |         close(tcp);
 767 |         return 1;
 768 |     }
 769 |     escucha_fd = tcp;
 770 |     printf("N#%d: TCP en puerto %d, servidor inicial N#1, modo %s\n",
 771 |            id_local, puerto_base + id_local, modo_auto ? "auto" : "interactivo");
 772 |     fflush(stdout);
 773 | 
 774 |     if (pthread_create(&h_aceptar, NULL, hilo_aceptar, NULL) != 0 ||
 775 |         pthread_create(&h_heartbeat, NULL, hilo_heartbeat, NULL) != 0) {
 776 |         fprintf(stderr, "N#%d: no se pudieron crear los hilos basicos\n", id_local);
 777 |         close(tcp);
 778 |         return 1;
 779 |     }
 780 |     if (modo_auto) {
 781 |         if (pthread_create(&h_auto, NULL, hilo_auto, NULL) != 0) {
 782 |             fprintf(stderr, "N#%d: no se pudo crear el hilo automatico\n", id_local);
 783 |             fin = 1;
 784 |         }
 785 |     } else if (pthread_create(&h_usuario, NULL, hilo_usuario, NULL) != 0) {
 786 |         fprintf(stderr, "N#%d: no se pudo crear el hilo de usuario\n", id_local);
 787 |         fin = 1;
 788 |     }
 789 | 
 790 |     pthread_join(h_heartbeat, NULL);
 791 |     pthread_join(h_aceptar, NULL);
 792 |     if (modo_auto)
 793 |         pthread_join(h_auto, NULL);
 794 |     else
 795 |         pthread_join(h_usuario, NULL);
 796 | 
 797 |     close(tcp);
 798 |     pthread_mutex_destroy(&tabla_mtx);
 799 |     printf("N#%d: terminado\n", id_local);
 800 |     return 0;
 801 | }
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

