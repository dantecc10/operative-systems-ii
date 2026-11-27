#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif
#ifndef _DEFAULT_SOURCE
#define _DEFAULT_SOURCE 1
#endif

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <dirent.h>
#include <limits.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>
#include <elf.h>

#define MAX_PROCESOS 26
#define MAX_NOMBRE 30
#define MAX_RUTA 256
#define MAX_ARGS 16
#define MAX_NOMBRE_CMD 128
#define MAX_RUTA_CMD 512
#define MAX_CATALOGO 4096
#define PAGINA_BYTES 4096
#define COLUMNAS_MAPA 16

#ifndef DURACION_TICK
#define DURACION_TICK 10
#endif
#define TICK_MIN 10
#define TICK_MAX 24

#define RESET   "\033[0m"
#define ROJO    "\033[31m"
#define VERDE   "\033[32m"
#define AMARILLO "\033[33m"
#define GRIS    "\033[90m"

/* Bandera modificada por el manejador de SIGINT */
static volatile sig_atomic_t terminar_simulacion = 0;
static int tick_global = 0;

/* Entrada de la tabla de paginas: pagina virtual -> marco fisico */
typedef struct EntradaPagina {
    int num_pagina;
    int num_marco;
    struct EntradaPagina *siguiente;
} EntradaPagina;

typedef struct {
    int pid;
    char nombre[MAX_NOMBRE];
    int bloques_total;
    int bloques_cargados;
    char ruta[MAX_RUTA];
    char etiqueta;
    size_t tamano_bytes;
    EntradaPagina *tabla_paginas;
    double inicio_seg;
    double tiempo_real;
    int terminado;
    int ticks_iniciales;
    int ticks_restantes;
    int activo;
} Proceso;

typedef struct {
    int *marcos;                       /* -1 = libre, si no = PID */
    unsigned char *memoria;            /* buffer fisico real (tamano maximo) */
    size_t *offset;                    /* offset del archivo en el marco */
    size_t *bytes;                     /* bytes copiados */
    int *pagina_virtual;               /* pagina virtual guardada en el marco */
    char *etiqueta;                    /* letra del proceso dueno */
    Proceso procesos[MAX_PROCESOS];    /* ranuras 'A' a 'Z' */
    int num_procesos;
} Sistema;

/* Catalogo de ejecutables encontrados en $PATH */
typedef struct {
    char nombre[MAX_NOMBRE_CMD];
    char ruta[MAX_RUTA_CMD];
} EntradaCatalogo;

typedef struct {
    EntradaCatalogo entradas[MAX_CATALOGO];
    int total;
    int directorios;
} Catalogo;

static Catalogo catalogo;
static int total_frames;   /* se calcula en tiempo de ejecucion */

/* Declaraciones adelantadas */
static int cargar_pendientes(Sistema *s, int idx);
static void liberar_slot(Sistema *s, int idx);

/* ----------------------------------------------------------------
 *  Senales y vida del sistema
 * ---------------------------------------------------------------- */

static void manejador_sigint(int sig) {
    (void)sig;
    terminar_simulacion = 1;
}

static void configurar_senales(void) {
    struct sigaction sa;

    memset(&sa, 0, sizeof(sa));
    sa.sa_handler = manejador_sigint;
    sigemptyset(&sa.sa_mask);
    sa.sa_flags = 0; /* sin SA_RESTART: select se interrumpe de inmediato */

    if (sigaction(SIGINT, &sa, NULL) == -1) {
        perror("sigaction");
        exit(1);
    }
}

/* Comprueba si un nombre ya fue indexado (se conserva el primero del PATH) */
static int catalogo_tiene(const Catalogo *cat, const char *nombre) {
    int i;

    for (i = 0; i < cat->total; i++) {
        if (strcmp(cat->entradas[i].nombre, nombre) == 0)
            return 1;
    }
    return 0;
}

/* Lee los 4 bytes magicos para evitar indexar scripts como ejecutables ELF */
static int archivo_es_elf(const char *ruta) {
    unsigned char ident[4];
    int fd = open(ruta, O_RDONLY);

    if (fd < 0)
        return 0;
    if (read(fd, ident, sizeof(ident)) != (ssize_t)sizeof(ident)) {
        close(fd);
        return 0;
    }
    close(fd);
    return ident[0] == ELFMAG0 && ident[1] == ELFMAG1 &&
           ident[2] == ELFMAG2 && ident[3] == ELFMAG3;
}

/* Indexa todos los ELF ejecutables de los directorios de $PATH */
static void inicializar_catalogo(Catalogo *cat) {
    char copia_path[4096];
    const char *path = getenv("PATH");
    char *directorio;
    char *saveptr = NULL;

    cat->total = 0;
    cat->directorios = 0;

    if (path == NULL || *path == '\0')
        path = "/bin:/usr/bin";
    strncpy(copia_path, path, sizeof(copia_path) - 1);
    copia_path[sizeof(copia_path) - 1] = '\0';

    directorio = strtok_r(copia_path, ":", &saveptr);
    while (directorio != NULL && cat->total < MAX_CATALOGO) {
        DIR *dir = opendir(directorio);
        struct dirent *entrada;

        if (dir == NULL) {
            directorio = strtok_r(NULL, ":", &saveptr);
            continue;
        }
        cat->directorios++;

        while ((entrada = readdir(dir)) != NULL && cat->total < MAX_CATALOGO) {
            char ruta[MAX_RUTA_CMD];
            struct stat st;

            if (strcmp(entrada->d_name, ".") == 0 || strcmp(entrada->d_name, "..") == 0)
                continue;
            if (catalogo_tiene(cat, entrada->d_name))
                continue;

            snprintf(ruta, sizeof(ruta), "%s/%s", directorio, entrada->d_name);
            if (stat(ruta, &st) != 0 || !S_ISREG(st.st_mode))
                continue;
            if (access(ruta, X_OK) != 0 || !archivo_es_elf(ruta))
                continue;

            snprintf(cat->entradas[cat->total].nombre, MAX_NOMBRE_CMD,
                     "%.*s", MAX_NOMBRE_CMD - 1, entrada->d_name);
            snprintf(cat->entradas[cat->total].ruta, MAX_RUTA_CMD,
                     "%.*s", MAX_RUTA_CMD - 1, ruta);
            cat->total++;
        }
        closedir(dir);
        directorio = strtok_r(NULL, ":", &saveptr);
    }

    printf("[+] Catalogo: %d ejecutables ELF en %d directorios de $PATH\n",
           cat->total, cat->directorios);
}

