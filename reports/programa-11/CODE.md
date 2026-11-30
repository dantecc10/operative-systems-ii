# Programa 11 — Codigo y referencia de funciones

Este documento es autonomo. Los bloques numerados son copia exacta de las fuentes de `programs/program-11/`; el prefijo `NNNN | ` es solo numeracion anadida. Al eliminarlo se recupera el archivo original.

## 1. Codigo completo

### `programs/program-11/estadisticos.x`

```c
   1 | /*
   2 |  * Programa 11: estadisticos distribuidos con cuatro programas RPC.
   3 |  * Cada programa calcula una metrica distinta sobre el MISMO dataset,
   4 |  * regenerado en cada servidor con srand(semilla).
   5 |  */
   6 | struct datos_req {
   7 | 	int cantidad;
   8 | 	int semilla;
   9 | };
  10 | 
  11 | program PROMEDIO_PROG {
  12 | 	version PROMEDIO_VER {
  13 | 		double promedio(datos_req) = 1;
  14 | 	} = 1;
  15 | } = 0x20000011;
  16 | 
  17 | program MODA_PROG {
  18 | 	version MODA_VER {
  19 | 		int moda(datos_req) = 1;
  20 | 	} = 1;
  21 | } = 0x20000012;
  22 | 
  23 | program VARIANZA_PROG {
  24 | 	version VARIANZA_VER {
  25 | 		double varianza(datos_req) = 1;
  26 | 	} = 1;
  27 | } = 0x20000013;
  28 | 
  29 | program MEDIANA_PROG {
  30 | 	version MEDIANA_VER {
  31 | 		double mediana(datos_req) = 1;
  32 | 	} = 1;
  33 | } = 0x20000014;
```

### `programs/program-11/servicio_promedio.c`

```c
   1 | /*
   2 |  * Programa 11 - Nodo 1: servicio de promedio.
   3 |  * Genera el mismo dataset que los otros tres nodos usando srand(semilla).
   4 |  */
   5 | #include "estadisticos.h"
   6 | #include <netinet/in.h>
   7 | #include <rpc/pmap_clnt.h>
   8 | #include <stdint.h>
   9 | #include <stdio.h>
  10 | #include <stdlib.h>
  11 | #include <string.h>
  12 | 
  13 | /* Edades de 1 a 100: rand() % 100 + 1, igual que en los programas 7, 8 y 9. */
  14 | #define MAX_EDAD 100
  15 | 
  16 | double *
  17 | promedio_1_svc(datos_req *argp, struct svc_req *rqstp)
  18 | {
  19 | 	static double resultado;
  20 | 	uint64_t suma = 0;
  21 | 	int cantidad = argp->cantidad;
  22 | 
  23 | 	(void)rqstp;
  24 | 	printf("Servicio promedio: cantidad=%d semilla=%d\n",
  25 | 	       cantidad, argp->semilla);
  26 | 	fflush(stdout);
  27 | 
  28 | 	if (cantidad <= 0) {
  29 | 		resultado = 0.0;
  30 | 		return &resultado;
  31 | 	}
  32 | 
  33 | 	srand((unsigned int)argp->semilla);
  34 | 	for (int i = 0; i < cantidad; i++) {
  35 | 		suma += (uint64_t)(rand() % MAX_EDAD + 1);
  36 | 	}
  37 | 
  38 | 	/* uint64 evita el desbordamiento de int al sumar 100000 valores. */
  39 | 	resultado = (double)suma / (double)cantidad;
  40 | 	return &resultado;
  41 | }
  42 | 
  43 | /* Despachador propio: este proceso registra solo PROMEDIO_PROG. */
  44 | static void
  45 | despachar_promedio(struct svc_req *rqstp, SVCXPRT *transp)
  46 | {
  47 | 	datos_req argumento;
  48 | 
  49 | 	switch (rqstp->rq_proc) {
  50 | 	case NULLPROC:
  51 | 		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
  52 | 		return;
  53 | 	case promedio:
  54 | 		break;
  55 | 	default:
  56 | 		svcerr_noproc(transp);
  57 | 		return;
  58 | 	}
  59 | 
  60 | 	memset(&argumento, 0, sizeof(argumento));
  61 | 	if (!svc_getargs(transp, (xdrproc_t)xdr_datos_req,
  62 | 	                 (caddr_t)&argumento)) {
  63 | 		svcerr_decode(transp);
  64 | 		return;
  65 | 	}
  66 | 
  67 | 	double *respuesta = promedio_1_svc(&argumento, rqstp);
  68 | 	if (respuesta != NULL &&
  69 | 	    !svc_sendreply(transp, (xdrproc_t)xdr_double, (caddr_t)respuesta)) {
  70 | 		svcerr_systemerr(transp);
  71 | 	}
  72 | 	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
  73 | 	                  (caddr_t)&argumento)) {
  74 | 		fprintf(stderr, "Promedio: no se pudieron liberar los argumentos\n");
  75 | 		exit(EXIT_FAILURE);
  76 | 	}
  77 | }
  78 | 
  79 | int
  80 | main(void)
  81 | {
  82 | 	SVCXPRT *transp;
  83 | 
  84 | 	(void)pmap_unset(PROMEDIO_PROG, PROMEDIO_VER);
  85 | 
  86 | 	transp = svcudp_create(RPC_ANYSOCK);
  87 | 	if (transp == NULL) {
  88 | 		fprintf(stderr, "Promedio: no se pudo crear el transporte UDP\n");
  89 | 		exit(EXIT_FAILURE);
  90 | 	}
  91 | 	if (!svc_register(transp, PROMEDIO_PROG, PROMEDIO_VER,
  92 | 	                  despachar_promedio, IPPROTO_UDP)) {
  93 | 		fprintf(stderr, "Promedio: fallo el registro UDP\n");
  94 | 		exit(EXIT_FAILURE);
  95 | 	}
  96 | 
  97 | 	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
  98 | 	if (transp == NULL) {
  99 | 		fprintf(stderr, "Promedio: no se pudo crear el transporte TCP\n");
 100 | 		exit(EXIT_FAILURE);
 101 | 	}
 102 | 	if (!svc_register(transp, PROMEDIO_PROG, PROMEDIO_VER,
 103 | 	                  despachar_promedio, IPPROTO_TCP)) {
 104 | 		fprintf(stderr, "Promedio: fallo el registro TCP\n");
 105 | 		exit(EXIT_FAILURE);
 106 | 	}
 107 | 
 108 | 	printf("Promedio listo: programa 0x%08x version %d\n",
 109 | 	       (unsigned int)PROMEDIO_PROG, PROMEDIO_VER);
 110 | 	fflush(stdout);
 111 | 	svc_run();
 112 | 	fprintf(stderr, "Promedio: svc_run finalizo\n");
 113 | 	return EXIT_FAILURE;
 114 | }
```

