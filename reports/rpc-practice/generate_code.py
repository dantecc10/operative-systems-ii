#!/usr/bin/env python3
"""Genera CODE.md a partir de los archivos reales de rpc-practice/.

Los bloques de código se numeran con anchura 4 y el separador ' | ';
de este modo son copia exacta de las fuentes una vez quitado el prefijo.
"""

from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
RPC = ROOT / "rpc-practice"
OUT = Path(__file__).resolve().parent / "CODE.md"

SOURCES = [
    ("rpc-practice/suma.x", RPC / "suma.x"),
    ("rpc-practice/suma_client.c", RPC / "suma_client.c"),
    ("rpc-practice/suma_server.c", RPC / "suma_server.c"),
]

REFERENCE = r"""
## 2. Funciones propias

#### `calculadora_prog_1(char *host, int num1, int num2)`

- **Línea de inicio:** 9 (`suma_client.c`).
- **Requerimiento:** declarada en el cliente escrito a mano; usa la interfaz generada por `rpcgen` en `suma.h` (`CLIENT`, `entradas`, `CALCULADORA_PROG`, `CALCULADORA_VER`).
- **Parámetros:** `char *host` — nombre o dirección del servidor; `int num1` y `int num2` — operands introducidos por el usuario.
- **Retorno:** `void` — no devuelve valor; imprime los dos resultados en `stdout`.
- **Uso:** crea el cliente RPC con `clnt_create()` sobre UDP; si falla, informa con `clnt_pcreateerror()` y termina. Copia `num1`/`num2` en `sumar_1_arg.a/.b` y en `restar_1_arg.a/.b` (ámbitos dos campos de la estructura XDR, ambos inicializados). Invoca `sumar_1()` y `restar_1()`, comprueba cada puntero devuelto, imprime `11` y `3` para `7` y `4`, y libera el cliente con `clnt_destroy()`.

#### `main(int argc, char *argv[])` del cliente

- **Línea de inicio:** 51 (`suma_client.c`).
- **Requerimiento:** punto de entrada del ejecutable `suma_client`, compilado con `suma_clnt.c` y `suma_xdr.c`.
- **Parámetros:** `int argc` — número de argumentos; `char *argv[]` — `argv[1]` es el host, `argv[2]` y `argv[3]` los dos enteros.
- **Retorno:** `int` — `0` al terminar correctamente; `1` si faltan argumentos.
- **Uso:** valida `argc < 4` antes de leer `argv` (corrección aplicada: sin esta validación se leía memoria fuera del vector). Guarda el host, convierte los dos operandos con `atoi()` y delega en `calculadora_prog_1()`; finaliza con `exit(0)`.

#### `sumar_1_svc(entradas *argp, struct svc_req *rqstp)`

- **Línea de inicio:** 9 (`suma_server.c`).
- **Requerimiento:** implementación manual del procedimiento remoto `sumar` (número 1) declarada en `suma.h`; es llamada por el despachador `calculadora_prog_1()` de `suma_svc.c`.
- **Parámetros:** `entradas *argp` — argumentos XDR descodificados (`a`, `b`); `struct svc_req *rqstp` — petición RPC (no se usa en el cuerpo).
- **Retorno:** `int *` — puntero a `result`, variable `static` que contiene `argp->a + argp->b`; el puntero debe sobrevivir al envío de la respuesta, por eso es estática.
- **Uso:** imprime `Servidor: Recibida petición de suma para %d y %d`, calcula la suma y devuelve el resultado al stub generado, que lo serializa con `xdr_int` y responde al cliente.

#### `restar_1_svc(entradas *argp, struct svc_req *rqstp)`

- **Línea de inicio:** 21 (`suma_server.c`).
- **Requerimiento:** implementación manual del procedimiento remoto `RESTAR` (número 2) declarada en `suma.h`; es llamada por el despachador `calculadora_prog_1()` de `suma_svc.c`.
- **Parámetros:** `entradas *argp` — argumentos XDR descodificados (`a`, `b`); `struct svc_req *rqstp` — petición RPC (no se usa en el cuerpo).
- **Retorno:** `int *` — puntero a `result`, variable `static` con `argp->a - argp->b`.
- **Uso:** imprime `Servidor: Recibida petición de resta para %d y %d`, calcula la resta y devuelve el puntero al stub para que `svc_sendreply()` transmita el entero al cliente.

## 3. Funciones del sistema

#### `clnt_create()`

- **Requerimiento:** `<rpc/rpc.h>` (incluido indirectamente por `suma.h`), enlazar con la biblioteca RPC (`-ltirpc` en este Makefile).
- **Parámetros:** `char *host`, `u_long prognum`, `u_long versnum`, `char *nettype`; aquí `"localhost"`, `CALCULADORA_PROG`, `CALCULADORA_VER` y `"udp"`.
- **Retorno:** `CLIENT *` — manejador de cliente, o `NULL` si no se pudo crear.
- **Uso:** se llama en `calculadora_prog_1()` (línea 18) para localizar el programa remoto mediante portmapper y preparar la conexión UDP. Si devuelve `NULL`, se informa y se termina.

#### `clnt_pcreateerror()`

- **Requerimiento:** `<rpc/rpc.h>`, incluido por `suma.h`.
- **Parámetros:** `char *s` — prefijo que identifica el host o la operación; aquí `host`.
- **Retorno:** `void` — escribe el mensaje en `stderr`.
- **Uso:** se invoca tras un `clnt_create()` fallido (línea 20) para mostrar la causa del error antes de `exit(1)`.

#### `clnt_perror()`

- **Requerimiento:** `<rpc/rpc.h>`, incluido por `suma.h`.
- **Parámetros:** `CLIENT *clnt` — cliente RPC; `char *s` — prefijo del mensaje, aquí `"call failed"`.
- **Retorno:** `void` — imprime en `stderr` el último error del cliente.
- **Uso:** se usa en los dos fallos de llamada (líneas 33 y 40), cuando `sumar_1()` o `restar_1()` devuelven `NULL`; evita desreferenciar un resultado inválido.

#### `clnt_destroy()`

- **Requerimiento:** `<rpc/rpc.h>`, incluido por `suma.h`.
- **Parámetros:** `CLIENT *clnt` — cliente previamente creado.
- **Retorno:** `void`.
- **Uso:** se llama al final de `calculadora_prog_1()` (línea 46) para liberar los recursos del cliente RPC; equivale al cierre de la conexión.

#### `sumar_1()`

- **Requerimiento:** función cliente generada por `rpcgen` en `suma_clnt.c`, prototipo en `suma.h`.
- **Parámetros:** `entradas *argp` — estructura con `a` y `b`; `CLIENT *clnt` — manejador de cliente.
- **Retorno:** `int *` — puntero al resultado estático, o `NULL` si `clnt_call()` falla.
- **Uso:** invocada en la línea 31; serializa `entradas` con `xdr_entradas`, envía el procedimiento `sumar` (1) y recibe el entero con `xdr_int` con un tiempo de espera de 25 segundos.

#### `restar_1()`

- **Requerimiento:** función cliente generada por `rpcgen` en `suma_clnt.c`, prototipo en `suma.h`.
- **Parámetros:** `entradas *argp` — estructura con `a` y `b`; `CLIENT *clnt` — manejador de cliente.
- **Retorno:** `int *` — puntero al resultado estático, o `NULL` si falla la llamada.
- **Uso:** invocada en la línea 38; empaqueta `restar_1_arg` (corregida para tener `a` y `b` inicializados) y solicita el procedimiento `RESTAR` (2) al servidor.

#### `printf()`

- **Requerimiento:** `<stdio.h>`, incluido por `suma.h` a través de `<rpc/rpc.h>` en este proyecto.
- **Parámetros:** `const char *format` y una lista variable de argumentos.
- **Retorno:** `int` — número de caracteres escritos, o negativo en caso de error.
- **Uso:** imprime los resultados en el cliente (líneas 35 y 42), el mensaje de uso (línea 56) y los mensajes de petición recibida en el servidor (líneas 14 y 26 de `suma_server.c`).

#### `atoi()`

- **Requerimiento:** `<stdlib.h>`.
- **Parámetros:** `const char *nptr` — cadena a convertir (`argv[2]` y `argv[3]`).
- **Retorno:** `int` — valor numérico; `0` si la cadena no comienza con un entero válido.
- **Uso:** convierte los dos argumentos de texto de la línea de comandos a enteros antes de pasarlos a `calculadora_prog_1()` (líneas 61 y 62).

#### `exit()`

- **Requerimiento:** `<stdlib.h>`.
- **Parámetros:** `int status` — código de salida (`0` éxito, `1` error).
- **Retorno:** no retorna; termina el proceso y cierra los flujos abiertos.
- **Uso:** aborta con `1` si falla `clnt_create()` (línea 21) o si faltan argumentos (línea 57), y termina con `0` al finalizar `main()` (línea 65).
"""


def numbered_block(path):
    lines = path.read_text(encoding="utf-8").splitlines()
    return "\n".join(f"{i:4d} | {line}" for i, line in enumerate(lines, 1))


def main():
    parts = [
        "# Práctica RPC con rpcgen — Código y referencia de funciones",
        "",
        "El código mostrado es copia exacta de `rpc-practice/suma.x`, "
        "`rpc-practice/suma_client.c` y `rpc-practice/suma_server.c`; "
        "los números y el separador `|` son sólo una numeración añadida para su lectura.",
        "",
        "## 1. Código completo",
        "",
    ]
    for label, path in SOURCES:
        parts.append(f"### `{label}`")
        parts.append("")
        parts.append("```c")
        parts.append(numbered_block(path))
        parts.append("```")
        parts.append("")
    parts.append(REFERENCE.strip())
    parts.append("")
    OUT.write_text("\n".join(parts), encoding="utf-8")
    print(f"Generado {OUT}")


if __name__ == "__main__":
    main()
