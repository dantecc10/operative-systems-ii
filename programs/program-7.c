#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <time.h>

#define N_DEFECTO 130000000ULL
#define EDAD_MIN 1
#define EDAD_MAX 100
#define NUM_EDADES 101

typedef struct
{
    size_t frecuencia;
    size_t cantidad;
    int valores[NUM_EDADES];
} Moda;

static double ahora(void)
{
    struct timespec ts;

    if (clock_gettime(CLOCK_MONOTONIC, &ts) != 0)
        return 0.0;

    return (double)ts.tv_sec + (double)ts.tv_nsec / 1000000000.0;
}

static void uso(const char *prog)
{
    fprintf(stderr,
            "Uso: %s [cantidad]\n"
            "  cantidad por defecto: %llu edades\n"
            "  rango de edades: %d a %d\n",
            prog, (unsigned long long)N_DEFECTO, EDAD_MIN, EDAD_MAX);
}

static int leer_cantidad(const char *texto, size_t *cantidad)
{
    char *fin = NULL;
    unsigned long long valor;

    valor = strtoull(texto, &fin, 10);
    if (fin == texto || *fin != '\0' || valor == 0 || texto[0] == '-' ||
        valor > (unsigned long long)SIZE_MAX)
        return 0;

    *cantidad = (size_t)valor;
    return 1;
}

static void generar_edades(uint8_t *datos, size_t n)
{
    size_t i;

    for (i = 0; i < n; i++)
        datos[i] = (uint8_t)((rand() % (EDAD_MAX - EDAD_MIN + 1)) + EDAD_MIN);
}

static long double calcular_promedio(const uint8_t *datos, size_t n)
{
    uint64_t suma = 0;
    size_t i;

    for (i = 0; i < n; i++)
        suma += datos[i];

    return (long double)suma / (long double)n;
}

static void calcular_moda(const uint8_t *datos, size_t n, Moda *moda)
{
    size_t histograma[NUM_EDADES];
    size_t i;
    size_t maximo = 0;

    memset(histograma, 0, sizeof(histograma));

    for (i = 0; i < n; i++)
        histograma[datos[i]]++;

    for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
    {
        if (histograma[i] > maximo)
            maximo = histograma[i];
    }

    moda->frecuencia = maximo;
    moda->cantidad = 0;

    for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
    {
        if (histograma[i] == maximo)
        {
            if (moda->cantidad < NUM_EDADES)
                moda->valores[moda->cantidad] = (int)i;
            moda->cantidad++;
        }
    }
}

static long double calcular_varianza(const uint8_t *datos, size_t n,
                                     long double promedio)
{
    long double suma = 0.0L;
    size_t i;

    for (i = 0; i < n; i++)
    {
        long double diferencia = (long double)datos[i] - promedio;
        suma += diferencia * diferencia;
    }

    return suma / (long double)n;
}

static long double calcular_mediana(const uint8_t *datos, size_t n)
{
    size_t histograma[NUM_EDADES];
    size_t objetivo1 = (n + 1) / 2;
    size_t objetivo2 = (n + 2) / 2;
    size_t acumulado = 0;
    size_t i;
    int valor1 = -1;
    int valor2 = -1;

    memset(histograma, 0, sizeof(histograma));

    for (i = 0; i < n; i++)
        histograma[datos[i]]++;

    for (i = (size_t)EDAD_MIN; i <= (size_t)EDAD_MAX; i++)
    {
        acumulado += histograma[i];

        if (valor1 < 0 && acumulado >= objetivo1)
            valor1 = (int)i;

        if (acumulado >= objetivo2)
        {
            valor2 = (int)i;
            break;
        }
    }

    if (valor1 < 0 || valor2 < 0)
        return 0.0L;

    return ((long double)valor1 + (long double)valor2) / 2.0L;
}

static void imprimir_moda(const Moda *moda)
{
    size_t i;
    size_t limite = moda->cantidad;

    if (limite > 10)
        limite = 10;

    printf("Moda                  : ");

    for (i = 0; i < limite; i++)
        printf("%s%d", (i == 0) ? "" : ", ", moda->valores[i]);

    if (moda->cantidad > limite)
        printf(", ...");

    printf(" (frecuencia %zu", moda->frecuencia);

    if (moda->cantidad > 1)
        printf(", %zu valores empatados", moda->cantidad);

    printf(")\n");
}

int main(int argc, char **argv)
{
    size_t n = (size_t)N_DEFECTO;
    uint8_t *datos;
    long double promedio;
    long double varianza;
    long double mediana;
    Moda moda;
    double inicio;
    double t_generacion;
    double t_promedio;
    double t_moda;
    double t_varianza;
    double t_mediana;
    double t_total;

    if (argc > 2)
    {
        uso(argv[0]);
        return 1;
    }

    if (argc == 2 && !leer_cantidad(argv[1], &n))
    {
        fprintf(stderr, "Cantidad invalida: %s\n", argv[1]);
        uso(argv[0]);
        return 1;
    }

    if (n > SIZE_MAX / sizeof(*datos))
    {
        fprintf(stderr, "La cantidad solicitada no cabe en memoria.\n");
        return 1;
    }

    datos = (uint8_t *)malloc(n * sizeof(*datos));
    if (datos == NULL)
    {
        perror("malloc");
        return 1;
    }

    srand((unsigned)time(NULL));

    printf("=== PROGRAMA 7: ESTADISTICOS SECUENCIALES ===\n\n");
    printf("Cantidad de edades    : %zu\n", n);
    printf("Rango de edades       : %d a %d\n", EDAD_MIN, EDAD_MAX);
    printf("Memoria del arreglo   : %.2f MB\n",
           (double)(n * sizeof(*datos)) / (1024.0 * 1024.0));

    inicio = ahora();

    t_generacion = ahora();
    generar_edades(datos, n);
    t_generacion = ahora() - t_generacion;

    t_promedio = ahora();
    promedio = calcular_promedio(datos, n);
    t_promedio = ahora() - t_promedio;

    t_moda = ahora();
    calcular_moda(datos, n, &moda);
    t_moda = ahora() - t_moda;

    t_varianza = ahora();
    varianza = calcular_varianza(datos, n, promedio);
    t_varianza = ahora() - t_varianza;

    t_mediana = ahora();
    mediana = calcular_mediana(datos, n);
    t_mediana = ahora() - t_mediana;

    t_total = ahora() - inicio;

    printf("\n--- RESULTADOS ---\n");
    printf("Promedio              : %.6Lf\n", promedio);
    imprimir_moda(&moda);
    printf("Varianza              : %.6Lf\n", varianza);
    printf("Mediana               : %.6Lf\n", mediana);

    printf("\n--- TIEMPOS ---\n");
    printf("Generacion            : %.6f s\n", t_generacion);
    printf("Promedio              : %.6f s\n", t_promedio);
    printf("Moda                  : %.6f s\n", t_moda);
    printf("Varianza              : %.6f s\n", t_varianza);
    printf("Mediana               : %.6f s\n", t_mediana);
    printf("Total                 : %.6f s\n", t_total);

    free(datos);
    return 0;
}
