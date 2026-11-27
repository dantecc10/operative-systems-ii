# Reporte de Programa 3 - Simulador de administración de memoria y paginación

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 3 (administración de memoria)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 26 de noviembre de 2026
- Lenguaje: C (gcc, Linux)

## 2. Objetivo

Desarrollar un simulador de administración de memoria con paginación en C que permita:

1. Visualizar la memoria física dividida en marcos de página.
2. Crear procesos que se dividen en bloques y se cargan en marcos libres.
3. Liberar procesos y reasignar los marcos liberados a otros procesos en espera.
4. Ejecutar una demostración automática que muestre todo el ciclo de vida.
5. Cargar y ejecutar binarios reales en un buffer físico de 256 marcos de 4096 bytes (1 MiB), midiendo el tiempo real y proyectando un tiempo simulado adicional `+t`, sin bloquear la interfaz.

## 3. Instrucciones de la actividad

> Desarrollar un simulador de administración de memoria y paginación que permita crear procesos, asignarles bloques de memoria, visualizar el estado de la memoria física y liberar procesos para reasignar memoria. La extensión del modo 5 ejecuta binarios reales y copia sus páginas al buffer físico.

## 4. Requisitos y entorno

- Sistema operativo: Linux.
- Compilador: gcc (probado con `gcc -O2 -Wall -Wextra`, sin advertencias).
- Librerías: solo las del estándar y POSIX (`stdio.h`, `stdlib.h`, `string.h`, `unistd.h`, `errno.h`, `signal.h`, `fcntl.h`, `sys/select.h`, `sys/stat.h`, `sys/types.h`, `sys/wait.h`, `time.h`). Sin dependencias externas.

