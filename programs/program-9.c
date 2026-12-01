#define _GNU_SOURCE
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <sched.h>
#include <unistd.h>
#include <dirent.h>

#define N_DEFECTO 130000000ULL
#define EDAD_MIN 1
#define EDAD_MAX 100
#define NUM_EDADES 101
#define NUM_METRICAS 4

typedef enum {
    MET_PROMEDIO = 0,
    MET_MODA,
    MET_VARIANZA,
    MET_MEDIANA
} Metrica;

typedef struct {
    long double promedio;
    size_t moda;
    size_t frecuencia_moda;
    long double varianza;
    long double mediana;
} Resultados;

typedef struct {
    int id;
    Metrica metrica;
    int nucleo;
    int nucleo_real;
    int nucleo_fisico;
    uint8_t *datos;
    size_t n;
    long double promedio_base;
    uint64_t suma;
    size_t histo[NUM_EDADES];
    long double suma_cuad;
    long double resultado;
    size_t frecuencia_resultado;
    double tiempo;
} Tarea;

/* Nombre legible de cada metrica */
static const char *nombre_metrica(Metrica m) {
    switch (m) {
        case MET_PROMEDIO: return "Promedio";
        case MET_MODA:     return "Moda";
        case MET_VARIANZA: return "Varianza";
        case MET_MEDIANA:  return "Mediana";
        default:           return "?";
    }
}

/* Instante actual en segundos con reloj monotonico */
static double ahora(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

/* Ayuda de uso del programa */
static void uso(const char *prog) {
    fprintf(stderr,
            "Uso: %s [cantidad]\n"
            "  cantidad por defecto: %llu edades\n",
            prog, (unsigned long long)N_DEFECTO);
}

/* Parsea un numero entero positivo */
static int leer_numero(const char *texto, size_t *valor) {
    char *fin = NULL;
    unsigned long long numero;

    numero = strtoull(texto, &fin, 10);
    if (fin == texto || *fin != '\0' || numero == 0 || texto[0] == '-' ||
        numero > (unsigned long long)SIZE_MAX)
        return 0;
    *valor = (size_t)numero;
    return 1;
}

/* Genera edades aleatorias entre EDAD_MIN y EDAD_MAX */
static void generar_edades(uint8_t *datos, size_t n) {
    size_t i;

    for (i = 0; i < n; i++)
        datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
}

/* -------------------------- parte secuencial -------------------------- */

/* Media aritmetica usando una suma de 64 bits */
static long double promedio_secuencial(const uint8_t *datos, size_t n) {
    uint64_t suma = 0;
    size_t i;

    for (i = 0; i < n; i++)
        suma += datos[i];
    return (long double)suma / (long double)n;
}

/* Edad mas frecuente; en empate gana la menor */
static void moda_secuencial(const uint8_t *datos, size_t n,
                            size_t *moda, size_t *frecuencia) {
    size_t histo[NUM_EDADES];
    size_t i;

    memset(histo, 0, sizeof(histo));
    for (i = 0; i < n; i++)
        histo[datos[i]]++;
    *moda = EDAD_MIN;
    *frecuencia = 0;
    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        if (histo[i] > *frecuencia) {
            *frecuencia = histo[i];
            *moda = i;
        }
    }
}

/* Varianza poblacional a partir del promedio ya calculado */
static long double varianza_secuencial(const uint8_t *datos, size_t n,
                                       long double promedio) {
    long double suma = 0.0L;
    size_t i;

    for (i = 0; i < n; i++) {
        long double d = (long double)datos[i] - promedio;
        suma += d * d;
    }
    return suma / (long double)n;
}

/* Mediana obtenida del histograma acumulado */
static long double mediana_secuencial(const uint8_t *datos, size_t n) {
    size_t histo[NUM_EDADES];
    size_t objetivo1 = (n + 1) / 2;
    size_t objetivo2 = (n + 2) / 2;
    size_t acumulado = 0;
    size_t i;
    long double v1 = -1.0L;
    long double v2 = -1.0L;

    memset(histo, 0, sizeof(histo));
    for (i = 0; i < n; i++)
        histo[datos[i]]++;
    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        acumulado += histo[i];
        if (v1 < 0.0L && acumulado >= objetivo1)
            v1 = (long double)i;
        if (acumulado >= objetivo2) {
            v2 = (long double)i;
            break;
        }
    }
    return (v1 + v2) / 2.0L;
}

