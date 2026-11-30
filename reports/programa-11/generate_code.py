#!/usr/bin/env python3
"""Genera CODE.md a partir de las fuentes reales de programs/program-11/.

Los bloques se numeran con anchura 4 y el separador ' | '. Al quitar ese
prefijo, cada bloque es copia exacta del archivo original (bytes y tabuladores
incluidos). Las referencias de funciones se mantienen en este script para que
CODE.md sea autonomo y no dependa de REPORT.md.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
PROG = ROOT / "programs" / "program-11"
OUT = Path(__file__).resolve().parent / "CODE.md"

SOURCES = [
    ("programs/program-11/estadisticos.x", PROG / "estadisticos.x"),
    ("programs/program-11/servicio_promedio.c", PROG / "servicio_promedio.c"),
    ("programs/program-11/servicio_moda.c", PROG / "servicio_moda.c"),
    ("programs/program-11/servicio_varianza.c", PROG / "servicio_varianza.c"),
    ("programs/program-11/servicio_mediana.c", PROG / "servicio_mediana.c"),
    ("programs/program-11/cliente.c", PROG / "cliente.c"),
    ("programs/program-11/Makefile", PROG / "Makefile"),
]

REFERENCE = r"""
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
"""


def numbered_block(path):
    lines = path.read_text(encoding="utf-8").splitlines()
    return "\n".join(f"{i:4d} | {line}" for i, line in enumerate(lines, 1))


def main():
    parts = [
        "# Programa 11 — Codigo y referencia de funciones",
        "",
        "Este documento es autonomo. Los bloques numerados son copia exacta de "
        "las fuentes de `programs/program-11/`; el prefijo `NNNN | ` es solo "
        "numeracion anadida. Al eliminarlo se recupera el archivo original.",
        "",
        "## 1. Codigo completo",
        "",
    ]
    for label, path in SOURCES:
        parts.append(f"### `{label}`")
        parts.append("")
        lenguaje = "make" if path.name == "Makefile" else "c"
        parts.append(f"```{lenguaje}")
        parts.append(numbered_block(path))
        parts.append("```")
        parts.append("")
    parts.append(REFERENCE.strip())
    parts.append("")
    OUT.write_text("\n".join(parts), encoding="utf-8")
    print(f"Generado {OUT}")


if __name__ == "__main__":
    main()
