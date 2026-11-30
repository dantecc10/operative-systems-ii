/*
 * Programa 12 - comunicacion en red con 4 nodos y tolerancia a fallos.
 *
 * Compilacion:
 *   gcc -O2 -Wall -Wextra -pthread nodo.c -o nodo
 *
 * Uso local (4 procesos en la misma maquina):
 *   NODE_ID=1 ./nodo --auto &
 *   NODE_ID=2 ./nodo --auto &
 *   NODE_ID=3 ./nodo --auto &
 *   NODE_ID=4 ./nodo --auto &
 *
 * Uso en Docker: cada contenedor recibe NODE_ID=1..4 y NODO_HOST="n%d".
 *
 * Topicos:
 *   TCP  PUERTO_BASE + ID  -> mensajes MSG / FWD / ACK
 *   UDP  PUERTO_BASE + ID  -> heartbeats "HB <id>" cada 2 s
 *   Servidor activo        -> menor ID vivo; con 6 s sin heartbeat se expulsa.
 */

#include <arpa/inet.h>
#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/types.h>
#include <time.h>
#include <unistd.h>

#define NUM_NODOS        4
#define PUERTO_BASE_DEF  7100
#define INTERVALO_HB     2.0
#define TIMEOUT_HB       6.0
#define INTERVALO_AUTO   5.0
#define MAX_LINEA        1024
#define MAX_TEXTO        512

typedef struct {
    int id;
    int activo;
    double ultimo;
} Nodo;

typedef struct {
    int fd;
    struct sockaddr_in dir;
} Conexion;

/* Declaraciones adelantadas (orden de definicion mas abajo). */
static void procesar_linea(int fd, char *linea);
static void imprimir_estado(void);

static Nodo nodos[NUM_NODOS + 1];
static struct sockaddr_in dirs[NUM_NODOS + 1];
static int resuelto[NUM_NODOS + 1];   /* 1 si el par ya tiene direccion */
static int avisado[NUM_NODOS + 1];   /* 1 si ya se avisó del fallo de DNS */
static char plantilla_global[128];    /* plantilla de nombres de los pares */
static pthread_mutex_t tabla_mtx = PTHREAD_MUTEX_INITIALIZER;
static volatile sig_atomic_t fin = 0;
static volatile sig_atomic_t escucha_fd = -1;
static int id_local = 0;
static int puerto_base = PUERTO_BASE_DEF;
static int modo_auto = 0;
static int servidor = 1;

/* Instante actual en segundos, reloj monotónico. */
static double ahora(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static void uso(const char *prog) {
    fprintf(stderr,
            "Uso: %s [ID] [--auto]\n"
            "  ID       1..4 (o variable de entorno NODE_ID)\n"
            "  --auto   enviar 'HOLA desde N#<id>' al servidor cada 5 s\n"
            "Variables de entorno:\n"
            "  NODE_ID      1..4\n"
            "  PUERTO_BASE  por defecto 7100; el nodo usa PUERTO_BASE + ID\n"
            "  NODO_HOST    plantilla del peer, por defecto 127.0.0.1; "
            "en Docker usar 'n%%d'\n",
            prog);
}

/* Lee ID, puerto y plantilla de host. Devuelve 0 o -1. */
static int leer_config(int argc, char **argv, char *plantilla, size_t cap) {
    int id = 0;
    int automatico = 0;
    long valor;
    char *sobrante;
    const char *entorno;
    int i;

    for (i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--auto") == 0) {
            automatico = 1;
            continue;
        }
        if (strcmp(argv[i], "--help") == 0) {
            uso(argv[0]);
            exit(0);
        }
        valor = strtol(argv[i], &sobrante, 10);
        if (*sobrante != '\0' || valor < 1 || valor > NUM_NODOS)
            return -1;
        id = (int)valor;
    }

    if (id == 0) {
        entorno = getenv("NODE_ID");
        if (entorno != NULL) {
            valor = strtol(entorno, &sobrante, 10);
            if (*sobrante != '\0' || valor < 1 || valor > NUM_NODOS)
                return -1;
            id = (int)valor;
        }
    }
    if (id == 0)
        return -1;

    entorno = getenv("PUERTO_BASE");
    if (entorno != NULL) {
        valor = strtol(entorno, &sobrante, 10);
        if (*sobrante != '\0' || valor < 1024 || valor > 60000 - NUM_NODOS)
            return -1;
        puerto_base = (int)valor;
    }

    entorno = getenv("NODO_HOST");
    if (entorno == NULL)
        entorno = "127.0.0.1";
    snprintf(plantilla, cap, "%s", entorno);

    id_local = id;
    modo_auto = automatico;
    return 0;
}