/* -------------------------- parte paralela --------------------------- */

/*
 * ============================================================================
 *  NUCLEO FISICO DE UNA CPU LOGICA
 * ============================================================================
 *
 * sched_getcpu() devuelve la CPU LOGICA en la que se esta ejecutando el
 * hilo, no el nucleo fisico. Con SMT (Simultaneous Multi-Threading) dos CPU
 * logicas pueden pertenecer al MISMO nucleo fisico, de modo que "el hilo 0 y
 * el hilo 8" estan en un solo nucleo de hardware.
 *
 * En Linux la topologia se publica en sysfs:
 *
 *     /sys/devices/system/cpu/cpuN/topology/core_id
 *
 * donde N es el indice de la CPU LOGICA y el contenido es el indice del
 * nucleo FISICO. Ejemplo en este equipo (8 nucleos, SMT x2):
 *
 *     cpu0  -> core_id 0        (y su hermano SMT es la cpu8)
 *     cpu8  -> core_id 0
 *     cpu15 -> core_id 7
 *
 * Con este dato el programa puede demostrar que los cuatro hilos fijados
 * (CPU logicas 0..3) quedaron en cuatro nucleos FISICOS distintos y no en
 * hermanos SMT del mismo.
 *
 * Valor de retorno
 * ----------------
 *   >= 0  indice del nucleo fisico.
 *   = -1  no se pudo determinar (sysfs ausente o la CPU no expone topologia).
 */
static int nucleo_fisico_de(int cpu_logica) {
    char ruta[256];
    int valor = -1;
    FILE *f;

    snprintf(ruta, sizeof(ruta), "/sys/devices/system/cpu/cpu%d/topology/core_id",
             cpu_logica);
    f = fopen(ruta, "r");
    if (f == NULL)
        return -1;
    if (fscanf(f, "%d", &valor) != 1)
        valor = -1;
    fclose(f);
    return valor;
}

/*
 * ============================================================================
 *  CUANTOS NUCLEOS FISICOS TIENE EL EQUIPO
 * ============================================================================
 *
 * sysconf(_SC_NPROCESSORS_ONLN) devuelve las CPU LOGICAS disponibles (16 en
 * este equipo), que no son los nucleos fisicos (8): con SMT cada nucleo
 * publica dos hilos de hardware.
 *
 * Para obtener los nucleos reales se recorre /sys/devices/system/cpu y se lee
 * el core_id de cada CPU logica; contando los valores DISTINTOS se obtiene el
 * numero de nucleos fisicos.
 *
 * Pasos:
 *  1. opendir() sobre /sys/devices/system/cpu.
 *  2. readdir() y filtro de las entradas "cpu" + digitos (cpu0, cpu1, ...).
 *     Se descartan cpufreq, cpuidle y demas.
 *  3. strtol() valida que tras "cpu" solo haya digitos.
 *  4. Se lee topology/core_id de esa CPU (nucleo_fisico_de()).
 *  5. Si la CPU no expone core_id, se usa su propio indice como valor unico
 *     (caso conservador: se cuentan como nucleos distintos).
 *  6. Se cuentan los valores distintos (comparacion lineal: son pocas CPUs).
 *
 * Devuelve 0 si el sysfs no esta disponible; en ese caso el programa no
 * muestra el dato en lugar de suponer un numero.
 */
