/*
 * Programa 11 - Nodo 2: servicio de moda.
 * Histograma de 101 entradas para edades 1 a 100; empate gana el menor.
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

int *
moda_1_svc(datos_req *argp, struct svc_req *rqstp)
{
	static int resultado;
	uint64_t histograma[TAM_HISTOGRAMA] = {0};
	int cantidad = argp->cantidad;

	(void)rqstp;
	printf("Servicio moda: cantidad=%d semilla=%d\n",
	       cantidad, argp->semilla);
	fflush(stdout);

	if (cantidad <= 0) {
		resultado = 0;
		return &resultado;
	}

	srand((unsigned int)argp->semilla);
	for (int i = 0; i < cantidad; i++) {
		histograma[rand() % MAX_EDAD + 1]++;
	}

	/* Se recorre en orden ascendente y solo se cambia con cuenta mayor. */
	uint64_t mejor_cuenta = histograma[1];
	int mejor_valor = 0;
	for (int valor = 1; valor <= MAX_EDAD; valor++) {
		if (histograma[valor] > mejor_cuenta) {
			mejor_cuenta = histograma[valor];
			mejor_valor = valor;
		}
	}

	resultado = mejor_valor;
	return &resultado;
}

/* Despachador propio: este proceso registra solo MODA_PROG. */
static void
despachar_moda(struct svc_req *rqstp, SVCXPRT *transp)
{
	datos_req argumento;

	switch (rqstp->rq_proc) {
	case NULLPROC:
		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
		return;
	case moda:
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

	int *respuesta = moda_1_svc(&argumento, rqstp);
	if (respuesta != NULL &&
	    !svc_sendreply(transp, (xdrproc_t)xdr_int, (caddr_t)respuesta)) {
		svcerr_systemerr(transp);
	}
	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
	                  (caddr_t)&argumento)) {
		fprintf(stderr, "Moda: no se pudieron liberar los argumentos\n");
		exit(EXIT_FAILURE);
	}
}

int
main(void)
{
	SVCXPRT *transp;

	(void)pmap_unset(MODA_PROG, MODA_VER);

	transp = svcudp_create(RPC_ANYSOCK);
	if (transp == NULL) {
		fprintf(stderr, "Moda: no se pudo crear el transporte UDP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, MODA_PROG, MODA_VER,
	                  despachar_moda, IPPROTO_UDP)) {
		fprintf(stderr, "Moda: fallo el registro UDP\n");
		exit(EXIT_FAILURE);
	}

	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
	if (transp == NULL) {
		fprintf(stderr, "Moda: no se pudo crear el transporte TCP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, MODA_PROG, MODA_VER,
	                  despachar_moda, IPPROTO_TCP)) {
		fprintf(stderr, "Moda: fallo el registro TCP\n");
		exit(EXIT_FAILURE);
	}

	printf("Moda lista: programa 0x%08x version %d\n",
	       (unsigned int)MODA_PROG, MODA_VER);
	fflush(stdout);
	svc_run();
	fprintf(stderr, "Moda: svc_run finalizo\n");
	return EXIT_FAILURE;
}