### `programs/program-11/servicio_moda.c`

```c
   1 | /*
   2 |  * Programa 11 - Nodo 2: servicio de moda.
   3 |  * Histograma de 101 entradas para edades 1 a 100; empate gana el menor.
   4 |  */
   5 | #include "estadisticos.h"
   6 | #include <netinet/in.h>
   7 | #include <rpc/pmap_clnt.h>
   8 | #include <stdint.h>
   9 | #include <stdio.h>
  10 | #include <stdlib.h>
  11 | #include <string.h>
  12 | 
  13 | /* Edades de 1 a 100; la entrada 0 del histograma queda sin uso. */
  14 | #define MAX_EDAD 100
  15 | #define TAM_HISTOGRAMA (MAX_EDAD + 1)
  16 | 
  17 | int *
  18 | moda_1_svc(datos_req *argp, struct svc_req *rqstp)
  19 | {
  20 | 	static int resultado;
  21 | 	uint64_t histograma[TAM_HISTOGRAMA] = {0};
  22 | 	int cantidad = argp->cantidad;
  23 | 
  24 | 	(void)rqstp;
  25 | 	printf("Servicio moda: cantidad=%d semilla=%d\n",
  26 | 	       cantidad, argp->semilla);
  27 | 	fflush(stdout);
  28 | 
  29 | 	if (cantidad <= 0) {
  30 | 		resultado = 0;
  31 | 		return &resultado;
  32 | 	}
  33 | 
  34 | 	srand((unsigned int)argp->semilla);
  35 | 	for (int i = 0; i < cantidad; i++) {
  36 | 		histograma[rand() % MAX_EDAD + 1]++;
  37 | 	}
  38 | 
  39 | 	/* Se recorre en orden ascendente y solo se cambia con cuenta mayor. */
  40 | 	uint64_t mejor_cuenta = histograma[1];
  41 | 	int mejor_valor = 0;
  42 | 	for (int valor = 1; valor <= MAX_EDAD; valor++) {
  43 | 		if (histograma[valor] > mejor_cuenta) {
  44 | 			mejor_cuenta = histograma[valor];
  45 | 			mejor_valor = valor;
  46 | 		}
  47 | 	}
  48 | 
  49 | 	resultado = mejor_valor;
  50 | 	return &resultado;
  51 | }
  52 | 
  53 | /* Despachador propio: este proceso registra solo MODA_PROG. */
  54 | static void
  55 | despachar_moda(struct svc_req *rqstp, SVCXPRT *transp)
  56 | {
  57 | 	datos_req argumento;
  58 | 
  59 | 	switch (rqstp->rq_proc) {
  60 | 	case NULLPROC:
  61 | 		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
  62 | 		return;
  63 | 	case moda:
  64 | 		break;
  65 | 	default:
  66 | 		svcerr_noproc(transp);
  67 | 		return;
  68 | 	}
  69 | 
  70 | 	memset(&argumento, 0, sizeof(argumento));
  71 | 	if (!svc_getargs(transp, (xdrproc_t)xdr_datos_req,
  72 | 	                 (caddr_t)&argumento)) {
  73 | 		svcerr_decode(transp);
  74 | 		return;
  75 | 	}
  76 | 
  77 | 	int *respuesta = moda_1_svc(&argumento, rqstp);
  78 | 	if (respuesta != NULL &&
  79 | 	    !svc_sendreply(transp, (xdrproc_t)xdr_int, (caddr_t)respuesta)) {
  80 | 		svcerr_systemerr(transp);
  81 | 	}
  82 | 	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
  83 | 	                  (caddr_t)&argumento)) {
  84 | 		fprintf(stderr, "Moda: no se pudieron liberar los argumentos\n");
  85 | 		exit(EXIT_FAILURE);
  86 | 	}
  87 | }
  88 | 
  89 | int
  90 | main(void)
  91 | {
  92 | 	SVCXPRT *transp;
  93 | 
  94 | 	(void)pmap_unset(MODA_PROG, MODA_VER);
  95 | 
  96 | 	transp = svcudp_create(RPC_ANYSOCK);
  97 | 	if (transp == NULL) {
  98 | 		fprintf(stderr, "Moda: no se pudo crear el transporte UDP\n");
  99 | 		exit(EXIT_FAILURE);
 100 | 	}
 101 | 	if (!svc_register(transp, MODA_PROG, MODA_VER,
 102 | 	                  despachar_moda, IPPROTO_UDP)) {
 103 | 		fprintf(stderr, "Moda: fallo el registro UDP\n");
 104 | 		exit(EXIT_FAILURE);
 105 | 	}
 106 | 
 107 | 	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
 108 | 	if (transp == NULL) {
 109 | 		fprintf(stderr, "Moda: no se pudo crear el transporte TCP\n");
 110 | 		exit(EXIT_FAILURE);
 111 | 	}
 112 | 	if (!svc_register(transp, MODA_PROG, MODA_VER,
 113 | 	                  despachar_moda, IPPROTO_TCP)) {
 114 | 		fprintf(stderr, "Moda: fallo el registro TCP\n");
 115 | 		exit(EXIT_FAILURE);
 116 | 	}
 117 | 
 118 | 	printf("Moda lista: programa 0x%08x version %d\n",
 119 | 	       (unsigned int)MODA_PROG, MODA_VER);
 120 | 	fflush(stdout);
 121 | 	svc_run();
 122 | 	fprintf(stderr, "Moda: svc_run finalizo\n");
 123 | 	return EXIT_FAILURE;
 124 | }
```

### `programs/program-11/servicio_varianza.c`