/* Devuelve la primera ruta del catalogo para ese nombre */
static const char *resolver_comando(const Catalogo *cat, const char *nombre) {
    int i;

    for (i = 0; i < cat->total; i++) {
        if (strcmp(cat->entradas[i].nombre, nombre) == 0)
            return cat->entradas[i].ruta;
    }
    return NULL;
}

/* Muestra todas las rutas del catalogo para un nombre */
static void listar_coincidencias(const Catalogo *cat, const char *nombre) {
    int i, n = 0;

    for (i = 0; i < cat->total; i++) {
        if (strcmp(cat->entradas[i].nombre, nombre) == 0) {
            printf("  %s\n", cat->entradas[i].ruta);
            n++;
        }
    }
    if (n == 0)
        printf("[!] No encontrado en $PATH: %s\n", nombre);
    else
        printf("  %d ruta(s) encontrada(s).\n", n);
}

/* Comandos internos del shell que no tienen archivo ejecutable en disco */
static int es_builtin(const char *nombre) {
    static const char *builtins[] = {
        "cd", "alias", "export", "source", "history", "jobs",
        "fg", "bg", "wait", "read", "set", "shift", "trap",
        "umask", "unset", "times", "exit", "salir", NULL
    };
    int i;

    for (i = 0; builtins[i] != NULL; i++) {
        if (strcmp(nombre, builtins[i]) == 0)
            return 1;
    }
    return 0;
}

/* RAM fisica del equipo (tope para la busqueda del buffer maximo) */
static size_t physical_ram(void) {
    long paginas = sysconf(_SC_PHYS_PAGES);
    long tam_pagina = sysconf(_SC_PAGE_SIZE);

    if (paginas < 1 || tam_pagina < 1)
        return 0;
    return (size_t)paginas * (size_t)tam_pagina;
}

/* Comprueba si malloc puede otorgar un bloque de ese tamano */
static int se_puede(size_t tamano) {
    void *p;

    if (tamano == 0)
        return 0;
    p = malloc(tamano);
    if (p == NULL)
        return 0;
    free(p);
    return 1;
}

/* Busqueda binaria del bloque mas grande que malloc acepta */
static size_t buscar_maximo(size_t tope) {
    size_t lo = 0, hi = tope, mid;

    while (lo < hi) {
        mid = lo + (hi - lo + 1) / 2;
        if (se_puede(mid))
            lo = mid;
        else
            hi = mid - 1;
    }
    return lo;
}

static void sistema_init(Sistema *s) {
    int i;
    size_t tope = physical_ram();
    size_t max;
    size_t marcos_n;

    if (tope == 0)
        tope = (size_t)64 * 1024 * 1024;
    max = buscar_maximo(tope);
    if (max < (size_t)PAGINA_BYTES)
        max = (size_t)PAGINA_BYTES;

    s->memoria = (unsigned char *)calloc(max, 1);
    while (s->memoria == NULL && max > (size_t)PAGINA_BYTES) {
        max /= 2;
        s->memoria = (unsigned char *)calloc(max, 1);
    }
    if (s->memoria == NULL) {
        perror("calloc");
        exit(1);
    }

    marcos_n = max / (size_t)PAGINA_BYTES;
    if (marcos_n < 1)
        marcos_n = 1;
    if (marcos_n > (size_t)INT_MAX)
        marcos_n = (size_t)INT_MAX;
    total_frames = (int)marcos_n;

    s->marcos = (int *)calloc(marcos_n, sizeof(int));
    s->offset = (size_t *)calloc(marcos_n, sizeof(size_t));
    s->bytes = (size_t *)calloc(marcos_n, sizeof(size_t));
    s->pagina_virtual = (int *)calloc(marcos_n, sizeof(int));
    s->etiqueta = (char *)calloc(marcos_n, sizeof(char));
    if (s->marcos == NULL || s->offset == NULL || s->bytes == NULL ||
        s->pagina_virtual == NULL || s->etiqueta == NULL) {
        perror("calloc (metadatos de marcos)");
        exit(1);
    }

    printf("[+] Buffer maximo reservado: %zu bytes (%.2f GiB)\n", max,
           (double)max / (1024.0 * 1024.0 * 1024.0));
    printf("[+] Marcos fisicos disponibles: %d de %d bytes\n",
           total_frames, PAGINA_BYTES);

    for (i = 0; i < total_frames; i++) {
        s->marcos[i] = -1;
        s->offset[i] = 0;
        s->bytes[i] = 0;
        s->pagina_virtual[i] = -1;
        s->etiqueta[i] = '.';
    }
    for (i = 0; i < MAX_PROCESOS; i++) {
        s->procesos[i].activo = 0;
        s->procesos[i].pid = -1;
        s->procesos[i].etiqueta = (char)('A' + i);
        s->procesos[i].tabla_paginas = NULL;
        s->procesos[i].ruta[0] = '\0';
    }
    s->num_procesos = 0;
    tick_global = 0;
    terminar_simulacion = 0;
}