Compilación:

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-3 program-3.c
```

## 5. Implementación realizada

El programa completo vive en un solo archivo (`programs/program-3.c`, 1013 líneas, 30 funciones propias). A continuación se explica **todo el código en el mismo orden en que aparece en el archivo**: cabeceras, constantes, estructuras de datos, cada función y al final un recorrido detallado de `main()`. Las secciones 5.17 a 5.23 documentan las funciones nuevas o modificadas por la carga real de binarios; en total hay 20 apartados de funciones (5.6 a 5.23).

### 5.1 Cabeceras e includes (líneas 1–12)
```c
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
```
- **`<stdio.h>`** — E/S estándar (`printf`, `fprintf`, `fgets`, `putchar`, `fflush`, `perror`). Imprime los estados y el volcado hexadecimal y lee la entrada del usuario.
- **`<stdlib.h>`** — Biblioteca general (`atoi`, `rand`, `srand`, `calloc`, `free`, `exit`). Convierte cadenas, siembra la duración aleatoria y reserva/libera el buffer físico.
- **`<string.h>`** — Manipulación de cadenas y memoria (`strncpy`, `strcspn`, `strrchr`, `memset`). Copia nombres y rutas, quita saltos de línea, extrae el nombre base y rellena de ceros los marcos.
- **`<unistd.h>`** — Funciones POSIX (`usleep`, `fork`, `getpid`, `access`, `pread`, `close`, `_exit`, `execv`). Pausa la animación, crea y ejecuta procesos, valida permisos, lee bloques del binario y cierra descriptores.
- **`<errno.h>`** — Código de error (`errno`). Permite distinguir los errores de `select` (`EINTR`) y los mensajes de `perror`.
- **`<signal.h>`** — Envío de señales (`kill`, `SIGTERM`). Termina los hijos reales al salir del modo 5.
- **`<fcntl.h>`** — `open` y la bandera `O_RDONLY`. Abre cada binario para copiar sus bloques con `pread`.
- **`<sys/select.h>`** — `select`, `fd_set`, `FD_ZERO`, `FD_SET`, `struct timeval`. Espera entrada del usuario con un límite de 200 ms mientras se recolectan hijos.
- **`<sys/stat.h>`** — `stat`, `struct stat`, `S_ISREG`. Valida que la ruta sea un archivo regular y obtiene `st_size` para calcular los bloques.
- **`<sys/types.h>`** — Tipos de sistema (`pid_t`, `off_t`, `ssize_t`). Identifica hijos y desplazamientos de archivo.
- **`<sys/wait.h>`** — `waitpid`, `WNOHANG`. Recolecta hijos sin bloquear la interfaz y anota el tiempo real.
- **`<time.h>`** — `clock_gettime`, `CLOCK_MONOTONIC`, `timespec`, `time`. Mide el tiempo real y siembra el generador aleatorio.

### 5.2 Constantes (líneas 14–22)
```c
#define TOTAL_FRAMES 256
#define MAX_PROCESOS 10
#define MAX_NOMBRE 30
#define MAX_RUTA 256
#define MAX_ARGS 16
#define PAGINA_BYTES 4096
#define DURACION_MIN_MS 200
#define DURACION_MAX_MS 3000
#define ESPERA_SELECT_US 200000
```
- **`TOTAL_FRAMES`** — 256 marcos de página; con 4096 bytes cada uno son 1 MiB de buffer físico real.
- **`MAX_PROCESOS`** — capacidad máxima de la cola de procesos (10).
- **`MAX_NOMBRE`** — longitud máxima del nombre visible de un proceso (30 caracteres).
- **`MAX_RUTA`** — espacio reservado para la ruta completa del binario (256 caracteres); vacío en los modos simulados.
- **`MAX_ARGS`** — máximo de argumentos para `execv` (16, incluido el `NULL` final, es decir hasta 15 argumentos reales).
- **`PAGINA_BYTES`** — tamaño de página y de cada marco (4096 bytes); también es el paso del `offset` en `pread`.
- **`DURACION_MIN_MS`** y **`DURACION_MAX_MS`** — rango del plazo simulado asignado a cada binario (200 a 3000 ms). Ya no es un tiempo de sueño: es el `+t` que se suma al tiempo real medido.
- **`ESPERA_SELECT_US`** — 200000 microsegundos (200 ms) de espera máxima en `select`.

### 5.3 Colores ANSI (líneas 24–29)
```c
/* Colores ANSI */
#define RESET   "\033[0m"
#define ROJO    "\033[31m"
#define VERDE   "\033[32m"
#define AMARILLO "\033[33m"
#define GRIS    "\033[90m"
```
Secuencias de escape ANSI que cambian el color del texto en la terminal: **`RESET`** restaura el color por defecto; **`ROJO`** marca procesos parcialmente cargados o en espera; **`VERDE`** marca marcos ocupados y procesos completos; **`AMARILLO`** marca procesos terminados esperando descarga; **`GRIS`** marca los marcos libres.

### 5.4 Estructura de datos: `Proceso` (líneas 31–42)
```c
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
```
- **`pid`** — PID real del hijo en el modo 5; PID inventado en los modos 1 a 4.
- **`nombre`** — etiqueta legible (`navegador`, `true`) o nombre base extraído de la ruta con `strrchr`.
- **`bloques_total`** y **`bloques_cargados`** — páginas solicitadas y páginas ya residentes en marcos.
- **`ruta`** — ruta del binario en el modo 5; cadena vacía en los procesos simulados, lo que permite distinguirlos en `asignar_memoria`.
- **`inicio_seg`** — instante de lanzamiento leído con `clock_gettime(CLOCK_MONOTONIC)`.
- **`duracion_sim_ms`** — plazo simulado elegido con `duracion_aleatoria()`.
- **`tiempo_real`** — segundos reales transcurridos hasta que `waitpid` recolectó al hijo.
- **`terminado`** — indica que el hijo real ya terminó y fue recolectado, pero sus marcos todavía no se descargan.

### 5.5 Estructura de datos: `Sistema` (líneas 44–52)
```c
/* Estado completo del sistema de paginacion */
typedef struct {
    int marcos[TOTAL_FRAMES];          /* -1 = libre, si no = PID */
    unsigned char *memoria;            /* buffer fisico real de marcos */
    size_t offset[TOTAL_FRAMES];       /* offset del archivo en cada marco */
    size_t bytes[TOTAL_FRAMES];        /* bytes copiados en cada marco */
    Proceso procesos[MAX_PROCESOS];
    int num_procesos;
} Sistema;
```
- **`marcos[i]`** — `-1` si el marco está libre; si no, el PID del proceso que lo ocupa.
- **`memoria`** — puntero al buffer físico real de `TOTAL_FRAMES * PAGINA_BYTES` bytes, reservado con `calloc`.
- **`offset[i]`** — desplazamiento en el archivo del que se copió el contenido del marco `i`.
- **`bytes[i]`** — bytes reales leídos del archivo en ese marco (4096 salvo en el último bloque).
- **`procesos`** y **`num_procesos`** — cola fija de hasta 10 procesos y su cantidad activa.

Declaración adelantada (líneas 54–55): `static int cargar_pendientes(Sistema *s, int idx);` permite que `liberar_proceso` (línea 216, antes de la definición) recargue los bloques pendientes de los procesos reales al liberar marcos.

### 5.6 Función `sistema_init` (líneas 60–73)
```c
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
```
Inicializa el sistema: los 256 marcos quedan libres (`-1`), `offset` y `bytes` a cero y la cola vacía. Reserva con `calloc` el buffer físico de 1 MiB; si falla, `perror("calloc")` y `exit(1)`. Es equivalente al arranque de un sistema operativo: toda la memoria física está disponible.

### 5.7 Función `asignar_memoria` (líneas 98–118)
```c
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
```
Implementa **first-fit** para los procesos simulados. La novedad está en la línea 102: si `p->ruta[0] != '\0'` el proceso se omite, porque los binarios reales no se "simulan" aquí: sus bytes se copian con `pread` desde `cargar_pendientes`. Para el resto, mientras falten bloques, se toma el primer marco `-1`, se le asigna el PID y se incrementa `bloques_cargados`; si no hay marcos libres se rompe el bucle. Se llama al crear, al liberar y dentro de `liberar_proceso` para mantener el estado consistente.

### 5.8 Función `buscar_proceso` (líneas 123–130)
```c
int buscar_proceso(const Sistema *s, int pid) {
    int i;
    for (i = 0; i < s->num_procesos; i++) {
        if (s->procesos[i].pid == pid)
            return i;
    }
    return -1;
}
```
Búsqueda lineal por PID, con `Sistema` de solo lectura. Devuelve el índice del proceso en `s->procesos` o `-1`. Se usa para rechazar PIDs duplicados, localizar un proceso al liberarlo y asociar los hijos recolectados por `waitpid`.

### 5.9 Función `mostrar_estado` (líneas 135–179)
```c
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
```
Imprime el estado de los modos 1 a 4: encabezado, los 256 marcos (`.` gris si libres, `P<pid>` verde si ocupados) y la tabla PID/Nombre/Bloques/Cargados/Estado. El estado es verde `EN MEMORIA (COMPLETO)` si todos los bloques están cargados, amarillo `PARCIALMENTE CARGADO` si tiene al menos uno, y rojo `EN ESPERA (SWAP)` si no tiene ninguno. Con cero procesos imprime un aviso.

### 5.10 Función `agregar_proceso` (líneas 184–211)
```c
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
```
Valida tres condiciones con código propio: `-1` cola llena, `-2` PID duplicado, `-3` bloques inválidos (`<= 0`). Llena el slot siguiente copiando el nombre con terminador nulo explícito, deja `ruta[0] = '\0'` y pone a cero todos los campos de tiempo y estado, incrementa `num_procesos` y llama a `asignar_memoria`. Devuelve `0` en éxito. Ya no se rechazan procesos con más bloques que `TOTAL_FRAMES`: un proceso puede quedar parcialmente cargado y esperar a que se liberen marcos.

### 5.11 Función `liberar_proceso` (líneas 216–254)
```c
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
```
Flujo de liberación en cinco pasos: (1) buscar el PID, `-1` si no existe; (2) copiar el nombre antes de borrarlo para el mensaje final; (3) recorrer los 256 marcos y, para los que pertenezcan al PID, poner `-1`, `offset = 0`, `bytes = 0` y `memset` de esos 4096 bytes en el buffer físico; (4) desplazar la cola y reducir `num_procesos`; (5) `asignar_memoria` para los simulados y `cargar_pendientes` para cada proceso con `ruta` no vacía, de modo que los binarios reales que esperaban bloques ocupen los marcos recién liberados y vuelvan a copiar sus bytes desde el archivo. Es el mismo principio que un SO al terminar un proceso: limpiar marcos, actualizar tablas y despertar a quienes esperaban memoria.

### 5.12 Función `modo_crear` (líneas 259–314)
```c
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
```
Interfaz del modo 1. Bucle `do...while` que comprueba capacidad antes y después de agregar, lee PID y bloques con `fgets` + `atoi` y el nombre con `fgets` + `strcspn`, valida PID positivo y no duplicado, traduce los códigos de `agregar_proceso` a mensajes y repite mientras la respuesta sea `s` o `S`. `fgets` evita los problemas de buffer de `scanf`.

### 5.13 Función `modo_liberar` (líneas 319–335)
```c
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
```
Modo 2: si no hay procesos avisa y termina; si los hay, pide el PID con `fgets` + `atoi`, llama a `liberar_proceso` e informa cuando el PID no existe.

### 5.14 Función `menu_mostrar_opciones` (líneas 340–346)
```c
static void menu_mostrar_opciones(void) {
    printf("\n1. Agregar proceso\n");
    printf("2. Liberar proceso\n");
    printf("3. Ver estado\n");
    printf("4. Salir\n");
    printf("Seleccione: ");
}
```
Función `static` que imprime las cuatro opciones del menú. Se separó de `modo_menu` para mantener limpia la lógica del bucle.

### 5.15 Función `modo_menu` (líneas 348–426)
```c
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
```
Modo 4: en cada ciclo muestra el estado y el menú, lee la opción con `atoi` y atiende 1 (agregar con las mismas validaciones del modo 1), 2 (liberar), 3 (no hace nada porque el estado ya se imprimió al inicio), 4 (salir) y `default` (opción inválida). Si `fgets` devuelve `NULL` por EOF, rompe el bucle.

### 5.16 Función `modo_auto` (líneas 431–488)
```c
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
```
Modo 3: seis pasos predefinidos con pausas de `usleep(1200000)` entre ellos: crear navegador/editor/terminal, agregar servidor y compilador hasta llenar 256 marcos, liberar el editor para ver la reasignación, liberar terminal y crear juego, intentar un gigante de 15 bloques y, por último, liberar todos los procesos. Cada paso termina con `mostrar_estado`.

### 5.17 Gestión del buffer: `sistema_limpiar` y `sistema_destruir` (líneas 76–92)
```c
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
```
- **`sistema_limpiar`** reinicia `marcos`, `offset` y `bytes`, hace `memset` de todo el buffer a cero y pone `num_procesos = 0`, **sin liberar la memoria**. Así el modo 5 puede reiniciarse (`t` o salida) sin volver a reservar 1 MiB.
- **`sistema_destruir`** sí llama a `free(s->memoria)` y deja el puntero en `NULL`. Se invoca al terminar `main` (y en la rama `default`), cerrando correctamente el ciclo de vida del buffer.

### 5.18 Cambios en `asignar_memoria` y `liberar_proceso` (líneas 98–118 y 216–254)

El código completo de ambas funciones ya se mostró en 5.7 y 5.11. Respecto a la versión anterior hay tres cambios funcionales:

1. `asignar_memoria` **omite** los procesos con `ruta[0] != '\0'` (líneas 102–103): no les asigna marcos "de cartón", porque sus páginas se copian byte a byte desde el archivo.
2. `liberar_proceso` **borra el contenido físico** de los marcos liberados con `memset` (líneas 234–235) y también resetea `offset` y `bytes`, para que un marco reciclado no conserve bytes de otro binario.
3. Después de reasignar, `liberar_proceso` llama a `cargar_pendientes` (líneas 246–249) para los procesos reales. Esta llamada es posible gracias a la declaración adelantada de la línea 55.

### 5.19 Utilidades de tiempo y validación: `ahora_segundos`, `duracion_aleatoria`, `es_ejecutable` (líneas 494–521)
```c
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
```
- **`ahora_segundos`** lee `CLOCK_MONOTONIC` con `clock_gettime` y devuelve `tv_sec + tv_nsec/1e9` como `double`; es inmune a cambios del reloj de pared. Devuelve `0.0` si la llamada falla. Es la base de `inicio_seg`, de `tiempo_real` y del plazo de descarga.
- **`duracion_aleatoria`** ya **no duerme** al hijo: devuelve `DURACION_MIN_MS + rand() % (rango + 1)`, es decir de 200 a 3000 ms. Ese número es el tiempo simulado `+t` que se anota al lanzar el binario.
- **`es_ejecutable`** encadena `stat`, `S_ISREG` y `access(X_OK)`. Sin esta validación no se abriría ni se ejecutaría una ruta que no sea un archivo regular ejecutable.

### 5.20 Copia física de bloques: `buscar_marco_libre`, `cargar_bloque_desde_archivo`, `cargar_pendientes`, `agregar_proceso_real` (líneas 523–622)
```c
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
```
- **`buscar_marco_libre`** devuelve el primer índice con `marcos[i] == -1` o `-1` si los 256 están ocupados. Es el `first-fit` reutilizado por la carga real.
- **`cargar_bloque_desde_archivo`** es el corazón de la copia: `open(p->ruta, O_RDONLY)`, `offset = (off_t)bloque * 4096`, `destino = memoria + marco*4096` y `pread(fd, destino, 4096, offset)`. `pread` lee en una posición absoluta sin desplazar el cursor, así que cada bloque va a su marco sin importar el orden. Después `close`, `memset(destino + leidos, 0, 4096 - leidos)` para completar el marco, registro de `marcos[marco] = p->pid`, `offset[marco]` y `bytes[marco]`, incremento de `bloques_cargados` y una línea de traza con marco, nombre, bloque, offset y bytes. Devuelve `-1` si falla `open` o `pread`.
- **`cargar_pendientes`** repite esa copia mientras queden bloques por cargar: pide un marco libre, llama a `cargar_bloque_desde_archivo` con `p->bloques_cargados` como número de bloque y cuenta cuántos copió. Se usa al registrar el proceso y otra vez después de liberar otro proceso.
- **`agregar_proceso_real`** valida capacidad y PID, extrae el nombre base con `strrchr`, guarda la ruta, anota `inicio_seg = ahora_segundos()` y `duracion_sim_ms`, inicializa `tiempo_real = 0` y `terminado = 0`, incrementa `num_procesos` y dispara `cargar_pendientes` sobre el índice recién creado. Devuelve `0`, `-1` (cola llena) o `-2` (PID duplicado).

### 5.21 Visualización y volcado: `mostrar_estado_carga`, `mostrar_marco` (líneas 624–715)
```c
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
```
- **`mostrar_estado_carga`** sustituye a `mostrar_estado` en el modo 5. Muestra `256 x 4096 bytes = 1.00 MiB`, el mapa de los 256 marcos en filas de 16, el contador de ocupados, la tabla con PID, archivo, bloques, cargados, tiempo real, `+Sim(s)` y estado (`TERMINADO (esperando descarga)`, `EN MEMORIA` o `PARCIAL`), y el detalle de hasta 24 marcos con su PID, offset y bytes. `+Sim(s)` es `duracion_sim_ms/1000 - tiempo_real`, limitado a cero si el hijo tardó más que el plazo.
- **`mostrar_marco`** (comando `v <marco>`) verifica que el marco exista y esté ocupado, apunta a `memoria + marco*4096` e imprime 64 bytes en cuatro filas de 16, con desplazamiento hexadecimal (`0000`, `0010`, `0020`, `0030`), bytes en hex y una columna ASCII con `putchar` (los bytes no imprimibles se muestran como `.`). Permite verificar que la cabecera del binario copiado es efectivamente `.ELF`.

### 5.22 Ejecución, recolección, descarga y parseo (líneas 717–862)
```c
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
```
- **`ejecutar_binario`** valida la ruta, calcula `bloques = ceil(st_size / 4096)` (al menos 1), copia los argumentos de `argv[start...]` en `args[]` con tope `MAX_ARGS - 1` y terminador `NULL`, elige `duracion_aleatoria()` y hace `fork`. El hijo llama a **`execv(ruta, args)`**: si tiene éxito pasa a ser el binario solicitado con sus argumentos; si falla, `perror("execv")` y `_exit(127)`. El padre llama a `agregar_proceso_real`; si no hay sitio, mata y recolecta al hijo. Finalmente imprime `Ejecutando '<ruta>': PID ..., ... bloques, t simulado ... ms`. La carga de bytes la hace `agregar_proceso_real` → `cargar_pendientes` → `pread`.
- **`reapear_hijos`** usa `waitpid(-1, &estado, WNOHANG)` en bucle. Para cada hijo registrado marca `terminado = 1` y calcula `tiempo_real = ahora_segundos() - inicio_seg`. Devuelve `1` si hubo cambios para redibujar el estado. **No libera marcos**: el hijo puede terminar en 0.2 s mientras su plazo simulado es de 2 s.
- **`descargar_procesos`** recorre la cola; si el proceso está terminado y `ahora - inicio_seg >= duracion_sim_ms/1000`, calcula `simulado = duracion_sim_ms/1000 - tiempo_real` (nunca negativo), imprime `Descargando '<nombre>' (PID ...): real X s + Y s (simulado)` y llama a `liberar_proceso`, que limpia los marcos y recarga los bloques pendientes de los demás binarios. Devuelve `1` si descargó algo.
- **`terminar_todos`** envía `SIGTERM` a cada PID, los espera con `waitpid` y llama a `sistema_limpiar` (no a `sistema_init`) para conservar el buffer entre sesiones del modo 5.
- **`dividir_comandos`** separa la línea del comando `e` por espacios o tabuladores, colocando `'\0'` en los separadores y `NULL` al final de `argv`; devuelve el número de argumentos. Es lo que permite `e /bin/sleep 5`.

### 5.23 Modo 5, ayuda y `main` (líneas 864–1013)
```c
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
```
- **`modo_fork`** (modo 5) siembra `srand(time(NULL) ^ getpid())`, lanza los binarios indicados en `argv[2..]`, muestra los comandos `e <ruta> [args]`, `v <marco>`, `l`, `t`, `q` y el estado inicial. Su bucle no bloqueante llama a `reapear_hijos` y `descargar_procesos`, imprime el prompt con `fflush`, prepara `FD_ZERO`/`FD_SET` y espera 200 ms con `select`. Si no hay entrada, vuelve a empezar (así se puede medir el plazo y descargar sin intervención); si hay línea, la lee con `fgets` y atiende `e` (con argumentos), `v` (volcado), `l` (estado), `t` (terminar todos) o `q` (salir). Al salir llama a `terminar_todos`.
- **`uso`** escribe en `stderr` las cinco opciones, un ejemplo de demo y un ejemplo de carga real con `e /bin/sleep 5` (ruta con argumentos).
- **`main`** valida `argc`, llama a `sistema_init`, despacha con `atoi(argv[1])` a los modos 1–5 (el 5 recibe `argc` y `argv` completos), muestra la ayuda en `default`, y siempre termina con `sistema_destruir` antes de devolver `0` (o `1` en las ramas de error).

### 5.24 Funciones del sistema utilizadas

Lista extraída del código fuente (sin comentarios ni cadenas). Para cada función se indica requerimiento, parámetros, retorno y uso concreto.

#### `atoi()`
Convierte una cadena a entero.

- Requerimiento: `<stdlib.h>`.
- Parámetros: Un puntero a la cadena terminada en nulo..
- Valor de retorno: `int`: el valor convertido, o `0` si no hay conversion valida..
- Uso en el programa: Lee PID, bloques, la opcion de `main`, el numero de marco de `v` y los tokens de `dividir_comandos`..

#### `strncpy()`
Copia a lo sumo n caracteres de una cadena a otro buffer.

- Requerimiento: `<string.h>`.
- Parámetros: Destino, origen y numero maximo de caracteres..
- Valor de retorno: `char *`: el destino. No garantiza el terminador si el origen es mas largo..
- Uso en el programa: Copia `nombre`, `nombre_eliminado`, `p->ruta` y el nombre base, anadiendo siempre `\0` manualmente..

#### `strcspn()`
Mide el prefijo que no contiene ningun caracter del conjunto dado.

- Requerimiento: `<string.h>`.
- Parámetros: La cadena y el conjunto de caracteres a rechazar..
- Valor de retorno: `size_t`: indice del primer caracter del conjunto..
- Uso en el programa: Con `nombre[strcspn(nombre, "\n")] = '\0'` quita el salto de linea dejado por `fgets`..

#### `strrchr()`
Busca la ultima aparicion de un caracter en una cadena.

- Requerimiento: `<string.h>`.
- Parámetros: La cadena y el caracter buscado (`'/'`)..
- Valor de retorno: `char *`: puntero a esa aparicion o `NULL` si no existe..
- Uso en el programa: En `agregar_proceso_real` extrae el nombre base de la ruta (`/bin/true` -> `true`)..

#### `fgets()`
Lee como maximo una linea de un flujo.

- Requerimiento: `<stdio.h>`.
- Parámetros: Buffer destino, tamano del buffer y flujo `FILE *` (aqui `stdin`)..
- Valor de retorno: `char *`: el buffer, o `NULL` en EOF/error..
- Uso en el programa: Lee todas las respuestas interactivas de los modos 1, 2, 4 y 5 sin los problemas de `scanf`..

#### `printf()`
Escribe texto formateado en `stdout`.

- Requerimiento: `<stdio.h>`.
- Parámetros: Cadena de formato y argumentos variables..
- Valor de retorno: `int`: numero de caracteres escritos, o negativo si hay error..
- Uso en el programa: Imprime estados, tablas, lineas de carga con offsets/bytes, el volcado hex y los mensajes de descarga..

#### `fprintf()`
Escribe texto formateado en un flujo cualquiera.

- Requerimiento: `<stdio.h>`.
- Parámetros: Flujo `FILE *`, cadena de formato y argumentos..
- Valor de retorno: `int`: numero de caracteres escritos, o negativo si hay error..
- Uso en el programa: `uso()` escribe la ayuda en `stderr` con `fprintf(stderr, ...)`..

#### `putchar()`
Escribe un caracter en `stdout`.

- Requerimiento: `<stdio.h>`.
- Parámetros: El caracter a escribir (un `int` convertible a `unsigned char`)..
- Valor de retorno: `int`: el caracter escrito o `EOF` si hay error..
- Uso en el programa: En `mostrar_marco` dibuja la columna ASCII del volcado, sustituyendo los no imprimibles por `.`..

#### `fflush()`
Fuerza la escritura de los datos pendientes de un flujo.

- Requerimiento: `<stdio.h>`.
- Parámetros: El flujo `FILE *` (aqui `stdout`)..
- Valor de retorno: `int`: `0` si tuvo exito o `EOF` si hay error..
- Uso en el programa: Se llama tras imprimir `fork> ` para que el prompt aparezca antes del `select`..

#### `perror()`
Imprime en `stderr` un mensaje seguido de la descripcion de `errno`.

- Requerimiento: `<stdio.h>`.
- Parámetros: Cadena de contexto que identifica la operacion fallida..
- Valor de retorno: `void`..
- Uso en el programa: Informa de fallos de `calloc`, `open`, `pread`, `stat`, `fork`, `execv` y `select`..

#### `usleep()`
Suspende la ejecucion durante microsegundos.

- Requerimiento: `<unistd.h>`.
- Parámetros: Microsegundos a dormir (800000 o 1200000)..
- Valor de retorno: `int`: `0` si tuvo exito o `-1` si fallo..
- Uso en el programa: Solo se usa en `modo_auto` para pausar entre pasos de la demostracion..

#### `rand()`
Devuelve un numero pseudoaleatorio entero.

- Requerimiento: `<stdlib.h>`.
- Parámetros: Ninguno..
- Valor de retorno: `int`: valor entre `0` y `RAND_MAX`..
- Uso en el programa: Con el modulo del rango produce la duracion simulada de 200 a 3000 ms..

#### `srand()`
Inicializa la semilla del generador pseudoaleatorio.

- Requerimiento: `<stdlib.h>`.
- Parámetros: Un `unsigned int` con la semilla..
- Valor de retorno: `void`..
- Uso en el programa: `modo_fork` la siembra con `time(NULL) ^ getpid()` para variar las duraciones entre ejecuciones..

#### `time()`
Devuelve el tiempo actual de calendario en segundos.

- Requerimiento: `<time.h>`.
- Parámetros: Puntero a `time_t` donde guardar el valor, o `NULL`..
- Valor de retorno: `time_t`: segundos desde la epoca..
- Uso en el programa: Aporta la mitad de la semilla aleatoria del modo 5; el tiempo de medicion usa `clock_gettime`, no `time`..

#### `getpid()`
Devuelve el PID del proceso llamante.

- Requerimiento: `<unistd.h>`.
- Parámetros: Ninguno..
- Valor de retorno: `pid_t`: identificador del proceso actual..
- Uso en el programa: Completa la semilla de `srand` para que cada ejecucion tenga duraciones distintas..

#### `fork()`
Crea un proceso hijo copiando el actual.

- Requerimiento: `<unistd.h>`.
- Parámetros: Ninguno..
- Valor de retorno: `pid_t`: `0` en el hijo, PID del hijo en el padre, `-1` si falla..
- Uso en el programa: En `ejecutar_binario` separa al hijo real (que ejecuta `execv`) del padre que registra y supervisa el proceso..

#### `exit()`
Termina el proceso y vacia los buffers de `stdio`.

- Requerimiento: `<stdlib.h>`.
- Parámetros: Codigo de salida (`1` en este programa)..
- Valor de retorno: No retorna..
- Uso en el programa: Se usa cuando `calloc` no puede reservar el buffer fisico en `sistema_init`..

#### `_exit()`
Termina el proceso inmediatamente sin limpieza de `stdio`.

- Requerimiento: `<unistd.h>`.
- Parámetros: Codigo de salida (`127`)..
- Valor de retorno: No retorna..
- Uso en el programa: Lo usa el hijo si `execv` falla, evitando duplicar los buffers heredados del padre..

#### `calloc()`
Reserva y pone a cero un bloque de memoria.

- Requerimiento: `<stdlib.h>`.
- Parámetros: Numero de elementos y tamano de cada elemento (`TOTAL_FRAMES`, `PAGINA_BYTES`)..
- Valor de retorno: `void *`: puntero al bloque, o `NULL` si falla..
- Uso en el programa: Reserva en `sistema_init` los 256*4096 bytes (1 MiB) que simulan la memoria fisica..

#### `free()`
Devuelve al heap un bloque reservado dinamicamente.

- Requerimiento: `<stdlib.h>`.
- Parámetros: Puntero devuelto por `calloc`..
- Valor de retorno: `void`..
- Uso en el programa: `sistema_destruir` libera `s->memoria` al terminar `main` y lo deja en `NULL`..

#### `memset()`
Rellena un area de memoria con un byte concreto.

- Requerimiento: `<string.h>`.
- Parámetros: Destino, byte de relleno y cantidad de bytes..
- Valor de retorno: `void *`: el destino..
- Uso en el programa: Limpia el buffer entero en `sistema_limpiar`, un marco en `liberar_proceso` y el resto del marco tras `pread` en `cargar_bloque_desde_archivo`..

#### `open()`
Abre un archivo y devuelve un descriptor.

- Requerimiento: `<fcntl.h>`.
- Parámetros: Ruta y banderas (`O_RDONLY`)..
- Valor de retorno: `int`: descriptor, o `-1` si falla..
- Uso en el programa: `cargar_bloque_desde_archivo` abre el binario en solo lectura antes de copiar cada bloque..

#### `pread()`
Lee desde un descriptor en un offset absoluto sin mover el cursor.

- Requerimiento: `<unistd.h>`.
- Parámetros: Descriptor, buffer destino, cantidad de bytes y `off_t` de origen..
- Valor de retorno: `ssize_t`: bytes leidos, `0` en fin de archivo, `-1` si hay error..
- Uso en el programa: Copia exactamente 4096 bytes de cada bloque del archivo a `memoria + marco*4096`; es la carga fisica real del modo 5..

#### `close()`
Cierra un descriptor de archivo.

- Requerimiento: `<unistd.h>`.
- Parámetros: Descriptor devuelto por `open`..
- Valor de retorno: `int`: `0` si tuvo exito o `-1` si fallo..
- Uso en el programa: Se invoca nada mas terminar cada `pread`, de modo que no queden descriptores abiertos..

#### `clock_gettime()`
Lee un reloj del sistema con resolucion de nanosegundos.

- Requerimiento: `<time.h>`.
- Parámetros: Identificador del reloj (`CLOCK_MONOTONIC`) y puntero a `struct timespec`..
- Valor de retorno: `int`: `0` si tuvo exito o `-1` si fallo..
- Uso en el programa: `ahora_segundos` lo usa para medir el instante de inicio, la duracion real hasta `waitpid` y el plazo total del proceso..

#### `stat()`
Obtiene metadatos de un archivo.

- Requerimiento: `<sys/stat.h>`.
- Parámetros: Ruta y puntero a `struct stat`..
- Valor de retorno: `int`: `0` si tuvo exito o `-1` si fallo..
- Uso en el programa: `es_ejecutable` comprueba el tipo y `ejecutar_binario` usa `st_size` para calcular los bloques..

#### `S_ISREG()`
Macro que comprueba si el modo de un `stat` corresponde a archivo regular.

- Requerimiento: `<sys/stat.h>`.
- Parámetros: El campo `st_mode` de `struct stat`..
- Valor de retorno: `int`: distinto de cero si es archivo regular..
- Uso en el programa: Evita aceptar directorios, dispositivos o enlaces como binarios en `es_ejecutable`..

#### `access()`
Comprueba permisos de acceso a una ruta.

- Requerimiento: `<unistd.h>`.
- Parámetros: Ruta y modo de acceso (`X_OK`)..
- Valor de retorno: `int`: `0` si el permiso se concede o `-1` si no..
- Uso en el programa: Confirma que el usuario pueda ejecutar el binario antes de abrirlo y lanzarlo..

#### `kill()`
Envia una señal a un proceso.

- Requerimiento: `<signal.h>`.
- Parámetros: PID destino y señal (`SIGTERM`)..
- Valor de retorno: `int`: `0` si tuvo exito o `-1` si fallo..
- Uso en el programa: Termina al hijo si no se pudo registrar y a todos los hijos vivos en `terminar_todos`..

#### `waitpid()`
Recolecta el estado de un hijo terminado.

- Requerimiento: `<sys/wait.h>`.
- Parámetros: PID (`-1` cualquiera), puntero al estado y opciones (`WNOHANG` o `0`)..
- Valor de retorno: `pid_t`: PID recolectado, `0` con `WNOHANG` si ninguno termino, `-1` si hay error..
- Uso en el programa: `reapear_hijos` sondea sin bloquear y anota el tiempo real; `terminar_todos` espera de forma bloqueante..

#### `select()`
Espera a que descriptores esten listos, con tiempo limite.

- Requerimiento: `<sys/select.h>`.
- Parámetros: Maximo descriptor + 1, conjuntos de lectura/escritura/error y `struct timeval`..
- Valor de retorno: `int`: descriptores listos, `0` si expiro el plazo, `-1` si hay error..
- Uso en el programa: Con 200 ms permite atender comandos y, entre tanto, recolectar y descargar procesos..

#### `FD_ZERO()`
Macro que inicializa un conjunto de descriptores vacio.

- Requerimiento: `<sys/select.h>`.
- Parámetros: Un `fd_set *`..
- Valor de retorno: `void` (macro)..
- Uso en el programa: Prepara `rfds` en cada iteracion del bucle de `modo_fork`..

#### `FD_SET()`
Macro que anade un descriptor al conjunto.

- Requerimiento: `<sys/select.h>`.
- Parámetros: Descriptor (`STDIN_FILENO`) y `fd_set *`..
- Valor de retorno: `void` (macro)..
- Uso en el programa: Anade la entrada estandar para que `select` avise cuando el usuario escriba un comando..

#### `execv()`
Sustituye el proceso actual por el ejecutable indicado.

- Requerimiento: `<unistd.h>`.
- Parámetros: Ruta del binario y arreglo de argumentos terminado en `NULL`..
- Valor de retorno: `int`: solo retorna `-1` si falla; en exito no regresa..
- Uso en el programa: El hijo ejecuta de verdad el binario solicitado con sus argumentos (`e /bin/sleep 5`)..

#### `sizeof`
Devuelve el tamano en bytes de un tipo u objeto.

- Requerimiento: `operador del lenguaje C`.
- Parámetros: Un tipo o una expresion; no se evalúa la expresion..
- Valor de retorno: `size_t`: tamano en bytes..
- Uso en el programa: Fija los tamanos de los buffers de lectura (`linea`, `nombre`) y el número de elementos en las reservas..

### 5.25 Funciones propias — resumen de las 30 funciones

Una línea por función, en orden de aparición, con su número de línea y lo que devuelve.

- **`sistema_init(Sistema *s)`** (línea 60): Inicializa el estado completo del simulador y reserva el buffer fisico. Retorno: `void`.
- **`sistema_limpiar(Sistema *s)`** (línea 76): Reinicia marcos y procesos conservando el buffer fisico ya reservado. Retorno: `void`.
- **`sistema_destruir(Sistema *s)`** (línea 89): Libera el buffer fisico al terminar el programa. Retorno: `void`.
- **`asignar_memoria(Sistema *s)`** (línea 98): Asigna marcos libres a los procesos simulados con first-fit. Retorno: `void`.
- **`buscar_proceso(const Sistema *s, int pid)`** (línea 123): Busca un proceso por su PID dentro de la cola. Retorno: `int`: indice del proceso en `s->procesos`, o `-1` si no existe.
- **`mostrar_estado(const Sistema *s)`** (línea 135): Imprime el estado de los modos simulados (1 a 4). Retorno: `void`.
- **`agregar_proceso(Sistema *s, int pid, const char *nombre, int bloques)`** (línea 184): Agrega un proceso simulado a la cola. Retorno: `int`: `0` exito, `-1` cola llena, `-2` PID duplicado, `-3` bloques invalidos.
- **`liberar_proceso(Sistema *s, int pid)`** (línea 216): Finaliza un proceso y devuelve sus marcos al sistema. Retorno: `int`: `0` exito o `-1` si el PID no existe.
- **`modo_crear(Sistema *s)`** (línea 259): Interfaz interactiva del modo 1 para crear procesos simulados. Retorno: `void`.
- **`modo_liberar(Sistema *s)`** (línea 319): Interfaz interactiva del modo 2 para finalizar un proceso. Retorno: `void`.
- **`menu_mostrar_opciones(void)`** (línea 340): Imprime las cuatro opciones del menu interactivo. Retorno: `void`.
- **`modo_menu(Sistema *s)`** (línea 348): Menu continuo del modo 4: agregar, liberar y ver estado. Retorno: `void`.
- **`modo_auto(Sistema *s)`** (línea 431): Demostracion automatica del modo 3. Retorno: `void`.
- **`ahora_segundos(void)`** (línea 495): Obtiene el instante actual del reloj monotonico en segundos. Retorno: `double`: segundos desde un punto arbitrario, o `0.0` si falla `clock_gettime`.
- **`duracion_aleatoria(void)`** (línea 505): Genera la duracion simulada de un proceso real. Retorno: `unsigned int`: milisegundos entre 200 y 3000.
- **`es_ejecutable(const char *ruta)`** (línea 511): Valida que una ruta corresponda a un archivo ejecutable. Retorno: `int`: `1` si es regular y ejecutable, `0` en caso contrario.
- **`buscar_marco_libre(const Sistema *s)`** (línea 524): Localiza el primer marco disponible. Retorno: `int`: indice del primer marco `-1`, o `-1` si los 256 estan ocupados.
- **`cargar_bloque_desde_archivo(Sistema *s, int idx, int marco, int bloque)`** (línea 538): Copia fisicamente una pagina del binario a un marco del buffer. Retorno: `int`: `0` si la copia termino, `-1` si fallo `open` o `pread`.
- **`cargar_pendientes(Sistema *s, int idx)`** (línea 573): Copia al buffer todos los bloques que le faltan a un proceso real. Retorno: `int`: numero de bloques copiados en esta llamada (0 si no es real o no hay huecos).
- **`agregar_proceso_real(Sistema *s, const char *ruta, int pid, int bloques, long duracion_ms)`** (línea 592): Registra un binario real y dispara su carga fisica. Retorno: `int`: `0` exito, `-1` cola llena, `-2` PID duplicado.
- **`mostrar_estado_carga(const Sistema *s)`** (línea 625): Muestra el estado del modo 5 con tiempos y bytes reales. Retorno: `void`.
- **`mostrar_marco(const Sistema *s, int marco)`** (línea 691): Vuelca los primeros 64 bytes de un marco en hexadecimal y ASCII. Retorno: `void`.
- **`ejecutar_binario(Sistema *s, int argc, char **argv, int start)`** (línea 722): Valida, lanza y registra un binario real con argumentos. Retorno: `int`: `0` si se lanzo y registro, `-1` si faltan argumentos, la ruta no es valida, falla `fork` o no se pudo registrar.
- **`reapear_hijos(Sistema *s)`** (línea 784): Recolecta los hijos reales que ya terminaron sin bloquear. Retorno: `int`: `1` si hubo cambios, `0` si no.
- **`descargar_procesos(Sistema *s)`** (línea 803): Descarga los marcos cuando se cumple real + simulado. Retorno: `int`: `1` si descargo al menos un proceso, `0` si no.
- **`terminar_todos(Sistema *s)`** (línea 831): Termina los hijos reales y deja el sistema reutilizable. Retorno: `void`.
- **`dividir_comandos(char *linea, char **argv, int max)`** (línea 845): Divide una linea de comando en tokens separados por espacios o tabuladores. Retorno: `int`: cantidad de argumentos obtenidos.
- **`modo_fork(Sistema *s, int argc, char **argv)`** (línea 868): Modo 5: carga real de binarios con interfaz no bloqueante. Retorno: `void`.
- **`uso(const char *prog)`** (línea 956): Imprime la ayuda del programa en stderr. Retorno: `void`.
- **`main(int argc, char **argv)`** (línea 975): Punto de entrada: valida la opcion y coordina todos los modos. Retorno: `int`: `0` en salida normal, `1` si faltan argumentos o la opcion no existe.

## 6. Diagramas de flujo

### 6.1 Diagrama de bloques: cómo `main()` llama a las funciones

Este diagrama muestra las **llamadas entre funciones** del programa (quién invoca a quién), desde `main()` hasta las utilidades de cada modo. No es un flujo de datos, sino el grafo de apelados: cada flecha es una llamada real presente en el código.

```mermaid
flowchart TD
    A["main()"] --> B["sistema_init()"]
    B --> C{"opcion = atoi(argv[1])"}

    C -->|"1"| M1["modo_crear()"]
    C -->|"2"| M2["modo_liberar()"]
    C -->|"3"| M3["modo_auto()"]
    C -->|"4"| M4["modo_menu()"]
    C -->|"5"| M5["modo_fork()"]
    C -->|"otra"| U["uso()"]

    M1 --> AG["agregar_proceso()"]
    M2 --> LI["liberar_proceso()"]
    M3 --> AG
    M3 --> LI
    M3 --> ME["mostrar_estado()"]
    M4 --> AG
    M4 --> LI
    M4 --> ME
    M4 --> MM["menu_mostrar_opciones()"]
    M1 --> ME
    M2 --> ME

    AG --> BP["buscar_proceso()"]
    AG --> AM["asignar_memoria()"]
    LI --> BP
    LI --> AM
    LI --> CP["cargar_pendientes()"]

    M5 --> DC["dividir_comandos()"]
    M5 --> EB["ejecutar_binario()"]
    M5 --> RH["reapear_hijos()"]
    M5 --> DP["descargar_procesos()"]
    M5 --> EC["mostrar_estado_carga()"]
    M5 --> MV["mostrar_marco()"]
    M5 --> TT["terminar_todos()"]

    EB --> EE["es_ejecutable()"]
    EB --> DA["duracion_aleatoria()"]
    EB --> APR["agregar_proceso_real()"]
    APR --> AH["ahora_segundos()"]
    APR --> CP
    CP --> BC["cargar_bloque_desde_archivo()"]
    BC --> BM["buscar_marco_libre()"]
    RH --> AH
    RH --> BP
    DP --> AH
    DP --> LI
    TT --> SL["sistema_limpiar()"]

    AG --> Z["sistema_destruir()"]
    LI --> Z
    ME --> Z
    EC --> Z
    MV --> Z
    U --> Z
    TT --> Z
    Z --> R["return 0"]