```c
   1 | /*
   2 |  * Programa 11 - Nodo 3: servicio de varianza poblacional.
   3 |  * Dos pasadas sobre el mismo dataset: media y suma de cuadrados.
   4 |  */
   5 | #include "estadisticos.h"
   6 | #include <netinet/in.h>
   7 | #include <rpc/pmap_clnt.h>
   8 | #include <stdint.h>
   9 | #include <stdio.h>
  10 | #include <stdlib.h>
  11 | #include <string.h>
  12 | 
  13 | /* Edades de 1 a 100: rand() % 100 + 1, igual que en los programas 7, 8 y 9. */
  14 | #define MAX_EDAD 100
  15 | 
  16 | double *
  17 | varianza_1_svc(datos_req *argp, struct svc_req *rqstp)
  18 | {
  19 | 	static double resultado;
  20 | 	int cantidad = argp->cantidad;
  21 | 
  22 | 	(void)rqstp;
  23 | 	printf("Servicio varianza: cantidad=%d semilla=%d\n",
  24 | 	       cantidad, argp->semilla);
  25 | 	fflush(stdout);
  26 | 
  27 | 	if (cantidad <= 0) {
  28 | 		resultado = 0.0;
  29 | 		return &resultado;
  30 | 	}
  31 | 
  32 | 	/* Primera pasada: suma exacta en uint64 y media en long double. */
  33 | 	uint64_t suma = 0;
  34 | 	srand((unsigned int)argp->semilla);
  35 | 	for (int i = 0; i < cantidad; i++) {
  36 | 		suma += (uint64_t)(rand() % MAX_EDAD + 1);
  37 | 	}
  38 | 	long double media = (long double)suma / (long double)cantidad;
  39 | 
  40 | 	/* Segunda pasada: misma semilla, acumula x^2. */
  41 | 	long double suma_cuadrados = 0.0L;
  42 | 	srand((unsigned int)argp->semilla);
  43 | 	for (int i = 0; i < cantidad; i++) {
  44 | 		long double x = (long double)(rand() % MAX_EDAD + 1);
  45 | 		suma_cuadrados += x * x;
  46 | 	}
  47 | 
  48 | 	/* Var(X) = E[X^2] - E[X]^2 (varianza poblacional, division entre n). */
  49 | 	long double var_calculada = suma_cuadrados / (long double)cantidad -
  50 | 	                            media * media;
  51 | 	if (var_calculada < 0.0L && var_calculada > -1.0e-9L) {
  52 | 		var_calculada = 0.0L; /* redondeo de punto flotante */
  53 | 	}
  54 | 	resultado = (double)var_calculada;
  55 | 	return &resultado;
  56 | }
  57 | 
  58 | /* Despachador propio: este proceso registra solo VARIANZA_PROG. */
  59 | static void
  60 | despachar_varianza(struct svc_req *rqstp, SVCXPRT *transp)
  61 | {
  62 | 	datos_req argumento;
  63 | 
  64 | 	switch (rqstp->rq_proc) {
  65 | 	case NULLPROC:
  66 | 		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
  67 | 		return;
  68 | 	case varianza:
  69 | 		break;
  70 | 	default:
  71 | 		svcerr_noproc(transp);
  72 | 		return;
  73 | 	}
  74 | 
  75 | 	memset(&argumento, 0, sizeof(argumento));
  76 | 	if (!svc_getargs(transp, (xdrproc_t)xdr_datos_req,
  77 | 	                 (caddr_t)&argumento)) {
  78 | 		svcerr_decode(transp);
  79 | 		return;
  80 | 	}
  81 | 
  82 | 	double *respuesta = varianza_1_svc(&argumento, rqstp);
  83 | 	if (respuesta != NULL &&
  84 | 	    !svc_sendreply(transp, (xdrproc_t)xdr_double, (caddr_t)respuesta)) {
  85 | 		svcerr_systemerr(transp);
  86 | 	}
  87 | 	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
  88 | 	                  (caddr_t)&argumento)) {
  89 | 		fprintf(stderr, "Varianza: no se pudieron liberar los argumentos\n");
  90 | 		exit(EXIT_FAILURE);
  91 | 	}
  92 | }
  93 | 
  94 | int
  95 | main(void)
  96 | {
  97 | 	SVCXPRT *transp;
  98 | 
  99 | 	(void)pmap_unset(VARIANZA_PROG, VARIANZA_VER);
 100 | 
 101 | 	transp = svcudp_create(RPC_ANYSOCK);
 102 | 	if (transp == NULL) {
 103 | 		fprintf(stderr, "Varianza: no se pudo crear el transporte UDP\n");
 104 | 		exit(EXIT_FAILURE);
 105 | 	}
 106 | 	if (!svc_register(transp, VARIANZA_PROG, VARIANZA_VER,
 107 | 	                  despachar_varianza, IPPROTO_UDP)) {
 108 | 		fprintf(stderr, "Varianza: fallo el registro UDP\n");
 109 | 		exit(EXIT_FAILURE);
 110 | 	}
 111 | 
 112 | 	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
 113 | 	if (transp == NULL) {
 114 | 		fprintf(stderr, "Varianza: no se pudo crear el transporte TCP\n");
 115 | 		exit(EXIT_FAILURE);
 116 | 	}
 117 | 	if (!svc_register(transp, VARIANZA_PROG, VARIANZA_VER,
 118 | 	                  despachar_varianza, IPPROTO_TCP)) {
 119 | 		fprintf(stderr, "Varianza: fallo el registro TCP\n");
 120 | 		exit(EXIT_FAILURE);
 121 | 	}
 122 | 
 123 | 	printf("Varianza lista: programa 0x%08x version %d\n",
 124 | 	       (unsigned int)VARIANZA_PROG, VARIANZA_VER);
 125 | 	fflush(stdout);
 126 | 	svc_run();
 127 | 	fprintf(stderr, "Varianza: svc_run finalizo\n");
 128 | 	return EXIT_FAILURE;
 129 | }
```

### `programs/program-11/servicio_mediana.c`