/* Todos los nodos empiezan como "vivos" para no elecciones falsas al arrancar. */
static void inicializar_tabla(void) {
    double ahora_s = ahora();
    int i;

    for (i = 1; i <= NUM_NODOS; i++) {
        nodos[i].id = i;
        nodos[i].activo = 1;
        nodos[i].ultimo = ahora_s;
    }
    servidor = 1;
}

/* Resuelve un par (n1..n4 o la IP indicada) y guarda su direccion.
 * NO es fatal: si el par no existe todavia (por ejemplo, porque su contenedor
 * esta detenido) el nodo sigue vivo y lo reintentara en el siguiente ciclo.
 * Devuelve 0 si se resolvio y -1 si no. */
static int resolver_uno(int i, int silencioso) {
    struct addrinfo indicaciones;
    struct addrinfo *resultado;
    char host[128];
    char puerto[16];

    if (strstr(plantilla_global, "%d") != NULL)
        snprintf(host, sizeof(host), plantilla_global, i);
    else
        snprintf(host, sizeof(host), "%s", plantilla_global);
    snprintf(puerto, sizeof(puerto), "%d", puerto_base + i);

    memset(&indicaciones, 0, sizeof(indicaciones));
    indicaciones.ai_family = AF_INET;
    indicaciones.ai_socktype = SOCK_STREAM;
    indicaciones.ai_flags = AI_NUMERICSERV;

    resultado = NULL;
    if (getaddrinfo(host, puerto, &indicaciones, &resultado) != 0 || resultado == NULL) {
        if (resuelto[i]) {
            fprintf(stderr, "N#%d: el par %s:%s dejo de resolverse\n",
                    id_local, host, puerto);
        } else if (!silencioso && !avisado[i]) {
            fprintf(stderr, "N#%d: no se pudo resolver %s:%s (se reintentara)\n",
                    id_local, host, puerto);
        }
        avisado[i] = 1;
        resuelto[i] = 0;
        return -1;
    }

    memcpy(&dirs[i], resultado->ai_addr, sizeof(dirs[i]));
    freeaddrinfo(resultado);
    if (!resuelto[i] && avisado[i])
        printf("N#%d: par %s resuelto de nuevo\n", id_local, host);
    resuelto[i] = 1;
    avisado[i] = 0;
    return 0;
}

/* Resuelve n1..n4 (o la IP indicada) y guarda las direcciones en dirs[].
 * Un par que no se puede resolver no es un error fatal: el nodo continua
 * vivo, lo marca como inalcanzable y lo reintentara mas tarde. */
static int preparar_direcciones(const char *plantilla) {
    int i;
    int fallos = 0;

    snprintf(plantilla_global, sizeof(plantilla_global), "%s", plantilla);

    for (i = 1; i <= NUM_NODOS; i++) {
        if (resolver_uno(i, 0) != 0)
            fallos++;
    }
    if (fallos > 0)
        printf("N#%d: %d par(es) sin resolver al inicio; se reintentara\n",
               id_local, fallos);
    return 0;
}

/* Conexion TCP no bloqueante con plazo de 500 ms; devuelve -1 si falla.
 * Si la direccion guardada no funciona (por ejemplo, porque el contenedor del
 * par se recreo y cambio de IP) se re-resuelve el nombre y se reintenta una
 * vez. */
