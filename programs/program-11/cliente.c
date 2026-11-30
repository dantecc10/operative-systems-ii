/*
 * Programa 11 - Cliente de los cuatro servicios estadisticos.
 * Uso: ./cliente cantidad semilla
 */
#include "estadisticos.h"
#include <limits.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#define HOST "127.0.0.1"
#define NUM_SERVICIOS 4

/* Convierte un argumento a entero positivo; devuelve 1 si es valido. */
static int
parsear_entero(const char *texto, int *destino)
{
	char *fin = NULL;
	long valor = strtol(texto, &fin, 10);

	if (fin == texto || *fin != '\0' || valor < 1 || valor > INT_MAX) {
		return 0;
	}
	*destino = (int)valor;
	return 1;
}

/* Diferencia entre dos instantes CLOCK_MONOTONIC, en segundos. */
static double
tiempo_transcurrido(struct timespec inicio, struct timespec fin)
{
	return (double)(fin.tv_sec - inicio.tv_sec) +
	       (double)(fin.tv_nsec - inicio.tv_nsec) / 1000000000.0;
}

int
main(int argc, char *argv[])
{
	int cantidad;
	int semilla;
	CLIENT *clientes[NUM_SERVICIOS];
	const char *nombres[NUM_SERVICIOS] = {
		"promedio", "moda", "varianza", "mediana"
	};
	int respondieron = 0;
	int estado = EXIT_SUCCESS;
	struct timespec inicio;
	struct timespec fin;

	if (argc != 3) {
		fprintf(stderr, "Uso: %s cantidad semilla\n", argv[0]);
		return EXIT_FAILURE;
	}
	if (!parsear_entero(argv[1], &cantidad) ||
	    !parsear_entero(argv[2], &semilla)) {
		fprintf(stderr, "cantidad y semilla deben ser enteros positivos\n");
		return EXIT_FAILURE;
	}

	/* Los cuatro programas viven en el mismo rpcbind; cambia el prognum. */
	clientes[0] = clnt_create(HOST, PROMEDIO_PROG, PROMEDIO_VER, "udp");
	clientes[1] = clnt_create(HOST, MODA_PROG, MODA_VER, "udp");
	clientes[2] = clnt_create(HOST, VARIANZA_PROG, VARIANZA_VER, "udp");
	clientes[3] = clnt_create(HOST, MEDIANA_PROG, MEDIANA_VER, "udp");

	for (int i = 0; i < NUM_SERVICIOS; i++) {
		if (clientes[i] == NULL) {
			clnt_pcreateerror(nombres[i]);
			for (int j = 0; j < i; j++) {
				clnt_destroy(clientes[j]);
			}
			return EXIT_FAILURE;
		}
	}

	datos_req peticion;
	peticion.cantidad = cantidad;
	peticion.semilla = semilla;

	printf("Dataset compartido: cantidad=%d semilla=%d (edades 1 a 100)\n\n",
	       cantidad, semilla);

	clock_gettime(CLOCK_MONOTONIC, &inicio);
	double *r_promedio = promedio_1(&peticion, clientes[0]);
	clock_gettime(CLOCK_MONOTONIC, &fin);
	if (r_promedio == NULL) {
		clnt_perror(clientes[0], "promedio_1");
	} else {
		printf("Promedio : %14.6f   %.6f s\n",
		       *r_promedio, tiempo_transcurrido(inicio, fin));
		respondieron++;
	}

	clock_gettime(CLOCK_MONOTONIC, &inicio);
	int *r_moda = moda_1(&peticion, clientes[1]);
	clock_gettime(CLOCK_MONOTONIC, &fin);
	if (r_moda == NULL) {
		clnt_perror(clientes[1], "moda_1");
	} else {
		printf("Moda     : %14d   %.6f s\n",
		       *r_moda, tiempo_transcurrido(inicio, fin));
		respondieron++;
	}

	clock_gettime(CLOCK_MONOTONIC, &inicio);
	double *r_varianza = varianza_1(&peticion, clientes[2]);
	clock_gettime(CLOCK_MONOTONIC, &fin);
	if (r_varianza == NULL) {
		clnt_perror(clientes[2], "varianza_1");
	} else {
		printf("Varianza : %14.6f   %.6f s\n",
		       *r_varianza, tiempo_transcurrido(inicio, fin));
		respondieron++;
	}

	clock_gettime(CLOCK_MONOTONIC, &inicio);
	double *r_mediana = mediana_1(&peticion, clientes[3]);
	clock_gettime(CLOCK_MONOTONIC, &fin);
	if (r_mediana == NULL) {
		clnt_perror(clientes[3], "mediana_1");
	} else {
		printf("Mediana  : %14.6f   %.6f s\n",
		       *r_mediana, tiempo_transcurrido(inicio, fin));
		respondieron++;
	}

	if (respondieron == NUM_SERVICIOS) {
		printf("\nVerificacion: los cuatro servidores respondieron\n");
	} else {
		fprintf(stderr, "\nVerificacion: solo %d de %d servidores respondieron\n",
		        respondieron, NUM_SERVICIOS);
		estado = EXIT_FAILURE;
	}

	for (int i = 0; i < NUM_SERVICIOS; i++) {
		clnt_destroy(clientes[i]);
	}
	return estado;
}
