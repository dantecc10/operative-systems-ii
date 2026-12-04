#!/usr/bin/env python3
"""Genera reports/programa-10/CODE.md con bloques numerados a partir de los
archivos reales del repositorio.

El prefijo de cada linea es f"{numero:4d} | ": al quitarlo (con la expresion
regular ^\\s*\\d+ \\| ) se recupera exactamente el contenido del archivo.
"""

from pathlib import Path

AQUI = Path(__file__).resolve().parent
RAIZ = AQUI.parents[1]

# (ruta relativa a la raiz del repo, lenguaje, titulo de la parte)
PARTES = [
    (
        "Parte 1.1",
        "La sesión real en el servidor: el contenedor mínimo",
        [
            ("programs/program-10/contenedor-gcc/Dockerfile", "dockerfile"),
            ("programs/program-10/contenedor-gcc/main.c", "c"),
        ],
    ),
    (
        "Parte 1.2",
        "La imagen de desarrollo de la materia",
        [
            ("programs/Dockerfile.dev", "dockerfile"),
            ("docker/build-programs.sh", "bash"),
        ],
    ),
    (
        "Parte 1.3",
        "Segunda variante ya implementada: el stack de CUEP con Docker Compose",
        [
            ("programs/program-10/backend.Dockerfile", "dockerfile"),
            ("programs/program-10/frontend.Dockerfile", "dockerfile"),
            ("programs/program-10/docker-compose.yml", "yaml"),
            ("programs/program-10/scripts/importar-dev.sh", "bash"),
            ("programs/program-10/scripts/stack.sh", "bash"),
            ("programs/program-10/scripts/backend-host.sh", "bash"),
        ],
    ),
]


def bloque(ruta: Path, lenguaje: str) -> str:
    # split("\n") deja un elemento final vacio cuando el archivo termina en
    # salto de linea: al quitar los prefijos y unir con "\n" se recupera el
    # archivo byte a byte.
    lineas = ruta.read_text(encoding="utf-8").split("\n")
    cuerpo = "\n".join(f"{i:4d} | {linea}" for i, linea in enumerate(lineas, 1))
    return f"```{lenguaje}\n{cuerpo}\n```"


CABECERA = """# Programa 10 — Material de estudio autónomo: Docker y el empaquetado de dependencias

Documento autocontenido: incluye el código íntegro de los archivos empleados en
la práctica y la explicación de cada función propia y de cada llamada al
sistema. No se necesita ningún otro documento para estudiarlo.

**Convención de los bloques:** cada bloque es una copia exacta de su archivo,
numerada con anchura 4 y el separador `|`. Al quitar el prefijo `NNNN | ` se
obtiene el fichero original byte a byte, incluido el salto de línea final
(por eso el último número de cada bloque corresponde a una línea vacía).

**Qué hay dentro:**

| Parte | Contenido | Para qué |
|---|---|---|
| 1.1 | `contenedor-gcc/Dockerfile` y `contenedor-gcc/main.c` | La sesión real en el servidor: imagen mínima `FROM gcc` con un monitor de `/proc` |
| 1.2 | `Dockerfile.dev` y `build-programs.sh` | La imagen de desarrollo de la materia, con las dependencias reales de los programas en C |
| 1.3 | Los dos Dockerfiles, el Compose y los tres scripts de CUEP | Segunda variante ya implementada, que queda documentada pero no es la entrega final |

Las secciones 2 y 3 analizan el programa de la parte 1.1: sus funciones
propias y las funciones del sistema que usa.
"""

