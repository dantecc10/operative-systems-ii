# Reporte de la Práctica RPC — Calculadora remota con `rpcgen`

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Práctica de llamadas a procedimientos remotos (RPC) con `rpcgen`
- Tema: Suma y resta remotas de dos enteros
- Alumno: Dante Castelán Carpinteyro
- Fecha: 26 de noviembre de 2026
- Directorio de trabajo: `rpc-practice/`
- Lenguaje y herramientas: C, `rpcgen` 1.4.2 (rpcsvc-proto), `gcc` 13.3.0, glibc 2.39, Linux x86_64 (kernel 7.1.5, base Ubuntu 24.04)

## 2. Objetivo

Implementar un sistema cliente-servidor basado en RPC (Remote Procedure Call) usando `rpcgen` para generar los stubs y las estructuras XDR a partir de una especificación escrita en `suma.x`. El cliente debe enviar dos enteros al servidor y obtener como respuesta la suma y la resta de éstos, de modo que la llamada remota se vea en el código como una llamada a función local.

Además, se pretende:

1. Definir la interfaz remota en el lenguaje de especificación de `rpcgen`.
2. Generar automáticamente cabecera, stubs de cliente, esqueleto de servidor y rutinas de serialización XDR.
3. Escribir a mano únicamente la lógica del cliente (`suma_client.c`) y del servidor (`suma_server.c`).
4. Mantener un `Makefile` que recompile correctamente sin borrar los archivos escritos a mano.
5. Verificar la ejecución real con `7` y `4`, obteniendo `11` y `3`.

## 3. Instrucciones de la actividad

> Realizar un programa RPC con `rpcgen` que sume y reste dos enteros. Definir la estructura de entrada con los dos operandos, declarar el programa, la versión y los procedimientos remotos en un archivo `.x`, generar el código con `rpcgen`, completar el cliente y el servidor, compilar con `make` y probar la comunicación entre dos terminales.

La especificación entregada por la actividad es la de un programa que recibe `host` y dos operandos por línea de comandos, muestra ambos resultados en el cliente y registra en el servidor cada petición atendida.

## 4. Requisitos y entorno

- Sistema operativo Linux con soporte RPC/TIRPC; se comprueba con `rpcinfo -p localhost` que el portmapper está activo en el puerto 111.
- Compiler y utilidades: `gcc` 13.3.0, `make`, `rpcgen` 1.4.2.
- Bibliotecas: RPC sobre TIRPC (`LDLIBS += -ltirpc`), incluidas `<rpc/rpc.h>`, `<stdio.h>` y `<stdlib.h>` de forma indirecta o directa.
- Transporte: UDP (también se registra TCP en el servidor generado).
- Programa RPC: `0x20000001` (536870913 en decimal), versión `1`.
- Compilación:

```bash
cd rpc-practice && make
```

- El `Makefile` es la plantilla generada por `rpcgen`, con una corrección: `suma_client.c` y `suma_server.c` se movieron de `TARGETS`/`TARGETS_*` a `SOURCES_CLNT.c`/`SOURCES_SVC.c`. Por tanto `make clean` borra los generados (`suma.h`, `suma_clnt.c`, `suma_svc.c`, `suma_xdr.c`), los objetos y los ejecutables, pero **conserva las fuentes escritas a mano**.

## 5. Especificación de `suma.x`

El archivo `rpc-practice/suma.x` es la única fuente de la interfaz:

```c
struct entradas {
	int a;
	int b;
};

program CALCULADORA_PROG {
	version CALCULADORA_VER {
		int sumar(entradas) = 1;
		int RESTAR(entradas) = 2;
	} = 1;
} = 0x20000001;
```