```

Lectura rápida: los modos 1–4 comparten el núcleo simulado (`agregar_proceso`, `liberar_proceso`, `mostrar_estado`), mientras que el modo 5 usa la rama de carga real (`ejecutar_binario` → `agregar_proceso_real` → `cargar_pendientes` → `cargar_bloque_desde_archivo` → `buscar_marco_libre`) y las utilidades de tiempo y descarga. Todas las ramas convergen en `sistema_destruir()` antes de `return 0`.

## 7. Ejecución

Compilación y corrida real utilizadas para verificar el documento (sin advertencias con `-Wall -Wextra`):

```bash
gcc -O2 -Wall -Wextra programs/program-3.c -o /tmp/opencode/p3-doc
{ printf 'e /bin/true\n'; sleep 0.5; printf 'v 0\n'; sleep 4; printf 'q\n'; } | /tmp/opencode/p3-doc 5
```

Salida real recortada (se omiten las 16 filas del mapa de marcos y parte de la tabla; se quitan los códigos de color ANSI para mayor legibilidad):

```text
fork>   [+] marco   0  <- true  bloque 0  offset        0  4096 bytes
  [+] marco   1  <- true  bloque 1  offset     4096  4096 bytes
  [+] marco   2  <- true  bloque 2  offset     8192  4096 bytes
  [+] marco   3  <- true  bloque 3  offset    12288  4096 bytes
  [+] marco   4  <- true  bloque 4  offset    16384  4096 bytes
  [+] marco   5  <- true  bloque 5  offset    20480  4096 bytes
  [+] marco   6  <- true  bloque 6  offset    24576  2360 bytes
