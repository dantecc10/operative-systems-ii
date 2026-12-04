# Programa 10 — Material de estudio autónomo: Docker y el empaquetado de dependencias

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

## 1. Código completo

### Parte 1.1 — La sesión real en el servidor: el contenedor mínimo

#### `programs/program-10/contenedor-gcc/Dockerfile` (7 líneas)

```dockerfile
   1 | FROM gcc
   2 | WORKDIR /app
   3 | COPY main.c .
   4 | RUN gcc main.c -o main
   5 | 
   6 | CMD ["./main"]
   7 | 
   8 | 
```

#### `programs/program-10/contenedor-gcc/main.c` (259 líneas)

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <dirent.h>
   4 | #include <ctype.h>
   5 | #include <unistd.h>
   6 | 
   7 | typedef struct Nodo
   8 | {
   9 |     int pid;
  10 |     int visto;
  11 |     struct Nodo *siguiente;
  12 | } Nodo;
  13 | 
  14 | /* Verifica si una cadena contiene solamente números */
  15 | int es_numero(const char *nombre)
  16 | {
  17 |     int i;
  18 | 
  19 |     if (nombre[0] == '\0')
  20 |         return 0;
  21 | 
  22 |     for (i = 0; nombre[i] != '\0'; i++)
  23 |     {
  24 |         if (!isdigit((unsigned char)nombre[i]))
  25 |             return 0;
  26 |     }
  27 | 
  28 |     return 1;
  29 | }
  30 | 
  31 | /* Busca si un PID ya está en la lista */
  32 | Nodo *buscar_pid(Nodo *lista, int pid)
  33 | {
  34 |     Nodo *actual = lista;
  35 | 
  36 |     while (actual != NULL)
  37 |     {
  38 |         if (actual->pid == pid)
  39 |             return actual;
  40 | 
  41 |         actual = actual->siguiente;
  42 |     }
  43 | 
  44 |     return NULL;
  45 | }
  46 | 
  47 | /* Agrega un PID a la lista */
  48 | void agregar(Nodo **lista, int pid)
  49 | {
  50 |     Nodo *nuevo;
  51 |     Nodo *actual;
  52 | 
  53 |     nuevo = malloc(sizeof(Nodo));
  54 | 
  55 |     if (nuevo == NULL)
  56 |     {
  57 |         perror("Error al reservar memoria");
  58 |         return;
  59 |     }
  60 | 
  61 |     nuevo->pid = pid;
  62 |     nuevo->visto = 1;
  63 |     nuevo->siguiente = NULL;
  64 | 
  65 |     if (*lista == NULL)
  66 |     {
  67 |         *lista = nuevo;
  68 |         return;
  69 |     }
  70 | 
  71 |     actual = *lista;
  72 | 
  73 |     while (actual->siguiente != NULL)
  74 |     {
  75 |         actual = actual->siguiente;
  76 |     }
  77 | 
  78 |     actual->siguiente = nuevo;
  79 | }
  80 | 
  81 | /* Marca todos los nodos como NO vistos */
  82 | void marcar_no_vistos(Nodo *lista)
  83 | {
  84 |     Nodo *actual = lista;
  85 | 
  86 |     while (actual != NULL)
  87 |     {
  88 |         actual->visto = 0;
  89 |         actual = actual->siguiente;
  90 |     }
  91 | }
  92 | 
  93 | /* Elimina los procesos que ya no existen */
  94 | void eliminar_no_vistos(Nodo **lista)
  95 | {
  96 |     Nodo *actual = *lista;
  97 |     Nodo *anterior = NULL;
  98 |     Nodo *temp;
  99 | 
 100 |     while (actual != NULL)
 101 |     { // Es decir, que existe un nodo actual, y que existe la lista, y que aún no se termina de recorrerla
 102 | 
 103 |         if (actual->visto == 0)
 104 |         { // Si el nodo no fue visto, se elimina
 105 | 
 106 |             /* El nodo es el primero */
 107 |             if (anterior == NULL)
 108 |             {
 109 |                 *lista = actual->siguiente; // Simplemente colocamos actual al siguiente nodo para recorrer el inicio de la lista, y así el actual queda fuera de la lista
 110 |                 temp = actual;              // almacenamos provisionalmente el nodo actual
 111 |                 actual = actual->siguiente; // se actualiza el nodo actual al siguiente
 112 |                 free(temp);                 // se libera la memoria del nodo retirado de la lista (era el primero), se deja limpia la memoria
 113 |             }
 114 | 
 115 |             /* El nodo está en medio o al final */
 116 |             else
 117 |             {
 118 |                 anterior->siguiente = actual->siguiente; // se recorre la lista para saltar el nodo actual
 119 |                 temp = actual;                           // almacenamos provisionalmente el nodo actual
 120 |                 actual = actual->siguiente;              // se actualiza el nodo actual al siguiente
 121 |                 free(temp);                              // se libera la memoria del nodo retirado de la lista
 122 |             }
 123 |         }
 124 |         else
 125 |         {
 126 |             anterior = actual;          // este nodo fue visto (por lo tanto existe), así que recorremos
 127 |             actual = actual->siguiente; // se actualiza el nodo actual al siguiente
 128 |         }
 129 |     }
 130 | }
 131 | 
 132 | /* Imprime la lista */
 133 | void imprimir_lista(Nodo *lista)
 134 | {
 135 |     Nodo *actual = lista;
 136 | 
 137 |     printf("IDs de procesos actuales:\n");
 138 | 
 139 |     while (actual != NULL)
 140 |     {
 141 |         printf("%d\n", actual->pid);
 142 |         actual = actual->siguiente;
 143 |     }
 144 | 
 145 |     printf("-------------------------\n");
 146 | }
 147 | 
 148 | /* Libera toda la lista */
 149 | void liberar_lista(Nodo *lista)
 150 | {
 151 |     Nodo *temp;
 152 | 
 153 |     while (lista != NULL)
 154 |     {
 155 |         temp = lista;
 156 |         lista = lista->siguiente;
 157 |         free(temp);
 158 |     }
 159 | }
 160 | 
 161 | int main()
 162 | {
 163 |     DIR *directorio;
 164 |     struct dirent *entrada;
 165 |     Nodo *lista = NULL;
 166 |     Nodo *nodo;
 167 |     int pid;
 168 | 
 169 |     directorio = opendir("/proc");
 170 | 
 171 |     if (directorio == NULL)
 172 |     {
 173 |         perror("No se pudo abrir /proc");
 174 |         return 1;
 175 |     }
 176 | 
 177 |     /* Monitorear continuamente */
 178 |     while (1)
 179 |     {
 180 | 
 181 |         /*
 182 |          * Volver al principio de /proc
 183 |          * antes de realizar otro recorrido.
 184 |          */
 185 |         rewinddir(directorio);
 186 | 
 187 |         /*
 188 |          * Suponemos inicialmente que
 189 |          * todos los procesos desaparecieron.
 190 |          */
 191 |         marcar_no_vistos(lista);
 192 | 
 193 |         /*
 194 |          * Recorrer nuevamente /proc.
 195 |          */
 196 |         while ((entrada = readdir(directorio)) != NULL)
 197 |         {
 198 | 
 199 |             if (es_numero(entrada->d_name))
 200 |             {
 201 | 
 202 |                 pid = atoi(entrada->d_name);
 203 | 
 204 |                 /*
 205 |                  * Buscar si el PID ya estaba
 206 |                  * en nuestra lista.
 207 |                  */
 208 |                 nodo = buscar_pid(lista, pid);
 209 | 
 210 |                 if (nodo != NULL)
 211 |                 {
 212 | 
 213 |                     /*
 214 |                      * Ya existía.
 215 |                      * Lo marcamos como encontrado.
 216 |                      */
 217 |                     nodo->visto = 1;
 218 |                 }
 219 |                 else
 220 |                 {
 221 | 
 222 |                     /*
 223 |                      * No existía.
 224 |                      * Es un proceso nuevo.
 225 |                      */
 226 |                     agregar(&lista, pid);
 227 |                 }
 228 |             }
 229 |         }
 230 | 
 231 |         /*
 232 |          * Eliminar los procesos que
 233 |          * ya no aparecieron en /proc.
 234 |          */
 235 |         eliminar_no_vistos(&lista);
 236 | 
 237 |         /*
 238 |          * Mostrar la lista actualizada.
 239 |          */
 240 |         imprimir_lista(lista);
 241 | 
 242 |         /*
 243 |          * Esperar 1 segundo antes
 244 |          * de volver a revisar.
 245 |          */
 246 |         sleep(5);
 247 |     }
 248 | 
 249 |     /*
 250 |      * Estas líneas nunca se alcanzan
 251 |      * con while(1), pero conceptualmente
 252 |      * serían necesarias para una salida
 253 |      * controlada.
 254 |      */
 255 |     closedir(directorio);
 256 |     liberar_lista(lista);
 257 | 
 258 |     return 0;
 259 | }
 260 | 