- **`struct entradas`**: agrupa los dos operandos (`int a`, `int b`) en un único argumento XDR. `rpcgen` genera `typedef struct entradas entradas` y la función `xdr_entradas()` en `suma_xdr.c`, que codifica ambos campos con `xdr_int`.
- **`program CALCULADORA_PROG`**: identificador del programa remoto, `0x20000001`. Debe ser único en el portmapper; `rpcinfo -p localhost` lo muestra como `536870913`.
- **`version CALCULADORA_VER`**: versión `1`, definida en `suma.h` como `#define CALCULADORA_VER 1`. Permite evolucionar la interfaz sin romper clientes antiguos.
- **Procedimientos**:
  - `sumar(entradas) = 1`: devuelve `int`; su stub cliente es `sumar_1()` y su implementación en el servidor es `sumar_1_svc()`.
  - `RESTAR(entradas) = 2`: devuelve `int`; su stub cliente es `restar_1()` y su implementación es `restar_1_svc()`. El nombre en mayúsculas se conserva tal cual aparece en `.x` y da lugar al procedimiento número 2.
- En `suma.h` aparecen también las macros `#define sumar 1` y `#define RESTAR 2`, junto con los prototipos de las cuatro funciones anteriores y de `xdr_entradas()`.

## 6. Flujo cliente-servidor

1. El usuario ejecuta `./suma_client localhost 7 4`.
2. `main()` valida los argumentos, convierte `7` y `4` con `atoi()` y llama a `calculadora_prog_1()`.
3. `calculadora_prog_1()` crea un `CLIENT` con `clnt_create()`; la biblioteca RPC consulta el portmapper para saber en qué puerto escucha `0x20000001` versión 1 sobre UDP.
4. Se rellenan dos variables `entradas` (`sumar_1_arg` y `restar_1_arg`) con los operandos.
5. `sumar_1()` y `restar_1()` (stubs generados en `suma_clnt.c`) serializan la estructura con `xdr_entradas` y envían los procedimientos 1 y 2 mediante `clnt_call()`, con un tiempo de espera de 25 segundos.
6. En el servidor, el despachador `calculadora_prog_1()` de `suma_svc.c` recibe cada petición, decide el procedimiento con `rqstp->rq_proc`, descodifica los argumentos con `svc_getargs()` y llama a `sumar_1_svc()` o `restar_1_svc()`.
7. Cada función del servidor imprime la petición, calcula el resultado y devuelve un puntero a una variable `static int` (necesaria para que el valor siga vivo durante `svc_sendreply()`).
8. El stub responde con `svc_sendreply()` usando `xdr_int`; el cliente recibe el entero, comprueba que el puntero no sea `NULL` y lo imprime.
9. `clnt_destroy()` libera el cliente. El servidor permanece en `svc_run()` atendiendo nuevas peticiones.

## 7. Implementación realizada

### 7.1 Código generado frente a código escrito a mano

| Archivo | Origen | Contenido |
|---|---|---|
| `suma.x` | Escrito a mano | Especificación de la interfaz (`entradas`, programa, versión, procedimientos). |
| `suma.h` | Generado por `rpcgen` | Constantes, `typedef`, prototipos de stubs y de `xdr_entradas()`. |
| `suma_clnt.c` | Generado por `rpcgen` | `sumar_1()` y `restar_1()`: serializan y ejecutan `clnt_call()`. |
| `suma_svc.c` | Generado por `rpcgen` | Despachador `calculadora_prog_1()`, registro UDP/TCP y `svc_run()`. |
| `suma_xdr.c` | Generado por `rpcgen` | `xdr_entradas()`: codifica los dos enteros. |
| `suma_client.c` | **Escrito a mano** | `calculadora_prog_1()` y `main()` del cliente. |
| `suma_server.c` | **Escrito a mano** | `sumar_1_svc()` y `restar_1_svc()`. |
| `Makefile` | Plantilla `rpcgen` adaptada | Compila y limpia sin eliminar `suma_client.c` ni `suma_server.c`. |

### 7.2 Correcciones aplicadas