[+] Ejecutando '/bin/true': PID 40593, 7 bloques, t simulado 1545 ms
...
(tabla de estados del modo 5)
...
PID      | Archivo                  |   Blq |  Carg |   Real(s) |   +Sim(s) | Estado
--------------------------------------------------------------------------------
40593    | true                     |     7 |     7 |     0.200 |     1.345 | TERMINADO (esperando descarga)
--------------------------------------------------------------------------------
Detalle de marcos ocupados (maximo 24):
  marco   0: PID 40593, offset        0, 4096 bytes
  marco   1: PID 40593, offset     4096, 4096 bytes
  marco   2: PID 40593, offset     8192, 4096 bytes
  marco   3: PID 40593, offset    12288, 4096 bytes
  marco   4: PID 40593, offset    16384, 4096 bytes
  marco   5: PID 40593, offset    20480, 4096 bytes
  marco   6: PID 40593, offset    24576, 2360 bytes
Marco 0 (PID 40593, offset 0, 4096 bytes):
  0000  7f 45 4c 46 02 01 01 00 00 00 00 00 00 00 00 00  |.ELF............|
  0010  03 00 3e 00 01 00 00 00 f0 19 00 00 00 00 00 00  |..>.............|
  0020  40 00 00 00 00 00 00 00 b8 61 00 00 00 00 00 00  |@........a......|
  0030  00 00 00 00 40 00 38 00 0d 00 40 00 1e 00 1d 00  |....@.8...@.....|