FUNCIONES_PROPIAS = """## 2. Funciones propias

Todas están en `programs/program-10/contenedor-gcc/main.c` (259 líneas). El
programa es un **monitor de `/proc`**: mantiene una lista enlazada de los PID
que ve vivos y, cada cinco segundos, vuelve a recorrer `/proc` para detectar
altas y bajas.

### 2.0 La estructura de datos (líneas 7-12)

```c
typedef struct Nodo
{
    int pid;
    int visto;
    struct Nodo *siguiente;
} Nodo;
```

`pid` es el identificador del proceso, `visto` es la marca de "lo vi en la
última pasada" y `siguiente` es el puntero al nodo siguiente. La marca `visto`
es lo que permite detectar las bajas recorrendo **una sola vez** la lista.

### 2.1 `es_numero()` — líneas 15-29

- **Propósito:** comprobar que el nombre de una entrada de `/proc` es
  puramente numérico, es decir, que es el nombre de un PID.
- **Parámetros:** `const char *nombre`, el nombre de la entrada.
- **Retorno:** `int`, `1` si todos los caracteres son dígitos, `0` en caso
  contrario (incluida la cadena vacía).
- **Papel concreto:** filtra las entradas no numéricas de `/proc` (`.`, `..`,
  `sys`, `net`, `self`, …). Usa `isdigit((unsigned char)nombre[i])`: el
  `cast` a `unsigned char` es obligatorio, porque `isdigit` con un valor
  negativo es comportamiento indefinido.

### 2.2 `buscar_pid()` — líneas 32-45

- **Propósito:** buscar un PID dentro de la lista.
- **Parámetros:** `Nodo *lista` (la cabeza) e `int pid`.
- **Retorno:** `Nodo *`, el nodo si el PID está en la lista, `NULL` si no.
- **Papel concreto:** en el bucle de `main`, decide si un PID del recorrido es
  un proceso ya conocido (se marca como visto) o uno nuevo (se agrega). Es
  una búsqueda lineal O(n) con n = número de procesos vivos: más que
  suficiente para el objetivo y sin complicar el código.

### 2.3 `agregar()` — líneas 48-79

- **Propósito:** insertar un PID nuevo al final de la lista.
- **Parámetros:** `Nodo **lista`, doble puntero para poder actualizar la
  cabeza, e `int pid`.
- **Retorno:** `void`.
- **Papel concreto:** reserva el nodo con `malloc`, comprueba el resultado (y
  llama a `perror` si falla), inicializa `pid`, `visto = 1` y
  `siguiente = NULL`. Si la lista está vacía el nodo nuevo es la cabeza; si
  no, recorre hasta el final y lo engancha. Como la inserción es **al final**,
  el orden en que se imprimen los PID es el orden en que aparecieron.

### 2.4 `marcar_no_vistos()` — líneas 82-91

- **Propósito:** poner `visto = 0` en todos los nodos de la lista.
- **Parámetros:** `Nodo *lista`.
- **Retorno:** `void`.
- **Papel concreto:** se llama al principio de cada pasada del `while (1)`:
  "de momento, doy por muerto todo lo que había". Es la mitad izquierda del
  algoritmo de detección de bajas.

### 2.5 `eliminar_no_vistos()` — líneas 94-130

- **Propósito:** borrar de la lista los nodos que no fueron vistos en el
  recorrido actual.
- **Parámetros:** `Nodo **lista`, doble puntero porque puede cambiar la
  cabeza.
- **Retorno:** `void`.
- **Papel concreto:** maneja los dos casos. Si el nodo a borrar es **el
  primero**, hay que avanzar la cabeza (`*lista = actual->siguiente`); si está
  **en medio o al final**, hay que puentearlo (`anterior->siguiente =
  actual->siguiente`). En ambos casos se guarda el nodo en `temp`, se avanza
  `actual` y se hace `free(temp)`, de modo que **no hay fuga de memoria**. Es
  la mitad derecha del algoritmo de detección de bajas.

### 2.6 `imprimir_lista()` — líneas 133-146

- **Propósito:** mostrar el estado actual de la lista.
- **Parámetros:** `Nodo *lista`.
- **Retorno:** `void`.
- **Papel concreto:** imprime la cabecera `IDs de procesos actuales:`, luego un
  PID por línea y termina con una línea de guiones. Es la salida que se ve
  repetida en la terminal mientras el contenedor está en primer plano.

### 2.7 `liberar_lista()` — líneas 149-159

- **Propósito:** liberar todos los nodos de la lista.
- **Parámetros:** `Nodo *lista`.
- **Retorno:** `void`.
- **Papel concreto:** recorre la lista guardando el puntero siguiente **antes**
  de hacer `free` del nodo actual. Con el `while (1)` de `main` esta función
  nunca llega a ejecutarse: existe por corrección del algoritmo, y el propio
  código lo admite en el comentario final.

### 2.8 `main()` — líneas 161-259

- **Propósito:** el bucle de monitoreo.
- **Parámetros:** ninguno (`int main()`).
- **Retorno:** `int`; devuelve `1` si no se pudo abrir `/proc` y `0` al final,
  aunque ese `return 0` es inalcanzable por el `while (1)`.
- **Papel concreto:** abre `/proc` **una sola vez** (línea 169) y, en cada
  vuelta del bucle:
  1. `rewinddir(directorio)` (línea 185) vuelve al principio del directorio
     para poder recorrerlo otra vez.
  2. `marcar_no_vistos(lista)` (línea 191) supone que todos los procesos
     desaparecieron.
  3. Recorre `/proc` con `readdir` (línea 196). Para cada entrada numérica
     comprueba con `buscar_pid` si el PID ya estaba: si estaba, lo marca
     como visto (línea 217); si no, lo agrega (línea 226).
  4. `eliminar_no_vistos(&lista)` (línea 235) borra los que no volvieron a
     aparecer.
  5. `imprimir_lista(lista)` (línea 240) muestra el estado.
  6. `sleep(5)` (línea 246) espera cinco segundos y repite.

  El programa **nunca termina**, y por eso el contenedor en primer plano se
  corta con `Ctrl+C`, que termina en
  `got 3 SIGTERM/SIGINTs, forcefully exiting`.
"""

