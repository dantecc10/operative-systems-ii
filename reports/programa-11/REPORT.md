# Reporte del Programa 11 — RPC distribuido de cuatro métricas

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 11, prácticas finales del audio (`de-la-rosa.ogg`, Parcial #4)
- Tema: estadísticos distribuidos con RPC y cuatro servicios, uno por métrica
- Alumno: Dante Castelán Carpinteyro
- Fecha: 30 de noviembre de 2026
- Código: `programs/program-11/`
- Documentación: `reports/programa-11/`
- Lenguaje y herramientas: C, `rpcgen` 1.4.2 (rpcsvc-proto), `gcc` 13.3.0, glibc 2.39, Linux x86_64 (kernel 7.1.5, base Pop!_OS 24.04), TIRPC (`-ltirpc`)

## 2. Objetivo

Implementar un sistema distribuido de cuatro nodos RPC donde cada nodo calcula una métrica estadística distinta: promedio, moda, varianza y mediana. El cliente envía únicamente la cantidad de datos y la semilla; cada servidor regenera de forma independiente el mismo dataset con `srand(semilla)` y devuelve su estadístico.

Objetivos concretos:

1. Definir cuatro programas RPC con números distintos en una sola especificación `estadisticos.x`.
2. Generar con `rpcgen` la cabecera, los stubs de cliente, el esqueleto de servidor y las rutinas XDR.
3. Escribir a mano cuatro servicios, cada uno con su propio despachador y registro en rpcbind.
4. Escribir un cliente que consulte los cuatro programas, muestre resultados y tiempos y verifique que los cuatro respondan.
5. Mantener un `Makefile` que recompile sin borrar las fuentes escritas a mano.
6. Documentar todas las funciones propias y nativas, y verificar la ejecución real.

## 3. Instrucciones del audio

Transcripción parafraseada de la instrucción del audio para el requisito 11:

> Implementar un programa RPC distribuido con cuatro servicios, uno por cada estadístico: promedio, moda, varianza y mediana. El cliente debe enviar la cantidad de datos y una semilla a los cuatro servicios. Cada servidor debe generar el mismo conjunto de edades usando esa semilla y devolver únicamente su métrica. Definir la interfaz con `rpcgen`, usar números de programa diferentes y mostrar en el cliente los cuatro resultados y sus tiempos de respuesta.

La consigna evoluciona los programas 7, 8 y 9: allí las cuatro métricas se calculaban en un solo proceso (secuencial, con hilos o con afinidad de núcleos); aquí cada métrica se traslada a un proceso servidor distinto y la comunicación ocurre mediante llamadas a procedimientos remotos. La lógica estadística se mantiene idéntica, incluido el rango de edades de 1 a 100 generado con `rand() % 100 + 1`.

## 4. Requisitos y entorno

- Sistema operativo Linux con RPC/TIRPC. Se comprueba con `rpcinfo -p 127.0.0.1` que el portmapper está activo en el puerto 111.
- Herramientas: `rpcgen` 1.4.2, `gcc` 13.3.0, `make` 4.3.
- Biblioteca de enlace: `-ltirpc`; cabeceras `<rpc/rpc.h>` y `<rpc/pmap_clnt.h>`.
- Transporte: UDP para las llamadas del cliente; cada servidor registra también TCP para completar el patrón rpcgen.
- Cuatro programas RPC: `0x20000011`, `0x20000012`, `0x20000013` y `0x20000014`, todos en versión 1.
- Dataset: `rand() % MAX_EDAD + 1` con `MAX_EDAD = 100`, es decir, 100 edades posibles de 1 a 100. Moda y mediana usan histogramas de `TAM_HISTOGRAMA = 101` entradas y dejan sin uso la entrada 0.
- Compilación verificada:

```bash
cd programs/program-11
make clean
make CFLAGS='-O2 -Wall -Wextra'
```

- El `Makefile` pone en `TARGETS` solo los archivos generados por `rpcgen`. Por tanto `make clean` elimina los generados, los objetos y los ejecutables, pero conserva `estadisticos.x`, `cliente.c`, los cuatro `servicio_*.c` y el propio `Makefile`.
- Detalle de compilación: `rpcgen` deja en `estadisticos_xdr.c` una variable local `buf` sin usar. Para no borrar ni editar el código generado, ese único objeto se compila con `-Wno-unused-variable`; el resto de las fuentes se compila con `-O2 -Wall -Wextra` y no produce avisos.

## 5. Especificación de `estadisticos.x`

La interfaz completa se declara en un único archivo:

```c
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
```

- **`struct datos_req`**: agrupa dos enteros en un único argumento XDR. `rpcgen` genera `typedef struct datos_req datos_req` y `xdr_datos_req()`, que codifica ambos campos con `xdr_int` (8 bytes en la red).
- **Cuatro programas**: cada uno tiene su propio número y una versión 1. Los números `0x20000011` a `0x20000014` son distintos entre sí y no colisionan con el portmapper (`0x20000001` de la práctica anterior).
- **Procedimientos**: todos son el número 1 y usan nombres en minúsculas, de modo que `rpcgen` produce exactamente `promedio_1`, `moda_1`, `varianza_1` y `mediana_1`, y las implementaciones esperadas `promedio_1_svc`, `moda_1_svc`, `varianza_1_svc` y `mediana_1_svc`.
- **Tipos de retorno**: `double` para promedio, varianza y mediana; `int` para la moda. Los stubs generados usan `xdr_double` y `xdr_int` según corresponda.
- **Archivos generados**: `estadisticos.h`, `estadisticos_clnt.c`, `estadisticos_svc.c` y `estadisticos_xdr.c`. El `estadisticos_svc.c` generado contiene un único `main()` que registra los cuatro programas en un solo proceso; como el objetivo son cuatro nodos separados, cada servicio implementa su propio despachador y registra únicamente su programa. El archivo generado se conserva como referencia del patrón `rpcgen`.

## 6. Flujo cliente y cuatro servidores

1. El usuario ejecuta `./cliente 100000 42`.
2. `main()` del cliente valida `argc`, convierte ambos argumentos con `parsear_entero()` y crea cuatro `CLIENT` con `clnt_create("127.0.0.1", PROGRAMA_X, 1, "udp")`. Cada consulta es resuelta por rpcbind a un puerto efímero distinto.
3. Se rellena una sola `datos_req` con `cantidad = 100000` y `semilla = 42`.
4. El cliente llama secuencialmente a `promedio_1`, `moda_1`, `varianza_1` y `mediana_1`, cronometrando cada llamada con `clock_gettime(CLOCK_MONOTONIC)`.
5. Cada stub generado serializa `datos_req` con `xdr_datos_req` y envía el procedimiento 1 mediante `clnt_call` con un tiempo de espera de 25 segundos.
6. En cada servidor, el despachador propio atiende `NULLPROC`, descodifica los argumentos con `svc_getargs` y llama a la función `*_1_svc` correspondiente.
7. La función del servidor ejecuta `srand(42)` y genera `rand() % 100 + 1` (edades de 1 a 100) exactamente `100000` veces. Los cuatro procesos obtienen la misma secuencia sin enviar el arreglo por la red.
8. Cada servidor devuelve un puntero a una variable `static` con su resultado; el despachador lo transmite con `svc_sendreply` y libera los argumentos con `svc_freeargs`.
9. El cliente comprueba los cuatro punteros, imprime valores y tiempos, verifica que `respondieron == 4` y cierra los manejadores con `clnt_destroy`.

## 7. Ejecución real

### 7.1 Compilación

```bash
cd programs/program-11
make clean
make CFLAGS='-O2 -Wall -Wextra'
```

Salida observada, sin errores ni avisos:

```text
rpcgen  estadisticos.x
cc -O2 -Wall -Wextra   -c -o cliente.o cliente.c
cc -O2 -Wall -Wextra   -c -o estadisticos_clnt.o estadisticos_clnt.c
cc  -O2 -Wall -Wextra -Wno-unused-variable -c -o estadisticos_xdr.o estadisticos_xdr.c
cc -O2 -Wall -Wextra    -o cliente cliente.o estadisticos_clnt.o estadisticos_xdr.o -ltirpc
cc -O2 -Wall -Wextra   -c -o servicio_promedio.o servicio_promedio.c
cc -O2 -Wall -Wextra    -o servicio_promedio servicio_promedio.o estadisticos_xdr.o -ltirpc
cc -O2 -Wall -Wextra   -c -o servicio_moda.o servicio_moda.c
cc -O2 -Wall -Wextra    -o servicio_moda servicio_moda.o estadisticos_xdr.o -ltirpc
cc -O2 -Wall -Wextra   -c -o servicio_varianza.o servicio_varianza.c
cc -O2 -Wall -Wextra    -o servicio_varianza servicio_varianza.o estadisticos_xdr.o -ltirpc
cc -O2 -Wall -Wextra   -c -o servicio_mediana.o servicio_mediana.c
cc -O2 -Wall -Wextra    -o servicio_mediana servicio_mediana.o estadisticos_xdr.o -ltirpc
```

### 7.2 Registro de los cuatro servicios

Una terminal por servicio:

```bash
cd programs/program-11
sudo ./servicio_promedio
```

```bash
cd programs/program-11
sudo ./servicio_moda
```

```bash
cd programs/program-11
sudo ./servicio_varianza
```

```bash
cd programs/program-11
sudo ./servicio_mediana
```

En este entorno los cuatro procesos se registraron sin privilegios porque rpcbind aceptó los cuatro programas de número alto; en equipos con rpcbind restringido se requiere `sudo`. Esa es la única limitación operativa del diseño: el registro en el portmapper depende de la política de permisos del sistema. Los puertos son efímeros y se consultan con `rpcinfo`:

```text
 536870929    1   udp  61327
 536870929    1   tcp  64169
 536870930    1   udp  61487
 536870930    1   tcp  49588
 536870931    1   udp  58706
 536870931    1   tcp  53538
 536870932    1   udp  55382
 536870932    1   tcp  50373
```

Mensajes de arranque observados en los servidores:

```text
Promedio listo: programa 0x20000011 version 1
Moda lista: programa 0x20000012 version 1
Varianza lista: programa 0x20000013 version 1
Mediana lista: programa 0x20000014 version 1
```

### 7.3 Llamada del cliente

```bash
cd programs/program-11
./cliente 100000 42
```

Salida real obtenida tras homogeneizar el dataset a edades de 1 a 100:

```text
Dataset compartido: cantidad=100000 semilla=42 (edades 1 a 100)

Promedio :      50.493520   0.002065 s
Moda     :             90   0.001949 s
Varianza :     834.870078   0.004190 s
Mediana  :      50.000000   0.002015 s

Verificacion: los cuatro servidores respondieron
```

Los mensajes que aparecieron en los servidores fueron:

```text
Servicio promedio: cantidad=100000 semilla=42
Servicio moda: cantidad=100000 semilla=42
Servicio varianza: cantidad=100000 semilla=42
Servicio mediana: cantidad=100000 semilla=42
```

Repetición con la misma tupla, para comprobar determinismo:

```text
Dataset compartido: cantidad=100000 semilla=42 (edades 1 a 100)

Promedio :      50.493520   0.001883 s
Moda     :             90   0.002005 s
Varianza :     834.870078   0.005137 s
Mediana  :      50.000000   0.001961 s

Verificacion: los cuatro servidores respondieron
```

Otro dataset (`cantidad = 1000`, `semilla = 7`):

```text
Dataset compartido: cantidad=1000 semilla=7 (edades 1 a 100)

Promedio :      50.101000   0.000273 s
Moda     :             83   0.000267 s
Varianza :     889.310799   0.000322 s
Mediana  :      50.000000   0.000257 s

Verificacion: los cuatro servidores respondieron
```

Validación de argumentos:

```text
$ ./cliente
Uso: ./cliente cantidad semilla
$ echo $?
1
$ ./cliente 100 -5
cantidad y semilla deben ser enteros positivos
$ echo $?
1
```

Los tiempos son variables porque incluyen la resolución en rpcbind, la serialización XDR y la transmisión UDP; los valores mostrados corresponden a una ejecución real en el equipo de pruebas. Los resultados son coherentes con el rango 1 a 100: el promedio ronda 50.5, la varianza es cercana a 833 y la mediana es 50.

## 8. Implementación realizada

### 8.1 Archivos generados frente a archivos escritos a mano

| Archivo | Origen | Contenido |
|---|---|---|
| `estadisticos.x` | Escrito a mano | Cuatro programas, versión 1, un procedimiento por métrica y `datos_req`. |
| `estadisticos.h` | Generado por `rpcgen` | Constantes de programa/versión, macros de procedimiento y prototipos. |
| `estadisticos_clnt.c` | Generado por `rpcgen` | Los cuatro stubs que ejecutan `clnt_call`. |
| `estadisticos_svc.c` | Generado por `rpcgen` | Despachadores de referencia y un `main` que registra los cuatro programas. |
| `estadisticos_xdr.c` | Generado por `rpcgen` | `xdr_datos_req`. |
| `cliente.c` | **Escrito a mano** | `parsear_entero`, `tiempo_transcurrido` y `main`. |
| `servicio_promedio.c` | **Escrito a mano** | `promedio_1_svc`, `despachar_promedio` y `main`. |
| `servicio_moda.c` | **Escrito a mano** | `moda_1_svc`, `despachar_moda` y `main`. |
| `servicio_varianza.c` | **Escrito a mano** | `varianza_1_svc`, `despachar_varianza` y `main`. |
| `servicio_mediana.c` | **Escrito a mano** | `mediana_1_svc`, `despachar_mediana` y `main`. |
| `Makefile` | Adaptado de la plantilla | Compila los cinco ejecutables y conserva las fuentes manuales en `clean`. |


### 8.2 Funciones propias

Las funciones siguientes estan escritas a mano. Las cuatro `main()` pertenecen
a ejecutables distintos, por lo que no se contradicen entre si.

#### Cliente

##### `parsear_entero(const char *texto, int *destino)`

- **Linea de inicio:** 16 de `cliente.c` (estatica).
- **Requerimiento:** `<stdlib.h>` para `strtol` y `<limits.h>` para `INT_MAX`.
- **Parametros:** `texto` — cadena de la linea de comandos; `destino` — puntero donde se guarda el entero validado.
- **Retorno:** `int` — `1` si la cadena es un entero positivo; `0` en caso contrario.
- **Uso:** convierte `argv[1]` y `argv[2]` en las lineas 54-55. Rechaza cadenas vacias, caracteres sobrantes al final, valores menores que 1 y valores fuera de `INT_MAX`. Escribe en `destino` solo cuando la validacion pasa.

##### `tiempo_transcurrido(struct timespec inicio, struct timespec fin)`

- **Linea de inicio:** 30 de `cliente.c` (estatica).
- **Requerimiento:** `<time.h>`, tipo `struct timespec`.
- **Parametros:** `inicio` y `fin` — dos lecturas de `CLOCK_MONOTONIC` tomadas alrededor de una llamada RPC.
- **Retorno:** `double` — segundos transcurridos, con resolucion de nanosegundos.
- **Uso:** se invoca en las lineas 90, 101, 112 y 123 para imprimir el tiempo de cada una de las cuatro metricas.

##### `main(int argc, char *argv[])` del cliente

- **Linea de inicio:** 37 de `cliente.c`.
- **Requerimiento:** punto de entrada de `cliente`, enlazado con `estadisticos_clnt.c` y `estadisticos_xdr.c`.
- **Parametros:** `argc` — numero de argumentos; `argv[1]` — cantidad; `argv[2]` — semilla.
- **Retorno:** `int` — `EXIT_SUCCESS` si responden los cuatro servicios; `EXIT_FAILURE` si faltan argumentos, falla `clnt_create` o falta alguna respuesta.
- **Uso:** valida `argc != 3`, llama a `parsear_entero`, crea cuatro `CLIENT` con `clnt_create` sobre `127.0.0.1` y UDP (lineas 61-64). Si alguno es `NULL`, informa con `clnt_pcreateerror`, destruye los creados y termina. Rellena `datos_req`, llama a `promedio_1`, `moda_1`, `varianza_1` y `mediana_1` cronometrando cada una, comprueba los punteros devueltos con `clnt_perror`, cuenta las respuestas correctas e imprime la verificacion final. Cierra con `clnt_destroy` en el bucle de la linea 136.

#### Servicio de promedio

##### `promedio_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 17 de `servicio_promedio.c`.
- **Requerimiento:** implementacion del procedimiento `promedio` declarada en `estadisticos.h`; la invoca el despachador generado a mano.
- **Parametros:** `argp` — `cantidad` y `semilla` descodificados; `rqstp` — peticion RPC, marcado como no usado con `(void)rqstp`.
- **Retorno:** `double *` — direccion de `static double resultado`; debe ser estatica para sobrevivir al envio de la respuesta.
- **Uso:** imprime la peticion, `srand(semilla)`, genera `cantidad` edades con `rand() % MAX_EDAD + 1`, es decir, de 1 a 100 al igual que los programas 7, 8 y 9, y las acumula en `uint64_t suma`. Devuelve `suma / cantidad`; si `cantidad <= 0`, devuelve `0.0`.

##### `despachar_promedio(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 45 de `servicio_promedio.c` (estatica).
- **Requerimiento:** sustituye al despachador unico de `estadisticos_svc.c` para que este proceso atienda solo `PROMEDIO_PROG`.
- **Parametros:** `rqstp` — cabecera de la peticion (procedimiento); `transp` — transporte UDP o TCP.
- **Retorno:** `void` — envia la respuesta o el error correspondiente.
- **Uso:** responde `NULLPROC` con `xdr_void`, rechaza otros procedimientos con `svcerr_noproc`, descodifica `datos_req` con `svc_getargs`, llama a `promedio_1_svc`, envia el `double` con `svc_sendreply` y libera los argumentos con `svc_freeargs`.

##### `main(void)` de `servicio_promedio`

- **Linea de inicio:** 80 de `servicio_promedio.c`.
- **Requerimiento:** punto de entrada del nodo 1.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` si falla el registro o cuando `svc_run` termina.
- **Uso:** ejecuta `pmap_unset(PROMEDIO_PROG, PROMEDIO_VER)`, crea transportes con `svcudp_create` y `svctcp_create`, registra `despachar_promedio` para UDP y TCP con `svc_register`, imprime el programa registrado y entra en `svc_run`.

#### Servicio de moda

##### `moda_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 16 de `servicio_moda.c`.
- **Requerimiento:** implementacion del procedimiento `moda` de `estadisticos.h`.
- **Parametros:** `argp` — peticion descodificada; `rqstp` — no usado.
- **Retorno:** `int *` — puntero a `static int resultado` con la moda.
- **Uso:** reinicia el histograma `uint64_t histograma[TAM_HISTOGRAMA]` de 101 entradas, regenera la secuencia con `srand(semilla)` e incrementa `histograma[rand() % MAX_EDAD + 1]`; la entrada 0 queda sin uso porque las edades van de 1 a 100. Parte de `histograma[1]` y recorre los valores en orden ascendente hasta `MAX_EDAD`, sustituyendo el mejor solo cuando la cuenta es estrictamente mayor, por lo que en empate gana el valor menor. Con `cantidad <= 0` devuelve `0`.

##### `despachar_moda(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 53 de `servicio_moda.c` (estatica).
- **Requerimiento:** despachador exclusivo de `MODA_PROG`.
- **Parametros:** `rqstp` — peticion RPC; `transp` — transporte.
- **Retorno:** `void`.
- **Uso:** igual que el despachador de promedio, pero serializa la respuesta con `xdr_int`.

##### `main(void)` de `servicio_moda`

- **Linea de inicio:** 88 de `servicio_moda.c`.
- **Requerimiento:** punto de entrada del nodo 2.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` al fallar o al salir de `svc_run`.
- **Uso:** limpia y registra `MODA_PROG` (`0x20000012`) en UDP y TCP, anuncia el programa y atiende peticiones con `svc_run`.

#### Servicio de varianza

##### `varianza_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 16 de `servicio_varianza.c`.
- **Requerimiento:** implementacion del procedimiento `varianza` de `estadisticos.h`.
- **Parametros:** `argp` — peticion descodificada; `rqstp` — no usado.
- **Retorno:** `double *` — puntero a `static double resultado` con la varianza poblacional.
- **Uso:** primera pasada: `srand(semilla)` y suma de las edades 1 a 100 en `uint64_t` para obtener `media` en `long double`. Segunda pasada: reinicia la semilla y acumula `x * x` en `suma_cuadrados`. Calcula `E[X^2] - E[X]^2` y divide entre `cantidad`; recorta a cero un resultado negativo de magnitud menor que `1e-9` por redondeo. La variable local se llama `var_calculada` porque `estadisticos.h` define la macro `varianza` como `1`.

##### `despachar_varianza(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 59 de `servicio_varianza.c` (estatica).
- **Requerimiento:** despachador exclusivo de `VARIANZA_PROG`.
- **Parametros:** `rqstp` — peticion RPC; `transp` — transporte.
- **Retorno:** `void`.
- **Uso:** descodifica, invoca `varianza_1_svc`, responde con `svc_sendreply` usando `xdr_double` y libera los argumentos; gestiona `NULLPROC` y procedimientos desconocidos.

##### `main(void)` de `servicio_varianza`

- **Linea de inicio:** 94 de `servicio_varianza.c`.
- **Requerimiento:** punto de entrada del nodo 3.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` al fallar o al salir de `svc_run`.
- **Uso:** registra `VARIANZA_PROG` (`0x20000013`) para UDP y TCP y entra en el bucle de atencion.

#### Servicio de mediana

##### `mediana_1_svc(datos_req *argp, struct svc_req *rqstp)`

- **Linea de inicio:** 16 de `servicio_mediana.c`.
- **Requerimiento:** implementacion del procedimiento `mediana` de `estadisticos.h`.
- **Parametros:** `argp` — peticion descodificada; `rqstp` — no usado.
- **Retorno:** `double *` — puntero a `static double resultado`.
- **Uso:** llena el histograma de 101 entradas con la secuencia de la semilla compartida, usando edades de 1 a 100 y dejando sin uso la entrada 0. Calcula los objetivos 1-indexados `(n+1)/2` y `(n+2)/2` (para `n` par son `n/2` y `n/2+1`). Barre el histograma de 1 a `MAX_EDAD` acumulando frecuencias y guarda el primer valor que alcanza cada objetivo en `valor1` y `valor2`; devuelve `(valor1 + valor2) / 2.0`. Si `cantidad <= 0`, devuelve `0.0`.

##### `despachar_mediana(struct svc_req *rqstp, SVCXPRT *transp)`

- **Linea de inicio:** 63 de `servicio_mediana.c` (estatica).
- **Requerimiento:** despachador exclusivo de `MEDIANA_PROG`.
- **Parametros:** `rqstp` — peticion RPC; `transp` — transporte.
- **Retorno:** `void`.
- **Uso:** actualiza el procedimiento `mediana`, usa `xdr_double` para la respuesta y `svc_freeargs` para liberar la entrada.

##### `main(void)` de `servicio_mediana`

- **Linea de inicio:** 98 de `servicio_mediana.c`.
- **Requerimiento:** punto de entrada del nodo 4.
- **Parametros:** ninguno.
- **Retorno:** `int` — `EXIT_FAILURE` al fallar o al salir de `svc_run`.
- **Uso:** registra `MEDIANA_PROG` (`0x20000014`) en UDP y TCP y mantiene el servidor vivo con `svc_run`.

### 8.3 Funciones del sistema y funciones generadas

#### Funciones generadas por rpcgen

##### `promedio_1(datos_req *, CLIENT *)`, `moda_1(datos_req *, CLIENT *)`, `varianza_1(datos_req *, CLIENT *)`, `mediana_1(datos_req *, CLIENT *)`

- **Requerimiento:** prototipos en `estadisticos.h`, cuerpo en `estadisticos_clnt.c` (generado por `rpcgen`).
- **Parametros:** puntero a `datos_req` y manejador `CLIENT`.
- **Retorno:** `double *`, `int *`, `double *` y `double *` respectivamente; `NULL` si `clnt_call` falla. Cada stub usa un `static` para el resultado.
- **Uso:** los invoca el cliente en las lineas 84, 95, 106 y 117. Serializan con `xdr_datos_req`, envian el procedimiento 1 de su programa y reciben con `xdr_double` o `xdr_int`, con un tiempo de espera de 25 segundos.

##### `xdr_datos_req(XDR *, datos_req *)`

- **Requerimiento:** generada por `rpcgen` en `estadisticos_xdr.c`, prototipo en `estadisticos.h`.
- **Parametros:** flujo XDR y puntero a la estructura.
- **Retorno:** `bool_t` — `TRUE` si la codificacion termina bien.
- **Uso:** la usan los stubs de cliente y los despachadores de los cuatro servidores; codifica `cantidad` y `semilla` con dos llamadas a `xdr_int`.

#### Biblioteca RPC / TIRPC

##### `clnt_create(char *host, u_long prognum, u_long versnum, char *nettype)`

- **Requerimiento:** `<rpc/rpc.h>` (incluido por `estadisticos.h`), enlace con `-ltirpc`.
- **Parametros:** aqui `HOST` = `127.0.0.1`, uno de los cuatro numeros de programa, su version 1 y `"udp"`.
- **Retorno:** `CLIENT *` o `NULL` si falla.
- **Uso:** cuatro llamadas en `cliente.c` (lineas 61-64); cada una consulta rpcbind para resolver el puerto de su programa.

##### `clnt_pcreateerror(char *s)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** prefijo de mensaje; aqui un nombre de servicio.
- **Retorno:** `void`, escribe en `stderr`.
- **Uso:** linea 68 del cliente, cuando `clnt_create` devuelve `NULL`.

##### `clnt_perror(CLIENT *clnt, char *s)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** cliente y prefijo (`"promedio_1"`, `"moda_1"`, `"varianza_1"`, `"mediana_1"`).
- **Retorno:** `void`, escribe en `stderr`.
- **Uso:** lineas 87, 98, 109 y 120; evita desreferenciar resultados `NULL`.

##### `clnt_destroy(CLIENT *clnt)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** manejador previamente creado.
- **Retorno:** `void`.
- **Uso:** lineas 70 y 136 del cliente; libera los cuatro manejadores, incluso en la ruta de error.

##### `pmap_unset(u_long prognum, u_long versnum)`

- **Requerimiento:** `<rpc/pmap_clnt.h>`, enlace con `-ltirpc`.
- **Parametros:** programa y version a eliminar del portmapper.
- **Retorno:** `bool_t` — exito al eliminar.
- **Uso:** primera instruccion de cada `main()` de servidor; evita registros obsoletos de ejecuciones anteriores.

##### `svcudp_create(int sock)` y `svctcp_create(int sock, u_int sendsz, u_int recvsz)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** `RPC_ANYSOCK` para que el kernel asigne un puerto efímero; tamanos de buffer 0 en TCP.
- **Retorno:** `SVCXPRT *` o `NULL`.
- **Uso:** llamados en los cuatro servidores para crear los transportes UDP y TCP que luego se registran.

##### `svc_register(SVCXPRT *, u_long, u_long, void (*)(struct svc_req *, SVCXPRT *), int protocol)`

- **Requerimiento:** `<rpc/rpc.h>` / `<rpc/pmap_clnt.h>`.
- **Parametros:** transporte, programa, version, funcion despachadora y `IPPROTO_UDP` o `IPPROTO_TCP`.
- **Retorno:** `bool_t` — `TRUE` si el registro fue aceptado.
- **Uso:** dos llamadas por servidor (UDP y TCP); publica el programa en rpcbind para que `clnt_create` pueda localizarlo.

##### `svc_getargs(SVCXPRT *, xdrproc_t, caddr_t)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** transporte, `xdr_datos_req` y direccion de la estructura `datos_req`.
- **Retorno:** `bool_t` — `FALSE` si la descodificacion falla.
- **Uso:** uno por despachador; si falla se responde con `svcerr_decode`.

##### `svc_sendreply(SVCXPRT *, xdrproc_t, char *)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** transporte, funcion XDR del resultado (`xdr_double`, `xdr_int` o `xdr_void`) y puntero al resultado.
- **Retorno:** `bool_t`.
- **Uso:** envia la metrica calculada; en `NULLPROC` se usa `xdr_void`. El casts `(xdrproc_t)(void *)xdr_void` evita el aviso `-Wcast-function-type` con `-Wall -Wextra`.

##### `svc_freeargs(SVCXPRT *, xdrproc_t, caddr_t)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** transporte, `xdr_datos_req` y la estructura descodificada.
- **Retorno:** `bool_t`.
- **Uso:** al final de cada despachador; si falla se imprime un mensaje y se termina con `EXIT_FAILURE`.

##### `svc_run(void)`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** ninguno.
- **Retorno:** `void` — no retorna en operacion normal.
- **Uso:** ultima instruccion util de cada servidor; mantiene el proceso atendiendo peticiones.

##### `svcerr_noproc`, `svcerr_decode`, `svcerr_systemerr`

- **Requerimiento:** `<rpc/rpc.h>`.
- **Parametros:** `SVCXPRT *` del transporte.
- **Retorno:** `void`.
- **Uso:** notifican, respectivamente, procedimiento desconocido, error de descodificacion y error al enviar la respuesta.

##### `xdr_int`, `xdr_double`, `xdr_void`

- **Requerimiento:** `<rpc/rpc.h>`, implementadas por TIRPC.
- **Parametros:** flujo XDR y, salvo `xdr_void`, puntero al dato.
- **Retorno:** `bool_t`.
- **Uso:** `xdr_int` codifica los dos campos de `datos_req` y la moda; `xdr_double` codifica promedio, varianza y mediana; `xdr_void` responde a `NULLPROC`.

#### Biblioteca C estandar

##### `srand(unsigned int seed)` y `rand(void)`

- **Requerimiento:** `<stdlib.h>`.
- **Parametros:** `srand` recibe la semilla del cliente convertida a `unsigned int`; `rand` no recibe argumentos.
- **Retorno:** `rand` devuelve un entero en `[0, RAND_MAX]`; `srand` no devuelve valor.
- **Uso:** los cuatro servidores reinician la misma secuencia con `srand((unsigned int)argp->semilla)` y toman `rand() % MAX_EDAD + 1`, es decir, edades de 1 a 100. La varianza llama a `srand` dos veces para las dos pasadas.

##### `strtol(const char *, char **, int)`

- **Requerimiento:** `<stdlib.h>`.
- **Parametros:** cadena, puntero al primer caracter no convertido y base 10.
- **Retorno:** `long` convertido.
- **Uso:** linea 19 del cliente, dentro de `parsear_entero`.

##### `clock_gettime(clockid_t, struct timespec *)`

- **Requerimiento:** `<time.h>`; se usa `CLOCK_MONOTONIC`.
- **Parametros:** reloj y estructura de salida.
- **Retorno:** `0` si tiene exito, `-1` si falla.
- **Uso:** ocho llamadas en el cliente (antes y despues de cada una de las cuatro RPC); alimentan `tiempo_transcurrido`.

##### `memset(void *, int, size_t)`

- **Requerimiento:** `<string.h>` en los servidores, `<memory.h>` en el stub generado.
- **Parametros:** destino, byte de relleno y longitud.
- **Retorno:** puntero al destino.
- **Uso:** inicializa `datos_req argumento` a cero en cada despachador antes de `svc_getargs`.

##### `printf`, `fprintf`, `fflush`

- **Requerimiento:** `<stdio.h>`.
- **Parametros:** formato, argumentos variables; `fprintf` recibe ademas el flujo, `fflush` recibe `stdout`.
- **Retorno:** `printf` y `fprintf` devuelven el numero de caracteres escritos (o negativo en error); `fflush` devuelve `0` si tiene exito.
- **Uso:** resultados y verificacion en el cliente, peticiones recibidas y mensajes de arranque en los servidores, y errores por `stderr` mediante `fprintf`.

##### `exit(int status)`

- **Requerimiento:** `<stdlib.h>`.
- **Parametros:** `EXIT_FAILURE` o `EXIT_SUCCESS`.
- **Retorno:** no retorna; cierra el proceso.
- **Uso:** rutas de error de `cliente.c`, `parsear_entero` no lo usa; los servidores terminan si falla el registro o `svc_freeargs`.

### 8.4 Constantes relevantes

- `MAX_EDAD` = `100` en los cuatro servidores: define `rand() % MAX_EDAD + 1`, el mismo rango 1 a 100 de los programas 7, 8 y 9.
- `TAM_HISTOGRAMA` = `MAX_EDAD + 1` = `101` en los servicios de moda y mediana: tamano del histograma; la entrada 0 queda sin uso porque las edades empiezan en 1.
- `HOST` = `"127.0.0.1"` en `cliente.c`: direccion del rpcbind.
- `NUM_SERVICIOS` = `4` en `cliente.c`: numero de programados cliente y de respuestas esperadas.
- `PROMEDIO_PROG` = `0x20000011`, `MODA_PROG` = `0x20000012`, `VARIANZA_PROG` = `0x20000013`, `MEDIANA_PROG` = `0x20000014`, todos con version `1`, definidos en `estadisticos.h` a partir de `estadisticos.x`.

## 9. Diagramas de flujo

### 9.1 Arquitectura de los cuatro nodos

```mermaid
flowchart LR
    U["Usuario: cantidad y semilla"] --> C["cliente"]
    C --> R["rpcbind 127.0.0.1 puerto 111"]
    R --> P["servicio_promedio 0x20000011"]
    R --> M["servicio_moda 0x20000012"]
    R --> V["servicio_varianza 0x20000013"]
    R --> D["servicio_mediana 0x20000014"]
    P --> CP["promedio_1 devuelve double"]
    M --> CM["moda_1 devuelve int"]
    V --> CV["varianza_1 devuelve double"]
    D --> CD["mediana_1 devuelve double"]
    CP --> C
    CM --> C
    CV --> C
    CD --> C
```

### 9.2 Cliente

```mermaid
flowchart TD
    A["main(argc, argv)"] --> B{"argc distinto de 3"}
    B -->|"si"| C["fprintf usage y EXIT_FAILURE"]
    B -->|"no"| D["parsear_entero de cantidad y semilla"]
    D --> E{"datos validos"}
    E -->|"no"| F["fprintf error y EXIT_FAILURE"]
    E -->|"si"| G["cuatro clnt_create sobre UDP"]
    G --> H{"algun cliente es NULL"}
    H -->|"si"| I["clnt_pcreateerror, destruye los creados y EXIT_FAILURE"]
    H -->|"no"| J["promedio_1 y cronometraje"]
    J --> K["moda_1 y cronometraje"]
    K --> L["varianza_1 y cronometraje"]
    L --> N["mediana_1 y cronometraje"]
    N --> O["cuenta respuestas correctas"]
    O --> Q{"respondieron igual a 4"}
    Q -->|"si"| S["imprime verificacion correcta"]
    Q -->|"no"| T["fprintf con el numero de respuestas"]
    S --> U["clnt_destroy de los cuatro clientes"]
    T --> U
    U --> W["EXIT_SUCCESS o EXIT_FAILURE"]
```

### 9.3 Servidor

```mermaid
flowchart TD
    A["main del servicio"] --> B["pmap_unset del programa propio"]
    B --> C["svcudp_create con RPC_ANYSOCK"]
    C --> D["svc_register UDP"]
    D --> E["svctcp_create con RPC_ANYSOCK"]
    E --> F["svc_register TCP"]
    F --> G["svc_run"]
    G --> H{"rq_proc"}
    H -->|"NULLPROC"| I["svc_sendreply con xdr_void"]
    H -->|"procedimiento 1"| J["svc_getargs con xdr_datos_req"]
    H -->|"otro"| K["svcerr_noproc"]
    J --> L{"descodificacion correcta"}
    L -->|"no"| M["svcerr_decode"]
    L -->|"si"| N[" funcion _1_svc del servicio "]
    N --> O["svc_sendreply con xdr_double o xdr_int"]
    O --> P["svc_freeargs"]
    I --> G
    K --> G
    M --> G
    P --> G
```

### 9.4 Generación del dataset y métricas

```mermaid
flowchart TD
    A["srand con la semilla recibida"] --> B["rand modulo 100 mas 1, edades 1 a 100"]
    B --> C["promedio: suma uint64 entre cantidad"]
    B --> D["moda: histograma de 101 entradas, entrada 0 sin uso"]
    B --> E["varianza: primera pasada media y segunda pasada suma de cuadrados"]
    B --> F["mediana: histograma y objetivos n+1 sobre 2 y n+2 sobre 2"]
    C --> G["respuesta al cliente"]
    D --> G
    E --> G
    F --> G
```

## 10. Cumplimiento del enunciado

| Requerimiento | Estado | Evidencia |
|---|:-:|---|
| Cuatro servicios RPC, uno por métrica | Cumplido | `servicio_promedio.c`, `servicio_moda.c`, `servicio_varianza.c`, `servicio_mediana.c`. |
| Cliente envía cantidad y semilla | Cumplido | `datos_req` con dos campos; `xdr_datos_req` los serializa. |
| Misma lógica estadística que programas 7, 8 y 9 | Cumplido | `rand() % MAX_EDAD + 1`, edades 1 a 100 en los cuatro servidores. |
| Cada servidor genera el mismo dataset con `srand` | Cumplido | `srand(semilla)` en los cuatro servicios; resultados repetibles. |
| Números de programa distintos, versión 1 | Cumplido | `0x20000011` a `0x20000014`; verificado con `rpcinfo`. |
| Procedimientos `promedio_1`, `moda_1`, `varianza_1`, `mediana_1` | Cumplido | Nombres en minúsculas en `estadisticos.x` y stubs generados. |
| Cliente imprime resultados y tiempos y verifica las cuatro respuestas | Cumplido | Salida real de la sección 7 con cuatro métricas y línea de verificación. |
| Manejo de errores con `clnt_perror` y `clnt_pcreateerror` | Cumplido | Rutas de error en `cliente.c`. |
| Cierre con `clnt_destroy` | Cumplido | Cierre de los cuatro manejadores al final y en la ruta de error. |
| Generación con `rpcgen` y enlace con `-ltirpc` | Cumplido | Cuatro archivos generados; `-ltirpc` en `LDLIBS`. |
| `make clean` conserva las fuentes manuales | Cumplido | `TARGETS` contiene solo archivos generados. |
| Compilación con `-O2 -Wall -Wextra` sin avisos | Cumplido | `make CFLAGS='-O2 -Wall -Wextra'` terminó con código 0. |
| Diagramas Mermaid sin signos de interrogación | Cumplido | Sección 9; ningún bloque contiene `?` ni `¿`. |

## 11. Conclusión

El programa demuestra que `rpcgen` permite separar la interfaz remota de la lógica de negocio: `estadisticos.x` define cuatro programas y la herramienta produce cabecera, stubs, despachadores y serialización XDR. El trabajo manual se reduce a tres funciones por servicio y tres en el cliente.

La clave de escalabilidad fue no enviar el dataset. Enviar dos enteros en lugar de cien mil edades reduce el tráfico de aproximadamente 400000 bytes a 8 bytes por petición y permite que cada nodo calcule su métrica en paralelo sobre una secuencia idéntica. La semilla compartida hace que el resultado sea reproducible y elimina la necesidad de sincronizar estado entre servidores. Tras la homogeneización, los cuatro nodos generan edades de 1 a 100 con `rand() % 100 + 1`, igual que los programas 7, 8 y 9, por lo que las cuatro métricas son comparables con las de las prácticas anteriores.

La ejecución real confirmó los cuatro valores y que los cuatro procesos responden; además, al repetir la misma semilla los resultados fueron idénticos. La única limitación observada es operativa: registrar programas en rpcbind puede exigir privilegios de root según la configuración del equipo, por lo que se documenta el uso de `sudo ./servicio_X`.

## 12. Anexo

### Anexo A — Archivos de `programs/program-11/`

```text
estadisticos.x          estadisticos.h          estadisticos_clnt.c
estadisticos_svc.c      estadisticos_xdr.c      cliente.c
servicio_promedio.c     servicio_moda.c         servicio_varianza.c
servicio_mediana.c      Makefile                README.md
cliente                 servicio_promedio       servicio_moda
servicio_varianza       servicio_mediana        *.o
```

### Anexo B — Verificación de los bloques de `CODE.md`

```bash
cd reports/programa-11
python3 generate_code.py
python3 - <<'PY'
import re
from pathlib import Path
code = Path('CODE.md').read_text(encoding='utf-8')
bloques = re.findall(r'^```(?:c|make)\n(.*?)^```$', code, re.M | re.S)
fuentes = [
    'programs/program-11/estadisticos.x',
    'programs/program-11/servicio_promedio.c',
    'programs/program-11/servicio_moda.c',
    'programs/program-11/servicio_varianza.c',
    'programs/program-11/servicio_mediana.c',
    'programs/program-11/cliente.c',
    'programs/program-11/Makefile',
]
raiz = Path(__file__).resolve().parents[2]
for bloque, ruta in zip(bloques, fuentes):
    original = (raiz / ruta).read_text(encoding='utf-8').splitlines()
    recuperado = [re.sub(r'^\s*\d+ \| ', '', ln) for ln in bloque.splitlines()]
    assert recuperado == original, ruta
print('Todos los bloques coinciden con las fuentes')
PY
```

Resultado: los siete bloques coincidieron byte a byte con sus archivos originales.

### Anexo C — Archivos de documentación

```text
reports/programa-11/REPORT.md           este reporte
reports/programa-11/CODE.md             codigo numerado y referencia de funciones
reports/programa-11/generate_code.py    generador de CODE.md
```

## 13. Bitácora de prompts

| # | Prompt textual | Sirve | LLM o agente |
|:-:|---|:-:|---|
| 1 | Cómo declaro cuatro programas RPC distintos con una sola versión en un archivo `.x` para `rpcgen` | Sí | OpenCode |
| 2 | Por qué el `estadisticos_svc.c` generado registra los cuatro programas en un solo proceso y cómo hago cuatro servidores separados | Sí | OpenCode |
| 3 | Cómo evito que la macro `varianza` generada por `rpcgen` colisione con una variable local | Sí | OpenCode |
| 4 | Cómo compilo sin avisos con `-Wall -Wextra` si el XDR generado tiene una variable `buf` sin usar | Sí | OpenCode |
| 5 | Cómo evito el aviso `-Wcast-function-type` al responder `NULLPROC` con `xdr_void` | Sí | OpenCode |
| 6 | Cómo mido el tiempo de cada llamada RPC con `clock_gettime(CLOCK_MONOTONIC)` | Sí | OpenCode |
| 7 | Cómo genero bloques de código numerados automáticamente y verifico que sean idénticos a las fuentes | Sí | OpenCode |
| 8 | Cómo documento todas las funciones propias y nativas en `CODE.md` sin referirme a `REPORT.md` | Sí | OpenCode |
| 9 | Cómo homogeneizo el dataset a edades de 1 a 100 para que RPC use la misma lógica que los programas 7, 8 y 9 | Sí | OpenCode |
