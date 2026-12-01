#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>
#include <pthread.h>
#include <unistd.h>
#include <dirent.h>

#define N_DEFECTO 130000000ULL
#define EDAD_MIN 1
#define EDAD_MAX 100
#define NUM_EDADES 101
#define MAX_HILOS 16

#define RESET  "\033[0m"
#define VERDE  "\033[32m"
#define AMARILLO "\033[33m"

typedef enum {
    FASE_PROMEDIO = 0,
    FASE_MODA,
    FASE_VARIANZA,
    FASE_MEDIANA,
    NUM_FASES
} Fase;

typedef struct {
    size_t frecuencia[NUM_EDADES];
} Histograma;

typedef struct {
    int id;
    uint8_t *datos;
    size_t inicio;
    size_t fin;
    Fase fase;
    long double suma;
    long double suma_cuad;
    Histograma histo;
    double tiempo;
} Tarea;

typedef struct {
    long double promedio;
    long double varianza;
    long double mediana;
    size_t moda;
    size_t frecuencia_moda;
} Resultados;

/*
 * ============================================================================
 *  NUCLEOS FISICOS DEL EQUIPO
 * ============================================================================
 *
 * Que cuenta esto y por que hace falta
 * ------------------------------------
 * La llamada al sistema que usa el programa para saber cuantas CPUs hay,
 *
 *     sysconf(_SC_NPROCESSORS_ONLN)
 *
 * devuelve el numero de CPU LOGICAS (los "procesadores" que el planificador
 * puede usar), NO el numero de nucleos fisicos. En un equipo con SMT (Simultaneous
 * Multi-Threading, aka Hyper-Threading) cada nucleo fisico expone DOS CPU
 * logicas, de modo que se puede ver el doble de nucleos reales.
 *
 * Ejemplo real (este equipo): un Ryzen 7 con SMT activo
 *
 *     nproc                              -> 16   (CPU logicas)
 *     lscpu | grep Core                  ->  8   (nucleos fisicos)
 *     cat /sys/devices/system/cpu/cpu0/topology/core_id   -> 0
 *     cat /sys/devices/system/cpu/cpu8/topology/core_id   -> 0
 *     cat /sys/devices/system/cpu/cpu8/topology/thread_siblings_list -> 0,8
 *
 * Es decir: las CPU 0 y 8 son las dos halves del MISMO nucleo fisico 0.
 *
 * De donde sale la informacion
 * ----------------------------
 * En Linux, sysfs expone la topologia de cada CPU en:
 *
 *     /sys/devices/system/cpu/cpuN/topology/core_id
 *
 * que contiene el indice del nucleo FISICO al que pertenece la CPU logica N.
 * Hay un archivo por CPU logica; contando los valores DISTINTOS se obtiene el
 * numero de nucleos fisicos (8 en el ejemplo).
 *
 * Lo que hace este programa con los datos
 * ---------------------------------------
 *  1. Abre /sys/devices/system/cpu con opendir().
 *  2. Recorre las entradas con readdir() y se queda solo con las que se
 *     llaman "cpu" seguido de digitos (cpu0, cpu1, ... cpu15). Se descartan
 *     "cpuidle", "cpufreq", "cpuidle" y el resto de entradas del directorio.
 *  3. Para cada CPU valida el numero con strtol() y exige que no sobre
 *     ningun caracter (asi "cpufreq" queda descartado).
 *  4. Construye la ruta .../cpuN/topology/core_id y lee el numero con
 *     fopen() + fscanf().
 *  5. Guarda el valor en un arreglo pequeno y cuenta solo los que NO estaban
 *     antes (comparacion lineal: son poche entradas, no compensa ordenar).
 *  6. Devuelve cuantos nucleos fisicos hay.
 *
 * Valores de retorno
 * ------------------
 *   > 0  numero de nucleos fisicos detectados.
 *   = 0  no se pudo determinar (sysfs ausente, por ejemplo en otro sistema
 *        operativo). En ese caso el programa NO muestra el dato: es mejor
 *        callar que inventar un numero.
 */