static int nucleos_fisicos(void) {
    static const char *raiz = "/sys/devices/system/cpu";
    char ruta[256];
    int ids[CPU_SETSIZE];
    int unicos = 0;
    int j;
    DIR *dir;
    struct dirent *entrada;

    dir = opendir(raiz);
    if (dir == NULL)
        return 0;

    while ((entrada = readdir(dir)) != NULL && unicos < (int)(sizeof(ids) / sizeof(ids[0]))) {
        char *fin;
        long valor;
        int cpu;

        /* Solo las entradas "cpu" + digitos. */
        if (strncmp(entrada->d_name, "cpu", 3) != 0)
            continue;
        cpu = (int)strtol(entrada->d_name + 3, &fin, 10);
        if (fin == entrada->d_name + 3 || *fin != '\0')
            continue;

        /* Nucleo fisico de esta CPU logica (si el sysfs lo publica). */
        snprintf(ruta, sizeof(ruta), "%s/cpu%d/topology/core_id", raiz, cpu);
        int fisico = nucleo_fisico_de(cpu);
        valor = (fisico >= 0) ? fisico : cpu;

        for (j = 0; j < unicos; j++) {
            if (ids[j] == (int)valor)
                break;
        }
        if (j == unicos)
            ids[unicos++] = (int)valor;
    }
    closedir(dir);
    return unicos;
}

/*
 * Cada hilo calcula una sola metrica sobre todos los datos.
 * Antes de trabajar se fija al nucleo indicado con pthread_setaffinity_np.
 */
static void *hilo_metrica(void *arg) {
    Tarea *t = (Tarea *)arg;
    cpu_set_t cpuset;
    size_t i;
    double inicio;

    CPU_ZERO(&cpuset);
    CPU_SET(t->nucleo, &cpuset);
    if (pthread_setaffinity_np(pthread_self(), sizeof(cpu_set_t), &cpuset) != 0)
        fprintf(stderr, "Aviso: no se pudo fijar el hilo %d al nucleo %d\n",
                t->id, t->nucleo);
    t->nucleo_real = sched_getcpu();
    t->nucleo_fisico = nucleo_fisico_de(t->nucleo_real);

    inicio = ahora();
    t->suma = 0;
    t->suma_cuad = 0.0L;
    memset(t->histo, 0, sizeof(t->histo));

    for (i = 0; i < t->n; i++) {
        uint8_t edad = t->datos[i];

        switch (t->metrica) {
            case MET_PROMEDIO:
                t->suma += edad;
                break;
            case MET_MODA:
            case MET_MEDIANA:
                t->histo[edad]++;
                break;
            case MET_VARIANZA: {
                long double d = (long double)edad - t->promedio_base;
                t->suma_cuad += d * d;
                break;
            }
            default:
                break;
        }
    }

    /* El resultado final se calcula en main durante la reduccion */
    t->tiempo = ahora() - inicio;
    return NULL;
}

/* Reduce los resultados parciales de los cuatro hilos en main */
static void reducir_resultados(Tarea tareas[NUM_METRICAS], size_t n,
                               Resultados *par) {
    size_t histo[NUM_EDADES];
    size_t acumulado = 0;
    size_t objetivo1 = (n + 1) / 2;
    size_t objetivo2 = (n + 2) / 2;
    size_t frecuencia = 0;
    size_t i;
    long double v1 = -1.0L;
    long double v2 = -1.0L;

    memset(histo, 0, sizeof(histo));
    memset(par, 0, sizeof(*par));

    par->promedio = (long double)tareas[MET_PROMEDIO].suma / (long double)n;
    par->varianza = tareas[MET_VARIANZA].suma_cuad / (long double)n;

    /*
     * Los hilos de moda y mediana recorren todos los datos y construyen
     * cada uno su histograma completo. main toma el del hilo de la moda
     * como histograma reducido; el otro es una copia redundante.
     */
    memcpy(histo, tareas[MET_MODA].histo, sizeof(histo));

    /* La moda recorre el histograma completo; en empate gana la menor edad */
    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        if (histo[i] > frecuencia) {
            frecuencia = histo[i];
            par->moda = i;
        }
    }
    par->frecuencia_moda = frecuencia;

    /* La mediana se detiene al alcanzar la mitad de los datos */
    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        acumulado += histo[i];
        if (v1 < 0.0L && acumulado >= objetivo1)
            v1 = (long double)i;
        if (acumulado >= objetivo2) {
            v2 = (long double)i;
            break;
        }
    }
    par->mediana = (v1 + v2) / 2.0L;

    /* Valores que se muestran en la tabla de hilos */
    tareas[MET_PROMEDIO].resultado = par->promedio;
    tareas[MET_MODA].resultado = (long double)par->moda;
    tareas[MET_MODA].frecuencia_resultado = par->frecuencia_moda;
    tareas[MET_VARIANZA].resultado = par->varianza;
    tareas[MET_MEDIANA].resultado = par->mediana;
}