- **Inicialización de `restar_1_arg`**: el esqueleto generado por `rpcgen` deja `restar_1_arg` sin asignar. El cliente original enviaba valores indeterminados para la resta; ahora se ejecuta `restar_1_arg.a = num1; restar_1_arg.b = num2;` antes de la llamada, igual que con `sumar_1_arg`. Por eso el resultado es `3` y no un valor aleatorio.
- **Validación de argumentos**: `main()` comprueba `if (argc < 4)` antes de leer `argv[2]` y `argv[3]`; muestra `usage: ./suma_client server_host a b` y sale con código `1`. Sin esta corrección, una invocación incompleta leía fuera del vector de argumentos.

### 7.3 Funciones propias

#### `calculadora_prog_1(char *host, int num1, int num2)`

- **Requerimiento:** definida en `suma_client.c` (línea 9) y declarada implícitamente antes de `main()`; usa `CLIENT`, `entradas`, `CALCULADORA_PROG` y `CALCULADORA_VER` de `suma.h`.
- **Parámetros:** `char *host` — servidor al que se conecta; `int num1`, `int num2` — operandos introducidos por el usuario.
- **Retorno:** `void`; comunica los resultados mediante `printf()`.
- **Uso:** crea el cliente UDP, rellena `sumar_1_arg` y `restar_1_arg`, llama a `sumar_1()` y `restar_1()`, verifica cada resultado con `NULL`, imprime los dos valores y destruye el cliente con `clnt_destroy()`.

#### `main(int argc, char *argv[])` del cliente

- **Requerimiento:** punto de entrada de `suma_client`, enlazado con `suma_clnt.c` y `suma_xdr.c`.
- **Parámetros:** `int argc` — número de argumentos; `char *argv[]` — `argv[1]` host, `argv[2]` y `argv[3]` operandos.
- **Retorno:** `int` — `0` si termina correctamente; `1` si `argc < 4`.
- **Uso:** valida la línea de comandos (corrección aplicada), Convierte los operandos con `atoi()`, llama a `calculadora_prog_1(host, n1, n2)` y finaliza con `exit(0)`.

#### `sumar_1_svc(entradas *argp, struct svc_req *rqstp)`

- **Requerimiento:** implementación manual del procedimiento 1, prototipo en `suma.h`, invocada por el despachador de `suma_svc.c`.
- **Parámetros:** `entradas *argp` — operandos descodificados; `struct svc_req *rqstp` — metadata de la petición, sin usar en el cuerpo.
- **Retorno:** `int *` — dirección de `static int result` con `argp->a + argp->b`; debe ser estática para sobrevivir al envío de la respuesta.
- **Uso:** imprime `Servidor: Recibida petición de suma para %d y %d`, calcula y devuelve la suma al stub.

#### `restar_1_svc(entradas *argp, struct svc_req *rqstp)`

- **Requerimiento:** implementación manual del procedimiento 2, prototipo en `suma.h`, invocada por el despachador de `suma_svc.c`.
- **Parámetros:** `entradas *argp` — operandos descodificados; `struct svc_req *rqstp` — metadata de la petición, sin usar.
- **Retorno:** `int *` — dirección de `static int result` con `argp->a - argp->b`.
- **Uso:** imprime `Servidor: Recibida petición de resta para %d y %d`, calcula y devuelve la resta al stub.

### 7.4 Funciones nativas y generadas utilizadas

#### `clnt_create()`

- **Requerimiento:** `<rpc/rpc.h>` vía `suma.h`; biblioteca TIRPC (`-ltirpc`).
- **Parámetros:** `char *host`, `u_long prognum`, `u_long versnum`, `char *nettype`; aquí `host`, `CALCULADORA_PROG`, `CALCULADORA_VER`, `"udp"`.
- **Retorno:** `CLIENT *`, o `NULL` si falla.
- **Uso:** crea el cliente y resuelve el programa remoto a través del portmapper (línea 18 del cliente).

#### `clnt_pcreateerror()`

- **Requerimiento:** `<rpc/rpc.h>` vía `suma.h`.
- **Parámetros:** `char *s` — prefijo; aquí `host`.
- **Retorno:** `void`, escribe en `stderr`.
- **Uso:** informa del fallo de `clnt_create()` antes de `exit(1)` (línea 20).