static int conectar_tcp(int id) {
    int intento;

    for (intento = 0; intento < 2; intento++) {
        int fd;
        int banderas;
        int rc;
        struct sockaddr_in dir;
        struct timeval espera;
        fd_set escritura;
        int error;
        socklen_t tam = sizeof(error);

        if (intento == 1) {
            /* Segundo intento: nombre re-resuelto (IP puede haber cambiado). */
            resolver_uno(id, 1);
            if (!resuelto[id])
                return -1;
        } else if (!resuelto[id]) {
            resolver_uno(id, 1);
            if (!resuelto[id])
                return -1;
        }

        fd = socket(AF_INET, SOCK_STREAM, 0);
        if (fd < 0) {
            perror("socket");
            return -1;
        }
        dir = dirs[id];
        banderas = fcntl(fd, F_GETFL, 0);
        if (banderas < 0 || fcntl(fd, F_SETFL, banderas | O_NONBLOCK) < 0) {
            close(fd);
            return -1;
        }
        rc = connect(fd, (struct sockaddr *)&dir, sizeof(dir));
        if (rc < 0 && errno == EINPROGRESS) {
            FD_ZERO(&escritura);
            FD_SET(fd, &escritura);
            espera.tv_sec = 0;
            espera.tv_usec = 500000;
            rc = select(fd + 1, NULL, &escritura, NULL, &espera);
            if (rc > 0)
                getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &tam);
            else
                error = ETIMEDOUT;
        } else {
            error = (rc == 0) ? 0 : errno;
        }
        if (error != 0) {
            close(fd);
            continue; /* se reintenta con la direccion re-resuelta */
        }
        fcntl(fd, F_SETFL, banderas);
        espera.tv_sec = 2;
        espera.tv_usec = 0;
        setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &espera, sizeof(espera));
        setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &espera, sizeof(espera));
        return fd;
    }
    return -1;
}

/* Envia todas las bytes de una linea; devuelve 0 o -1. */
static int enviar_texto(int fd, const char *linea) {
    size_t total = strlen(linea);
    size_t enviado = 0;

    while (enviado < total) {
        ssize_t n = send(fd, linea + enviado, total - enviado, 0);
        if (n < 0) {
            if (errno == EINTR)
                continue;
            return -1;
        }
        if (n == 0)
            return -1;
        enviado += (size_t)n;
    }
    return 0;
}

/* Cliente temporal: conecta, envia una linea y procesa las respuestas. */
static void enviar_tcp(int id, const char *linea) {
    int fd = conectar_tcp(id);
    char buf[MAX_LINEA];
    ssize_t n;

    if (fd < 0) {
        fprintf(stderr, "N#%d: N#%d no esta disponible\n", id_local, id);
        return;
    }
    if (enviar_texto(fd, linea) < 0) {
        close(fd);
        return;
    }
    shutdown(fd, SHUT_WR);
    while ((n = recv(fd, buf, sizeof(buf) - 1, 0)) > 0) {
        char *p;
        char *salto;
        buf[n] = '\0';
        p = buf;
        while ((salto = strchr(p, '\n')) != NULL) {
            *salto = '\0';
            if (*p != '\0')
                procesar_linea(fd, p);
            p = salto + 1;
        }
    }
    close(fd);
}

/* Envia "MSG <origen> <texto>" al nodo destino. */
static void enviar_mensaje(int destino, int origen, const char *texto) {
    char linea[MAX_LINEA];

    if (destino < 1 || destino > NUM_NODOS)
        return;
    snprintf(linea, sizeof(linea), "MSG %d %s\n", origen, texto);
    enviar_tcp(destino, linea);
}