...
[-] Descargando 'true' (PID 40593): real 0.200 s + 1.345 s (simulado)

[-] Proceso 'true' (PID 40593) finalizado y memoria liberada.
...
fork> [+] Todos los procesos terminados y la memoria fue liberada.
Saliendo del modo fork.
```

En la corrida se observa el ciclo completo: siete bloques de `/bin/true` se copian con `pread` en los marcos 0 a 6 (el último solo 2360 bytes); el hijo PID 40593 se lanza con `execv` y se le asigna `t simulado 1545 ms`; el volcado del marco 0 muestra la cabecera `.ELF` de los bytes copiados; el hijo termina en 0.200 s reales y, al cumplirse el plazo de 1.545 s, se descarga con `real 0.200 s + 1.345 s (simulado)`, limpiando los siete marcos.

Comandos disponibles en el modo 5:

```text
e <ruta> [args]  ejecutar un binario real (con argumentos)
v <marco>        volcar 64 bytes de un marco ocupado
l                mostrar el estado
t                terminar todos los procesos
q                salir
```

También se pueden pasar binarios iniciales desde la línea de comandos: `./program-3 5 /bin/ls /bin/true`, o combinar rutas con argumentos: `./program-3 5 /bin/sleep 5`.

## 8. Cumplimiento del enunciado

- Memoria física con marcos de página: cumplido con un buffer real de 256 marcos de 4096 bytes (1 MiB) reservado con `calloc`.
- Creación de procesos por bloques y asignación first-fit: cumplido en `agregar_proceso` y `asignar_memoria`.
- Visualización del estado: cumplido en `mostrar_estado` (modos 1–4) y `mostrar_estado_carga` (modo 5).
- Liberación y reasignación: cumplido en `liberar_proceso`, que además limpia el contenido de los marcos y recarga los bloques pendientes de los binarios reales.
- Demostración automática y menú interactivo: cumplidos en `modo_auto` y `modo_menu`.
- Ejecución real de binarios desde rutas: cumplido con `fork` + `execv(ruta, args)`, con hasta 15 argumentos.
- Carga efectiva de las páginas del binario: cumplido con `open` + `pread` byte a byte en el buffer físico; cada marco registra su offset y sus bytes, y el comando `v` permite verificarlos (`.ELF`).
- Tiempo real y tiempo simulado: cumplido con `clock_gettime(CLOCK_MONOTONIC)`: se mide `tiempo_real` hasta `waitpid` y se proyecta un `+t` aleatorio de 200–3000 ms.
- Descarga al cumplirse el plazo: cumplido en `descargar_procesos`, que espera a que `real + simulado` se complete antes de liberar los marcos.
- Interfaz no bloqueante: cumplido con `select` (200 ms), `waitpid(WNOHANG)` y los comandos `e`, `v`, `l`, `t`, `q`.
- Validación de ejecutables: cumplido con `stat` + `S_ISREG` + `access(X_OK)` antes de abrir y ejecutar.

## 9. Conclusión

Los modos 1 a 4 ilustran los conceptos clásicos de paginación: marcos de tamaño fijo, bloques por proceso, first-fit, liberación con reasignación y visualización con colores ANSI. El modo 5 lleva la simulación al terreno real: el buffer de 1 MiB ya no es una idea abstracta sino memoria reservada con `calloc`, cada bloque del binario se lee con `pread` desde su offset y se escribe en el marco correspondiente, y el proceso hijo ejecuta de verdad el archivo con `execv` y sus argumentos.

La separación entre tiempo real y tiempo simulado es la parte más interesante: el hijo puede terminar en dos décimas de segundo, pero el simulador mantiene sus marcos ocupados hasta que transcurre el plazo `duración aleatoria`. `reapear_hijos` anota el tiempo real sin liberar memoria y `descargar_procesos` libera los marcos solo cuando se cumple `real + simulado`. El volcado hexadecimal del comando `v` cierra el círculo: permite comprobar que los bytes de la memoria del simulador son los del ejecutable, empezando por su cabecera `.ELF`.

## 10. Anexo A - Comandos usados

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-3 program-3.c
./program-3 3    # demo automática
./program-3 1    # crear proceso
./program-3 2    # liberar proceso
./program-3 4    # menú interactivo
./program-3 5 /bin/ls /bin/true       # carga real con binarios iniciales
./program-3 5 /bin/sleep 5            # carga real con argumentos
./program-3 5                         # modo 5 interactivo: e <ruta> [args], v <marco>, l, t, q

# Verificar si un archivo es ejecutable antes de lanzarlo
test -x /bin/ls && echo ejecutable
```