static void sistema_limpiar(Sistema *s) {
    int i;

    for (i = 0; i < MAX_PROCESOS; i++)
        liberar_slot(s, i);
    for (i = 0; i < total_frames; i++) {
        s->marcos[i] = -1;
        s->offset[i] = 0;
        s->bytes[i] = 0;
        s->pagina_virtual[i] = -1;
        s->etiqueta[i] = '.';
    }
    /* Los marcos ya se limpian uno por uno en liberar_tabla_paginas();
     * no se hace memset de todo el buffer para no tocar gigabytes. */
}

static void sistema_destruir(Sistema *s) {
    free(s->marcos);
    free(s->offset);
    free(s->bytes);
    free(s->pagina_virtual);
    free(s->etiqueta);
    free(s->memoria);
    s->marcos = NULL;
    s->offset = NULL;
    s->bytes = NULL;
    s->pagina_virtual = NULL;
    s->etiqueta = NULL;
    s->memoria = NULL;
}

/* Numero de marcos libres */
static int contar_marcos_libres(const Sistema *s) {
    int libres = 0;
    int i;

    for (i = 0; i < total_frames; i++) {
        if (s->marcos[i] == -1)
            libres++;
    }
    return libres;
}

/* ----------------------------------------------------------------
 *  Tabla de paginas y asignacion (first-fit)
 * ---------------------------------------------------------------- */

static int buscar_marco_libre(const Sistema *s) {
    int i;
    for (i = 0; i < total_frames; i++) {
        if (s->marcos[i] == -1)
            return i;
    }
    return -1;
}

static int insertar_entrada_pagina(Sistema *s, int idx, int pagina, int marco) {
    Proceso *p = &s->procesos[idx];
    EntradaPagina **cola = &p->tabla_paginas;
    EntradaPagina *nueva;

    while (*cola != NULL)
        cola = &(*cola)->siguiente;

    nueva = (EntradaPagina *)malloc(sizeof(EntradaPagina));
    if (nueva == NULL)
        return -1;

    nueva->num_pagina = pagina;
    nueva->num_marco = marco;
    nueva->siguiente = NULL;
    *cola = nueva;

    s->marcos[marco] = p->pid;
    s->pagina_virtual[marco] = pagina;
    s->etiqueta[marco] = p->etiqueta;
    p->bloques_cargados++;
    return 0;
}

static void liberar_tabla_paginas(Sistema *s, int idx) {
    EntradaPagina *actual = s->procesos[idx].tabla_paginas;

    while (actual != NULL) {
        int marco = actual->num_marco;
        EntradaPagina *siguiente = actual->siguiente;

        if (marco >= 0 && marco < total_frames) {
            if (s->memoria != NULL)
                memset(s->memoria + (size_t)marco * PAGINA_BYTES, 0, PAGINA_BYTES);
            s->marcos[marco] = -1;
            s->offset[marco] = 0;
            s->bytes[marco] = 0;
            s->pagina_virtual[marco] = -1;
            s->etiqueta[marco] = '.';
        }
        free(actual);
        actual = siguiente;
    }
    s->procesos[idx].tabla_paginas = NULL;
    s->procesos[idx].bloques_cargados = 0;
}

/* Asigna un marco a un proceso simulado (sin archivo que copiar) */
static int asignar_marco_simulado(Sistema *s, int idx) {
    int libre = buscar_marco_libre(s);

    if (libre < 0)
        return -1;
    if (s->memoria != NULL)
        memset(s->memoria + (size_t)libre * PAGINA_BYTES, 0, PAGINA_BYTES);
    return insertar_entrada_pagina(s, idx, s->procesos[idx].bloques_cargados, libre);
}

/* first-fit para los procesos simulados de los modos 1-4 */
static void asignar_memoria(Sistema *s) {
    int j;

    for (j = 0; j < MAX_PROCESOS; j++) {
        Proceso *p = &s->procesos[j];
        if (!p->activo || p->ruta[0] != '\0')
            continue;
        while (p->bloques_cargados < p->bloques_total) {
            if (asignar_marco_simulado(s, j) != 0)
                break;
        }
    }
}

/* Busca la ranura de un PID; devuelve indice o -1 */
static int buscar_proceso(const Sistema *s, int pid) {
    int i;
    for (i = 0; i < MAX_PROCESOS; i++) {
        if (s->procesos[i].activo && s->procesos[i].pid == pid)
            return i;
    }
    return -1;
}

/* Busca una ranura libre para un proceso nuevo */
static int buscar_slot_libre(const Sistema *s) {
    int i;
    for (i = 0; i < MAX_PROCESOS; i++) {
        if (!s->procesos[i].activo)
            return i;
    }
    return -1;
}

/* ----------------------------------------------------------------
 *  Visualizacion
 * ---------------------------------------------------------------- */

static void barra_progreso(int restantes, int iniciales, char *buf, size_t tam) {
    int ancho = 20;
    int llenos = (iniciales > 0) ? (restantes * ancho) / iniciales : 0;
    int i;

    if (tam < (size_t)ancho + 1)
        return;
    for (i = 0; i < ancho; i++)
        buf[i] = (i < llenos) ? '#' : '-';
    buf[ancho] = '\0';
}