#### `clnt_perror()`

- **Requerimiento:** `<rpc/rpc.h>` vía `suma.h`.
- **Parámetros:** `CLIENT *clnt`, `char *s` — aquí `"call failed"`.
- **Retorno:** `void`, escribe en `stderr`.
- **Uso:** se llama cuando `sumar_1()` o `restar_1()` devuelven `NULL` (líneas 33 y 40), evitando desreferenciar un resultado inválido.

#### `clnt_destroy()`

- **Requerimiento:** `<rpc/rpc.h>` vía `suma.h`.
- **Parámetros:** `CLIENT *clnt` — manejador creado por `clnt_create()`.
- **Retorno:** `void`.
- **Uso:** libera el cliente al terminar `calculadora_prog_1()` (línea 46).

#### `sumar_1()`

- **Requerimiento:** stub generado por `rpcgen` en `suma_clnt.c`, prototipo en `suma.h`.
- **Parámetros:** `entradas *argp`, `CLIENT *clnt`.
- **Retorno:** `int *` — resultado estático o `NULL` si `clnt_call()` falla.
- **Uso:** serializa `sumar_1_arg` con `xdr_entradas`, envía procedimiento `sumar` (1) y recibe `xdr_int` con timeout de 25 s (línea 31).

#### `restar_1()`

- **Requerimiento:** stub generado por `rpcgen` en `suma_clnt.c`, prototipo en `suma.h`.
- **Parámetros:** `entradas *argp`, `CLIENT *clnt`.
- **Retorno:** `int *` — resultado estático o `NULL` si falla.
- **Uso:** envía `restar_1_arg` —ya inicializada con los dos operandos— al procedimiento `RESTAR` (2) (línea 38).

#### `printf()`

- **Requerimiento:** `<stdio.h>` (llegado a través de `<rpc/rpc.h>` en el cliente y del stub en el servidor).
- **Parámetros:** `const char *format` y argumentos variables.
- **Retorno:** `int` — caracteres escritos o valor negativo en error.
- **Uso:** muestra los resultados en el cliente, el mensaje de uso y las peticiones recibidas en el servidor.

#### `atoi()`

- **Requerimiento:** `<stdlib.h>`.
- **Parámetros:** `const char *nptr` — cadena a convertir.
- **Retorno:** `int` — valor convertido, o `0` si la cadena no es numérica.
- **Uso:** convierte `argv[2]` y `argv[3]` a enteros en `main()` (líneas 61-62).

#### `exit()`

- **Requerimiento:** `<stdlib.h>`.
- **Parámetros:** `int status` — `0` éxito, `1` error.
- **Retorno:** no retorna.
- **Uso:** termina con error si falla la conexión o faltan argumentos, y con `0` al finalizar `main()`.

## 8. Diagramas de flujo

### 8.1 Cliente `main()`

```mermaid
flowchart TD
    A["main(argc, argv)"] --> B{"argc menor que 4"}
    B -->|"Sí"| C["printf usage y exit(1)"]
    B -->|"No"| D["host = argv[1]"]
    D --> E["n1 = atoi(argv[2]); n2 = atoi(argv[3])"]
    E --> F["calculadora_prog_1 con host n1 n2"]
    F --> G["exit(0)"]
```

### 8.2 Cliente `calculadora_prog_1()`

```mermaid
flowchart TD
    A["calculadora_prog_1(host, num1, num2)"] --> B["clnt_create(host, CALCULADORA_PROG, CALCULADORA_VER, udp)"]
    B --> C{"clnt es NULL"}
    C -->|"Sí"| D["clnt_pcreateerror(host) y exit(1)"]
    C -->|"No"| E["sumar_1_arg = num1, num2"]
    E --> F["restar_1_arg = num1, num2"]
    F --> G["sumar_1 con sumar_1_arg"]
    G --> H{"resultado es NULL"}
    H -->|"Sí"| I["clnt_perror(call failed)"]
    H -->|"No"| J["printf resultado de la suma"]
    I --> K["restar_1 con restar_1_arg"]
    J --> K
    K --> L{"resultado de resta es NULL"}
    L -->|"Sí"| M["clnt_perror(call failed)"]
    L -->|"No"| N["printf resultado de la resta"]
    M --> O["clnt_destroy(clnt)"]
    N --> O
```