/* Compara los resultados secuenciales y paralelos */
static int coinciden(const Resultados *a, const Resultados *b) {
    long double d1 = a->promedio - b->promedio;
    long double d2 = a->varianza - b->varianza;
    long double d3 = a->mediana - b->mediana;

    if (d1 < 0.0L) d1 = -d1;
    if (d2 < 0.0L) d2 = -d2;
    if (d3 < 0.0L) d3 = -d3;
    return d1 < 0.000001L && d2 < 0.000001L && d3 < 0.000001L &&
           a->moda == b->moda && a->frecuencia_moda == b->frecuencia_moda;
}

/* Imprime la tabla de hilos con nucleo asignado, real, resultado y tiempo */
static void imprimir_tabla(const Tarea tareas[NUM_METRICAS]) {
    char resultado[32];
    int i;

    printf("\n%-6s %-10s %-14s %-11s %-13s %-14s %10s\n",
           "Hilo", "Metrica", "CPU logica", "CPU real", "Nucleo fisico",
           "Resultado", "Tiempo(s)");
    printf("--------------------------------------------------------------------------\n");
    for (i = 0; i < NUM_METRICAS; i++) {
        if (tareas[i].metrica == MET_MODA)
            snprintf(resultado, sizeof(resultado), "%d (f=%zu)",
                     (int)tareas[i].resultado, tareas[i].frecuencia_resultado);
        else
            snprintf(resultado, sizeof(resultado), "%.6Lf", tareas[i].resultado);
        if (tareas[i].nucleo_fisico >= 0)
            printf("%-6d %-10s %-14d %-11d %-13d %-14s %10.4f\n",
                   tareas[i].id, nombre_metrica(tareas[i].metrica),
                   tareas[i].nucleo, tareas[i].nucleo_real, tareas[i].nucleo_fisico,
                   resultado, tareas[i].tiempo);
        else
            printf("%-6d %-10s %-14d %-11d %-13s %-14s %10.4f\n",
                   tareas[i].id, nombre_metrica(tareas[i].metrica),
                   tareas[i].nucleo, tareas[i].nucleo_real, "n/d",
                   resultado, tareas[i].tiempo);
    }
}

/* Imprime los cuatro valores de un conjunto de resultados */
static void imprimir_resultados(const Resultados *r, const char *titulo) {
    printf("\n--- %s ---\n", titulo);
    printf("Promedio           : %.6Lf\n", r->promedio);
    printf("Moda               : %zu (frecuencia %zu)\n", r->moda, r->frecuencia_moda);
    printf("Varianza           : %.6Lf\n", r->varianza);
    printf("Mediana            : %.6Lf\n", r->mediana);
}