```c
   1 | /*
   2 |  * Programa 11 - Nodo 4: servicio de mediana.
   3 |  * Histograma acumulativo con objetivos (n+1)/2 y (n+2)/2.
   4 |  */
   5 | #include "estadisticos.h"
   6 | #include <netinet/in.h>
   7 | #include <rpc/pmap_clnt.h>
   8 | #include <stdint.h>
   9 | #include <stdio.h>
  10 | #include <stdlib.h>
  11 | #include <string.h>
  12 | 
  13 | /* Edades de 1 a 100; la entrada 0 del histograma queda sin uso. */
  14 | #define MAX_EDAD 100
  15 | #define TAM_HISTOGRAMA (MAX_EDAD + 1)
  16 | 
  17 | double *
  18 | mediana_1_svc(datos_req *argp, struct svc_req *rqstp)
  19 | {
  20 | 	static double resultado;
  21 | 	uint64_t histograma[TAM_HISTOGRAMA] = {0};
  22 | 	int cantidad = argp->cantidad;
  23 | 
  24 | 	(void)rqstp;
  25 | 	printf("Servicio mediana: cantidad=%d semilla=%d\n",
  26 | 	       cantidad, argp->semilla);
  27 | 	fflush(stdout);
  28 | 
  29 | 	if (cantidad <= 0) {
  30 | 		resultado = 0.0;
  31 | 		return &resultado;
  32 | 	}
  33 | 
  34 | 	srand((unsigned int)argp->semilla);
  35 | 	for (int i = 0; i < cantidad; i++) {
  36 | 		histograma[rand() % MAX_EDAD + 1]++;
  37 | 	}
  38 | 
  39 | 	/* Objetivos 1-indexados: para n par son n/2 y n/2+1. */
  40 | 	int objetivo1 = (cantidad + 1) / 2;
  41 | 	int objetivo2 = (cantidad + 2) / 2;
  42 | 	uint64_t acumulado = 0;
  43 | 	int valor1 = -1;
  44 | 	int valor2 = -1;
  45 | 
  46 | 	for (int valor = 1; valor <= MAX_EDAD; valor++) {
  47 | 		acumulado += histograma[valor];
  48 | 		if (valor1 < 0 && acumulado >= (uint64_t)objetivo1) {
  49 | 			valor1 = valor;
  50 | 		}
  51 | 		if (valor2 < 0 && acumulado >= (uint64_t)objetivo2) {
  52 | 			valor2 = valor;
  53 | 		}
  54 | 		if (valor1 >= 0 && valor2 >= 0) {
  55 | 			break;
  56 | 		}
  57 | 	}
  58 | 
  59 | 	resultado = ((double)valor1 + (double)valor2) / 2.0;
  60 | 	return &resultado;
  61 | }
  62 | 
  63 | /* Despachador propio: este proceso registra solo MEDIANA_PROG. */
  64 | static void
  65 | despachar_mediana(struct svc_req *rqstp, SVCXPRT *transp)
  66 | {
  67 | 	datos_req argumento;
  68 | 
  69 | 	switch (rqstp->rq_proc) {
  70 | 	case NULLPROC:
  71 | 		(void)svc_sendreply(transp, (xdrproc_t)(void *)xdr_void, NULL);
  72 | 		return;
  73 | 	case mediana:
  74 | 		break;
  75 | 	default:
  76 | 		svcerr_noproc(transp);
  77 | 		return;
  78 | 	}
  79 | 
  80 | 	memset(&argumento, 0, sizeof(argumento));
  81 | 	if (!svc_getargs(transp, (xdrproc_t)xdr_datos_req,
  82 | 	                 (caddr_t)&argumento)) {
  83 | 		svcerr_decode(transp);
  84 | 		return;
  85 | 	}
  86 | 
  87 | 	double *respuesta = mediana_1_svc(&argumento, rqstp);
  88 | 	if (respuesta != NULL &&
  89 | 	    !svc_sendreply(transp, (xdrproc_t)xdr_double, (caddr_t)respuesta)) {
  90 | 		svcerr_systemerr(transp);
  91 | 	}
  92 | 	if (!svc_freeargs(transp, (xdrproc_t)xdr_datos_req,
  93 | 	                  (caddr_t)&argumento)) {
  94 | 		fprintf(stderr, "Mediana: no se pudieron liberar los argumentos\n");
  95 | 		exit(EXIT_FAILURE);
  96 | 	}
  97 | }
  98 | 
  99 | int
 100 | main(void)
 101 | {
 102 | 	SVCXPRT *transp;
 103 | 
 104 | 	(void)pmap_unset(MEDIANA_PROG, MEDIANA_VER);
 105 | 
 106 | 	transp = svcudp_create(RPC_ANYSOCK);
 107 | 	if (transp == NULL) {
 108 | 		fprintf(stderr, "Mediana: no se pudo crear el transporte UDP\n");
 109 | 		exit(EXIT_FAILURE);
 110 | 	}
 111 | 	if (!svc_register(transp, MEDIANA_PROG, MEDIANA_VER,
 112 | 	                  despachar_mediana, IPPROTO_UDP)) {
 113 | 		fprintf(stderr, "Mediana: fallo el registro UDP\n");
 114 | 		exit(EXIT_FAILURE);
 115 | 	}
 116 | 
 117 | 	transp = svctcp_create(RPC_ANYSOCK, 0, 0);
 118 | 	if (transp == NULL) {
 119 | 		fprintf(stderr, "Mediana: no se pudo crear el transporte TCP\n");
 120 | 		exit(EXIT_FAILURE);
 121 | 	}
 122 | 	if (!svc_register(transp, MEDIANA_PROG, MEDIANA_VER,
 123 | 	                  despachar_mediana, IPPROTO_TCP)) {
 124 | 		fprintf(stderr, "Mediana: fallo el registro TCP\n");
 125 | 		exit(EXIT_FAILURE);
 126 | 	}
 127 | 
 128 | 	printf("Mediana lista: programa 0x%08x version %d\n",
 129 | 	       (unsigned int)MEDIANA_PROG, MEDIANA_VER);
 130 | 	fflush(stdout);
 131 | 	svc_run();
 132 | 	fprintf(stderr, "Mediana: svc_run finalizo\n");
 133 | 	return EXIT_FAILURE;
 134 | }
```

### `programs/program-11/cliente.c`

