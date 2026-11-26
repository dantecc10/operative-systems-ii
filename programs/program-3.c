#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <sys/select.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <time.h>

#define TOTAL_FRAMES 256
#define MAX_PROCESOS 10
#define MAX_NOMBRE 30
#define MAX_RUTA 256
#define MAX_ARGS 16
#define PAGINA_BYTES 4096
#define DURACION_MIN_MS 200
#define DURACION_MAX_MS 3000
#define ESPERA_SELECT_US 200000

/* Colores ANSI */
#define RESET   "\033[0m"
#define ROJO    "\033[31m"
#define VERDE   "\033[32m"
#define AMARILLO "\033[33m"
#define GRIS    "\033[90m"

/* Estructura que representa un proceso */
typedef struct {
    int pid;
    char nombre[MAX_NOMBRE];
    int bloques_total;
    int bloques_cargados;
    char ruta[MAX_RUTA];       /* vacia en los modos simulados */
    double inicio_seg;         /* instante de lanzamiento (CLOCK_MONOTONIC) */
    long duracion_sim_ms;      /* tiempo simulado asignado */
    double tiempo_real;        /* tiempo real medido hasta waitpid */
    int terminado;             /* el hijo real ya fue recolectado */
} Proceso;

/* Estado completo del sistema de paginacion */
typedef struct {
    int marcos[TOTAL_FRAMES];          /* -1 = libre, si no = PID */
    unsigned char *memoria;            /* buffer fisico real de marcos */
    size_t offset[TOTAL_FRAMES];       /* offset del archivo en cada marco */
    size_t bytes[TOTAL_FRAMES];        /* bytes copiados en cada marco */
    Proceso procesos[MAX_PROCESOS];
    int num_procesos;
} Sistema;

/* Declaraciones adelantadas de las funciones de carga real */
static int cargar_pendientes(Sistema *s, int idx);

/* ----------------------------------------------------------------
 *  Inicializacion
 * ---------------------------------------------------------------- */
void sistema_init(Sistema *s) {
    int i;
    for (i = 0; i < TOTAL_FRAMES; i++) {
        s->marcos[i] = -1;
        s->offset[i] = 0;
        s->bytes[i] = 0;
    }
    s->num_procesos = 0;
    s->memoria = (unsigned char *)calloc((size_t)TOTAL_FRAMES, PAGINA_BYTES);
    if (s->memoria == NULL) {
        perror("calloc");
        exit(1);
    }
}

/* Limpia marcos y procesos sin liberar el buffer (lo reutiliza) */
static void sistema_limpiar(Sistema *s) {
    int i;
    for (i = 0; i < TOTAL_FRAMES; i++) {
        s->marcos[i] = -1;
        s->offset[i] = 0;
        s->bytes[i] = 0;
    }
    if (s->memoria != NULL)
        memset(s->memoria, 0, (size_t)TOTAL_FRAMES * PAGINA_BYTES);
    s->num_procesos = 0;
}

/* Libera el buffer fisico al terminar el programa */
static void sistema_destruir(Sistema *s) {
    free(s->memoria);
    s->memoria = NULL;
}

/* ----------------------------------------------------------------
 *  Asignacion de memoria (first-fit)
 *  Los procesos reales se cargan con cargar_pendientes(), no aqui.
 * ---------------------------------------------------------------- */
void asignar_memoria(Sistema *s) {
    int j, i;
    for (j = 0; j < s->num_procesos; j++) {
        Proceso *p = &s->procesos[j];
        if (p->ruta[0] != '\0')
            continue;
        while (p->bloques_cargados < p->bloques_total) {
            int libre = -1;
            for (i = 0; i < TOTAL_FRAMES; i++) {
                if (s->marcos[i] == -1) {
                    libre = i;
                    break;
                }
            }
            if (libre == -1)
                break; /* memoria fisica llena */
            s->marcos[libre] = p->pid;
            p->bloques_cargados++;
        }
    }
}

/* ----------------------------------------------------------------
 *  Buscar proceso por PID ( retorna indice o -1 )
 * ---------------------------------------------------------------- */
int buscar_proceso(const Sistema *s, int pid) {
    int i;
    for (i = 0; i < s->num_procesos; i++) {
        if (s->procesos[i].pid == pid)
            return i;
    }
    return -1;
}

/* ----------------------------------------------------------------
 *  Mostrar estado del sistema (modos simulados)
 * ---------------------------------------------------------------- */