/* El servidor reenvia el mensaje a los otros clientes como FWD. */
static void reenviar_mensaje(int origen, const char *texto) {
    char linea[MAX_LINEA];
    int destinos[NUM_NODOS];
    int cantidad = 0;
    int i;

    snprintf(linea, sizeof(linea), "FWD %d %s\n", origen, texto);
    pthread_mutex_lock(&tabla_mtx);
    for (i = 1; i <= NUM_NODOS; i++) {
        if (i != id_local && i != origen && nodos[i].activo)
            destinos[cantidad++] = i;
    }
    pthread_mutex_unlock(&tabla_mtx);

    for (i = 0; i < cantidad; i++) {
        printf("[SERVIDOR N#%d] reenviando a N#%d: %s\n",
               id_local, destinos[i], texto);
        enviar_tcp(destinos[i], linea);
    }
    fflush(stdout);
}

/* Lee una linea terminada en '\n' de un socket. Devuelve 1 si hay datos. */
static int leer_linea(int fd, char *buf, size_t cap) {
    size_t usado = 0;
    ssize_t n;
    size_t i;

    while (usado < cap - 1) {
        n = recv(fd, buf + usado, cap - 1 - usado, 0);
        if (n <= 0)
            break;
        for (i = 0; i < (size_t)n; i++) {
            if (buf[usado + i] == '\n') {
                buf[usado + i] = '\0';
                return (usado + i > 0);
            }
        }
        usado += (size_t)n;
    }
    buf[usado] = '\0';
    return (usado > 0);
}

/* Interpreta HB, MSG, FWD y ACK. */
static void procesar_linea(int fd, char *linea) {
    int quien;
    int servidor_actual;
    char texto[MAX_TEXTO];
    char ack[MAX_LINEA];

    if (strncmp(linea, "HB ", 3) == 0) {
        quien = atoi(linea + 3);
        if (quien >= 1 && quien <= NUM_NODOS && quien != id_local) {
            pthread_mutex_lock(&tabla_mtx);
            nodos[quien].ultimo = ahora();
            nodos[quien].activo = 1;
            pthread_mutex_unlock(&tabla_mtx);
        }
        return;
    }
    if (strncmp(linea, "MSG ", 4) == 0) {
        if (sscanf(linea, "MSG %d %511[^\n]", &quien, texto) != 2)
            return;
        pthread_mutex_lock(&tabla_mtx);
        servidor_actual = servidor;
        pthread_mutex_unlock(&tabla_mtx);
        if (servidor_actual == id_local) {
            printf("[SERVIDOR N#%d] recibido de N#%d: %s\n",
                   id_local, quien, texto);
            snprintf(ack, sizeof(ack), "ACK %d %s\n", id_local, texto);
            enviar_texto(fd, ack);
            reenviar_mensaje(quien, texto);
        } else {
            printf("N#%d: mensaje directo de N#%d: %s (servidor N#%d)\n",
                   id_local, quien, texto, servidor_actual);
        }
        fflush(stdout);
        return;
    }
    if (strncmp(linea, "FWD ", 4) == 0) {
        if (sscanf(linea, "FWD %d %511[^\n]", &quien, texto) == 2) {
            printf("N#%d: reenvio de N#%d: %s\n", id_local, quien, texto);
            fflush(stdout);
        }
        return;
    }
    if (strncmp(linea, "ACK ", 4) == 0) {
        if (sscanf(linea, "ACK %d %511[^\n]", &quien, texto) == 2) {
            printf("N#%d: ACK de servidor N#%d: %s\n",
                   id_local, quien, texto);
            fflush(stdout);
        }
    }
}

/* Hilo dedicado a una conexion TCP entrante. */
static void *atender_conexion(void *arg) {
    Conexion *con = (Conexion *)arg;
    char linea[MAX_LINEA];

    if (leer_linea(con->fd, linea, sizeof(linea)) > 0)
        procesar_linea(con->fd, linea);
    close(con->fd);
    free(con);
    return NULL;
}