```c
   1 | /*
   2 |  * Programa 11 - Cliente de los cuatro servicios estadisticos.
   3 |  * Uso: ./cliente cantidad semilla
   4 |  */
   5 | #include "estadisticos.h"
   6 | #include <limits.h>
   7 | #include <stdio.h>
   8 | #include <stdlib.h>
   9 | #include <time.h>
  10 | 
  11 | #define HOST "127.0.0.1"
  12 | #define NUM_SERVICIOS 4
  13 | 
  14 | /* Convierte un argumento a entero positivo; devuelve 1 si es valido. */
  15 | static int
  16 | parsear_entero(const char *texto, int *destino)
  17 | {
  18 | 	char *fin = NULL;
  19 | 	long valor = strtol(texto, &fin, 10);
  20 | 
  21 | 	if (fin == texto || *fin != '\0' || valor < 1 || valor > INT_MAX) {
  22 | 		return 0;
  23 | 	}
  24 | 	*destino = (int)valor;
  25 | 	return 1;
  26 | }
  27 | 
  28 | /* Diferencia entre dos instantes CLOCK_MONOTONIC, en segundos. */
  29 | static double
  30 | tiempo_transcurrido(struct timespec inicio, struct timespec fin)
  31 | {
  32 | 	return (double)(fin.tv_sec - inicio.tv_sec) +
  33 | 	       (double)(fin.tv_nsec - inicio.tv_nsec) / 1000000000.0;
  34 | }
  35 | 
  36 | int
  37 | main(int argc, char *argv[])
  38 | {
  39 | 	int cantidad;
  40 | 	int semilla;
  41 | 	CLIENT *clientes[NUM_SERVICIOS];
  42 | 	const char *nombres[NUM_SERVICIOS] = {
  43 | 		"promedio", "moda", "varianza", "mediana"
  44 | 	};
  45 | 	int respondieron = 0;
  46 | 	int estado = EXIT_SUCCESS;
  47 | 	struct timespec inicio;
  48 | 	struct timespec fin;
  49 | 
  50 | 	if (argc != 3) {
  51 | 		fprintf(stderr, "Uso: %s cantidad semilla\n", argv[0]);
  52 | 		return EXIT_FAILURE;
  53 | 	}
  54 | 	if (!parsear_entero(argv[1], &cantidad) ||
  55 | 	    !parsear_entero(argv[2], &semilla)) {
  56 | 		fprintf(stderr, "cantidad y semilla deben ser enteros positivos\n");
  57 | 		return EXIT_FAILURE;
  58 | 	}
  59 | 
  60 | 	/* Los cuatro programas viven en el mismo rpcbind; cambia el prognum. */
  61 | 	clientes[0] = clnt_create(HOST, PROMEDIO_PROG, PROMEDIO_VER, "udp");
  62 | 	clientes[1] = clnt_create(HOST, MODA_PROG, MODA_VER, "udp");
  63 | 	clientes[2] = clnt_create(HOST, VARIANZA_PROG, VARIANZA_VER, "udp");
  64 | 	clientes[3] = clnt_create(HOST, MEDIANA_PROG, MEDIANA_VER, "udp");
  65 | 
  66 | 	for (int i = 0; i < NUM_SERVICIOS; i++) {
  67 | 		if (clientes[i] == NULL) {
  68 | 			clnt_pcreateerror(nombres[i]);
  69 | 			for (int j = 0; j < i; j++) {
  70 | 				clnt_destroy(clientes[j]);
  71 | 			}
  72 | 			return EXIT_FAILURE;
  73 | 		}
  74 | 	}
  75 | 
  76 | 	datos_req peticion;
  77 | 	peticion.cantidad = cantidad;
  78 | 	peticion.semilla = semilla;
  79 | 
  80 | 	printf("Dataset compartido: cantidad=%d semilla=%d (edades 1 a 100)\n\n",
  81 | 	       cantidad, semilla);
  82 | 
  83 | 	clock_gettime(CLOCK_MONOTONIC, &inicio);
  84 | 	double *r_promedio = promedio_1(&peticion, clientes[0]);
  85 | 	clock_gettime(CLOCK_MONOTONIC, &fin);
  86 | 	if (r_promedio == NULL) {
  87 | 		clnt_perror(clientes[0], "promedio_1");
  88 | 	} else {
  89 | 		printf("Promedio : %14.6f   %.6f s\n",
  90 | 		       *r_promedio, tiempo_transcurrido(inicio, fin));
  91 | 		respondieron++;
  92 | 	}
  93 | 
  94 | 	clock_gettime(CLOCK_MONOTONIC, &inicio);
  95 | 	int *r_moda = moda_1(&peticion, clientes[1]);
  96 | 	clock_gettime(CLOCK_MONOTONIC, &fin);
  97 | 	if (r_moda == NULL) {
  98 | 		clnt_perror(clientes[1], "moda_1");
  99 | 	} else {
 100 | 		printf("Moda     : %14d   %.6f s\n",
 101 | 		       *r_moda, tiempo_transcurrido(inicio, fin));
 102 | 		respondieron++;
 103 | 	}
 104 | 
 105 | 	clock_gettime(CLOCK_MONOTONIC, &inicio);
 106 | 	double *r_varianza = varianza_1(&peticion, clientes[2]);
 107 | 	clock_gettime(CLOCK_MONOTONIC, &fin);
 108 | 	if (r_varianza == NULL) {
 109 | 		clnt_perror(clientes[2], "varianza_1");
 110 | 	} else {
 111 | 		printf("Varianza : %14.6f   %.6f s\n",
 112 | 		       *r_varianza, tiempo_transcurrido(inicio, fin));
 113 | 		respondieron++;
 114 | 	}
 115 | 
 116 | 	clock_gettime(CLOCK_MONOTONIC, &inicio);
 117 | 	double *r_mediana = mediana_1(&peticion, clientes[3]);
 118 | 	clock_gettime(CLOCK_MONOTONIC, &fin);
 119 | 	if (r_mediana == NULL) {
 120 | 		clnt_perror(clientes[3], "mediana_1");
 121 | 	} else {
 122 | 		printf("Mediana  : %14.6f   %.6f s\n",
 123 | 		       *r_mediana, tiempo_transcurrido(inicio, fin));
 124 | 		respondieron++;
 125 | 	}
 126 | 
 127 | 	if (respondieron == NUM_SERVICIOS) {
 128 | 		printf("\nVerificacion: los cuatro servidores respondieron\n");
 129 | 	} else {
 130 | 		fprintf(stderr, "\nVerificacion: solo %d de %d servidores respondieron\n",
 131 | 		        respondieron, NUM_SERVICIOS);
 132 | 		estado = EXIT_FAILURE;
 133 | 	}
 134 | 
 135 | 	for (int i = 0; i < NUM_SERVICIOS; i++) {
 136 | 		clnt_destroy(clientes[i]);
 137 | 	}
 138 | 	return estado;
 139 | }
```

### `programs/program-11/Makefile`

```make
   1 | # Programa 11 - Estadisticos distribuidos con cuatro programas RPC.
   2 | # Generado con rpcgen sobre TIRPC (-ltirpc).
   3 | 
   4 | RPCGEN = rpcgen
   5 | RPCGENFLAGS =
   6 | 
   7 | CFLAGS ?= -O2 -Wall -Wextra
   8 | LDLIBS += -ltirpc
   9 | 
  10 | SOURCES_X = estadisticos.x
  11 | # Solo los archivos creados por rpcgen se consideran TARGETS; "clean" no
  12 | # debe borrar las fuentes escritas a mano (cliente.c y servicio_*.c).
  13 | TARGETS = estadisticos.h estadisticos_clnt.c estadisticos_svc.c estadisticos_xdr.c
  14 | 
  15 | SERVICIOS = servicio_promedio servicio_moda servicio_varianza servicio_mediana
  16 | BINARIOS = cliente $(SERVICIOS)
  17 | 
  18 | OBJ_CLIENTE = cliente.o estadisticos_clnt.o estadisticos_xdr.o
  19 | OBJ_SERVICIO = $(SERVICIOS:=.o) estadisticos_xdr.o
  20 | OBJECTS = $(OBJ_CLIENTE) $(SERVICIOS:=.o)
  21 | 
  22 | # rpcgen deja "register int32_t *buf;" sin usar en el xdr generado.
  23 | # La supresion se aplica solo a ese archivo generado, no al codigo propio.
  24 | XDR_CFLAGS = -Wno-unused-variable
  25 | 
  26 | .PHONY: all clean
  27 | 
  28 | all: $(BINARIOS)
  29 | 
  30 | $(TARGETS) &: $(SOURCES_X)
  31 | 	$(RPCGEN) $(RPCGENFLAGS) $(SOURCES_X)
  32 | 
  33 | estadisticos_xdr.o: estadisticos_xdr.c estadisticos.h
  34 | 	$(CC) $(CPPFLAGS) $(CFLAGS) $(XDR_CFLAGS) -c -o $@ $<
  35 | 
  36 | $(OBJ_CLIENTE) $(SERVICIOS:=.o): estadisticos.h
  37 | 
  38 | cliente: $(OBJ_CLIENTE)
  39 | 	$(LINK.c) -o $@ $(OBJ_CLIENTE) $(LDLIBS)
  40 | 
  41 | servicio_%: servicio_%.o estadisticos_xdr.o
  42 | 	$(LINK.c) -o $@ servicio_$*.o estadisticos_xdr.o $(LDLIBS)
  43 | 
  44 | clean:
  45 | 	$(RM) core $(TARGETS) $(OBJECTS) $(BINARIOS)
```