static int nucleos_fisicos(void) {
    static const char *raiz = "/sys/devices/system/cpu"; /* raiz del sysfs */
    char ruta[256];                       /* ruta completa al archivo core_id */
    int ids[MAX_HILOS * 4];               /* nucleos fisicos ya vistos */
    int total = 0;                        /* CPUs examinate (diagnostico) */
    int unicos = 0;                       /* nucleos fisicos distintos */
    int j;
    DIR *dir;
    struct dirent *entrada;

    dir = opendir(raiz);
    if (dir == NULL)
        return 0;                          /* sin sysfs: no hay dato */

    while ((entrada = readdir(dir)) != NULL && total < (int)(sizeof(ids) / sizeof(ids[0]))) {
        char *fin;                         /* puntero al final del numero leido */
        long valor;                        /* valor de core_id */
        int cpu;                           /* indice de la CPU logica */

        /* Solo interesan las entradas "cpu" + digitos (cpu0, cpu1, ...). */
        if (strncmp(entrada->d_name, "cpu", 3) != 0)
            continue;
        cpu = (int)strtol(entrada->d_name + 3, &fin, 10);
        if (fin == entrada->d_name + 3 || *fin != '\0')
            continue;                      /* "cpufreq", "cpuidle", ... no valen */

        /* Lee el indice del nucleo fisico de esta CPU logica. */
        snprintf(ruta, sizeof(ruta), "%s/cpu%d/topology/core_id", raiz, cpu);
        FILE *f = fopen(ruta, "r");
        if (f == NULL)
            continue;                      /* esa CPU no expone topologia */
        if (fscanf(f, "%ld", &valor) != 1)
            valor = cpu; /* sin core_id: cada CPU se cuenta aparte */
        fclose(f);

        /* cuenta el valor solo si es un nucleo fisico nuevo. */
        for (j = 0; j < unicos; j++) {
            if (ids[j] == (int)valor)
                break;
        }
        if (j == unicos)
            ids[unicos++] = (int)valor;
        total++;
    }
    closedir(dir);
    return unicos;
}