/* Hilo que acepta conexiones TCP y lanza un hilo por cada una. */
static void *hilo_aceptar(void *arg) {
    struct sockaddr_in cliente;
    socklen_t tam;
    pthread_t trabajador;
    Conexion *con;
    int fd;

    (void)arg;
    while (!fin) {
        tam = sizeof(cliente);
        fd = accept((int)escucha_fd, (struct sockaddr *)&cliente, &tam);
        if (fd < 0) {
            if (fin || errno == EBADF || errno == EINVAL)
                break;
            if (errno == EINTR)
                continue;
            perror("accept");
            continue;
        }
        con = malloc(sizeof(*con));
        if (con == NULL) {
            close(fd);
            continue;
        }
        con->fd = fd;
        con->dir = cliente;
        if (pthread_create(&trabajador, NULL, atender_conexion, con) != 0) {
            close(fd);
            free(con);
            continue;
        }
        pthread_detach(trabajador);
    }
    return NULL;
}

/* Expulsa nodos con mas de 6 s sin heartbeat y elige al menor vivo. */
static int reeleccion(void) {
    char avisos[MAX_LINEA];
    size_t usado = 0;
    double ahora_s;
    int mejor;
    int cambio;
    int i;

    pthread_mutex_lock(&tabla_mtx);
    ahora_s = ahora();
    for (i = 1; i <= NUM_NODOS; i++) {
        if (i == id_local || !nodos[i].activo)
            continue;
        if (ahora_s - nodos[i].ultimo > TIMEOUT_HB) {
            nodos[i].activo = 0;
            usado += (size_t)snprintf(avisos + usado, sizeof(avisos) - usado,
                                      "N#%d: N#%d sin heartbeat por 6 s, "
                                      "marcado como caido\n", id_local, i);
        }
    }
    mejor = id_local;
    for (i = 1; i <= NUM_NODOS; i++) {
        if (nodos[i].activo && i < mejor)
            mejor = i;
    }
    cambio = (mejor != servidor);
    servidor = mejor;
    pthread_mutex_unlock(&tabla_mtx);

    if (usado > 0) {
        printf("%s", avisos);
        fflush(stdout);
    }
    return cambio;
}

/* Envia y recibe heartbeats UDP cada 2 s y ejecuta la reeleccion. */
static void *hilo_heartbeat(void *arg) {
    struct sockaddr_in local;
    struct sockaddr_in remoto;
    struct timeval espera;
    fd_set lectura;
    char paquete[32];
    char buf[64];
    socklen_t tam;
    double limite;
    double restante;
    ssize_t n;
    int udp;
    int listo;
    int quien;
    int i;

    (void)arg;
    udp = socket(AF_INET, SOCK_DGRAM, 0);
    if (udp < 0) {
        perror("socket UDP");
        return NULL;
    }
    i = 1;
    setsockopt(udp, SOL_SOCKET, SO_REUSEADDR, &i, sizeof(i));
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons((uint16_t)(puerto_base + id_local));
    if (bind(udp, (struct sockaddr *)&local, sizeof(local)) < 0) {
        perror("bind UDP");
        close(udp);
        return NULL;
    }
    snprintf(paquete, sizeof(paquete), "HB %d\n", id_local);
    printf("N#%d: heartbeats UDP cada %.0f s en puerto %d\n",
           id_local, INTERVALO_HB, puerto_base + id_local);
    fflush(stdout);

    while (!fin) {
        for (i = 1; i <= NUM_NODOS; i++) {
            if (i == id_local)
                continue;
            /* Se re-resuelve en cada ronda: un contenedor que se reinicia puede
             * cambiar de IP y un par detenido deja de existir en el DNS. */
            resolver_uno(i, 1);
            if (!resuelto[i])
                continue;
            sendto(udp, paquete, strlen(paquete), 0,
                   (struct sockaddr *)&dirs[i], (socklen_t)sizeof(dirs[i]));
        }
        limite = ahora() + INTERVALO_HB;
        while (!fin && ahora() < limite) {
            restante = limite - ahora();
            if (restante > 0.25)
                restante = 0.25;
            espera.tv_sec = (long)restante;
            espera.tv_usec = (long)((restante - (double)espera.tv_sec) * 1000000.0);
            FD_ZERO(&lectura);
            FD_SET(udp, &lectura);
            listo = select(udp + 1, &lectura, NULL, NULL, &espera);
            if (listo > 0) {
                tam = sizeof(remoto);
                n = recvfrom(udp, buf, sizeof(buf) - 1, 0,
                             (struct sockaddr *)&remoto, &tam);
                if (n > 0) {
                    buf[n] = '\0';
                    if (sscanf(buf, "HB %d", &quien) == 1 &&
                        quien >= 1 && quien <= NUM_NODOS && quien != id_local) {
                        pthread_mutex_lock(&tabla_mtx);
                        nodos[quien].ultimo = ahora();
                        nodos[quien].activo = 1;
                        pthread_mutex_unlock(&tabla_mtx);
                    }
                }
            } else if (listo < 0 && errno != EINTR) {
                perror("select UDP");
                break;
            }
        }
        if (reeleccion()) {
            int srv;
            pthread_mutex_lock(&tabla_mtx);
            srv = servidor;
            pthread_mutex_unlock(&tabla_mtx);
            if (srv == id_local)
                printf("ASUMIENDO ROL DE SERVIDOR\n");
            else
                printf("N#%d: servidor activo N#%d\n", id_local, srv);
            fflush(stdout);
        }
    }
    close(udp);
    return NULL;
}

