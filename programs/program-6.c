#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>

#define TAM_RUTA 4096
#define TAM_LINEA 8192
#define BYTES_CONTENIDO 256
#define MAX_BLOQUES_MOSTRAR 24

typedef struct
{
    unsigned long inicio;
    unsigned long fin;
    char permisos[5];
    unsigned long offset;
    char ruta[TAM_RUTA];
} Mapeo;

static size_t memoria_fisica(void)
{
    long paginas = sysconf(_SC_PHYS_PAGES);
    long pagina = sysconf(_SC_PAGE_SIZE);

    if (paginas < 1 || pagina < 1)
        return 0;

    return (size_t)paginas * (size_t)pagina;
}

static int se_puede(size_t tamano)
{
    void *p;

    if (tamano == 0)
        return 0;

    p = malloc(tamano);
    if (p == NULL)
        return 0;

    free(p);
    return 1;
}

static size_t buscar_maximo(size_t tope)
{
    size_t lo;
    size_t hi;
    size_t mid;

    if (tope == SIZE_MAX)
    {
        size_t n = 1;

        while (1)
        {
            if (se_puede(n))
            {
                if (n > SIZE_MAX / 2)
                {
                    lo = n;
                    hi = SIZE_MAX;
                    break;
                }
                n *= 2;
            }
            else
            {
                lo = n / 2;
                hi = n;
                break;
            }
        }
    }
    else
    {
        lo = 0;
        hi = tope;
    }

    while (lo < hi)
    {
        mid = lo + (hi - lo + 1) / 2;

        if (se_puede(mid))
            lo = mid;
        else
            hi = mid - 1;
    }

    return lo;
}

static void uso(const char *prog)
{
    fprintf(stderr,
            "Uso: %s [PID]\n"
            "  Sin PID se analiza el proceso actual.\n"
            "  PID debe ser visible en /proc/PID/maps.\n",
            prog);
}

static int leer_pid(const char *texto, pid_t *pid)
{
    char *fin = NULL;
    long valor;

    valor = strtol(texto, &fin, 10);
    if (fin == texto || *fin != '\0' || valor <= 0 || valor > INT_MAX)
        return 0;

    *pid = (pid_t)valor;
    return 1;
}

static void recortar_ruta(char *ruta)
{
    char *inicio = ruta;
    char *deleted;
    size_t largo;

    while (*inicio == ' ' || *inicio == '\t')
        inicio++;

    if (inicio != ruta)
        memmove(ruta, inicio, strlen(inicio) + 1);

    largo = strlen(ruta);
    while (largo > 0 &&
           (ruta[largo - 1] == ' ' || ruta[largo - 1] == '\t' ||
            ruta[largo - 1] == '\r'))
        ruta[--largo] = '\0';

    deleted = strstr(ruta, " (deleted)");
    if (deleted != NULL)
        *deleted = '\0';
}

static int leer_mapeo_ejecutable(pid_t pid, Mapeo *salida)
{
    char ruta[TAM_RUTA];
    char linea[TAM_LINEA];
    FILE *f;

    snprintf(ruta, sizeof(ruta), "/proc/%ld/maps", (long)pid);
    f = fopen(ruta, "r");
    if (f == NULL)
    {
        perror(ruta);
        return 0;
    }

    while (fgets(linea, sizeof(linea), f) != NULL)
    {
        Mapeo m;
        int campos;

        memset(&m, 0, sizeof(m));
        campos = sscanf(linea, "%lx-%lx %4s %lx %*s %*s %4095[^\n]",
                        &m.inicio, &m.fin, m.permisos, &m.offset, m.ruta);
        if (campos < 4)
            continue;

        recortar_ruta(m.ruta);

        if (m.permisos[2] == 'x' && m.ruta[0] == '/')
        {
            *salida = m;
            fclose(f);
            return 1;
        }
    }

    fclose(f);
    return 0;
}

static void mostrar_contenido(const unsigned char *datos, size_t cantidad)
{
    size_t i;

    for (i = 0; i < cantidad; i += 16)
    {
        size_t j;

        printf("  %08zx  ", i);
        for (j = 0; j < 16; j++)
        {
            if (i + j < cantidad)
                printf("%02x ", datos[i + j]);
            else
                printf("   ");
        }

        printf(" |");
        for (j = 0; j < 16 && i + j < cantidad; j++)
        {
            unsigned char c = datos[i + j];
            putchar((c >= 32 && c < 127) ? c : '.');
        }
        printf("|\n");
    }
}