## 2. Funciones propias

Las funciones siguientes estan escritas a mano. Las cuatro `main()` pertenecen
a ejecutables distintos, por lo que no se contradicen entre si.

### Cliente

#### `parsear_entero(const char *texto, int *destino)`

- **Linea de inicio:** 16 de `cliente.c` (estatica).
- **Requerimiento:** `<stdlib.h>` para `strtol` y `<limits.h>` para `INT_MAX`.
- **Parametros:** `texto` — cadena de la linea de comandos; `destino` — puntero donde se guarda el entero validado.
- **Retorno:** `int` — `1` si la cadena es un entero positivo; `0` en caso contrario.
- **Uso:** convierte `argv[1]` y `argv[2]` en las lineas 54-55. Rechaza cadenas vacias, caracteres sobrantes al final, valores menores que 1 y valores fuera de `INT_MAX`. Escribe en `destino` solo cuando la validacion pasa.

#### `tiempo_transcurrido(struct timespec inicio, struct timespec fin)`

- **Linea de inicio:** 30 de `cliente.c` (estatica).
- **Requerimiento:** `<time.h>`, tipo `struct timespec`.
- **Parametros:** `inicio` y `fin` — dos lecturas de `CLOCK_MONOTONIC` tomadas alrededor de una llamada RPC.
- **Retorno:** `double` — segundos transcurridos, con resolucion de nanosegundos.
- **Uso:** se invoca en las lineas 90, 101, 112 y 123 para imprimir el tiempo de cada una de las cuatro metricas.

#### `main(int argc, char *argv[])` del cliente

- **Linea de inicio:** 37 de `cliente.c`.
- **Requerimiento:** punto de entrada de `cliente`, enlazado con `estadisticos_clnt.c` y `estadisticos_xdr.c`.
- **Parametros:** `argc` — numero de argumentos; `argv[1]` — cantidad; `argv[2]` — semilla.
- **Retorno:** `int` — `EXIT_SUCCESS` si responden los cuatro servicios; `EXIT_FAILURE` si faltan argumentos, falla `clnt_create` o falta alguna respuesta.
- **Uso:** valida `argc != 3`, llama a `parsear_entero`, crea cuatro `CLIENT` con `clnt_create` sobre `127.0.0.1` y UDP (lineas 61-64). Si alguno es `NULL`, informa con `clnt_pcreateerror`, destruye los creados y termina. Rellena `datos_req`, llama a `promedio_1`, `moda_1`, `varianza_1` y `mediana_1` cronometrando cada una, comprueba los punteros devueltos con `clnt_perror`, cuenta las respuestas correctas e imprime la verificacion final. Cierra con `clnt_destroy` en el bucle de la linea 136.

### Servicio de promedio

#### `promedio_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 17 de `servicio_promedio.c`.
- **Requerimiento:** implementacion del procedimiento `promedio` declarada en `estadisticos.h`; la invoca el despachador generado a mano.
- **Parametros:** `argp` — `cantidad` y `semilla` descodificados; `rqstp` — peticion RPC, marcado como no usado con `(void)rqstp`.
- **Retorno:** `double *` — direccion de `static double resultado`; debe ser estatica para sobrevivir al envio de la respuesta.
- **Uso:** imprime la peticion, `srand(semilla)`, genera `cantidad` edades con `rand() % MAX_EDAD + 1`, es decir, de 1 a 100 al igual que los programas 7, 8 y 9, y las acumula en `uint64_t suma`. Devuelve `suma / cantidad`; si `cantidad <= 0`, devuelve `0.0`.

#### `despachar_promedio(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 45 de `servicio_promedio.c` (estatica).
- **Requerimiento:** sustituye al despachador unico de `estadisticos_svc.c` para que este proceso atienda solo `PROMEDIO_PROG`.
- **Parametros:** `rqstp` — cabecera de la peticion (procedimiento); `transp` — transporte UDP o TCP.
- **Retorno:** `void` — envia la respuesta o el error correspondiente.
- **Uso:** responde `NULLPROC` con `xdr_void`, rechaza otros procedimientos con `svcerr_noproc`, descodifica `datos_req` con `svc_getargs`, llama a `promedio_1_svc`, envia el `double` con `svc_sendreply` y libera los argumentos con `svc_freeargs`.

#### `main(void)` de `servicio_promedio`

- **Linea de inicio:** 80 de `servicio_promedio.c`.
- **Requerimiento:** punto de entrada del nodo 1.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` si falla el registro o cuando `svc_run` termina.
- **Uso:** ejecuta `pmap_unset(PROMEDIO_PROG, PROMEDIO_VER)`, crea transportes con `svcudp_create` y `svctcp_create`, registra `despachar_promedio` para UDP y TCP con `svc_register`, imprime el programa registrado y entra en `svc_run`.

### Servicio de moda

#### `moda_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 16 de `servicio_moda.c`.
- **Requerimiento:** implementacion del procedimiento `moda` de `estadisticos.h`.
- **Parametros:** `argp` — peticion descodificada; `rqstp` — no usado.
- **Retorno:** `int *` — puntero a `static int resultado` con la moda.
- **Uso:** reinicia el histograma `uint64_t histograma[TAM_HISTOGRAMA]` de 101 entradas, regenera la secuencia con `srand(semilla)` e incrementa `histograma[rand() % MAX_EDAD + 1]`; la entrada 0 queda sin uso porque las edades van de 1 a 100. Parte de `histograma[1]` y recorre los valores en orden ascendente hasta `MAX_EDAD`, sustituyendo el mejor solo cuando la cuenta es estrictamente mayor, por lo que en empate gana el valor menor. Con `cantidad <= 0` devuelve `0`.

#### `despachar_moda(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 53 de `servicio_moda.c` (estatica).
- **Requerimiento:** despachador exclusivo de `MODA_PROG`.
- **Parametros:** `rqstp` — peticion RPC; `transp` — transporte.
- **Retorno:** `void`.
- **Uso:** igual que el despachador de promedio, pero serializa la respuesta con `xdr_int`.

#### `main(void)` de `servicio_moda`