/* Cliente automatico: HOLA cada 5 s al servidor activo. */
static void *hilo_auto(void *arg) {
    struct timespec pausa;
    char texto[64];
    int srv;
    int i;

    (void)arg;
    pausa.tv_sec = 0;
    pausa.tv_nsec = 100000000L;
    while (!fin) {
        pthread_mutex_lock(&tabla_mtx);
        srv = servidor;
        pthread_mutex_unlock(&tabla_mtx);
        if (srv != id_local) {
            snprintf(texto, sizeof(texto), "HOLA desde N#%d", id_local);
            printf("N#%d -> servidor N#%d: %s\n", id_local, srv, texto);
            fflush(stdout);
            enviar_mensaje(srv, id_local, texto);
        } else {
            printf("[SERVIDOR N#%d] esperando mensajes de clientes\n", id_local);
            fflush(stdout);
        }
        for (i = 0; i < (int)(INTERVALO_AUTO * 10) && !fin; i++)
            nanosleep(&pausa, NULL);
    }
    return NULL;
}

/* Hilo interactivo: 'estado', 'salir' o cualquier texto como mensaje. */
static void *hilo_usuario(void *arg) {
    char linea[MAX_LINEA];
    size_t largo;
    int srv;

    (void)arg;
    printf("N#%d: escriba 'estado', 'salir' o un mensaje:\n", id_local);
    fflush(stdout);
    while (!fin) {
        if (fgets(linea, sizeof(linea), stdin) == NULL) {
            printf("N#%d: stdin cerrado, termina el modo interactivo\n", id_local);
            fflush(stdout);
            break;
        }
        largo = strlen(linea);
        if (largo > 0 && linea[largo - 1] == '\n')
            linea[--largo] = '\0';
        if (largo == 0)
            continue;
        if (strcmp(linea, "salir") == 0 || strcmp(linea, "quit") == 0) {
            fin = 1;
            shutdown((int)escucha_fd, SHUT_RDWR);
            break;
        }
        if (strcmp(linea, "estado") == 0) {
            imprimir_estado();
            continue;
        }
        pthread_mutex_lock(&tabla_mtx);
        srv = servidor;
        pthread_mutex_unlock(&tabla_mtx);
        printf("N#%d -> servidor N#%d: %s\n", id_local, srv, linea);
        fflush(stdout);
        enviar_mensaje(srv, id_local, linea);
    }
    return NULL;
}