static size_t cargar_bloques(const char *ruta, unsigned char *buffer,
                             size_t capacidad, size_t pagina)
{
    FILE *f;
    size_t bloque = 0;
    size_t usado = 0;

    f = fopen(ruta, "rb");
    if (f == NULL)
    {
        perror(ruta);
        return 0;
    }

    while (usado < capacidad)
    {
        size_t a_leer = pagina;
        size_t leido;

        if (a_leer > capacidad - usado)
            a_leer = capacidad - usado;

        leido = fread(buffer + usado, 1, a_leer, f);
        if (leido == 0)
            break;

        if (bloque < MAX_BLOQUES_MOSTRAR)
        {
            printf("  Bloque %3zu: offset %10zu  bytes %8zu  buffer %p\n",
                   bloque, usado, leido, (void *)(buffer + usado));
        }
        else if (bloque == MAX_BLOQUES_MOSTRAR)
        {
            printf("  ... bloques restantes omitidos en pantalla ...\n");
        }

        usado += leido;
        bloque++;

        if (leido < a_leer)
            break;
    }

    fclose(f);
    return bloque;
}

int main(int argc, char **argv)
{
    pid_t pid = getpid();
    long pagina_larga;
    size_t pagina;
    Mapeo mapeo;
    struct stat st;
    size_t total_bloques;
    size_t tope;
    size_t buffer_tam;
    unsigned char *buffer;
    size_t bloques;
    size_t a_mostrar;

    if (argc > 2)
    {
        uso(argv[0]);
        return 1;
    }

    if (argc == 2 && !leer_pid(argv[1], &pid))
    {
        fprintf(stderr, "PID invalido: %s\n", argv[1]);
        uso(argv[0]);
        return 1;
    }

    pagina_larga = sysconf(_SC_PAGESIZE);
    if (pagina_larga < 1)
        pagina_larga = 4096;
    pagina = (size_t)pagina_larga;

    printf("=== PROGRAMA 6: BUFFER, PAGINAS Y /proc/PID ===\n\n");
    printf("PID analizado        : %ld\n", (long)pid);
    printf("Tamano de pagina     : %zu bytes\n", pagina);
    printf("Memoria fisica       : %zu bytes\n", memoria_fisica());

    if (!leer_mapeo_ejecutable(pid, &mapeo))
    {
        fprintf(stderr, "No se encontro un mapeo ejecutable con archivo en /proc/%ld/maps\n",
                (long)pid);
        return 1;
    }

    printf("Rango de direcciones : 0x%lx - 0x%lx\n", mapeo.inicio, mapeo.fin);
    printf("Tamano del rango     : %lu bytes\n", mapeo.fin - mapeo.inicio);
    printf("Permisos             : %s\n", mapeo.permisos);
    printf("Offset en el archivo : 0x%lx\n", mapeo.offset);
    printf("Archivo mapeado      : %s\n", mapeo.ruta);

    if (stat(mapeo.ruta, &st) != 0)
    {
        perror(mapeo.ruta);
        return 1;
    }

    if (!S_ISREG(st.st_mode) || st.st_size <= 0)
    {
        fprintf(stderr, "El mapeo no corresponde a un archivo regular con contenido.\n");
        return 1;
    }

    total_bloques = (size_t)((st.st_size + (off_t)pagina - 1) / (off_t)pagina);

    printf("Tamano del archivo   : %lld bytes\n", (long long)st.st_size);
    printf("Bloques del archivo  : %zu bloques de %zu bytes\n",
           total_bloques, pagina);

    printf("\nCalculando el buffer maximo con malloc...\n");
    fflush(stdout);

    tope = memoria_fisica();
    buffer_tam = buscar_maximo(tope);
    if (buffer_tam == 0)
    {
        fprintf(stderr, "No se pudo reservar memoria.\n");
        return 1;
    }

    buffer = (unsigned char *)malloc(buffer_tam);
    if (buffer == NULL)
    {
        perror("malloc");
        return 1;
    }

    printf("Buffer reservado     : %zu bytes (%.2f GiB) en %p\n",
           buffer_tam, (double)buffer_tam / (1024.0 * 1024.0 * 1024.0),
           (void *)buffer);

    printf("\nCopiando el archivo bloque por bloque al buffer...\n");
    bloques = cargar_bloques(mapeo.ruta, buffer, buffer_tam, pagina);

    printf("\nBloques cargados     : %zu de %zu\n", bloques, total_bloques);
    if ((uintmax_t)st.st_size > (uintmax_t)buffer_tam)
        printf("Estado               : carga parcial por limite del buffer\n");
    else
        printf("Estado               : archivo completo dentro del buffer\n");

    a_mostrar = (size_t)st.st_size;
    if (a_mostrar > BYTES_CONTENIDO)
        a_mostrar = BYTES_CONTENIDO;

    printf("\nPrimeros %zu bytes del contenido de %s:\n", a_mostrar, mapeo.ruta);
    mostrar_contenido(buffer, a_mostrar);

    free(buffer);
    return 0;
}