/* Mapa de 256 marcos en cuadricula 16x16 (estilo referencia) */
static void imprimir_mapa_memoria(const Sistema *s) {
    int libres = contar_marcos_libres(s);
    int ocupados = total_frames - libres;
    int fila, col, i, hay_activos = 0;
    int mostrados = (total_frames < 256) ? total_frames : 256;

    printf("\n============================================================\n");
    printf(" SIMULADOR DE PAGINACION | TICK #%d | MARCOS: %d/%d ocupados (%.1f%%)\n",
           tick_global, ocupados, total_frames, (ocupados * 100.0f) / total_frames);
    printf("============================================================\n");

    for (fila = 0; fila < mostrados / COLUMNAS_MAPA; fila++) {
        printf("  %03d-%03d: ", fila * COLUMNAS_MAPA, (fila + 1) * COLUMNAS_MAPA - 1);
        for (col = 0; col < COLUMNAS_MAPA; col++) {
            int marco = fila * COLUMNAS_MAPA + col;
            printf("[%c]", s->etiqueta[marco]);
        }
        printf("\n");
    }
    if (mostrados < total_frames)
        printf("  ... (%d marcos mas; %d en total)\n",
               total_frames - mostrados, total_frames);

    printf("------------------------------------------------------------\n");
    printf(" PROCESOS ACTIVOS Y TIEMPO DE VIDA RESTANTE:\n");
    for (i = 0; i < MAX_PROCESOS; i++) {
        const Proceso *p = &s->procesos[i];
        char barra[21];

        if (!p->activo)
            continue;
        hay_activos = 1;
        barra_progreso(p->ticks_restantes, p->ticks_iniciales, barra, sizeof(barra));
        printf("  [%c] PID:%4d | Pags:%3d | [%s] %2d/%2d ticks | real %.3f s | %s",
               p->etiqueta, p->pid, p->bloques_total, barra,
               p->ticks_restantes, p->ticks_iniciales, p->tiempo_real, p->nombre);
        if (p->ruta[0] != '\0')
            printf(" -> %s", p->ruta);
        printf("\n");
    }
    if (!hay_activos)
        printf("  (Ningun proceso activo en memoria en este momento)\n");
    printf("============================================================\n");
}

/* Estado antiguo de los modos 1-4 */
static void mostrar_estado(const Sistema *s) {
    int i;

    printf("\n============================================================\n");
    printf("  SIMULADOR DE ADMINISTRACION DE MEMORIA Y PAGINACION\n");
    printf("============================================================\n\n");

    printf("Memoria Fisica (Marcos de Pagina: %d):\n[ ", total_frames);
    for (i = 0; i < (total_frames < 256 ? total_frames : 256); i++) {
        if (s->marcos[i] == -1)
            printf(GRIS "." RESET " ");
        else
            printf(VERDE "%c" RESET " ", s->etiqueta[i]);
    }
    printf("]\n\n");

    printf("%-5s | %-5s | %-15s | %-8s | %-8s | %s\n",
           "Slot", "Etq", "Nombre", "Bloques", "Cargados", "Estado");
    printf("---------------------------------------------------------------------------\n");
    for (i = 0; i < MAX_PROCESOS; i++) {
        const Proceso *p = &s->procesos[i];
        const char *estado;

        if (!p->activo)
            continue;
        if (p->bloques_cargados >= p->bloques_total)
            estado = VERDE "EN MEMORIA (COMPLETO)" RESET;
        else if (p->bloques_cargados > 0)
            estado = AMARILLO "PARCIALMENTE CARGADO" RESET;
        else
            estado = ROJO "EN ESPERA (SWAP)" RESET;

        printf("%-5d | %-5c | %-15s | %-8d | %-8d | %s\n",
               i, p->etiqueta, p->nombre, p->bloques_total,
               p->bloques_cargados, estado);
    }
    printf("---------------------------------------------------------------------------\n\n");
}

/* Volcado hexadecimal de un marco */
static void mostrar_marco(const Sistema *s, int marco) {
    const unsigned char *datos;
    size_t i, j;

    if (marco < 0 || marco >= total_frames || s->marcos[marco] == -1) {
        printf("[!] El marco %d no esta ocupado.\n", marco);
        return;
    }

    datos = s->memoria + (size_t)marco * PAGINA_BYTES;
    printf("\nMarco %d (PID %d, etiqueta %c, pagina virtual %d, offset %zu, %zu bytes):\n",
           marco, s->marcos[marco], s->etiqueta[marco],
           s->pagina_virtual[marco], s->offset[marco], s->bytes[marco]);

    for (i = 0; i < 64; i += 16) {
        printf("  %04zx  ", i);
        for (j = 0; j < 16; j++)
            printf("%02x ", datos[i + j]);
        printf(" |");
        for (j = 0; j < 16; j++) {
            unsigned char c = datos[i + j];
            putchar((c >= 32 && c < 127) ? c : '.');
        }
        printf("|\n");
    }
}

/* ----------------------------------------------------------------
 *  Procesos simulados (modos 1-4)
 * ---------------------------------------------------------------- */

static int agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques) {
    int idx = buscar_slot_libre(s);
    Proceso *p;

    if (idx < 0)
        return -1;
    if (buscar_proceso(s, pid) != -1)
        return -2;
    if (bloques <= 0)
        return -3;

    p = &s->procesos[idx];
    p->pid = pid;
    strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
    p->nombre[MAX_NOMBRE - 1] = '\0';
    p->bloques_total = bloques;
    p->bloques_cargados = 0;
    p->ruta[0] = '\0';
    p->tamano_bytes = 0;
    p->tabla_paginas = NULL;
    p->inicio_seg = 0.0;
    p->tiempo_real = 0.0;
    p->terminado = 0;
    p->ticks_iniciales = TICK_MIN;
    p->ticks_restantes = TICK_MIN;
    p->activo = 1;
    s->num_procesos++;

    asignar_memoria(s);
    return 0;
}

static void liberar_slot(Sistema *s, int idx) {
    Proceso *p = &s->procesos[idx];

    if (!p->activo)
        return;

    liberar_tabla_paginas(s, idx);
    printf("\n[-] Proceso [%c] (PID %d - '%s') termino: %d marcos liberados.\n",
           p->etiqueta, p->pid, p->nombre, p->bloques_total);

    p->activo = 0;
    p->pid = -1;
    p->ruta[0] = '\0';
    p->tamano_bytes = 0;
    p->etiqueta = (char)('A' + idx);
    p->ticks_restantes = 0;
    p->terminado = 0;
    s->num_procesos--;
}