- **Linea de inicio:** 88 de `servicio_moda.c`.
- **Requerimiento:** punto de entrada del nodo 2.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` al fallar o al salir de `svc_run`.
- **Uso:** limpia y registra `MODA_PROG` (`0x20000012`) en UDP y TCP, anuncia el programa y atiende peticiones con `svc_run`.

### Servicio de varianza

#### `varianza_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 16 de `servicio_varianza.c`.
- **Requerimiento:** implementacion del procedimiento `varianza` de `estadisticos.h`.
- **Parametros:** `argp` — peticion descodificada; `rqstp` — no usado.
- **Retorno:** `double *` — puntero a `static double resultado` con la varianza poblacional.
- **Uso:** primera pasada: `srand(semilla)` y suma de las edades 1 a 100 en `uint64_t` para obtener `media` en `long double`. Segunda pasada: reinicia la semilla y acumula `x * x` en `suma_cuadrados`. Calcula `E[X^2] - E[X]^2` y divide entre `cantidad`; recorta a cero un resultado negativo de magnitud menor que `1e-9` por redondeo. La variable local se llama `var_calculada` porque `estadisticos.h` define la macro `varianza` como `1`.

#### `despachar_varianza(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 59 de `servicio_varianza.c` (estatica).
- **Requerimiento:** despachador exclusivo de `VARIANZA_PROG`.
- **Parametros:** `rqstp` — peticion RPC; `transp` — transporte.
- **Retorno:** `void`.
- **Uso:** descodifica, invoca `varianza_1_svc`, responde con `svc_sendreply` usando `xdr_double` y libera los argumentos; gestiona `NULLPROC` y procedimientos desconocidos.

#### `main(void)` de `servicio_varianza`

- **Linea de inicio:** 94 de `servicio_varianza.c`.
- **Requerimiento:** punto de entrada del nodo 3.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` al fallar o al salir de `svc_run`.
- **Uso:** registra `VARIANZA_PROG` (`0x20000013`) para UDP y TCP y entra en el bucle de atencion.

### Servicio de mediana

#### `mediana_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 16 de `servicio_mediana.c`.
- **Requerimiento:** implementacion del procedimiento `mediana` de `estadisticos.h`.
- **Parametros:** `argp` — peticion descodificada; `rqstp` — no usado.
- **Retorno:** `double *` — puntero a `static double resultado`.
- **Uso:** llena el histograma de 101 entradas con la secuencia de la semilla compartida, usando edades de 1 a 100 y dejando sin uso la entrada 0. Calcula los objetivos 1-indexados `(n+1)/2` y `(n+2)/2` (para `n` par son `n/2` y `n/2+1`). Barre el histograma de 1 a `MAX_EDAD` acumulando frecuencias y guarda el primer valor que alcanza cada objetivo en `valor1` y `valor2`; devuelve `(valor1 + valor2) / 2.0`. Si `cantidad <= 0`, devuelve `0.0`.

#### `despachar_mediana(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 63 de `servicio_mediana.c` (estatica).
- **Requerimiento:** despachador exclusivo de `MEDIANA_PROG`.
- **Parametros:** `rqstp` — peticion RPC; `transp` — transporte.
- **Retorno:** `void`.
- **Uso:** actualiza el procedimiento `mediana`, usa `xdr_double` para la respuesta y `svc_freeargs` para liberar la entrada.

#### `main(void)` de `servicio_mediana`

- **Linea de inicio:** 98 de `servicio_mediana.c`.
- **Requerimiento:** punto de entrada del nodo 4.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` al fallar o al salir de `svc_run`.
- **Uso:** registra `MEDIANA_PROG` (`0x20000014`) en UDP y TCP y mantiene el servidor vivo con `svc_run`.

## 3. Funciones del sistema y funciones generadas

### Funciones generadas por rpcgen

#### `promedio_1(datos_req *, CLIENT *)`, `moda_1(datos_req *, CLIENT *)`, `varianza_1(datos_req *, CLIENT *)`, `mediana_1(datos_req *, CLIENT *)`

- **Requerimiento:** prototipos en `estadisticos.h`, cuerpo en `estadisticos_clnt.c` (generado por `rpcgen`).
- **Parametros:** puntero a `datos_req` y manejador `CLIENT`.
- **Retorno:** `double *`, `int *`, `double *` y `double *` respectivamente; `NULL` si `clnt_call` falla. Cada stub usa un `static` para el resultado.
- **Uso:** los invoca el cliente en las lineas 84, 95, 106 y 117. Serializan con `xdr_datos_req`, envian el procedimiento 1 de su programa y reciben con `xdr_double` o `xdr_int`, con un tiempo de espera de 25 segundos.

#### `xdr_datos_req(XDR *, datos_req *)`

- **Requerimiento:** generada por `rpcgen` en `estadisticos_xdr.c`, prototipo en `estadisticos.h`.
- **Parametros:** flujo XDR y puntero a la estructura.
- **Retorno:** `bool_t` — `TRUE` si la codificacion termina bien.
- **Uso:** la usan los stubs de cliente y los despachadores de los cuatro servidores; codifica `cantidad` y `semilla` con dos llamadas a `xdr_int`.

### Biblioteca RPC / TIRPC

#### `clnt_create(char *host, u_long prognum, u_long versnum, char *nettype)`

- **Requerimiento:** `<rpc/rpc.h>` (incluido por `estadisticos.h`), enlace con `-ltirpc`.
- **Parametros:** aqui `HOST` = `127.0.0.1`, uno de los cuatro numeros de programa, su version 1 y `"udp"`.
- **Retorno:** `CLIENT *` o `NULL` si falla.
- **Uso:** cuatro llamadas en `cliente.c` (lineas 61-64); cada una consulta rpcbind para resolver el puerto de su programa.

#### `clnt_pcreateerror(char *s)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** prefijo de mensaje; aqui un nombre de servicio.
- **Retorno:** `void`, escribe en `stderr`.
- **Uso:** linea 68 del cliente, cuando `clnt_create` devuelve `NULL`.

#### `clnt_perror(CLIENT *clnt, char *s)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** cliente y prefijo (`"promedio_1"`, `"moda_1"`, `"varianza_1"`, `"mediana_1"`).
- **Retorno:** `void`, escribe en `stderr`.
- **Uso:** lineas 87, 98, 109 y 120; evita desreferenciar resultados `NULL`.

#### `clnt_destroy(CLIENT *clnt)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** manejador previamente creado.
- **Retorno:** `void`.
- **Uso:** lineas 70 y 136 del cliente; libera los cuatro manejadores, incluso en la ruta de error.

#### `pmap_unset(u_long prognum, u_long versnum)`

- **Requerimiento:** `<rpc/pmap_clnt.h>`, enlace con `-ltirpc`.
- **Parametros:** programa y version a eliminar del portmapper.
- **Retorno:** `bool_t` — exito al eliminar.
- **Uso:** primera instruccion de cada `main()` de servidor; evita registros obsoletos de ejecuciones anteriores.