FUNCIONES_SISTEMA = """## 3. Funciones del sistema

Las que usa `main.c`, todas de biblioteca estándar o de POSIX. No hace falta
ninguna otra: el programa no usa `pthread`, ni `fork`, ni sockets, ni
`signal`.

### 3.1 De `<dirent.h>` — recorrido de directorios

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `opendir` | `DIR *opendir(const char *name)` | Abre `/proc` y devuelve el descriptor `DIR *`. Si falla, `main` imprime `No se pudo abrir /proc` con `perror` y termina con `return 1` (líneas 169-175). |
| `readdir` | `struct dirent *readdir(DIR *dirp)` | Devuelve la siguiente entrada de `/proc`. El nombre de la entrada está en `entrada->d_name` (línea 196). Al llegar al final devuelve `NULL`, y ese `NULL` es la condición de salida del bucle interno. |
| `rewinddir` | `void rewinddir(DIR *dirp)` | Rebobina el directorio para volver a recorrerlo desde el principio en la siguiente vuelta del `while (1)` (línea 185). Sin esta llamada, la segunda vuelta no leería nada. |
| `closedir` | `int closedir(DIR *dirp)` | Cierra el descriptor del directorio. Está en las líneas 255-258, **inalcanzables** por el `while (1)`. |

### 3.2 De `<ctype.h>` — clasificación de caracteres

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `isdigit` | `int isdigit(int c)` | Comprueba que cada carácter del nombre de la entrada es un dígito. La entrada solo se acepta si **todos** lo son (línea 24). Se llama con `(unsigned char)` porque el comportamiento es indefinido para valores negativos. |

### 3.3 De `<stdlib.h>` — conversiones y memoria

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `atoi` | `int atoi(const char *nptr)` | Convierte el nombre de la entrada (por ejemplo `"4211"`) en el PID numérico (línea 202). |
| `malloc` | `void *malloc(size_t size)` | Reserva memoria para cada nodo nuevo de la lista (línea 53). El resultado se comprueba: si es `NULL` se llama a `perror("Error al reservar memoria")` y se abandona la inserción. |
| `free` | `void free(void *ptr)` | Devuelve la memoria del nodo que se elimina de la lista (líneas 112, 121, 155). Es lo que evita la fuga de memoria en `eliminar_no_vistos` y `liberar_lista`. |

### 3.4 De `<stdio.h>` — salida

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `printf` | `int printf(const char *format, ...)` | Imprime la cabecera `IDs de procesos actuales:` (línea 137), cada PID (línea 141) y la línea de guiones (línea 145). |
| `perror` | `void perror(const char *s)` | Imprime el mensaje y el motivo del último error del sistema (`errno`). Se usa en dos sitios: `Error al reservar memoria` (línea 57) y `No se pudo abrir /proc` (línea 173). |

### 3.5 De `<unistd.h>` — espera

| Función | Prototipo | Para qué la usa el programa |
|---|---|---|
| `sleep` | `unsigned int sleep(unsigned int seconds)` | Espera cinco segundos entre pasadas del bucle (línea 246). El comentario de las líneas 243-244 dice "Esperar 1 segundo", pero el código duerme **5 segundos**: el comportamiento real es un muestreo cada cinco segundos. |

### 3.6 Lo que el programa **no** usa, y por qué importa

El programa no abre ningún archivo de `/proc/PID/…`, no lee `stat`, no usa
`/proc/stat` ni `/proc/cpuinfo` y no necesita ninguna utilidad externa. Todo
lo que necesita viene del núcleo a través de `/proc` y de la biblioteca
estándar.

Eso es exactamente lo que hace visible la demostración del contenedor: **la
imagen no necesita llevar ninguna herramienta extra porque el programa no
invoca ninguna**. Y a la inversa, si el programa hubiera necesitado `ps` o
`top`, la imagen `gcc` los traería (`procps` está en sus capas) pero no un
editor de texto (`nano`, `vim`, `vi` no están: dan `command not found`).
"""


def main() -> None:
    partes = [CABECERA.rstrip(), "", "## 1. Código completo", ""]
    for titulo_parte, titulo, archivos in PARTES:
        partes += [f"### {titulo_parte} — {titulo}", ""]
        for relativa, lenguaje in archivos:
            ruta = RAIZ / relativa
            contenido = ruta.read_text(encoding="utf-8")
            n = len(contenido.splitlines())
            partes += [
                f"#### `{relativa}` ({n} líneas)",
                "",
                bloque(ruta, lenguaje),
                "",
            ]
    partes.append(FUNCIONES_PROPIAS.strip())
    partes.append("")
    partes.append(FUNCIONES_SISTEMA.strip())
    partes.append("")
    destino = AQUI / "CODE.md"
    destino.write_text("\n".join(partes), encoding="utf-8")
    print(f"Escrito {destino} ({len(destino.read_text(encoding='utf-8').splitlines())} lineas)")


if __name__ == "__main__":
    main()