/* Muestra la tabla de nodos vivos y el servidor electo. */
static void imprimir_estado(void) {
    double ahora_s = ahora();
    int i;

    pthread_mutex_lock(&tabla_mtx);
    printf("N#%d: tabla de nodos (servidor N#%d)\n", id_local, servidor);
    for (i = 1; i <= NUM_NODOS; i++) {
        printf("  N#%d %-4s ultimo heartbeat hace %5.1f s\n", i,
               nodos[i].activo ? "VIVO" : "CAIDO",
               ahora_s - nodos[i].ultimo);
    }
    pthread_mutex_unlock(&tabla_mtx);
    fflush(stdout);
}

static void manejador_senal(int senal) {
    (void)senal;
    fin = 1;
    if (escucha_fd >= 0)
        shutdown((int)escucha_fd, SHUT_RDWR);
}

/* Ctrl-C y docker stop => salida ordenada; ignora SIGPIPE. */
static void instalar_senales(void) {
    struct sigaction accion;

    memset(&accion, 0, sizeof(accion));
    accion.sa_handler = manejador_senal;
    sigemptyset(&accion.sa_mask);
    accion.sa_flags = 0;
    sigaction(SIGINT, &accion, NULL);
    sigaction(SIGTERM, &accion, NULL);
    signal(SIGPIPE, SIG_IGN);
}

int main(int argc, char **argv) {
    char plantilla[128];
    pthread_t h_aceptar;
    pthread_t h_heartbeat;
    pthread_t h_auto;
    pthread_t h_usuario;
    struct sockaddr_in local;
    int tcp;
    int reusar = 1;

    if (leer_config(argc, argv, plantilla, sizeof(plantilla)) != 0) {
        uso(argv[0]);
        return 1;
    }
    if (preparar_direcciones(plantilla) != 0)
        return 1;
    inicializar_tabla();
    instalar_senales();

    tcp = socket(AF_INET, SOCK_STREAM, 0);
    if (tcp < 0) {
        perror("socket TCP");
        return 1;
    }
    setsockopt(tcp, SOL_SOCKET, SO_REUSEADDR, &reusar, sizeof(reusar));
    memset(&local, 0, sizeof(local));
    local.sin_family = AF_INET;
    local.sin_addr.s_addr = htonl(INADDR_ANY);
    local.sin_port = htons((uint16_t)(puerto_base + id_local));
    if (bind(tcp, (struct sockaddr *)&local, sizeof(local)) < 0 ||
        listen(tcp, 16) < 0) {
        perror("bind/listen TCP");
        close(tcp);
        return 1;
    }
    escucha_fd = tcp;
    printf("N#%d: TCP en puerto %d, servidor inicial N#1, modo %s\n",
           id_local, puerto_base + id_local, modo_auto ? "auto" : "interactivo");
    fflush(stdout);

    if (pthread_create(&h_aceptar, NULL, hilo_aceptar, NULL) != 0 ||
        pthread_create(&h_heartbeat, NULL, hilo_heartbeat, NULL) != 0) {
        fprintf(stderr, "N#%d: no se pudieron crear los hilos basicos\n", id_local);
        close(tcp);
        return 1;
    }
    if (modo_auto) {
        if (pthread_create(&h_auto, NULL, hilo_auto, NULL) != 0) {
            fprintf(stderr, "N#%d: no se pudo crear el hilo automatico\n", id_local);
            fin = 1;
        }
    } else if (pthread_create(&h_usuario, NULL, hilo_usuario, NULL) != 0) {
        fprintf(stderr, "N#%d: no se pudo crear el hilo de usuario\n", id_local);
        fin = 1;
    }

    pthread_join(h_heartbeat, NULL);
    pthread_join(h_aceptar, NULL);
    if (modo_auto)
        pthread_join(h_auto, NULL);
    else
        pthread_join(h_usuario, NULL);

    close(tcp);
    pthread_mutex_destroy(&tabla_mtx);
    printf("N#%d: terminado\n", id_local);
    return 0;
}
