/*
 * Programa 11 - Nodo 3: servicio de varianza poblacional.
 * Dos pasadas sobre el mismo dataset: media y suma de cuadrados.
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
varianza_1_svc(datos_req *argp, struct svc_req *rqstp)
{
	static double resultado;
	int cantidad = argp->cantidad;

	(void)rqstp;
	printf("Servicio varianza: cantidad=%d semilla=%d\n",
	       cantidad, argp->semilla);
	fflush(stdout);

	if (cantidad <= 0) {
		resultado = 0.0;
		return &resultado;
	}

	/* Primera pasada: suma exacta en uint64 y media en long double. */
	uint64_t suma = 0;
	srand((unsigned int)argp->semilla);
	for (int i = 0; i < cantidad; i++) {
		suma += (uint64_t)(rand() % MAX_EDAD + 1);
	}
	long double media = (long double)suma / (long double)cantidad;

	/* Segunda pasada: misma semilla, acumula x^2. */
	long double suma_cuadrados = 0.0L;
	srand((unsigned int)argp->semilla);
	for (int i = 0; i < cantidad; i++) {
		long double x = (long double)(rand() % MAX_EDAD + 1);
		suma_cuadrados += x * x;
	}

	/* Var(X) = E[X^2] - E[X]^2 (varianza poblacional, division entre n). */
	long double var_calculada = suma_cuadrados / (long double)cantidad -
	                            media * media;
	if (var_calculada < 0.0L && var_calculada > -1.0e-9L) {
		var_calculada = 0.0L; /* redondeo de punto flotante */
	}
	resultado = (double)var_calculada;
	return &resultado;
}

/* Despachador propio: este proceso registra solo VARIANZA_PROG. */
static void
despachar_varianza(struct svc_req *rqstp, SVCXPRT *transp)
{
	datos_req argumento;

	switch (rqstp->rq_proc) {
	case NULLPROC:
		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
		return;
	case varianza:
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

	double *respuesta = varianza_1_svc(&argumento, rqstp);
	if (respuesta != NULL &&
	    !svc_sendreply(transp, (xdrproc_t)xdr_double, (caddr_t)respuesta)) {
		svcerr_systemerr(transp);
	}
	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
	                  (caddr_t)&argumento)) {
		fprintf(stderr, "Varianza: no se pudieron liberar los argumentos\n");
		exit(EXIT_FAILURE);
	}
}

int
main(void)
{
	SVCXPRT *transp;

	(void)pmap_unset(VARIANZA_PROG, VARIANZA_VER);

	transp = svcudp_create(RPC_ANYSOCK);
	if (transp == NULL) {
		fprintf(stderr, "Varianza: no se pudo crear el transporte UDP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, VARIANZA_PROG, VARIANZA_VER,
	                  despachar_varianza, IPPROTO_UDP)) {
		fprintf(stderr, "Varianza: fallo el registro UDP\n");
		exit(EXIT_FAILURE);
	}

	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
	if (transp == NULL) {
		fprintf(stderr, "Varianza: no se pudo crear el transporte TCP\n");
		exit(EXIT_FAILURE);
	}
	if (!svc_register(transp, VARIANZA_PROG, VARIANZA_VER,
	                  despachar_varianza, IPPROTO_TCP)) {
		fprintf(stderr, "Varianza: fallo el registro TCP\n");
		exit(EXIT_FAILURE);
	}

	printf("Varianza lista: programa 0x%08x version %d\n",
	       (unsigned int)VARIANZA_PROG, VARIANZA_VER);
	fflush(stdout);
	svc_run();
	fprintf(stderr, "Varianza: svc_run finalizo\n");
	return EXIT_FAILURE;
}