void mostrar_estado(const Sistema *s) {
    int i;
    printf("\n");
    printf("============================================================\n");
    printf("  SIMULADOR DE ADMINISTRACION DE MEMORIA Y PAGINACION\n");
    printf("============================================================\n\n");

    /* Memoria fisica */
    printf("Memoria Fisica (Marcos de Pagina: %d):\n[ ", TOTAL_FRAMES);
    for (i = 0; i < TOTAL_FRAMES; i++) {
        if (s->marcos[i] == -1)
            printf(GRIS "." RESET " ");
        else
            printf(VERDE "P%d" RESET " ", s->marcos[i]);
    }
    printf("]\n\n");

    /* Tabla de procesos */
    printf("Cola de Procesos Activos:\n");
    printf("---------------------------------------------------------------------------\n");
    printf("%-5s | %-15s | %-8s | %-8s | %s\n",
           "PID", "Nombre", "Bloques", "Cargados", "Estado");
    printf("---------------------------------------------------------------------------\n");

    if (s->num_procesos == 0) {
        printf("                     (No hay procesos activos)                     \n");
    } else {
        for (i = 0; i < s->num_procesos; i++) {
            const Proceso *p = &s->procesos[i];
            const char *estado;

            if (p->bloques_cargados >= p->bloques_total)
                estado = VERDE "EN MEMORIA (COMPLETO)" RESET;
            else if (p->bloques_cargados > 0)
                estado = AMARILLO "PARCIALMENTE CARGADO" RESET;
            else
                estado = ROJO "EN ESPERA (SWAP)" RESET;

            printf("%-5d | %-15s | %-8d | %-8d | %s\n",
                   p->pid, p->nombre, p->bloques_total,
                   p->bloques_cargados, estado);
        }
    }
    printf("---------------------------------------------------------------------------\n\n");
}

/* ----------------------------------------------------------------
 *  Agregar proceso al sistema (modos simulados)
 * ---------------------------------------------------------------- */
int agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques) {
    Proceso *p;

    if (s->num_procesos >= MAX_PROCESOS)
        return -1; /* cola llena */

    if (buscar_proceso(s, pid) != -1)
        return -2; /* PID duplicado */

    if (bloques <= 0)
        return -3; /* bloques invalidos */

    p = &s->procesos[s->num_procesos];
    p->pid = pid;
    strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
    p->nombre[MAX_NOMBRE - 1] = '\0';
    p->bloques_total = bloques;
    p->bloques_cargados = 0;
    p->ruta[0] = '\0';
    p->inicio_seg = 0.0;
    p->duracion_sim_ms = 0;
    p->tiempo_real = 0.0;
    p->terminado = 0;
    s->num_procesos++;

    asignar_memoria(s);
    return 0; /* exito */
}

/* ----------------------------------------------------------------
 *  Liberar proceso (libera marcos y reasigna)
 * ---------------------------------------------------------------- */
int liberar_proceso(Sistema *s, int pid) {
    int idx, i, j;
    char nombre_eliminado[MAX_NOMBRE];

    idx = buscar_proceso(s, pid);
    if (idx == -1)
        return -1; /* no encontrado */

    /* Copiar nombre antes de eliminar */
    strncpy(nombre_eliminado, s->procesos[idx].nombre, MAX_NOMBRE - 1);
    nombre_eliminado[MAX_NOMBRE - 1] = '\0';

    /* Liberar marcos en memoria fisica y borrar su contenido */
    for (i = 0; i < TOTAL_FRAMES; i++) {
        if (s->marcos[i] == pid) {
            s->marcos[i] = -1;
            s->offset[i] = 0;
            s->bytes[i] = 0;
            if (s->memoria != NULL)
                memset(s->memoria + (size_t)i * PAGINA_BYTES, 0, PAGINA_BYTES);
        }
    }

    /* Eliminar de la cola (desplazar) */
    for (j = idx; j < s->num_procesos - 1; j++)
        s->procesos[j] = s->procesos[j + 1];
    s->num_procesos--;

    /* Reasignar bloques pendientes: simulados y reales */
    asignar_memoria(s);
    for (j = 0; j < s->num_procesos; j++) {
        if (s->procesos[j].ruta[0] != '\0')
            cargar_pendientes(s, j);
    }

    printf("\n[-] Proceso '%s' (PID %d) finalizado y memoria liberada.\n",
           nombre_eliminado, pid);
    return 0;
}

/* ----------------------------------------------------------------
 *  Modo interactivo: crear proceso(s)
 * ---------------------------------------------------------------- */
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
                printf("[+] Proceso '%s' agregado.\n", nombre);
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

