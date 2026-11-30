/*
 * Programa 11: estadisticos distribuidos con cuatro programas RPC.
 * Cada programa calcula una metrica distinta sobre el MISMO dataset,
 * regenerado en cada servidor con srand(semilla).
 */
struct datos_req {
	int cantidad;
	int semilla;
};

program PROMEDIO_PROG {
	version PROMEDIO_VER {
		double promedio(datos_req) = 1;
	} = 1;
} = 0x20000011;

program MODA_PROG {
	version MODA_VER {
		int moda(datos_req) = 1;
	} = 1;
} = 0x20000012;

program VARIANZA_PROG {
	version VARIANZA_VER {
		double varianza(datos_req) = 1;
	} = 1;
} = 0x20000013;

program MEDIANA_PROG {
	version MEDIANA_VER {
		double mediana(datos_req) = 1;
	} = 1;
} = 0x20000014;
