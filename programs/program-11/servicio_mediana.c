/*
 * Programa 11 - Nodo 4: servicio de mediana.
 * Histograma acumulativo con objetivos (n+1)/2 y (n+2)/2.
 */
#include "estadisticos.h"
#include <netinet/in.h>
#include <rpc/pmap_clnt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Edades de 1 a 100; la entrada 0 del histograma queda sin uso. */
#define MAX_EDAD 100
#define TAM_HISTOGRAMA (MAX_EDAD + 1)

double *
mediana_1_svc(datos_req *argp, struct svc_req *rqstp)
{
	static double resultado;
	uint64_t histograma[TAM_HISTOGRAMA] = {0};
	int cantidad = argp->cantidad;

	(void)rqstp;
	printf("Servicio mediana: cantidad=%d semilla=%d\n",
	       cantidad, argp->semilla);
	fflush(stdout);

	if (cantidad <= 0) {
		resultado = 0.0;
		return &resultado;
	}

	srand((unsigned int)argp->semilla);
	for (int i = 0; i < cantidad; i++) {
		histograma[rand() % MAX_EDAD + 1]++;
	}

	/* Objetivos 1-indexados: para n par son n/2 y n/2+1. */
	int objetivo1 = (cantidad + 1) / 2;
	int objetivo2 = (cantidad + 2) / 2;
	uint64_t acumulado = 0;
	int valor1 = -1;
	int valor2 = -1;

	for (int valor = 1; valor <= MAX_EDAD; valor++) {
		acumulado += histograma[valor];
		if (valor1 < 0 && acumulado >= (uint64_t)objetivo1) {
			valor1 = valor;
		}
		if (valor2 < 0 && acumulado >= (uint64_t)objetivo2) {
			valor2 = valor;
		}
		if (valor1 >= 0 && valor2 >= 0) {
			break;
		}
	}

	resultado = ((double)valor1 + (double)valor2) / 2.0;
	return &resultado;
}

/* Despachador propio: este proceso registra solo MEDIANA_PROG. */
static void
despachar_mediana(struct svc_req *rqstp, SVCXPRT *transp)
{
	datos_req argumento;

	switch (rqstp->rq_proc) {
	case NULLPROC:
		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
		return;
	case mediana:
		break;
	default:
		svcerr_noproc(transp);
		return;
	}

	memset(&argumento, 0, sizeof(argumento));
	if (!svc_getargs(transp, (xdrproc_t)xdr_datos_req,
	                 (caddr_t)&argumento)) {
		svcerr_decode(transp);
		return;
	}

	double *respuesta = mediana_1_svc(&argumento, rqstp);
	if (respuesta != NULL &&
	    !svc_sendreply(transp, (xdrproc_t)xdr_double, (caddr_t)respuesta)) {
		svcerr_systemerr(transp);
	}
	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
	                  (caddr_t)&argumento)) {
		fprintf(stderr, "Mediana: no se pudieron liberar los argumentos\n");
		exit(EXIT_FAILURE);
	}
}

int
main(void)
{
	SVCXPRT *transp;

	(void)pmap_unset(MEDIANA_PROG, MEDIANA_VER);

	transp = svcudp_create(RPC_ANYSOCK);
	if (transp == NULL) {
		fprintf(stderr, "Mediana: no se pudo crear el transporte UDP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, MEDIANA_PROG, MEDIANA_VER,
	                  despachar_mediana, IPPROTO_UDP)) {
		fprintf(stderr, "Mediana: fallo el registro UDP\n");
		exit(EXIT_FAILURE);
	}

	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
	if (transp == NULL) {
		fprintf(stderr, "Mediana: no se pudo crear el transporte TCP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, MEDIANA_PROG, MEDIANA_VER,
	                  despachar_mediana, IPPROTO_TCP)) {
		fprintf(stderr, "Mediana: fallo el registro TCP\n");
		exit(EXIT_FAILURE);
	}

	printf("Mediana lista: programa 0x%08x version %d\n",
	       (unsigned int)MEDIANA_PROG, MEDIANA_VER);
	fflush(stdout);
	svc_run();
	fprintf(stderr, "Mediana: svc_run finalizo\n");
	return EXIT_FAILURE;
}