/* ----------------------------------------------------------------
 *  Modo interactivo: liberar proceso
 * ---------------------------------------------------------------- */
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

/* ----------------------------------------------------------------
 *  Modo menu interactivo: agregar + liberar + ver estado
 * ---------------------------------------------------------------- */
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
                /* Agregar proceso */
                if (s->num_procesos >= MAX_PROCESOS) {
                    printf("[!] Cola de procesos llena (maximo %d).\n", MAX_PROCESOS);
                    break;
                }

                printf("PID: ");
                if (fgets(linea, sizeof(linea), stdin) == NULL) return;
                pid = atoi(linea);
                if (pid <= 0) {
                    printf("[!] PID invalido.\n");
                    break;
                }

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
                /* Liberar proceso */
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
                /* Ver estado (ya se muestra al inicio del ciclo) */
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

/* ----------------------------------------------------------------
 *  Modo automatico (demostracion)
 * ---------------------------------------------------------------- */
void modo_auto(Sistema *s) {
    printf("\n>>> MODO AUTOMATICO - Demostracion de paginacion <<<\n");
    usleep(800000);

    /* Paso 1: crear procesos */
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

    /* Paso 2: crear mas procesos para llenar memoria */
    printf("\n[2] Agregando mas procesos...\n");
    agregar_proceso(s, 400, "servidor", 3);
    mostrar_estado(s);
    usleep(1200000);

    agregar_proceso(s, 500, "compilador", 2);
    mostrar_estado(s);
    usleep(1200000);

    /* Paso 3: liberar un proceso y ver reasignacion */
    printf("\n[3] Liberando proceso 'editor' (PID 200)...\n");
    liberar_proceso(s, 200);
    mostrar_estado(s);
    usleep(1200000);

    /* Paso 4: liberar otro y crear uno nuevo */
    printf("\n[4] Liberando 'terminal' (PID 300) y creando 'juego' (PID 600)...\n");
    liberar_proceso(s, 300);
    agregar_proceso(s, 600, "juego", 6);
    mostrar_estado(s);
    usleep(1200000);

    /* Paso 5: intentar crear mas de los que caben */
    printf("\n[5] Intentando crear proceso que excede la memoria disponible...\n");
    agregar_proceso(s, 700, "gigante", 15);
    mostrar_estado(s);
    usleep(1200000);

    /* Paso 6: limpiar todo */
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
 *  Utilidades para el modo de carga real
 * ---------------------------------------------------------------- */

/* Instante actual en segundos usando un reloj monotonic */
static double ahora_segundos(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;

    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

/* Duracion aleatoria entre DURACION_MIN_MS y DURACION_MAX_MS */
static unsigned int duracion_aleatoria(void) {
    return DURACION_MIN_MS +
           (unsigned int)(rand() % (DURACION_MAX_MS - DURACION_MIN_MS + 1));
}

/* Verifica que la ruta sea un archivo regular ejecutable */
static int es_ejecutable(const char *ruta) {
    struct stat st;

    if (stat(ruta, &st) != 0)
        return 0;
    if (!S_ISREG(st.st_mode))
        return 0;
    if (access(ruta, X_OK) != 0)
        return 0;
    return 1;
}

/* Busca el primer marco libre; devuelve -1 si no hay espacio */
static int buscar_marco_libre(const Sistema *s) {
    int i;
    for (i = 0; i < TOTAL_FRAMES; i++) {
        if (s->marcos[i] == -1)
            return i;
    }
    return -1;
}

/*
 * Copia fisicamente un bloque del archivo a un marco real.
 * El bloque se lee con pread desde (bloque * PAGINA_BYTES) y se guarda
 * en memoria[marco * PAGINA_BYTES]. El resto del marco se rellena con ceros.
 */
static int cargar_bloque_desde_archivo(Sistema *s, int idx, int marco, int bloque) {
    Proceso *p = &s->procesos[idx];
    unsigned char *destino;
    off_t offset;
    ssize_t leidos;
    int fd;

    fd = open(p->ruta, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return -1;
    }

    offset = (off_t)bloque * PAGINA_BYTES;
    destino = s->memoria + (size_t)marco * PAGINA_BYTES;
    leidos = pread(fd, destino, PAGINA_BYTES, offset);
    close(fd);

    if (leidos < 0) {
        perror("pread");
        return -1;
    }

    memset(destino + leidos, 0, (size_t)(PAGINA_BYTES - leidos));
    s->marcos[marco] = p->pid;
    s->offset[marco] = (size_t)offset;
    s->bytes[marco] = (size_t)leidos;
    p->bloques_cargados++;

    printf("  [+] marco %3d  <- %s  bloque %d  offset %8zu  %zu bytes\n",
           marco, p->nombre, bloque, (size_t)offset, (size_t)leidos);
    return 0;
}

/* Copia al buffer real todos los bloques pendientes de un proceso real */
static int cargar_pendientes(Sistema *s, int idx) {
    Proceso *p = &s->procesos[idx];
    int cargados = 0;

    if (p->ruta[0] == '\0')
        return 0;

    while (p->bloques_cargados < p->bloques_total) {
        int libre = buscar_marco_libre(s);
        if (libre < 0)
            break; /* memoria fisica llena */
        if (cargar_bloque_desde_archivo(s, idx, libre, p->bloques_cargados) != 0)
            break;
        cargados++;
    }
    return cargados;
}

/* Registra un proceso real y copia sus bloques al buffer fisico */
static int agregar_proceso_real(Sistema *s, const char *ruta, int pid,
                                int bloques, long duracion_ms) {
    Proceso *p;
    const char *nombre;

    if (s->num_procesos >= MAX_PROCESOS)
        return -1;

    if (buscar_proceso(s, pid) != -1)
        return -2;

    nombre = strrchr(ruta, '/');
    nombre = (nombre != NULL) ? nombre + 1 : ruta;

    p = &s->procesos[s->num_procesos];
    p->pid = pid;
    strncpy(p->nombre, nombre, MAX_NOMBRE - 1);
    p->nombre[MAX_NOMBRE - 1] = '\0';
    p->bloques_total = bloques;
    p->bloques_cargados = 0;
    strncpy(p->ruta, ruta, MAX_RUTA - 1);
    p->ruta[MAX_RUTA - 1] = '\0';
    p->inicio_seg = ahora_segundos();
    p->duracion_sim_ms = duracion_ms;
    p->tiempo_real = 0.0;
    p->terminado = 0;
    s->num_procesos++;

    cargar_pendientes(s, s->num_procesos - 1);
    return 0;
}

/* Estado del modo de carga real: marcos, tiempos y bytes copiados */
static void mostrar_estado_carga(const Sistema *s) {
    int i;
    size_t ocupados = 0;

    printf("\n============================================================\n");
    printf("  CARGA REAL DE BINARIOS EN MEMORIA FISICA\n");
    printf("============================================================\n");
    printf("Marcos: %d x %d bytes = %.2f MiB\n\n", TOTAL_FRAMES, PAGINA_BYTES,
           (double)TOTAL_FRAMES * PAGINA_BYTES / (1024.0 * 1024.0));

    for (i = 0; i < TOTAL_FRAMES; i++) {
        if (i % 16 == 0)
            printf("%3d: ", i);
        if (s->marcos[i] == -1)
            printf(GRIS " .   " RESET);
        else {
            printf(VERDE "%6d" RESET, s->marcos[i]);
            ocupados++;
        }
        if (i % 16 == 15)
            printf("\n");
    }
    printf("\nMarcos ocupados: %zu de %d\n\n", ocupados, TOTAL_FRAMES);

    printf("%-8s | %-24s | %5s | %5s | %9s | %9s | %s\n",
           "PID", "Archivo", "Blq", "Carg", "Real(s)", "+Sim(s)", "Estado");
    printf("--------------------------------------------------------------------------------\n");

    if (s->num_procesos == 0) {
        printf("(sin procesos)\n");
    } else {
        for (i = 0; i < s->num_procesos; i++) {
            const Proceso *p = &s->procesos[i];
            const char *estado;
            double simulado = p->duracion_sim_ms / 1000.0 - p->tiempo_real;

            if (simulado < 0.0)
                simulado = 0.0;

            if (p->terminado)
                estado = AMARILLO "TERMINADO (esperando descarga)" RESET;
            else if (p->bloques_cargados >= p->bloques_total)
                estado = VERDE "EN MEMORIA" RESET;
            else
                estado = ROJO "PARCIAL" RESET;

            printf("%-8d | %-24.24s | %5d | %5d | %9.3f | %9.3f | %s\n",
                   p->pid, p->nombre, p->bloques_total, p->bloques_cargados,
                   p->tiempo_real, simulado, estado);
        }
    }
    printf("--------------------------------------------------------------------------------\n");

    printf("Detalle de marcos ocupados (maximo 24):\n");
    ocupados = 0;
    for (i = 0; i < TOTAL_FRAMES && ocupados < 24; i++) {
        if (s->marcos[i] != -1) {
            printf("  marco %3d: PID %d, offset %8zu, %4zu bytes\n",
                   i, s->marcos[i], s->offset[i], s->bytes[i]);
            ocupados++;
        }
    }
    printf("\n");
}

/* Volcado hexadecimal de un marco para verificar los bytes copiados */
static void mostrar_marco(const Sistema *s, int marco) {
    const unsigned char *datos;
    size_t i, j;

    if (marco < 0 || marco >= TOTAL_FRAMES || s->marcos[marco] == -1) {
        printf("[!] El marco %d no esta ocupado.\n", marco);
        return;
    }

    datos = s->memoria + (size_t)marco * PAGINA_BYTES;
    printf("\nMarco %d (PID %d, offset %zu, %zu bytes):\n",
           marco, s->marcos[marco], s->offset[marco], s->bytes[marco]);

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

/*
 * Lanza un binario real: valida la ruta, crea un hijo que ejecuta
 * execv con los argumentos dados y copia byte a byte cada bloque
 * del archivo al buffer fisico del simulador.
 */
static int ejecutar_binario(Sistema *s, int argc, char **argv, int start) {
    struct stat st;
    char *args[MAX_ARGS];
    char *ruta;
    int nargs = 0;
    int bloques;
    long duracion;
    pid_t hijo;

    if (start >= argc) {
        printf("[!] Uso: e <ruta_del_ejecutable> [argumentos...]\n");
        return -1;
    }
    ruta = argv[start];

    if (!es_ejecutable(ruta)) {
        printf("[!] '%s' no es un archivo ejecutable valido.\n", ruta);
        return -1;
    }

    if (stat(ruta, &st) != 0) {
        perror("stat");
        return -1;
    }

    bloques = (int)((st.st_size + PAGINA_BYTES - 1) / PAGINA_BYTES);
    if (bloques < 1)
        bloques = 1;

    while (start + nargs < argc && nargs < MAX_ARGS - 1) {
        args[nargs] = argv[start + nargs];
        nargs++;
    }
    args[nargs] = NULL;

    duracion = (long)duracion_aleatoria();

    hijo = fork();
    if (hijo < 0) {
        perror("fork");
        return -1;
    }

    if (hijo == 0) {
        execv(ruta, args);
        perror("execv");
        _exit(127);
    }

    if (agregar_proceso_real(s, ruta, (int)hijo, bloques, duracion) != 0) {
        kill(hijo, SIGTERM);
        waitpid(hijo, NULL, 0);
        printf("[!] No se pudo registrar '%s' (cola llena o PID duplicado).\n", ruta);
        return -1;
    }

    printf("[+] Ejecutando '%s': PID %d, %d bloques, t simulado %ld ms\n",
           ruta, (int)hijo, bloques, duracion);
    return 0;
}

/* Recolecta hijos terminados; anota el tiempo real, aun sin descargar */
static int reapear_hijos(Sistema *s) {
    int cambios = 0;
    int estado;
    int idx;
    pid_t pid;

    while ((pid = waitpid(-1, &estado, WNOHANG)) > 0) {
        idx = buscar_proceso(s, (int)pid);
        if (idx != -1) {
            s->procesos[idx].terminado = 1;
            s->procesos[idx].tiempo_real =
                ahora_segundos() - s->procesos[idx].inicio_seg;
            cambios = 1;
        }
    }
    return cambios;
}

/* Descarga los procesos cuyo tiempo real + simulado ya se cumplio */
static int descargar_procesos(Sistema *s) {
    double ahora = ahora_segundos();
    double transcurrido;
    double simulado;
    int cambios = 0;
    int i = 0;

    while (i < s->num_procesos) {
        Proceso *p = &s->procesos[i];

        transcurrido = ahora - p->inicio_seg;
        if (p->terminado && transcurrido * 1000.0 >= (double)p->duracion_sim_ms) {
            simulado = p->duracion_sim_ms / 1000.0 - p->tiempo_real;
            if (simulado < 0.0)
                simulado = 0.0;

            printf("\n[-] Descargando '%s' (PID %d): real %.3f s + %.3f s (simulado)\n",
                   p->nombre, p->pid, p->tiempo_real, simulado);
            liberar_proceso(s, p->pid);
            cambios = 1;
        } else {
            i++;
        }
    }
    return cambios;
}

/* Termina los hijos reales y deja el sistema listo para reutilizarlo */
static void terminar_todos(Sistema *s) {
    int i;

    for (i = 0; i < s->num_procesos; i++)
        kill((pid_t)s->procesos[i].pid, SIGTERM);

    for (i = 0; i < s->num_procesos; i++)
        waitpid((pid_t)s->procesos[i].pid, NULL, 0);

    sistema_limpiar(s);
    printf("[+] Todos los procesos terminados y la memoria fue liberada.\n");
}

/* Divide una linea en argumentos separados por espacios */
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

/*
 * Modo 5: carga efectiva de binarios. Mantiene la interfaz no bloqueante
 * para lanzar mas ejecutables mientras los anteriores siguen cargados.
 */
void modo_fork(Sistema *s, int argc, char **argv) {
    char linea[512];
    char *args[MAX_ARGS];
    fd_set rfds;
    struct timeval tv;
    int listo;
    int mostrar_prompt = 1;
    int i;

    srand((unsigned int)time(NULL) ^ (unsigned int)getpid());

    for (i = 2; i < argc; i++)
        ejecutar_binario(s, argc, argv, i);

    printf("\n=== MODO 5: CARGA REAL DE BINARIOS ===\n");
    printf("Comandos:\n");
    printf("  e <ruta> [args]  ejecutar un binario real (con argumentos)\n");
    printf("  v <marco>        volcar 64 bytes de un marco ocupado\n");
    printf("  l                mostrar el estado\n");
    printf("  t                terminar todos los procesos\n");
    printf("  q                salir\n\n");

    mostrar_estado_carga(s);

    while (1) {
        if (reapear_hijos(s) || descargar_procesos(s)) {
            mostrar_estado_carga(s);
            mostrar_prompt = 1;
        }

        if (mostrar_prompt) {
            printf("fork> ");
            fflush(stdout);
            mostrar_prompt = 0;
        }

        FD_ZERO(&rfds);
        FD_SET(STDIN_FILENO, &rfds);
        tv.tv_sec = 0;
        tv.tv_usec = ESPERA_SELECT_US;

        listo = select(STDIN_FILENO + 1, &rfds, NULL, NULL, &tv);

        if (listo < 0) {
            if (errno == EINTR)
                continue;
            perror("select");
            break;
        }

        if (listo == 0)
            continue;

        if (fgets(linea, sizeof(linea), stdin) == NULL)
            break;

        linea[strcspn(linea, "\n")] = '\0';

        if (linea[0] == 'q' || linea[0] == 'Q') {
            break;
        } else if (linea[0] == 't' || linea[0] == 'T') {
            terminar_todos(s);
            mostrar_estado_carga(s);
        } else if (linea[0] == 'l' || linea[0] == 'L' || linea[0] == '\0') {
            mostrar_estado_carga(s);
        } else if (linea[0] == 'e' || linea[0] == 'E') {
            int n = dividir_comandos(linea + 1, args, MAX_ARGS);
            if (n < 1)
                printf("[!] Uso: e <ruta_del_ejecutable> [argumentos...]\n");
            else
                ejecutar_binario(s, n, args, 0);
            mostrar_estado_carga(s);
        } else if (linea[0] == 'v' || linea[0] == 'V') {
            mostrar_marco(s, atoi(linea + 1));
        } else {
            printf("[!] Comando no reconocido.\n");
        }

        mostrar_prompt = 1;
    }

    terminar_todos(s);
    printf("Saliendo del modo fork.\n");
}

/* ----------------------------------------------------------------
 *  Uso del programa
 * ---------------------------------------------------------------- */
void uso(const char *prog) {
    fprintf(stderr,
        "Uso: %s <opcion>\n\n"
        "Opciones:\n"
        "  1   Crear nuevo proceso (solicita PID, nombre, bloques)\n"
        "  2   Finalizar proceso (solicita PID)\n"
        "  3   Ejecutar demostracion automatica\n"
        "  4   Menu interactivo (agregar, liberar, ver estado)\n"
        "  5   Cargar y ejecutar binarios reales desde rutas\n"
        "\n"
        "Ejemplo: %s 3\n"
        "Ejemplo carga real: %s 5 /bin/ls /bin/true\n"
        "Dentro del modo 5: e /bin/sleep 5 (ruta con argumentos)\n",
        prog, prog, prog);
}

/* ----------------------------------------------------------------
 *  Main
 * ---------------------------------------------------------------- */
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