### 8.3 Servidor: registro y despacho

```mermaid
flowchart TD
    A["main del servidor generado"] --> B["pmap_unset(CALCULADORA_PROG, CALCULADORA_VER)"]
    B --> C["svcudp_create y svc_register UDP"]
    C --> D["svctcp_create y svc_register TCP"]
    D --> E["svc_run"]
    E --> F{"valor de rqstp rq_proc"}
    F -->|"NULLPROC"| G["svc_sendreply xdr_void"]
    F -->|"sumar"| H["svc_getargs xdr_entradas"]
    F -->|"RESTAR"| H
    F -->|"otro"| I["svcerr_noproc"]
    H --> J{"procedimiento elegido"}
    J -->|"sumar"| K["sumar_1_svc"]
    J -->|"RESTAR"| L["restar_1_svc"]
    K --> M["svc_sendreply xdr_int"]
    L --> M
    M --> N["svc_freeargs"]
```

### 8.4 Funciones del servidor escritas a mano

```mermaid
flowchart TD
    A["sumar_1_svc(argp, rqstp)"] --> B["printf peticion de suma"]
    B --> C["result = argp->a + argp->b"]
    C --> D["return &result"]
    E["restar_1_svc(argp, rqstp)"] --> F["printf peticion de resta"]
    F --> G["result = argp->a - argp->b"]
    G --> H["return &result"]
```

## 9. Ejecución real

Compilación (el `make clean && make` regenera los archivos sin borrar los manuales):

```bash
cd rpc-practice && make
```

Salida observada:

```text
cc -g    -c -o suma_client.o suma_client.c
cc -g    -c -o suma_clnt.o suma_clnt.c
cc -g    -c -o suma_xdr.o suma_xdr.c
cc -g     -o suma_client suma_client.o suma_clnt.o suma_xdr.o -ltirpc
cc -g    -c -o suma_server.o suma_server.c
cc -g    -c -o suma_svc.o suma_svc.c
cc -g     -o suma_server suma_server.o suma_svc.o suma_xdr.o -ltirpc
```

Terminal 1 — arrancar el servidor:

```bash
sudo ./suma_server
```

Terminal 2 — invocar los dos procedimientos remotos:

```bash
./suma_client localhost 7 4
```

Salida del cliente:

```text
Cliente: El resultado de la suma remota es: 11
Cliente: El resultado de la resta remota es: 3
```

Salida del servidor:

```text
Servidor: Recibida petición de suma para 7 y 4
Servidor: Recibida petición de resta para 7 y 4
```

Prueba de la validación de argumentos:

```text
$ ./suma_client localhost 7
usage: ./suma_client server_host a b
$ echo $?
1
```

Nota: si la salida del servidor se redirige a un archivo, `printf` queda totalmente buffered; para ver los mensajes de inmediato se puede usar `stdbuf -oL ./suma_server`. En una terminal interactiva no hace falta.

## 10. Cumplimiento del enunciado

| Requerimiento | Estado | Evidencia |
|---|:-:|---|
| Especificación `.x` con estructura, programa, versión y dos procedimientos | Cumplido | `suma.x`: `entradas`, `CALCULADORA_PROG`, versión 1, `sumar=1`, `RESTAR=2`. |
| Generación de stubs y XDR con `rpcgen` | Cumplido | `suma.h`, `suma_clnt.c`, `suma_svc.c`, `suma_xdr.c`. |
| Cliente que envía dos enteros y muestra suma y resta | Cumplido | `suma_client.c`, salida `11` y `3`. |
| Servidor que atiende e imprime cada petición | Cumplido | `suma_server.c`, dos mensajes en el servidor. |
| Número de programa `0x20000001` | Cumplido | `rpcinfo -p localhost` muestra `536870913  1  udp ...`. |
| `make clean && make` sin perder fuentes manuales | Cumplido | `TARGETS` only contiene archivos generados; verificado con `sha256sum`. |
| `restar_1_arg` inicializada y `argc` validada | Cumplido | Correcciones descritas en 7.2. |