/* Instante actual en segundos (reloj monotonic) */
static double ahora(void) {
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static void uso(const char *prog) {
    fprintf(stderr,
            "Uso: %s [cantidad] [hilos]\n"
            "  cantidad por defecto: %llu edades\n"
            "  hilos por defecto: las CPU logicas disponibles (maximo %d)\n",
            prog, (unsigned long long)N_DEFECTO, MAX_HILOS);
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

/* -------------------------- version secuencial -------------------------- */

static long double promedio_secuencial(const uint8_t *datos, size_t n) {
    uint64_t suma = 0;
    size_t i;

    for (i = 0; i < n; i++)
        suma += datos[i];
    return (long double)suma / (long double)n;
}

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

/* -------------------------- version paralela --------------------------- */

/* Cada hilo procesa solo su rango y la fase indicada */
static void *trabajar(void *arg) {
    Tarea *t = (Tarea *)arg;
    size_t i;
    double inicio = ahora();

    t->suma = 0.0L;
    t->suma_cuad = 0.0L;
    memset(&t->histo, 0, sizeof(t->histo));

    for (i = t->inicio; i < t->fin; i++) {
        uint8_t edad = t->datos[i];
        switch (t->fase) {
            case FASE_PROMEDIO:
                t->suma += (long double)edad;
                break;
            case FASE_MODA:
            case FASE_MEDIANA:
                t->histo.frecuencia[edad]++;
                break;
            case FASE_VARIANZA:
                break;
            default:
                break;
        }
    }
    t->tiempo = ahora() - inicio;
    return NULL;
}

/* Fase de varianza: necesita el promedio ya calculado */
static void *trabajar_varianza(void *arg) {
    Tarea *t = (Tarea *)arg;
    size_t i;
    double inicio = ahora();

    t->suma_cuad = 0.0L;
    /* El promedio global se guarda temporalmente en t->suma */
    for (i = t->inicio; i < t->fin; i++) {
        long double d = (long double)t->datos[i] - t->suma;
        t->suma_cuad += d * d;
    }
    t->tiempo = ahora() - inicio;
    return NULL;
}

/* Lanza y espera los hilos de una fase; guarda el tiempo de cada uno */
static void ejecutar_fase(Tarea *tareas, int nhilos, Fase fase,
                          double tiempos[NUM_FASES][MAX_HILOS]) {
    pthread_t hilos[MAX_HILOS];
    int i;

    for (i = 0; i < nhilos; i++) {
        tareas[i].fase = fase;
        if (fase == FASE_VARIANZA)
            pthread_create(&hilos[i], NULL, trabajar_varianza, &tareas[i]);
        else
            pthread_create(&hilos[i], NULL, trabajar, &tareas[i]);
    }
    for (i = 0; i < nhilos; i++) {
        pthread_join(hilos[i], NULL);
        tiempos[fase][i] = tareas[i].tiempo;
    }
}

/* Reduce los histogramas parciales en uno solo */
static void reducir_histograma(const Tarea *tareas, int nhilos, Histograma *total) {
    int h, i;

    memset(total, 0, sizeof(*total));
    for (h = 0; h < nhilos; h++) {
        for (i = EDAD_MIN; i <= EDAD_MAX; i++)
            total->frecuencia[i] += tareas[h].histo.frecuencia[i];
    }
}

static long double reducir_suma(const Tarea *tareas, int nhilos, size_t n) {
    long double total = 0.0L;
    int i;

    for (i = 0; i < nhilos; i++)
        total += tareas[i].suma;
    return total / (long double)n;
}

static long double reducir_varianza(const Tarea *tareas, int nhilos, size_t n) {
    long double total = 0.0L;
    int i;

    for (i = 0; i < nhilos; i++)
        total += tareas[i].suma_cuad;
    return total / (long double)n;
}

static size_t reducir_moda(const Histograma *histo) {
    size_t mejor = EDAD_MIN;
    size_t frecuencia = 0;
    size_t i;

    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        if (histo->frecuencia[i] > frecuencia) {
            frecuencia = histo->frecuencia[i];
            mejor = i;
        }
    }
    return mejor;
}

static long double reducir_mediana(const Histograma *histo, size_t n) {
    size_t objetivo1 = (n + 1) / 2;
    size_t objetivo2 = (n + 2) / 2;
    size_t acumulado = 0;
    size_t i;
    long double v1 = -1.0L;
    long double v2 = -1.0L;

    for (i = EDAD_MIN; i <= EDAD_MAX; i++) {
        acumulado += histo->frecuencia[i];
        if (v1 < 0.0L && acumulado >= objetivo1)
            v1 = (long double)i;
        if (acumulado >= objetivo2) {
            v2 = (long double)i;
            break;
        }
    }
    return (v1 + v2) / 2.0L;
}

/* Frecuencia de la moda calculada a partir del histograma reducido */
static size_t frecuencia_de_moda(const Histograma *histo, size_t moda) {
    return histo->frecuencia[moda];
}

/* Imprime la tabla de tiempos por hilo y fase */
static void imprimir_tiempos(const double tiempos[NUM_FASES][MAX_HILOS], int nhilos) {
    const char *nombres[NUM_FASES] = { "Promedio", "Moda", "Varianza", "Mediana" };
    int f, i;

    printf("\n%-8s", "Hilo");
    for (f = 0; f < NUM_FASES; f++)
        printf(" %10s", nombres[f]);
    printf("\n------------------------------------------------------------\n");

    for (i = 0; i < nhilos; i++) {
        printf("%-8d", i);
        for (f = 0; f < NUM_FASES; f++)
            printf(" %10.4f", tiempos[f][i]);
        printf("\n");
    }
}

/* Compara ambos resultados y devuelve 1 si coinciden */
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

int main(int argc, char **argv) {
    size_t n = (size_t)N_DEFECTO;
    size_t nhilos_tmp;
    int nhilos;
    int nucleos;
    uint8_t *datos;
    Tarea tareas[MAX_HILOS];
    double tiempos[NUM_FASES][MAX_HILOS];
    double inicio, generacion, t_sec, t_par;
    long double tamanio;
    Resultados sec, par;
    Histograma histo;
    int i;

    nhilos = (int)sysconf(_SC_NPROCESSORS_ONLN);
    if (nhilos < 1)
        nhilos = 1;
    if (nhilos > MAX_HILOS)
        nhilos = MAX_HILOS;

    if (argc > 3) {
        uso(argv[0]);
        return 1;
    }
    if (argc >= 2 && !leer_numero(argv[1], &n)) {
        fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
        uso(argv[0]);
        return 1;
    }
    if (argc == 3 && !leer_numero(argv[2], &nhilos_tmp)) {
        fprintf(stderr, "Numero de hilos invalido: %s\n", argv[2]);
        uso(argv[0]);
        return 1;
    }
    if (argc == 3) {
        if (nhilos_tmp < 1 || nhilos_tmp > MAX_HILOS) {
            fprintf(stderr, "Los hilos deben estar entre 1 y %d\n", MAX_HILOS);
            return 1;
        }
        nhilos = (int)nhilos_tmp;
    }

    if (n > SIZE_MAX / sizeof(*datos)) {
        fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
        return 1;
    }

    datos = (uint8_t *)malloc(n * sizeof(*datos));
    if (datos == NULL) {
        perror("malloc");
        return 1;
    }

    srand((unsigned)time(NULL));
    printf("=== PROGRAMA 8: ESTADISTICOS PARALELOS CON HILOS ===\n\n");
    printf("Cantidad de edades : %zu\n", n);
    printf("Rango de edades    : %d a %d\n", EDAD_MIN, EDAD_MAX);
    printf("Hilos              : %d\n", nhilos);
    printf("CPU logicas        : %d\n", (int)sysconf(_SC_NPROCESSORS_ONLN));
    nucleos = nucleos_fisicos();
    if (nucleos > 0) {
        printf("Nucleos fisicos    : %d", nucleos);
        if (nucleos < nhilos)
            printf(" (SMT x%d)", nhilos / nucleos);
        printf("\n");
    }
    tamanio = (long double)(n * sizeof(*datos)) / (1024.0L * 1024.0L);
    printf("Memoria del arreglo: %.2Lf MiB\n\n", tamanio);

    inicio = ahora();
    generar_edades(datos, n);
    generacion = ahora() - inicio;
    printf("Generacion         : %.4f s\n", generacion);

    /* ------------------------ secuencial ------------------------ */
    inicio = ahora();
    sec.promedio = promedio_secuencial(datos, n);
    moda_secuencial(datos, n, &sec.moda, &sec.frecuencia_moda);
    sec.varianza = varianza_secuencial(datos, n, sec.promedio);
    sec.mediana = mediana_secuencial(datos, n);
    t_sec = ahora() - inicio;

    printf("\n--- RESULTADOS SECUENCIALES ---\n");
    printf("Promedio           : %.6Lf\n", sec.promedio);
    printf("Moda               : %zu (frecuencia %zu)\n", sec.moda, sec.frecuencia_moda);
    printf("Varianza           : %.6Lf\n", sec.varianza);
    printf("Mediana            : %.6Lf\n", sec.mediana);
    printf("Tiempo secuencial  : %.4f s\n", t_sec);

    /* ------------------------- paralelo ------------------------- */
    for (i = 0; i < nhilos; i++) {
        size_t inicio_rango = (n / (size_t)nhilos) * (size_t)i +
                              (size_t)i * (n % (size_t)nhilos) / (size_t)nhilos;
        size_t fin_rango = (n / (size_t)nhilos) * (size_t)(i + 1) +
                           (size_t)(i + 1) * (n % (size_t)nhilos) / (size_t)nhilos;
        tareas[i].id = i;
        tareas[i].datos = datos;
        tareas[i].inicio = inicio_rango;
        tareas[i].fin = fin_rango;
        tareas[i].tiempo = 0.0;
    }

    inicio = ahora();

    ejecutar_fase(tareas, nhilos, FASE_PROMEDIO, tiempos);
    par.promedio = reducir_suma(tareas, nhilos, n);

    ejecutar_fase(tareas, nhilos, FASE_MODA, tiempos);
    reducir_histograma(tareas, nhilos, &histo);
    par.moda = reducir_moda(&histo);
    par.frecuencia_moda = frecuencia_de_moda(&histo, par.moda);

    for (i = 0; i < nhilos; i++)
        tareas[i].suma = par.promedio; /* el promedio global para la varianza */
    ejecutar_fase(tareas, nhilos, FASE_VARIANZA, tiempos);
    par.varianza = reducir_varianza(tareas, nhilos, n);

    ejecutar_fase(tareas, nhilos, FASE_MEDIANA, tiempos);
    reducir_histograma(tareas, nhilos, &histo);
    par.mediana = reducir_mediana(&histo, n);

    t_par = ahora() - inicio;

    printf("\n--- RESULTADOS PARALELOS ---\n");
    printf("Promedio           : %.6Lf\n", par.promedio);
    printf("Moda               : %zu (frecuencia %zu)\n", par.moda, par.frecuencia_moda);
    printf("Varianza           : %.6Lf\n", par.varianza);
    printf("Mediana            : %.6Lf\n", par.mediana);
    printf("Tiempo paralelo    : %.4f s\n", t_par);

    imprimir_tiempos(tiempos, nhilos);

    printf("\n--- COMPARACION ---\n");
    printf("Secuencial         : %.4f s\n", t_sec);
    printf("Paralelo           : %.4f s\n", t_par);
    if (t_par > 0.0)
        printf("Aceleracion        : %.2fx %s\n", t_sec / t_par,
               t_sec / t_par > 1.0 ? VERDE "(mas rapido)" RESET : AMARILLO "(mas lento)" RESET);
    printf("Resultados         : %s\n",
           coinciden(&sec, &par) ? VERDE "coinciden" RESET : AMARILLO "difieren" RESET);

    free(datos);
    return 0;
}