static int liberar_proceso(Sistema *s, int pid) {
    int idx = buscar_proceso(s, pid);
    int j;

    if (idx < 0)
        return -1;

    liberar_slot(s, idx);
    asignar_memoria(s);
    for (j = 0; j < MAX_PROCESOS; j++) {
        if (s->procesos[j].activo && s->procesos[j].ruta[0] != '\0')
            cargar_pendientes(s, j);
    }
    return 0;
}

void modo_crear(Sistema *s) {
    int pid, bloques;
    char nombre[MAX_NOMBRE];
    char linea[128];
    char respuesta;

    do {
        if (s->num_procesos >= MAX_PROCESOS) {
            printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
            return;
        }

        printf("\n--- CREAR NUEVO PROCESO ---\n");

        printf("PID: ");
        if (fgets(linea, sizeof(linea), stdin) == NULL) return;
        pid = atoi(linea);
        if (pid <= 0) {
            printf("[!] PID invalido.\n");
            continue;
        }

        if (buscar_proceso(s, pid) != -1) {
            printf("[!] Ya existe un proceso con PID %d.\n", pid);
            continue;
        }

        printf("Nombre: ");
        if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
        nombre[strcspn(nombre, "\n")] = '\0';

        printf("Bloques (>=1): ");
        if (fgets(linea, sizeof(linea), stdin) == NULL) return;
        bloques = atoi(linea);

        switch (agregar_proceso(s, pid, nombre, bloques)) {
            case -1: printf("[!] Cola llena.\n"); break;
            case -2: printf("[!] PID duplicado.\n"); break;
            case -3: printf("[!] Bloques invalidos.\n"); break;
            default:
                printf("[+] Proceso '%s' agregado como [%c].\n", nombre,
                       s->procesos[buscar_proceso(s, pid)].etiqueta);
                mostrar_estado(s);
                break;
        }

        if (s->num_procesos >= MAX_PROCESOS) {
            printf("\n[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
            return;
        }

        printf("\nAgregar otro proceso? (s/n): ");
        if (fgets(linea, sizeof(linea), stdin) == NULL) return;
        respuesta = linea[0];

    } while (respuesta == 's' || respuesta == 'S');
}

void modo_liberar(Sistema *s) {
    int pid;
    char linea[128];

    if (s->num_procesos == 0) {
        printf("\n[!] No hay procesos activos.\n");
        return;
    }

    printf("\n--- FINALIZAR PROCESO ---\n");
    printf("PID a finalizar: ");
    if (fgets(linea, sizeof(linea), stdin) == NULL) return;
    pid = atoi(linea);

    if (liberar_proceso(s, pid) == -1)
        printf("[!] No se encontro proceso con PID %d.\n", pid);
}

static void menu_mostrar_opciones(void) {
    printf("\n1. Agregar proceso\n");
    printf("2. Liberar proceso\n");
    printf("3. Ver estado\n");
    printf("4. Salir\n");
    printf("Seleccione: ");
}

void modo_menu(Sistema *s) {
    int opcion;
    char linea[128];
    int pid, bloques;
    char nombre[MAX_NOMBRE];

    do {
        mostrar_estado(s);
        menu_mostrar_opciones();

        if (fgets(linea, sizeof(linea), stdin) == NULL) break;
        opcion = atoi(linea);

        switch (opcion) {
            case 1:
                if (s->num_procesos >= MAX_PROCESOS) {
                    printf("[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
                    break;
                }
                printf("PID: ");
                if (fgets(linea, sizeof(linea), stdin) == NULL) return;
                pid = atoi(linea);
                if (pid <= 0) { printf("[!] PID invalido.\n"); break; }
                if (buscar_proceso(s, pid) != -1) {
                    printf("[!] Ya existe un proceso con PID %d.\n", pid);
                    break;
                }
                printf("Nombre: ");
                if (fgets(nombre, sizeof(nombre), stdin) == NULL) return;
                nombre[strcspn(nombre, "\n")] = '\0';
                printf("Bloques (>=1): ");
                if (fgets(linea, sizeof(linea), stdin) == NULL) return;
                bloques = atoi(linea);
                switch (agregar_proceso(s, pid, nombre, bloques)) {
                    case -1: printf("[!] Cola llena.\n"); break;
                    case -2: printf("[!] PID duplicado.\n"); break;
                    case -3: printf("[!] Bloques invalidos.\n"); break;
                    default: printf("[+] Proceso '%s' agregado.\n", nombre); break;
                }
                break;

            case 2:
                if (s->num_procesos == 0) {
                    printf("[!] No hay procesos activos.\n");
                    break;
                }
                printf("PID a finalizar: ");
                if (fgets(linea, sizeof(linea), stdin) == NULL) return;
                pid = atoi(linea);
                if (liberar_proceso(s, pid) == -1)
                    printf("[!] No se encontro proceso con PID %d.\n", pid);
                break;

            case 3:
                break;

            case 4:
                printf("Saliendo del menu...\n");
                break;

            default:
                printf("[!] Opcion invalida.\n");
                break;
        }
    } while (opcion != 4);
}

void modo_auto(Sistema *s) {
    printf("\n>>> MODO AUTOMATICO - Demostracion de paginacion <<<\n");
    usleep(800000);

    printf("\n[1] Creando procesos...\n");
    agregar_proceso(s, 100, "navegador", 5);
    mostrar_estado(s);
    usleep(1200000);
    agregar_proceso(s, 200, "editor", 3);
    mostrar_estado(s);
    usleep(1200000);
    agregar_proceso(s, 300, "terminal", 4);
    mostrar_estado(s);
    usleep(1200000);

    printf("\n[2] Agregando mas procesos...\n");
    agregar_proceso(s, 400, "servidor", 3);
    mostrar_estado(s);
    usleep(1200000);
    agregar_proceso(s, 500, "compilador", 2);
    mostrar_estado(s);
    usleep(1200000);

    printf("\n[3] Liberando proceso 'editor' (PID 200)...\n");
    liberar_proceso(s, 200);
    mostrar_estado(s);
    usleep(1200000);

    printf("\n[4] Liberando 'terminal' (PID 300) y creando 'juego' (PID 600)...\n");
    liberar_proceso(s, 300);
    agregar_proceso(s, 600, "juego", 6);
    mostrar_estado(s);
    usleep(1200000);

    printf("\n[5] Intentando crear proceso que excede la memoria disponible...\n");
    agregar_proceso(s, 700, "gigante", 15);
    mostrar_estado(s);
    usleep(1200000);

    printf("\n[6] Liberando todos los procesos...\n");
    liberar_proceso(s, 100);
    liberar_proceso(s, 400);
    liberar_proceso(s, 500);
    liberar_proceso(s, 600);
    liberar_proceso(s, 700);
    mostrar_estado(s);

    printf(">>> DEMO COMPLETADA <<<\n");
}

/* ----------------------------------------------------------------
 *  Carga real de binarios (modo 5)
 * ---------------------------------------------------------------- */

static double ahora_segundos(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static unsigned int duracion_aleatoria(void) {
    return (unsigned int)(TICK_MIN + (rand() % (TICK_MAX - TICK_MIN + 1)));
}

static int es_ejecutable(const char *ruta) {
    struct stat st;

    if (stat(ruta, &st) != 0 || !S_ISREG(st.st_mode))
        return 0;
    if (access(ruta, X_OK) != 0)
        return 0;
    return 1;
}

/* Valida la cabecera ELF; devuelve el fd abierto o -1 */
static int validar_elf(const char *ruta, size_t *tamano) {
    unsigned char ident[EI_NIDENT];
    struct stat st;
    int fd;

    fd = open(ruta, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return -1;
    }
    if (fstat(fd, &st) != 0) {
        perror("fstat");
        close(fd);
        return -1;
    }
    if (st.st_size < (off_t)sizeof(Elf64_Ehdr)) {
        printf("[!] '%s' es demasiado pequeno para ser un ELF.\n", ruta);
        close(fd);
        return -1;
    }
    if (read(fd, ident, EI_NIDENT) != EI_NIDENT) {
        perror("read");
        close(fd);
        return -1;
    }
    if (ident[EI_MAG0] != ELFMAG0 || ident[EI_MAG1] != ELFMAG1 ||
        ident[EI_MAG2] != ELFMAG2 || ident[EI_MAG3] != ELFMAG3) {
        printf("[!] '%s' no es un ejecutable ELF valido.\n", ruta);
        close(fd);
        return -1;
    }
    if (lseek(fd, 0, SEEK_SET) < 0) {
        perror("lseek");
        close(fd);
        return -1;
    }
    *tamano = (size_t)st.st_size;
    return fd;
}

/* Copia una pagina del ELF al marco y registra la entrada de pagina */
static int cargar_pagina(Sistema *s, int idx, int fd, int pagina, int marco) {
    unsigned char *destino = s->memoria + (size_t)marco * PAGINA_BYTES;
    ssize_t leidos = pread(fd, destino, PAGINA_BYTES, (off_t)pagina * PAGINA_BYTES);

    if (leidos < 0) {
        perror("pread");
        return -1;
    }
    memset(destino + leidos, 0, (size_t)(PAGINA_BYTES - leidos));
    s->offset[marco] = (size_t)pagina * PAGINA_BYTES;
    s->bytes[marco] = (size_t)leidos;
    if (insertar_entrada_pagina(s, idx, pagina, marco) != 0)
        return -1;

    printf("  [+] marco %3d  <- %s  pagina %d  offset %8zu  %zu bytes\n",
           marco, s->procesos[idx].nombre, pagina, s->offset[marco], s->bytes[marco]);
    return 0;
}

/* Copia las paginas pendientes de un proceso real (carga atomica: todas) */
static int cargar_pendientes(Sistema *s, int idx) {
    Proceso *p = &s->procesos[idx];
    int fd;

    if (p->ruta[0] == '\0')
        return 0;
    fd = open(p->ruta, O_RDONLY);
    if (fd < 0)
        return -1;

    while (p->bloques_cargados < p->bloques_total) {
        int libre = buscar_marco_libre(s);
        if (libre < 0)
            break;
        if (cargar_pagina(s, idx, fd, p->bloques_cargados, libre) != 0)
            break;
    }
    close(fd);
    return p->bloques_cargados;
}

/* Registra el proceso real y copia todas sus paginas desde el fd */
static int agregar_proceso_real(Sistema *s, const char *ruta, int pid,
                                int paginas, size_t tamano, int fd, int ticks) {
    int idx = buscar_slot_libre(s);
    Proceso *p;
    const char *nombre;
    int i;

    if (idx < 0)
        return -1;

    nombre = strrchr(ruta, '/');
    nombre = (nombre != NULL) ? nombre + 1 : ruta;

    p = &s->procesos[idx];
    p->pid = pid;
    strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
    p->nombre[MAX_NOMBRE - 1] = '\0';
    p->bloques_total = paginas;
    p->bloques_cargados = 0;
    strncpy(p->ruta, ruta, MAX_RUTA - 1);
    p->ruta[MAX_RUTA - 1] = '\0';
    p->tamano_bytes = tamano;
    p->tabla_paginas = NULL;
    p->inicio_seg = ahora_segundos();
    p->tiempo_real = 0.0;
    p->terminado = 0;
    p->ticks_iniciales = ticks;
    p->ticks_restantes = ticks;
    p->activo = 1;
    s->num_procesos++;

    for (i = 0; i < paginas; i++) {
        int marco = buscar_marco_libre(s);
        if (marco < 0 || cargar_pagina(s, idx, fd, i, marco) != 0)
            break;
    }
    return 0;
}

/* Divide una linea en tokens */
static int dividir_comandos(char *linea, char **argv, int max) {
    int n = 0;
    char *p = linea;

    while (*p != '\0' && n < max - 1) {
        while (*p == ' ' || *p == '\t')
            p++;
        if (*p == '\0')
            break;
        argv[n++] = p;
        while (*p != '\0' && *p != ' ' && *p != '\t')
            p++;
        if (*p != '\0')
            *p++ = '\0';
    }
    argv[n] = NULL;
    return n;
}

/* Lanza un ELF real con execv y carga sus paginas en marcos fisicos */
static int ejecutar_binario(Sistema *s, int argc, char **argv, int start) {
    char *args[MAX_ARGS];
    char *ruta;
    size_t tamano = 0;
    int paginas, fd, nargs = 0;
    int ticks;
    pid_t hijo;

    if (start >= argc) {
        printf("[!] Uso: e <ruta> [argumentos...]\n");
        return -1;
    }
    ruta = argv[start];
    if (!es_ejecutable(ruta)) {
        printf("[!] '%s' no es un archivo ejecutable valido.\n", ruta);
        return -1;
    }

    fd = validar_elf(ruta, &tamano);
    if (fd < 0)
        return -1;

    paginas = (int)((tamano + PAGINA_BYTES - 1) / PAGINA_BYTES);
    if (paginas < 1)
        paginas = 1;

    if (paginas > contar_marcos_libres(s)) {
        printf("[!] Memoria insuficiente para '%s': necesita %d paginas, hay %d marcos libres.\n",
               ruta, paginas, contar_marcos_libres(s));
        close(fd);
        return -1;
    }
    if (buscar_slot_libre(s) < 0) {
        printf("[!] Limite de procesos simultaneos alcanzado (%d).\n", MAX_PROCESOS);
        close(fd);
        return -1;
    }

    while (start + nargs < argc && nargs < MAX_ARGS - 1) {
        args[nargs] = argv[start + nargs];
        nargs++;
    }
    args[nargs] = NULL;
    ticks = (int)duracion_aleatoria();

    hijo = fork();
    if (hijo < 0) {
        perror("fork");
        close(fd);
        return -1;
    }
    if (hijo == 0) {
        int devnull;

        close(fd);
        /* El binario no debe robar las teclas del simulador ni ensuciar
         * el mapa con su propia salida: se aísla su E/S antes de execv. */
        devnull = open("/dev/null", O_RDWR);
        if (devnull >= 0) {
            dup2(devnull, STDIN_FILENO);
            dup2(devnull, STDOUT_FILENO);
            dup2(devnull, STDERR_FILENO);
            if (devnull > STDERR_FILENO)
                close(devnull);
        }
        execv(ruta, args);
        perror("execv");
        _exit(127);
    }

    if (agregar_proceso_real(s, ruta, (int)hijo, paginas, tamano, fd, ticks) != 0) {
        close(fd);
        kill(hijo, SIGTERM);
        waitpid(hijo, NULL, 0);
        printf("[!] No se pudo registrar '%s'.\n", ruta);
        return -1;
    }
    close(fd);

    printf("[+] Proceso [%c] (PID %d) cargado: '%s' (%zu bytes -> %d paginas, vida %d ticks)\n",
           s->procesos[buscar_proceso(s, (int)hijo)].etiqueta, (int)hijo,
           ruta, tamano, paginas, ticks);
    return 0;
}

/* Recolecta hijos reales y anota su tiempo real */
static int reapear_hijos(Sistema *s) {
    int estado, idx, cambios = 0;
    pid_t pid;

    while ((pid = waitpid(-1, &estado, WNOHANG)) > 0) {
        idx = buscar_proceso(s, (int)pid);
        if (idx >= 0) {
            s->procesos[idx].terminado = 1;
            s->procesos[idx].tiempo_real = ahora_segundos() - s->procesos[idx].inicio_seg;
            cambios = 1;
        }
    }
    return cambios;
}

/* Descuenta un tick a todos los procesos; libera los que llegan a cero */
static void procesar_tick(Sistema *s) {
    int i;

    tick_global++;
    printf("\n[RELOJ] Tick #%d completado (%d segundos transcurridos)...\n",
           tick_global, DURACION_TICK);

    for (i = 0; i < MAX_PROCESOS; i++) {
        Proceso *p = &s->procesos[i];
        if (!p->activo)
            continue;
        p->ticks_restantes--;
        if (p->ticks_restantes <= 0) {
            if (!p->terminado && p->pid > 0) {
                kill((pid_t)p->pid, SIGTERM);
                waitpid((pid_t)p->pid, NULL, 0);
            }
            liberar_slot(s, i);
        }
    }
}

/* Termina hijos reales y limpia todos los marcos */
static void terminar_todos(Sistema *s) {
    int i;

    for (i = 0; i < MAX_PROCESOS; i++) {
        if (s->procesos[i].activo && s->procesos[i].pid > 0) {
            kill((pid_t)s->procesos[i].pid, SIGTERM);
            waitpid((pid_t)s->procesos[i].pid, NULL, 0);
        }
    }
    sistema_limpiar(s);
    printf("[OK] Procesos terminados, tablas de paginas y marcos liberados.\n");
}

/* Resuelve un nombre desde $PATH (o usa la ruta tal cual) y lo lanza */
static void lanzar_token(Sistema *s, const char *token) {
    const char *ruta = token;
    char *args[2];

    if (strchr(token, '/') == NULL) {
        if (es_builtin(token)) {
            printf("[!] '%s' es un comando interno del shell, no tiene ejecutable en disco.\n",
                   token);
            return;
        }
        ruta = resolver_comando(&catalogo, token);
        if (ruta == NULL) {
            printf("[!] No encontrado en $PATH: %s\n", token);
            return;
        }
    }
    args[0] = (char *)ruta;
    args[1] = NULL;
    ejecutar_binario(s, 1, args, 0);
}

void modo_fork(Sistema *s, int argc, char **argv) {
    char linea[512];
    char *args[MAX_ARGS];
    fd_set rfds;
    struct timeval tv;
    int listo, i;

    configurar_senales();
    inicializar_catalogo(&catalogo);
    srand((unsigned int)time(NULL) ^ (unsigned int)getpid());

    for (i = 2; i < argc && !terminar_simulacion; i++)
        ejecutar_binario(s, argc, argv, i);

    printf("\n=== MODO 5: CARGA REAL DE BINARIOS (tick cada %d s) ===\n", DURACION_TICK);
    printf("Comandos:\n");
    printf("  ls, cat, ...     cargar por nombre (se resuelve en $PATH)\n");
    printf("  e <ruta|nombre>  cargar y ejecutar un ELF\n");
    printf("  bin <nombre>     mostrar todas las rutas del catalogo\n");
    printf("  v <marco>        volcar 64 bytes de un marco\n");
    printf("  l / mapa         mostrar el estado\n");
    printf("  t               terminar todos los procesos\n");
    printf("  q / salir       salir\n\n");

    imprimir_mapa_memoria(s);
    printf("Carga en caliente activa > ");
    fflush(stdout);

    while (!terminar_simulacion) {
        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        tv.tv_sec = DURACION_TICK;
        tv.tv_usec = 0;

        listo = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);
        if (listo < 0) {
            if (errno == EINTR)
                break;
            perror("select");
            break;
        }
        if (listo == 0) {
            procesar_tick(s);
            imprimir_mapa_memoria(s);
            if (!terminar_simulacion) {
                printf("Carga en caliente activa > ");
                fflush(stdout);
            }
            continue;
        }

        if (fgets(linea, sizeof(linea), stdin) == NULL) {
            terminar_simulacion = 1;
            break;
        }
        linea[strcspn(linea, "\r\n")] = '\0';

        if (strcmp(linea, "q") == 0 || strcmp(linea, "salir") == 0 ||
            strcmp(linea, "exit") == 0) {
            terminar_simulacion = 1;
        } else if (strcmp(linea, "t") == 0) {
            terminar_todos(s);
            imprimir_mapa_memoria(s);
        } else if (strcmp(linea, "l") == 0 || strcmp(linea, "mapa") == 0 || linea[0] == '\0') {
            imprimir_mapa_memoria(s);
        } else if (linea[0] == 'v' || linea[0] == 'V') {
            mostrar_marco(s, atoi(linea + 1));
        } else if (linea[0] == 'e' || linea[0] == 'E') {
            int n = dividir_comandos(linea + 1, args, MAX_ARGS);
            if (n < 1)
                printf("[!] Uso: e <ruta_o_nombre> [argumentos...]\n");
            else {
                for (i = 0; i < n && !terminar_simulacion; i++)
                    lanzar_token(s, args[i]);
            }
            imprimir_mapa_memoria(s);
        } else if (strncmp(linea, "bin", 3) == 0 &&
                   (linea[3] == ' ' || linea[3] == '\0')) {
            int n = dividir_comandos(linea + 3, args, MAX_ARGS);
            if (n < 1)
                printf("[!] Uso: bin <nombre>\n");
            else {
                for (i = 0; i < n; i++)
                    listar_coincidencias(&catalogo, args[i]);
            }
        } else {
            /* Nombres de comando o rutas, varios por linea */
            int n = dividir_comandos(linea, args, MAX_ARGS);
            for (i = 0; i < n && !terminar_simulacion; i++)
                lanzar_token(s, args[i]);
            imprimir_mapa_memoria(s);
        }

        reapear_hijos(s);
        if (!terminar_simulacion) {
            printf("Carga en caliente activa > ");
            fflush(stdout);
        }
    }

    terminar_todos(s);
    printf("Saliendo del modo fork. Simulacion finalizada sin fugas de memoria.\n");
}

void uso(const char *prog) {
    fprintf(stderr,
        "Uso: %s <opcion> [rutas...]\n\n"
        "Opciones:\n"
        "  1   Crear nuevo proceso (PID, nombre, bloques)\n"
        "  2   Finalizar proceso (PID)\n"
        "  3   Demostracion automatica\n"
        "  4   Menu interactivo\n"
        "  5   Cargar y ejecutar ELF reales (tick cada %d s)\n"
        "\n"
        "Ejemplo: %s 5 /bin/ls /bin/true\n"
        "Dentro del modo 5: ls, cd, bin ls, e /bin/sleep 5, mapa, v 0, t, q\n",
        prog, DURACION_TICK, prog);
}

int main(int argc, char **argv) {
    Sistema s;

    if (argc < 2) {
        uso(argv[0]);
        return 1;
    }

    sistema_init(&s);

    switch (atoi(argv[1])) {
        case 1:
            mostrar_estado(&s);
            modo_crear(&s);
            mostrar_estado(&s);
            break;
        case 2:
            mostrar_estado(&s);
            modo_liberar(&s);
            mostrar_estado(&s);
            break;
        case 3:
            modo_auto(&s);
            break;
        case 4:
            modo_menu(&s);
            break;
        case 5:
            modo_fork(&s, argc, argv);
            break;
        default:
            uso(argv[0]);
            sistema_destruir(&s);
            return 1;
    }

    sistema_destruir(&s);
    return 0;
}