## 11. Conclusión

La práctica muestra cómo `rpcgen` separa claramente la interfaz (`suma.x`) de la lógica de negocio (`suma_client.c` y `suma_server.c`). El programador escribe dos funciones de cliente y dos de servidor, mientras que la serialización XDR, el registro en portmapper, el despacho de procedimientos y la gestión de `clnt_call` son generados automáticamente. La ejecución real confirmó que los dos procedimientos devuelven `11` y `3` para `7` y `4`, y que el servidor recibe una petición por cada operación. Las dos correcciones aplicadas —inicializar `restar_1_arg` y validar `argc`— fueron decisivas: la primera garantiza un resultado determinista y la segunda evita accesos inválidos a la línea de comandos. Finalmente, el arreglo del `Makefile` evita un fallo ya ocurrido anteriormente: `make clean` borraba las fuentes escritas a mano.

## 12. Anexo

### Anexo A — Archivos del directorio `rpc-practice/`

```text
Makefile        suma.x          suma.h          suma_clnt.c
suma_svc.c      suma_xdr.c      suma_client.c   suma_server.c
suma_client     suma_server     *.o
```

### Anexo B — Fragmento relevante del `Makefile` corregido

```make
# Código escrito a mano: se mantiene en SOURCES_* para que "clean" no lo borre.
SOURCES_CLNT.c = suma_client.c
SOURCES_SVC.c = suma_server.c
SOURCES.x = suma.x

# Sólo los archivos generados por rpcgen se tratan como TARGETS.
TARGETS_SVC.c = suma_svc.c suma_xdr.c
TARGETS_CLNT.c = suma_clnt.c suma_xdr.c
TARGETS = suma.h suma_xdr.c suma_clnt.c suma_svc.c
```

### Anexo C — Registro del servicio RPC

```text
$ rpcinfo -p localhost
    100000    4   tcp    111  portmapper
    100000    3   tcp    111  portmapper
    100000    2   tcp    111  portmapper
    100000    4   udp    111  portmapper
    100000    3   udp    111  portmapper
    100000    2   udp    111  portmapper
 536870913    1   udp  50614
```

### Anexo D — Comandos de verificación

```bash
cd rpc-practice
sha256sum suma_client.c suma_server.c suma.x > /tmp/rpc.sha
make clean && make
sha256sum -c /tmp/rpc.sha
```

## 13. Bitácora de prompts

| # | Prompt textual | ¿Sirve? | LLM / Agente |
|:-:|:-:|:-:|:-:|
| 1 | ¿Cómo se declara un programa RPC y sus procedimientos en un archivo `.x` para `rpcgen`? | Sí | Gemini |
| 2 | ¿Qué archivos genera `rpcgen` a partir de una especificación `.x`? | Sí | Gemini |
| 3 | ¿Por qué la función `_svc` debe devolver un puntero a una variable `static`? | Sí | Gemini |
| 4 | ¿Cómo se usa `clnt_create` y `clnt_destroy` en un cliente RPC sobre UDP? | Sí | Gemini |
| 5 | ¿Qué significado tiene el número de programa `0x20000001` y cómo se consulta con `rpcinfo`? | Sí | Gemini |
| 6 | ¿Cómo evito que `make clean` borre los archivos `suma_client.c` y `suma_server.c` escritos a mano? | Sí | OpenCode |
| 7 | ¿Por qué la resta daba un valor incorrecto y cómo se inicializa `restar_1_arg`? | Sí | OpenCode |
| 8 | ¿Cómo genero un documento con bloques de código numerados automáticamente desde los archivos fuente? | Sí | OpenCode |
