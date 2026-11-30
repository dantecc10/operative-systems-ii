/*
 * Programa 11 - Nodo 1: servicio de promedio.
 * Genera el mismo dataset que los otros tres nodos usando srand(semilla).
 */
#include "estadisticos.h"
#include <netinet/in.h>
#include <rpc/pmap_clnt.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* Edades de 1 a 100: rand() % 100 + 1, igual que en los programas 7, 8 y 9. */
#define MAX_EDAD 100

double *
promedio_1_svc(datos_req *argp, struct svc_req *rqstp)
{
	static double resultado;
	uint64_t suma = 0;
	int cantidad = argp->cantidad;

	(void)rqstp;
	printf("Servicio promedio: cantidad=%d semilla=%d\n",
	       cantidad, argp->semilla);
	fflush(stdout);

	if (cantidad <= 0) {
		resultado = 0.0;
		return &resultado;
	}

	srand((unsigned int)argp->semilla);
	for (int i = 0; i < cantidad; i++) {
		suma += (uint64_t)(rand() % MAX_EDAD + 1);
	}

	/* uint64 evita el desbordamiento de int al sumar 100000 valores. */
	resultado = (double)suma / (double)cantidad;
	return &resultado;
}

/* Despachador propio: este proceso registra solo PROMEDIO_PROG. */
static void
despachar_promedio(struct svc_req *rqstp, SVCXPRT *transp)
{
	datos_req argumento;

	switch (rqstp->rq_proc) {
	case NULLPROC:
		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
		return;
	case promedio:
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

	double *respuesta = promedio_1_svc(&argumento, rqstp);
	if (respuesta != NULL &&
	    !svc_sendreply(transp, (xdrproc_t)xdr_double, (caddr_t)respuesta)) {
		svcerr_systemerr(transp);
	}
	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
	                  (caddr_t)&argumento)) {
		fprintf(stderr, "Promedio: no se pudieron liberar los argumentos\n");
		exit(EXIT_FAILURE);
	}
}

int
main(void)
{
	SVCXPRT *transp;

	(void)pmap_unset(PROMEDIO_PROG, PROMEDIO_VER);

	transp = svcudp_create(RPC_ANYSOCK);
	if (transp == NULL) {
		fprintf(stderr, "Promedio: no se pudo crear el transporte UDP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, PROMEDIO_PROG, PROMEDIO_VER,
	                  despachar_promedio, IPPROTO_UDP)) {
		fprintf(stderr, "Promedio: fallo el registro UDP\n");
		exit(EXIT_FAILURE);
	}

	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
	if (transp == NULL) {
		fprintf(stderr, "Promedio: no se pudo crear el transporte TCP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, PROMEDIO_PROG, PROMEDIO_VER,
	                  despachar_promedio, IPPROTO_TCP)) {
		fprintf(stderr, "Promedio: fallo el registro TCP\n");
		exit(EXIT_FAILURE);
	}

	printf("Promedio listo: programa 0x%08x version %d\n",
	       (unsigned int)PROMEDIO_PROG, PROMEDIO_VER);
	fflush(stdout);
	svc_run();
	fprintf(stderr, "Promedio: svc_run finalizo\n");
	return EXIT_FAILURE;
}