## 11. Bitácora de prompts

Prompts usados para llegar al resultado final:

| # | Prompt textual | ¿Sirve? | LLM / Agente |
|:-:|:-:|:-:|:-:|
| 1 | **"¿Cómo representar la memoria física en C para simular paginación?"** — Conduce al arreglo `int marcos[TOTAL_FRAMES]` donde `-1` es libre y cualquier otro valor es el PID. | Sí | Gemini |
| 2 | **"¿Cómo implementar la asignación first-fit en C?"** — Conduce a `asignar_memoria`, que recorre la memoria buscando el primer marco libre y omite los procesos con ruta real. | Sí | Gemini |
| 3 | **"¿Cómo manejar la liberación de un proceso y reasignar sus marcos a otros?"** — Conduce a `liberar_proceso`, que limpia marcos y bytes, desplaza la cola, reasigna y recarga los bloques pendientes de los binarios reales. | Sí | Gemini |
| 4 | **"¿Cómo mostrar el estado de la memoria con colores en terminal?"** — Conduce al uso de secuencias ANSI (`\033[32m` para verde, `\033[31m` para rojo, etc.). | Sí | Gemini |
| 5 | **"¿Cómo hacer que el programa reciba la opción por argumento en vez de un menú?"** — Conduce al uso de `argv[1]` con `atoi` y un `switch` en `main`. | Sí | Gemini |
| 6 | **"¿Cómo crear una demostración automática que muestre todo el ciclo de vida?"** — Conduce a `modo_auto`, que crea procesos, muestra estado, libera y repite con pausas. | Sí | Gemini |
| 7 | **"¿Cómo evitar problemas con scanf y el buffer de entrada?"** — Conduce al uso de `fgets` + `atoi` en lugar de `scanf` directo. | Sí | Gemini |
| 8 | **"¿Cómo validar PIDs duplicados y bloques inválidos antes de agregar un proceso?"** — Conduce a las validaciones en `agregar_proceso` que retornan códigos de error específicos. | Sí | Gemini |
| 9 | **"El programa 3 con fork debería poder mantener la simulación de procesos en ejecución durante un tiempo aleatorio en ms o s, y mientras ofrecer la interfaz al usuario para mientras 'ejecutar' otro binario de las rutas de archivos ejecutables (si es que es ejecutable)"** — Conduce al modo 5: `fork` + `execv` con argumentos, carga real de cada bloque con `open`/`pread` en un buffer de 1 MiB, medición con `clock_gettime`, proyección de `+t` simulado, descarga de marcos al cumplirse el plazo y menú no bloqueante con `select` y comando `v` para volcar marcos. | Sí | opencode |