#### `svcudp_create(int sock)` y `svctcp_create(int sock, u_int sendsz, u_int recvsz)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** `RPC_ANYSOCK` para que el kernel asigne un puerto efímero; tamanos de buffer 0 en TCP.
- **Retorno:** `SVCXPRT *` o `NULL`.
- **Uso:** llamados en los cuatro servidores para crear los transportes UDP y TCP que luego se registran.

#### `svc_register(SVCXPRT *, u_long, u_long, void (*)(struct svc_req *, SVCXPRT *), int protocol)`

- **Requerimiento:** `<rpc/rpc.h>` / `<rpc/pmap_clnt.h>`.
- **Parametros:** transporte, programa, version, funcion despachadora y `IPPROTO_UDP` o `IPPROTO_TCP`.
- **Retorno:** `bool_t` — `TRUE` si el registro fue aceptado.
- **Uso:** dos llamadas por servidor (UDP y TCP); publica el programa en rpcbind para que `clnt_create` pueda localizarlo.

#### `svc_getargs(SVCXPRT *, xdrproc_t, caddr_t)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** transporte, `xdr_datos_req` y direccion de la estructura `datos_req`.
- **Retorno:** `bool_t` — `FALSE` si la descodificacion falla.
- **Uso:** uno por despachador; si falla se responde con `svcerr_decode`.

#### `svc_sendreply(SVCXPRT *, xdrproc_t, char *)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** transporte, funcion XDR del resultado (`xdr_double`, `xdr_int` o `xdr_void`) y puntero al resultado.
- **Retorno:** `bool_t`.
- **Uso:** envia la metrica calculada; en `NULLPROC` se usa `xdr_void`. El casts `(xdrproc_t)(void *)xdr_void` evita el aviso `-Wcast-function-type` con `-Wall -Wextra`.

#### `svc_freeargs(SVCXPRT *, xdrproc_t, caddr_t)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** transporte, `xdr_datos_req` y la estructura descodificada.
- **Retorno:** `bool_t`.
- **Uso:** al final de cada despachador; si falla se imprime un mensaje y se termina con `EXIT_FAILURE`.

#### `svc_run(void)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** ninguno.
- **Retorno:** `void` — no retorna en operacion normal.
- **Uso:** ultima instruccion util de cada servidor; mantiene el proceso atendiendo peticiones.

#### `svcerr_noproc`, `svcerr_decode`, `svcerr_systemerr`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** `SVCXPRT *` del transporte.
- **Retorno:** `void`.
- **Uso:** notifican, respectivamente, procedimiento desconocido, error de descodificacion y error al enviar la respuesta.

#### `xdr_int`, `xdr_double`, `xdr_void`

- **Requerimiento:** `<rpc/rpc.h>`, implementadas por TIRPC.
- **Parametros:** flujo XDR y, salvo `xdr_void`, puntero al dato.
- **Retorno:** `bool_t`.
- **Uso:** `xdr_int` codifica los dos campos de `datos_req` y la moda; `xdr_double` codifica promedio, varianza y mediana; `xdr_void` responde a `NULLPROC`.

### Biblioteca C estandar

#### `srand(unsigned int seed)` y `rand(void)`

- **Requerimiento:** `<stdlib.h>`.
- **Parametros:** `srand` recibe la semilla del cliente convertida a `unsigned int`; `rand` no recibe argumentos.
- **Retorno:** `rand` devuelve un entero en `[0, RAND_MAX]`; `srand` no devuelve valor.
- **Uso:** los cuatro servidores reinician la misma secuencia con `srand((unsigned int)argp->semilla)` y toman `rand() % MAX_EDAD + 1`, es decir, edades de 1 a 100. La varianza llama a `srand` dos veces para las dos pasadas.

#### `strtol(const char *, char **, int)`

- **Requerimiento:** `<stdlib.h>`.
- **Parametros:** cadena, puntero al primer caracter no convertido y base 10.
- **Retorno:** `long` convertido.
- **Uso:** linea 19 del cliente, dentro de `parsear_entero`.

#### `clock_gettime(clockid_t, struct timespec *)`

- **Requerimiento:** `<time.h>`; se usa `CLOCK_MONOTONIC`.
- **Parametros:** reloj y estructura de salida.
- **Retorno:** `0` si tiene exito, `-1` si falla.
- **Uso:** ocho llamadas en el cliente (antes y despues de cada una de las cuatro RPC); alimentan `tiempo_transcurrido`.

#### `memset(void *, int, size_t)`

- **Requerimiento:** `<string.h>` en los servidores, `<memory.h>` en el stub generado.
- **Parametros:** destino, byte de relleno y longitud.
- **Retorno:** puntero al destino.
- **Uso:** inicializa `datos_req argumento` a cero en cada despachador antes de `svc_getargs`.

#### `printf`, `fprintf`, `fflush`

- **Requerimiento:** `<stdio.h>`.
- **Parametros:** formato, argumentos variables; `fprintf` recibe ademas el flujo, `fflush` recibe `stdout`.
- **Retorno:** `printf` y `fprintf` devuelven el numero de caracteres escritos (o negativo en error); `fflush` devuelve `0` si tiene exito.
- **Uso:** resultados y verificacion en el cliente, peticiones recibidas y mensajes de arranque en los servidores, y errores por `stderr` mediante `fprintf`.

#### `exit(int status)`

- **Requerimiento:** `<stdlib.h>`.
- **Parametros:** `EXIT_FAILURE` o `EXIT_SUCCESS`.
- **Retorno:** no retorna; cierra el proceso.
- **Uso:** rutas de error de `cliente.c`, `parsear_entero` no lo usa; los servidores terminan si falla el registro o `svc_freeargs`.

## 4. Constantes relevantes

- `MAX_EDAD` = `100` en los cuatro servidores: define `rand() % MAX_EDAD + 1`, el mismo rango 1 a 100 de los programas 7, 8 y 9.
- `TAM_HISTOGRAMA` = `MAX_EDAD + 1` = `101` en los servicios de moda y mediana: tamano del histograma; la entrada 0 queda sin uso porque las edades empiezan en 1.
- `HOST` = `"127.0.0.1"` en `cliente.c`: direccion del rpcbind.
- `NUM_SERVICIOS` = `4` en `cliente.c`: numero de programados cliente y de respuestas esperadas.
- `PROMEDIO_PROG` = `0x20000011`, `MODA_PROG` = `0x20000012`, `VARIANZA_PROG` = `0x20000013`, `MEDIANA_PROG` = `0x20000014`, todos con version `1`, definidos en `estadisticos.h` a partir de `estadisticos.x`.