```

### Parte 1.2 — La imagen de desarrollo de la materia

#### `programs/Dockerfile.dev` (32 líneas)

```dockerfile
   1 | # Imagen de desarrollo para los programas en C de Sistemas Operativos II.
   2 | #
   3 | # Base: gcc 13 sobre Debian bookworm. La imagen oficial gcc ya incluye gcc,
   4 | # make, libc6-dev y las cabeceras POSIX, asi que no hay que instalar un
   5 | # toolchain por separado.
   6 | FROM gcc:13-bookworm
   7 | 
   8 | # Dependencias concretas de nuestros programas:
   9 | #   libext2fs-dev  -> program-5 (<ext2fs/ext2_fs.h>)
  10 | #   rpcsvc-proto   -> program-11 (rpcgen)
  11 | #   libtirpc-dev   -> program-11 (-ltirpc)
  12 | #   rpcbind        -> program-11 (registro RPC en 127.0.0.1:111)
  13 | #   e2fsprogs      -> mkfs.ext4 para probar program-5 con una imagen ext4
  14 | #   util-linux     -> losetup para exponer la imagen como /dev/loopX
  15 | RUN apt-get update \
  16 |     && apt-get install -y --no-install-recommends \
  17 |         libext2fs-dev \
  18 |         rpcsvc-proto \
  19 |         libtirpc-dev \
  20 |         rpcbind \
  21 |         e2fsprogs \
  22 |         util-linux \
  23 |         ca-certificates \
  24 |     && rm -rf /var/lib/apt/lists/*
  25 | 
  26 | # Directorio de trabajo. Los fuentes se montan con -v en tiempo de ejecucion,
  27 | # asi que la imagen no copia ningun archivo del repositorio.
  28 | WORKDIR /workspace
  29 | 
  30 | # Por defecto se abre un bash interactivo; el comando se puede sobrescribir
  31 | # en cada `docker run`.
  32 | CMD ["bash"]
  33 | 
```

#### `docker/build-programs.sh` (45 líneas)

```bash
   1 | #!/usr/bin/env bash
   2 | #
   3 | # Compila los programas en C de la materia dentro del contenedor `so2-c-dev`.
   4 | #
   5 | # Uso:
   6 | #   bash docker/build-programs.sh
   7 | #
   8 | # El script detecta si `docker` funciona sin sudo; si no es asi, usa `sudo
   9 | # docker` internamente. Construye la imagen si aun no existe.
  10 | #
  11 | set -euo pipefail
  12 | 
  13 | REPO_ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
  14 | PROGRAMS_DIR="$REPO_ROOT/programs"
  15 | IMAGE="${IMAGE:-so2-c-dev}"
  16 | 
  17 | if docker info >/dev/null 2>&1; then
  18 |     DOCKER=(docker)
  19 | else
  20 |     DOCKER=(sudo docker)
  21 | fi
  22 | 
  23 | if ! "${DOCKER[@]}" image inspect "$IMAGE" >/dev/null 2>&1; then
  24 |     echo "==> Construyendo la imagen $IMAGE"
  25 |     "${DOCKER[@]}" build -f "$PROGRAMS_DIR/Dockerfile.dev" -t "$IMAGE" "$REPO_ROOT"
  26 | fi
  27 | 
  28 | echo "==> Compilando dentro del contenedor (los binarios quedan en programs/)"
  29 | "${DOCKER[@]}" run --rm \
  30 |     -v "$PROGRAMS_DIR:/workspace" \
  31 |     -w /workspace \
  32 |     "$IMAGE" bash -c '
  33 | set -e
  34 | cd /workspace
  35 | for n in 1 2 3 4 5 6 7 8 9; do
  36 |     echo "---- program-$n"
  37 |     gcc -O2 -Wall -Wextra -pthread "program-$n.c" -o "program-$n"
  38 | done
  39 | echo "---- program-11"
  40 | cd program-11
  41 | make CFLAGS="-O2 -Wall -Wextra"
  42 | '
  43 | 
  44 | echo "==> Listo. Binarios en $PROGRAMS_DIR"
  45 | echo "    Si quedaron de root: sudo chown -R \$USER:\$USER \"$PROGRAMS_DIR\""
  46 | 
```

> La variante pesada con Docker Compose (CUEP) es una práctica anterior y se
> documenta aparte, en `variante-cuep/`.

## 2. Funciones propias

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

## 3. Funciones del sistema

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