int main(int argc, char **argv) {
    size_t n = (size_t)N_DEFECTO;
    uint8_t *datos;
    Tarea tareas[NUM_METRICAS];
    pthread_t hilos[NUM_METRICAS];
    Resultados sec, par;
    double t_metrica[NUM_METRICAS];
    double inicio, generacion, t_sec, t_par;
    long cores = 0;
    int nucleos;
    int fisicos;
    int i, creados = 0;
    const char *nombres[NUM_METRICAS] = { "Promedio", "Moda", "Varianza", "Mediana" };

    if (argc > 2) {
        uso(argv[0]);
        return 1;
    }
    if (argc == 2 && !leer_numero(argv[1], &n)) {
        fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
        uso(argv[0]);
        return 1;
    }
    if (n > SIZE_MAX / sizeof(*datos)) {
        fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
        return 1;
    }

    cores = sysconf(_SC_NPROCESSORS_ONLN);
    nucleos = (cores > 0) ? (int)cores : 1;
    if (nucleos > CPU_SETSIZE)
        nucleos = CPU_SETSIZE;
    if (nucleos < NUM_METRICAS)
        printf("AVISO: solo hay %d CPU logicas; se asignan round-robin a 4 hilos.\n",
               nucleos);
    fisicos = nucleos_fisicos();

    datos = (uint8_t *)malloc(n * sizeof(*datos));
    if (datos == NULL) {
        perror("malloc");
        return 1;
    }

    srand((unsigned)time(NULL));
    printf("=== PROGRAMA 9: UN HILO POR NUCLEO Y UNA METRICA POR HILO ===\n\n");
    printf("Cantidad de edades : %zu\n", n);
    printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
    printf("CPU logicas        : %d\n", (int)cores);
    printf("Nucleos fisicos    : %d\n", fisicos);
    printf("Hilos creados      : %d\n", NUM_METRICAS);
    printf("Memoria del arreglo: %.2f MiB\n\n",
           (double)n * sizeof(*datos) / (1024.0 * 1024.0));

    inicio = ahora();
    generar_edades(datos, n);
    generacion = ahora() - inicio;
    printf("Generacion         : %.4f s\n", generacion);

    /* ------------------------ secuencial ------------------------ */
    inicio = ahora();
    sec.promedio = promedio_secuencial(datos, n);
    t_metrica[0] = ahora() - inicio;

    inicio = ahora();
    moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
    t_metrica[1] = ahora() - inicio;

    inicio = ahora();
    sec.varianza = varianza_secuencial(datos, n, sec.promedio);
    t_metrica[2] = ahora() - inicio;

    inicio = ahora();
    sec.mediana = mediana_secuencial(datos, n);
    t_metrica[3] = ahora() - inicio;

    t_sec = t_metrica[0] + t_metrica[1] + t_metrica[2] + t_metrica[3];
    imprimir_resultados(&sec, "RESUMEN SECUENCIAL");
    printf("\n%-10s %12s %12s\n", "Metrica", "Tiempo(s)", "Porcentaje");
    printf("--------------------------------------\n");
    for (i = 0; i < NUM_METRICAS; i++)
        printf("%-10s %12.4f %11.2f%%\n", nombres[i], t_metrica[i],
               t_sec > 0.0 ? 100.0 * t_metrica[i] / t_sec : 0.0);
    printf("Total secuencial   : %.4f s\n", t_sec);

    /* ------------------------- paralelo ------------------------- */
    for (i = 0; i < NUM_METRICAS; i++) {
        tareas[i].id = i;
        tareas[i].metrica = (Metrica)i;
        tareas[i].nucleo = i % nucleos;
        tareas[i].nucleo_real = -1;
        tareas[i].datos = datos;
        tareas[i].n = n;
        tareas[i].promedio_base = sec.promedio;
        tareas[i].suma = 0;
        tareas[i].suma_cuad = 0.0L;
        tareas[i].resultado = 0.0L;
        tareas[i].frecuencia_resultado = 0;
        tareas[i].tiempo = 0.0;
        memset(tareas[i].histo, 0, sizeof(tareas[i].histo));
    }

    inicio = ahora();
    for (i = 0; i < NUM_METRICAS; i++) {
        if (pthread_create(&hilos[i], NULL, hilo_metrica, &tareas[i]) != 0) {
            fprintf(stderr, "Error: no se pudo crear el hilo %d\n", i);
            break;
        }
        creados++;
    }
    for (i = 0; i < creados; i++)
        pthread_join(hilos[i], NULL);
    t_par = ahora() - inicio;

    if (creados != NUM_METRICAS) {
        free(datos);
        return 1;
    }

    reducir_resultados(tareas, n, &par);
    imprimir_resultados(&par, "RESUMEN PARALELO");
    printf("Tiempo paralelo    : %.4f s\n", t_par);
    imprimir_tabla(tareas);

    printf("\n--- COMPARACION Y VERIFICACION ---\n");
    printf("Tiempo secuencial  : %.4f s\n", t_sec);
    printf("Tiempo paralelo    : %.4f s\n", t_par);
    printf("Tiempo paralelo    : %.2f%% del secuencial\n",
           t_sec > 0.0 ? 100.0 * t_par / t_sec : 0.0);
    if (t_par > 0.0)
        printf("Aceleracion        : %.2fx\n", t_sec / t_par);
    printf("Resultados         : %s\n",
           coinciden(&sec, &par) ? "coinciden" : "difieren");

    free(datos);
    return 0;
}
