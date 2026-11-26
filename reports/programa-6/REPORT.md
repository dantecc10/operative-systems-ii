# Reporte de Programa 6 - Buffer máximo, páginas, bloques y verificación en `/proc/PID`

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 6 (buffer máximo, paginación y mapas de proceso)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 9 de noviembre de 2026
- Lenguaje: C (gcc 13.3.0, Linux)
- Archivo: `programs/program-6.c` (365 líneas)
- Estado del reporte: **actualizado al código actual** y a la ejecución real del equipo.

## 2. Objetivo

Desarrollar un programa en C que una el manejo de memoria de los programas anteriores con la información real de `/proc`. El programa debe:

1. Obtener el tamaño de página del sistema con `sysconf(_SC_PAGESIZE)`.
2. Reservar el buffer más grande que `malloc` permita, usando la misma idea de `program-2`.
3. Elegir un proceso: el propio programa o un PID recibido por argumento.
4. Leer `/proc/PID/maps` y localizar un mapeo ejecutable respaldado por un archivo.
5. Mostrar el rango de direcciones, permisos, offset y nombre del archivo mapeado.
6. Dividir ese archivo en bloques del tamaño de página.
7. Copiar los bloques al buffer reservado y comprobar que el archivo cabe completo.
8. Mostrar los primeros bytes del contenido cargado en el buffer.

La idea central es responder a la pregunta: **¿qué archivo contiene el rango de direcciones que el proceso tiene mapeado en memoria y qué contenido tiene ese archivo?**

## 3. Instrucciones de la actividad

> Reservar la máxima cantidad de buffer, verificar el tamaño de página en Linux, dividir un proceso en bloques, cargarlo al buffer y verificar en `/proc/PID` el archivo que contiene el rango de direcciones de memoria del proceso, mostrando su nombre y contenido.

## 4. Requisitos y entorno

- Sistema operativo: Linux con el sistema de archivos virtual `/proc` montado.
- Compilador: `gcc` con biblioteca estándar de C y llamadas POSIX.
- Cabeceras usadas: `stdio.h`, `stdlib.h`, `string.h`, `stdint.h`, `limits.h`, `unistd.h`, `sys/types.h` y `sys/stat.h`.
- No requiere `sudo` para analizar el proceso propio ni procesos del mismo usuario.
- Tamaño de página observado en el equipo: **4096 bytes (4 KiB)**.
- Memoria física reportada por el sistema: **16008593408 bytes (14.91 GiB)**.
- El buffer máximo se calcula con `malloc`; en Linux con *overcommit* el tamaño reservado puede ser mayor que la memoria que realmente se toca. El programa solo copia el archivo, así que únicamente se “tocan” las páginas ocupadas por ese archivo.
- Uso: `./program-6` analiza el proceso actual; `./program-6 <PID>` analiza otro proceso visible.

Compilación:

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-6 program-6.c
```

La compilación termina sin errores ni advertencias.

## 5. Implementación realizada

El código vive en `programs/program-6.c` (365 líneas). A continuación se explica **en el mismo orden en que aparece en el archivo**.

### 5.1 Cabeceras e includes (líneas 1–8)

```c
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <limits.h>
#include <unistd.h>
#include <sys/types.h>
#include <sys/stat.h>
```

- **`<stdio.h>`** — `printf`, `fprintf`, `perror`, `snprintf`, `fopen`, `fgets`, `fread`, `fclose`, `sscanf` y `putchar`. Se usa para leer `/proc`, abrir el ejecutable y mostrar todos los resultados.
- **`<stdlib.h>`** — `malloc`, `free`, `strtol` y `exit` implícito por `return`. Reserva el buffer máximo y convierte el PID.
- **`<string.h>`** — `memset`, `memmove`, `strlen` y `strstr`. Limpia estructuras, recorta la ruta y detecta el sufijo ` (deleted)`.
- **`<stdint.h>`** — Define `SIZE_MAX`, usado por la búsqueda del máximo buffer.
- **`<limits.h>`** — Define `INT_MAX`, usado para validar que el PID quepa en `pid_t`.
- **`<unistd.h>`** — `sysconf`, `getpid` y `_SC_PAGESIZE` / `_SC_PHYS_PAGES`. Obtiene página, memoria física y PID actual.
- **`<sys/types.h>`** — Define `pid_t` y `off_t`.
- **`<sys/stat.h>`** — `stat`, `struct stat` y `S_ISREG`. Comprueba que el archivo mapeado sea regular.

### 5.2 Constantes y estructura `Mapeo` (líneas 10–22)

```c
#define TAM_RUTA 4096
#define TAM_LINEA 8192
#define BYTES_CONTENIDO 256
#define MAX_BLOQUES_MOSTRAR 24

typedef struct
{
    unsigned long inicio;
    unsigned long fin;
    char permisos[5];
    unsigned long offset;
    char ruta[TAM_RUTA];
} Mapeo;
```

- `TAM_RUTA` — tamaño máximo para rutas de `/proc` y nombres de archivo.
- `TAM_LINEA` — tamaño del búfer para leer una línea completa de `/proc/PID/maps`.
- `BYTES_CONTENIDO` — cuántos bytes del archivo se muestran al final (256).
- `MAX_BLOQUES_MOSTRAR` — límite de líneas de bloques en pantalla para no inundar la terminal.
- `Mapeo` — guarda una línea de `/proc/PID/maps`: dirección inicial, final, permisos (`r-xp`), offset dentro del archivo y ruta del archivo respaldado.

### 5.3 Función `memoria_fisica` (líneas 24–33)

```c
static size_t memoria_fisica(void)
{
    long paginas = sysconf(_SC_PHYS_PAGES);
    long pagina = sysconf(_SC_PAGE_SIZE);

    if (paginas < 1 || pagina < 1)
        return 0;

    return (size_t)paginas * (size_t)pagina;
}
```

Calcula la RAM física aproximada multiplicando el número de páginas físicas por el tamaño de página. Se usa como tope para la búsqueda del buffer máximo. Si el sistema no devuelve los valores, retorna `0` para que el programa pueda detectar el problema.

### 5.4 Función `se_puede` (líneas 35–48)

```c
static int se_puede(size_t tamano)
{
    void *p;

    if (tamano == 0)
        return 0;

    p = malloc(tamano);
    if (p == NULL)
        return 0;

    free(p);
    return 1;
}
```

Prueba si `malloc` puede entregar un bloque del tamaño indicado. No usa la memoria; solo reserva y libera. Es la misma estrategia de `program-2`: en Linux con *overcommit*, `malloc` puede aceptar bloques grandes aunque no se toquen todas sus páginas.

### 5.5 Función `buscar_maximo` (líneas 50–97)

```c
static size_t buscar_maximo(size_t tope)
{
    size_t lo;
    size_t hi;
    size_t mid;

    if (tope == SIZE_MAX)
    {
        size_t n = 1;

        while (1)
        {
            if (se_puede(n))
            {
                if (n > SIZE_MAX / 2)
                {
                    lo = n;
                    hi = SIZE_MAX;
                    break;
                }
                n *= 2;
            }
            else
            {
                lo = n / 2;
                hi = n;
                break;
            }
        }
    }
    else
    {
        lo = 0;
        hi = tope;
    }

    while (lo < hi)
    {
        mid = lo + (hi - lo + 1) / 2;

        if (se_puede(mid))
            lo = mid;
        else
            hi = mid - 1;
    }

    return lo;
}
```

Cuando el tope es un valor conocido (la RAM física), hace búsqueda binaria entre `0` y `tope`. Cuando el tope es `SIZE_MAX`, primero duplica el tamaño `1, 2, 4, ...` hasta encontrar un fallo y después busca el máximo dentro del intervalo. El resultado es el mayor tamaño que `malloc` aceptó durante las pruebas.

### 5.6 Funciones `uso` y `leer_pid` (líneas 99–119)

```c
static void uso(const char *prog)
{
    fprintf(stderr,
            "Uso: %s [PID]\n"
            "  Sin PID se analiza el proceso actual.\n"
            "  PID debe ser visible en /proc/PID/maps.\n",
            prog);
}

static int leer_pid(const char *texto, pid_t *pid)
{
    char *fin = NULL;
    long valor;

    valor = strtol(texto, &fin, 10);
    if (fin == texto || *fin != '\0' || valor <= 0 || valor > INT_MAX)
        return 0;

    *pid = (pid_t)valor;
    return 1;
}
```

`uso` explica las dos formas de ejecución. `leer_pid` convierte el argumento con `strtol`, exige que todo el texto sea numérico, que sea positivo y que no exceda `INT_MAX`. Si falla, `main` muestra el error y termina.

### 5.7 Función `recortar_ruta` (líneas 121–142)

```c
static void recortar_ruta(char *ruta)
{
    char *inicio = ruta;
    char *deleted;
    size_t largo;

    while (*inicio == ' ' || *inicio == '\t')
        inicio++;

    if (inicio != ruta)
        memmove(ruta, inicio, strlen(inicio) + 1);

    largo = strlen(ruta);
    while (largo > 0 &&
           (ruta[largo - 1] == ' ' || ruta[largo - 1] == '\t' ||
            ruta[largo - 1] == '\r'))
        ruta[--largo] = '\0';

    deleted = strstr(ruta, " (deleted)");
    if (deleted != NULL)
        *deleted = '\0';
}
```

La ruta que aparece en `/proc/PID/maps` puede venir con espacios al inicio, espacios al final o con el sufijo ` (deleted)` cuando el archivo fue reemplazado o borrado. Esta función deja la ruta limpia para poder abrirla con `stat` y `fopen`.

### 5.8 Función `leer_mapeo_ejecutable` (líneas 144–181)

```c
static int leer_mapeo_ejecutable(pid_t pid, Mapeo *salida)
{
    char ruta[TAM_RUTA];
    char linea[TAM_LINEA];
    FILE *f;

    snprintf(ruta, sizeof(ruta), "/proc/%ld/maps", (long)pid);
    f = fopen(ruta, "r");
    if (f == NULL)
    {
        perror(ruta);
        return 0;
    }

    while (fgets(linea, sizeof(linea), f) != NULL)
    {
        Mapeo m;
        int campos;

        memset(&m, 0, sizeof(m));
        campos = sscanf(linea, "%lx-%lx %4s %lx %*s %*s %4095[^\n]",
                        &m.inicio, &m.fin, m.permisos, &m.offset, m.ruta);
        if (campos < 4)
            continue;

        recortar_ruta(m.ruta);

        if (m.permisos[2] == 'x' && m.ruta[0] == '/')
        {
            *salida = m;
            fclose(f);
            return 1;
        }
    }

    fclose(f);
    return 0;
}
```

Abre `/proc/PID/maps` y lee línea por línea con `fgets`. Cada línea tiene el formato:

```text
inicio-fin permisos offset dispositivo inodo ruta
```

`sscanf` convierte las dos direcciones en hexadecimal (`%lx`), copia los permisos (`%4s`), el offset (`%lx`), ignora dispositivo e inodo con `%*s`, y guarda el resto de la línea como ruta con `%4095[^\n]`. Se elige el primer mapeo que tenga permiso de ejecución (`m.permisos[2] == 'x'`) y una ruta absoluta (`m.ruta[0] == '/'`). Ese es el archivo ejecutable cuyo rango de direcciones se va a mostrar.

### 5.9 Función `mostrar_contenido` (líneas 183–208)

```c
static void mostrar_contenido(const unsigned char *datos, size_t cantidad)
{
    size_t i;

    for (i = 0; i < cantidad; i += 16)
    {
        size_t j;

        printf("  %08zx  ", i);
        for (j = 0; j < 16; j++)
        {
            if (i + j < cantidad)
                printf("%02x ", datos[i + j]);
            else
                printf("   ");
        }

        printf(" |");
        for (j = 0; j < 16 && i + j < cantidad; j++)
        {
            unsigned char c = datos[i + j];
            putchar((c >= 32 && c < 127) ? c : '.');
        }
        printf("|\n");
    }
}
```

Muestra un volcado hexadecimal clásico de 16 bytes por línea y, a la derecha, la representación ASCII. Los bytes no imprimibles se muestran como punto. Así se puede comprobar que el archivo cargado es un binario ELF: los primeros bytes son `7f 45 4c 46`, que corresponden a `\x7fELF`.

### 5.10 Función `cargar_bloques` (líneas 210–255)

```c
static size_t cargar_bloques(const char *ruta, unsigned char *buffer,
                             size_t capacidad, size_t pagina)
{
    FILE *f;
    size_t bloque = 0;
    size_t usado = 0;

    f = fopen(ruta, "rb");
    if (f == NULL)
    {
        perror(ruta);
        return 0;
    }

    while (usado < capacidad)
    {
        size_t a_leer = pagina;
        size_t leido;

        if (a_leer > capacidad - usado)
            a_leer = capacidad - usado;

        leido = fread(buffer + usado, 1, a_leer, f);
        if (leido == 0)
            break;

        if (bloque < MAX_BLOQUES_MOSTRAR)
        {
            printf("  Bloque %3zu: offset %10zu  bytes %8zu  buffer %p\n",
                   bloque, usado, leido, (void *)(buffer + usado));
        }
        else if (bloque == MAX_BLOQUES_MOSTRAR)
        {
            printf("  ... bloques restantes omitidos en pantalla ...\n");
        }

        usado += leido;
        bloque++;

        if (leido < a_leer)
            break;
    }

    fclose(f);
    return bloque;
}
```

Abre el ejecutable en modo binario y copia bloques de `pagina` bytes al buffer. La última lectura puede ser más pequeña si el tamaño del archivo no es múltiplo exacto de la página. Si el buffer se llena antes de terminar el archivo, el ciclo se detiene y `main` informa carga parcial. Para no saturar la pantalla, solo imprime los primeros 24 bloques, pero el conteo `bloques` incluye todos los bloques copiados.

### 5.11 Función `main` — recorrido completo (líneas 257–365)

```c
int main(int argc, char **argv)
{
    pid_t pid = getpid();
    long pagina_larga;
    size_t pagina;
    Mapeo mapeo;
    struct stat st;
    size_t total_bloques;
    size_t tope;
    size_t buffer_tam;
    unsigned char *buffer;
    size_t bloques;
    size_t a_mostrar;
```

Primero declara las variables. El PID por defecto es el del propio programa (`getpid()`), y `pagina` será el tamaño de página.

```c
    if (argc > 2)
    {
        uso(argv[0]);
        return 1;
    }

    if (argc == 2 && !leer_pid(argv[1], &pid))
    {
        fprintf(stderr, "PID invalido: %s\n", argv[1]);
        uso(argv[0]);
        return 1;
    }
```

Valida la línea de comandos: como máximo un argumento, que debe ser un PID numérico positivo. Si no se pasa argumento, se conserva el PID propio.

```c
    pagina_larga = sysconf(_SC_PAGESIZE);
    if (pagina_larga < 1)
        pagina_larga = 4096;
    pagina = (size_t)pagina_larga;
```

Obtiene el tamaño de página con `sysconf(_SC_PAGESIZE)`. Si la llamada falla, usa 4096 como valor seguro.

```c
    printf("=== PROGRAMA 6: BUFFER, PAGINAS Y /proc/PID ===\n\n");
    printf("PID analizado        : %ld\n", (long)pid);
    printf("Tamano de pagina     : %zu bytes\n", pagina);
    printf("Memoria fisica       : %zu bytes\n", memoria_fisica());
```

Muestra la cabecera, el PID, el tamaño de página y la memoria física detectada.

```c
    if (!leer_mapeo_ejecutable(pid, &mapeo))
    {
        fprintf(stderr, "No se encontro un mapeo ejecutable con archivo en /proc/%ld/maps\n",
                (long)pid);
        return 1;
    }
```

Busca el mapeo ejecutable del proceso. Si el PID no existe, no hay permisos o no hay una región ejecutable respaldada por archivo, termina con error.

```c
    printf("Rango de direcciones : 0x%lx - 0x%lx\n", mapeo.inicio, mapeo.fin);
    printf("Tamano del rango     : %lu bytes\n", mapeo.fin - mapeo.inicio);
    printf("Permisos             : %s\n", mapeo.permisos);
    printf("Offset en el archivo : 0x%lx\n", mapeo.offset);
    printf("Archivo mapeado      : %s\n", mapeo.ruta);
```

Imprime el rango de direcciones del mapeo, sus permisos, el offset dentro del archivo y la ruta del archivo. Este es el archivo que “contiene” las direcciones de memoria del proceso.

```c
    if (stat(mapeo.ruta, &st) != 0)
    {
        perror(mapeo.ruta);
        return 1;
    }

    if (!S_ISREG(st.st_mode) || st.st_size <= 0)
    {
        fprintf(stderr, "El mapeo no corresponde a un archivo regular con contenido.\n");
        return 1;
    }

    total_bloques = (size_t)((st.st_size + (off_t)pagina - 1) / (off_t)pagina);
```

Obtiene el tamaño real del archivo con `stat`, verifica que sea un archivo regular con contenido y calcula el número de bloques redondeando hacia arriba:

```text
bloques = (tamano + pagina - 1) / pagina
```

```c
    printf("\nCalculando el buffer maximo con malloc...\n");
    fflush(stdout);

    tope = memoria_fisica();
    buffer_tam = buscar_maximo(tope);
    if (buffer_tam == 0)
    {
        fprintf(stderr, "No se pudo reservar memoria.\n");
        return 1;
    }

    buffer = (unsigned char *)malloc(buffer_tam);
    if (buffer == NULL)
    {
        perror("malloc");
        return 1;
    }
```

Calcula y reserva el buffer máximo. La búsqueda usa la RAM física como tope y luego se hace la reserva definitiva del tamaño encontrado.

```c
    printf("Buffer reservado     : %zu bytes (%.2f GiB) en %p\n",
           buffer_tam, (double)buffer_tam / (1024.0 * 1024.0 * 1024.0),
           (void *)buffer);

    printf("\nCopiando el archivo bloque por bloque al buffer...\n");
    bloques = cargar_bloques(mapeo.ruta, buffer, buffer_tam, pagina);

    printf("\nBloques cargados     : %zu de %zu\n", bloques, total_bloques);
    if ((uintmax_t)st.st_size > (uintmax_t)buffer_tam)
        printf("Estado               : carga parcial por limite del buffer\n");
    else
        printf("Estado               : archivo completo dentro del buffer\n");
```

Imprime el buffer, copia el archivo bloque por bloque y compara el tamaño del archivo contra el buffer para indicar si la carga fue completa o parcial.

```c
    a_mostrar = (size_t)st.st_size;
    if (a_mostrar > BYTES_CONTENIDO)
        a_mostrar = BYTES_CONTENIDO;

    printf("\nPrimeros %zu bytes del contenido de %s:\n", a_mostrar, mapeo.ruta);
    mostrar_contenido(buffer, a_mostrar);

    free(buffer);
    return 0;
}
```

Muestra los primeros 256 bytes del contenido cargado, libera el buffer y termina.

### 5.12 Funciones del sistema utilizadas

A continuación se describen las funciones y macros de la biblioteca estándar y del sistema que se usan para consultar `/proc/PID/maps`, medir la memoria, convertir entradas y mostrar resultados.

#### `getpid()`
La función `getpid()` devuelve el PID del proceso que realiza la llamada.

- Requerimiento: incluir `<unistd.h>` (y `<sys/types.h>` para `pid_t`).
- Parámetros: ninguno.
- Valor de retorno: el PID del proceso actual, de tipo `pid_t`.
- Uso en el programa: inicializa `pid` en `main()` cuando no se pasa un PID por argumento, de modo que el análisis recae sobre el propio proceso.

#### `sysconf()`
La función `sysconf()` consulta parámetros de configuración del sistema en tiempo de ejecución.

- Requerimiento: incluir `<unistd.h>`.
- Parámetros: una constante de consulta; aquí `_SC_PHYS_PAGES`, `_SC_PAGE_SIZE` y `_SC_PAGESIZE`.
- Valor de retorno: un `long` con el valor solicitado, o `-1` si la consulta falla.
- Uso en el programa: `memoria_fisica()` multiplica páginas físicas por tamaño de página, y `main()` obtiene el tamaño de página (con valor de respaldo 4096 si la consulta falla).

#### `malloc()`
La función `malloc()` reserva dinámicamente un bloque de memoria en el *heap*.

- Requerimiento: incluir `<stdlib.h>`.
- Parámetros: el número de bytes a reservar (`size_t`).
- Valor de retorno: puntero `void *` al bloque reservado, o `NULL` si no hay memoria suficiente.
- Uso en el programa: `se_puede()` sondea tamaños durante la búsqueda binaria y `main()` reserva el buffer definitivo de `buffer_tam` bytes.

#### `free()`
La función `free()` libera un bloque previamente reservado con `malloc()`.

- Requerimiento: incluir `<stdlib.h>`.
- Parámetros: el puntero al bloque que se quiere liberar.
- Valor de retorno: no devuelve valor.
- Uso en el programa: `se_puede()` devuelve cada sondeo de la búsqueda y `main()` libera el buffer antes de terminar.

#### `fopen()`
La función `fopen()` abre un archivo y devuelve un flujo asociado.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: la ruta del archivo y el modo de apertura (`"r"` para `maps`, `"rb"` para el ejecutable).
- Valor de retorno: puntero `FILE *` al flujo abierto, o `NULL` si falla la apertura.
- Uso en el programa: abre `/proc/PID/maps` para localizar el mapeo y abre el archivo ejecutable mapeado para copiarlo por bloques.

#### `fgets()`
La función `fgets()` lee una línea de un flujo de texto.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: buffer destino, tamaño máximo del buffer y el flujo `FILE *`.
- Valor de retorno: el buffer leído, o `NULL` al llegar al final o si hay error.
- Uso en el programa: recorre línea por línea `/proc/PID/maps` dentro de `leer_mapeo_ejecutable()`.

#### `fread()`
La función `fread()` lee datos binarios desde un flujo.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: destino, tamaño de cada elemento, número de elementos y el flujo `FILE *`.
- Valor de retorno: el número de elementos leídos (aquí bytes), menor que el solicitado al final del archivo.
- Uso en el programa: `cargar_bloques()` copia el ejecutable en porciones de una página directamente en `buffer + usado`.

#### `fclose()`
La función `fclose()` cierra un flujo abierto con `fopen()`.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: el puntero `FILE *` del flujo.
- Valor de retorno: `0` si se cierra correctamente o `EOF` si hay error.
- Uso en el programa: cierra `/proc/PID/maps` al encontrar el mapeo o al agotar las líneas, y cierra el ejecutable al terminar la carga por bloques.

#### `sscanf()`
La función `sscanf()` extrae campos formateados desde una cadena.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: la cadena de entrada, la cadena de formato y los punteros donde guardar los campos.
- Valor de retorno: el número de campos convertidos correctamente; `%*s` lee y descarta un campo sin asignarlo.
- Uso en el programa: interpreta cada línea de `maps` para obtener inicio, fin, permisos, offset y ruta, descartando dispositivo e inode.

#### `snprintf()`
La función `snprintf()` escribe texto formateado en un buffer con límite de tamaño.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: buffer destino, tamaño del buffer, formato y argumentos.
- Valor de retorno: el número de caracteres que se habrían escrito sin contar el `'\0'`; nunca desborda el buffer.
- Uso en el programa: construye la ruta `/proc/%ld/maps` a partir del PID antes de abrirla.

#### `stat()`
La función `stat()` obtiene metadatos de un archivo.

- Requerimiento: incluir `<sys/stat.h>` (y `<sys/types.h>`).
- Parámetros: la ruta del archivo y un puntero a `struct stat` donde se guardan los datos.
- Valor de retorno: `0` si tuvo éxito o `-1` si falla.
- Uso en el programa: obtiene el tipo y el tamaño del archivo mapeado para validarlo y calcular el número de bloques.

#### `strtol()`
La función `strtol()` convierte una cadena a entero largo con control de errores.

- Requerimiento: incluir `<stdlib.h>`.
- Parámetros: la cadena, un puntero `char **` donde se guarda el primer carácter no convertido y la base (10).
- Valor de retorno: el valor `long` convertido; con `&fin` permite detectar caracteres sobrantes.
- Uso en el programa: `leer_pid()` valida el argumento PID (cadena completa, positivo y dentro de `INT_MAX`).

#### `memmove()`
La función `memmove()` copia un bloque de bytes solapándose de forma segura.

- Requerimiento: incluir `<string.h>`.
- Parámetros: destino, origen y número de bytes a copiar.
- Valor de retorno: puntero al destino.
- Uso en el programa: en `recortar_ruta()` elimina los espacios y tabuladores iniciales desplazando la ruta sobre sí misma.

#### `memset()`
La función `memset()` rellena un bloque de memoria con un byte dado.

- Requerimiento: incluir `<string.h>`.
- Parámetros: puntero al bloque, valor del byte y tamaño en bytes.
- Valor de retorno: puntero al bloque rellenado.
- Uso en el programa: pone a cero la estructura `Mapeo m` antes de analizar cada línea de `maps`.

#### `strlen()`
La función `strlen()` calcula la longitud de una cadena sin contar el terminador nulo.

- Requerimiento: incluir `<string.h>`.
- Parámetros: la cadena de caracteres.
- Valor de retorno: un `size_t` con el número de caracteres.
- Uso en el programa: `recortar_ruta()` la usa para copiar la ruta con su `'\0'` y para recortar los espacios finales.

#### `strstr()`
La función `strstr()` busca una subcadena dentro de otra.

- Requerimiento: incluir `<string.h>`.
- Parámetros: la cadena donde buscar y la subcadena buscada.
- Valor de retorno: puntero a la primera coincidencia, o `NULL` si no aparece.
- Uso en el programa: detecta el sufijo ` (deleted)` en la ruta de `maps` y lo elimina truncando la cadena.

#### `fprintf()`
La función `fprintf()` escribe texto formateado en un flujo concreto.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: flujo `FILE *`, cadena de formato y argumentos.
- Valor de retorno: el número de caracteres escritos o un valor negativo si hay error.
- Uso en el programa: escribe la ayuda y los mensajes de error en `stderr` (PID inválido, mapeo no encontrado, archivo no regular, fallo de reserva).

#### `printf()`
La función `printf()` escribe texto formateado en la salida estándar.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: cadena de formato y argumentos.
- Valor de retorno: el número de caracteres impresos o un valor negativo si hay error.
- Uso en el programa: imprime el encabezado, PID, página, RAM, datos del mapeo, tamaño del archivo, resumen del buffer y el volcado hexadecimal.

#### `perror()`
La función `perror()` imprime en `stderr` un mensaje basado en `errno`, precedido de un prefijo.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: cadena de prefijo que identifica la operación fallida.
- Valor de retorno: no devuelve valor.
- Uso en el programa: informa de fallos al abrir `maps`, al abrir el ejecutable, al hacer `stat()` y al reservar el buffer con `malloc()`.

#### `fflush()`
La función `fflush()` fuerza la escritura de los datos pendientes de un flujo de salida.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: el flujo `FILE *` a vaciar (`stdout`).
- Valor de retorno: `0` si tuvo éxito o `EOF` si hay error.
- Uso en el programa: garantiza que el mensaje «Calculando el buffer máximo» aparezca antes de la búsqueda larga de tamaños con `malloc()`.

#### `putchar()`
La función `putchar()` escribe un carácter en la salida estándar.

- Requerimiento: incluir `<stdio.h>`.
- Parámetros: el carácter a escribir (como `int`).
- Valor de retorno: el carácter escrito, o `EOF` si hay error.
- Uso en el programa: en `mostrar_contenido()` dibuja la columna ASCII del volcado, sustituyendo los bytes no imprimibles por `'.'`.

#### `S_ISREG()`
La macro `S_ISREG()` comprueba si un modo de archivo corresponde a un archivo regular.

- Requerimiento: incluir `<sys/stat.h>`.
- Parámetros: el campo `st_mode` de `struct stat`.
- Valor de retorno: valor distinto de cero si es archivo regular, y cero en caso contrario.
- Uso en el programa: valida que el archivo asociado al mapeo sea regular (junto con `st.st_size > 0`) antes de calcular bloques y copiarlo.

### 5.13 Funciones auxiliares propias — resumen

- `memoria_fisica()` — calcula RAM física.
- `se_puede()` — prueba si `malloc` acepta un tamaño.
- `buscar_maximo()` — búsqueda binaria del buffer máximo.
- `uso()` — ayuda de línea de comandos.
- `leer_pid()` — valida y convierte el PID.
- `recortar_ruta()` — limpia la ruta leída de `maps`.
- `leer_mapeo_ejecutable()` — localiza el mapeo ejecutable con archivo.
- `mostrar_contenido()` — volcado hexadecimal y ASCII.
- `cargar_bloques()` — copia el archivo al buffer por páginas.

## 6. Alcance y limitaciones

- El buffer máximo se calcula con `malloc`, pero en Linux con *overcommit* puede representar memoria virtual que no se toca por completo. El programa solo escribe las páginas del archivo copiado.
- Se elige el **primer** mapeo ejecutable con ruta absoluta. Puede ser el segmento `r-xp` del ejecutable, no necesariamente el primer segmento del archivo; aun así, el archivo cargado es el mismo.
- Si el PID pertenece a otro usuario y el sistema restringe la lectura de `/proc/PID/maps`, el programa no puede analizarlo.
- La “verificación” se hace con el rango de direcciones del mapeo y con el archivo asociado; el programa no lee la memoria del proceso con `ptrace`.
- El contenido mostrado es solo una muestra de los primeros 256 bytes, no el binario completo en pantalla.
- El programa no ejecuta binarios arbitrarios: por defecto analiza su propio proceso y, si recibe un PID, solo lee `/proc`.

## 7. Diagramas de flujo

### 7.1 Flujo principal de `main()`

```mermaid
flowchart TD
    A[Inicio] --> B[Leer argumentos]
    B --> C{Tiene PID}
    C -->|Si| D[Validar y convertir PID]
    C -->|No| E[Usar getpid]
    D --> F[Obtener tamano de pagina]
    E --> F
    F --> G[Leer /proc/PID/maps]
    G --> H{Encontro mapeo ejecutable}
    H -->|No| I[Mostrar error y salir]
    H -->|Si| J[Mostrar rango, permisos y archivo]
    J --> K[stat del archivo]
    K --> L[Calcular bloques]
    L --> M[Buscar buffer maximo]
    M --> N[Copiar bloques al buffer]
    N --> O[Mostrar resumen]
    O --> P[Mostrar primeros 256 bytes]
    P --> Q[Liberar buffer]
    Q --> R[Fin]
```

### 7.2 Selección del mapeo en `/proc/PID/maps`

```mermaid
flowchart TD
    A[Abrir /proc/PID/maps] --> B[Leer linea]
    B --> C{Fin de archivo}
    C -->|Si| D[Error: no hay mapeo]
    C -->|No| E[Parsear inicio-fin, permisos, offset y ruta]
    E --> F[Recortar ruta]
    F --> G{Tiene permiso x y ruta absoluta}
    G -->|No| B
    G -->|Si| H[Guardar Mapeo y regresar]
```

### 7.3 Carga por bloques

```mermaid
flowchart TD
    A[Abrir archivo en modo binario] --> B[bloque = 0 y usado = 0]
    B --> C{usado menor que capacidad}
    C -->|No| D[Regresar bloques cargados]
    C -->|Si| E[Calcular bytes a leer]
    E --> F[fread al buffer + usado]
    F --> G{Leido igual a cero}
    G -->|Si| D
    G -->|No| H[Imprimir bloque]
    H --> I[Sumar bytes y bloques]
    I --> J{Leido menor que solicitado}
    J -->|Si| D
    J -->|No| C
```

## 8. Ejecución

Compilación:

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-6 program-6.c
```

Ejecución analizando el proceso propio:

```bash
./program-6
```

Salida real obtenida en el equipo:

```text
=== PROGRAMA 6: BUFFER, PAGINAS Y /proc/PID ===

PID analizado        : 247059
Tamano de pagina     : 4096 bytes
Memoria fisica       : 16008593408 bytes
Rango de direcciones : 0x6452d50e0000 - 0x6452d50e1000
Tamano del rango     : 4096 bytes
Permisos             : r-xp
Offset en el archivo : 0x1000
Archivo mapeado      : /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-6
Tamano del archivo   : 17104 bytes
Bloques del archivo  : 5 bloques de 4096 bytes

Calculando el buffer maximo con malloc...
Buffer reservado     : 16008593408 bytes (14.91 GiB) en 0x770f62903010

Copiando el archivo bloque por bloque al buffer...
  Bloque   0: offset          0  bytes     4096  buffer 0x770f62903010
  Bloque   1: offset       4096  bytes     4096  buffer 0x770f62904010
  Bloque   2: offset       8192  bytes     4096  buffer 0x770f62905010
  Bloque   3: offset      12288  bytes     4096  buffer 0x770f62906010
  Bloque   4: offset      16384  bytes      720  buffer 0x770f62907010

Bloques cargados     : 5 de 5
Estado               : archivo completo dentro del buffer

Primeros 256 bytes del contenido de /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-6:
  00000000  7f 45 4c 46 02 01 01 00 00 00 00 00 00 00 00 00  |.ELF............|
  00000010  03 00 3e 00 01 00 00 00 00 1c 00 00 00 00 00 00  |..>.............|
  00000020  40 00 00 00 00 00 00 00 10 3b 00 00 00 00 00 00  |@........;......|
  00000030  00 00 00 00 40 00 38 00 0d 00 40 00 1f 00 1e 00  |....@.8...@.....|
```

También se probó con un proceso externo:

```bash
sleep 30 &
./program-6 $!
```

En esa prueba el programa mostró:

```text
PID analizado        : 247120
Rango de direcciones : 0x5b34cf3eb000 - 0x5b34cf3ef000
Permisos             : r-xp
Offset en el archivo : 0x2000
Archivo mapeado      : /usr/bin/sleep
Tamano del archivo   : 35336 bytes
Bloques del archivo  : 9 bloques de 4096 bytes
Bloques cargados     : 9 de 9
Estado               : archivo completo dentro del buffer
```

La verificación es coherente: el rango mostrado pertenece al ejecutable, el archivo asociado existe, el número de bloques se calcula con páginas de 4096 bytes y todos los bloques del archivo caben en el buffer.

## 9. Cumplimiento del enunciado

| Requisito | Cumplimiento |
|-----------|--------------|
| Reservar la máxima cantidad de buffer | `buscar_maximo()` + `malloc()` reservan el mayor bloque aceptado, usando la RAM física como tope. |
| Verificar el tamaño de página | `sysconf(_SC_PAGESIZE)` reporta 4096 bytes. |
| Dividir un proceso en bloques | El archivo ejecutable se divide en bloques del tamaño de página. |
| Cargar el proceso al buffer | `cargar_bloques()` copia el archivo bloque por bloque al buffer. |
| Verificar en `/proc/PID` el archivo del rango | `leer_mapeo_ejecutable()` lee `/proc/PID/maps` y muestra rango, permisos, offset y ruta. |
| Mostrar nombre y contenido | Se muestra la ruta del archivo y un volcado hexadecimal/ASCII de sus primeros 256 bytes. |
| Mostrar bloques cargados | Se muestra el conteo de bloques cargados contra el total. |

## 10. Conceptos clave para la defensa

### 10.1 ¿Qué es una página?

La unidad mínima de memoria que el sistema operativo administra. En este equipo mide 4096 bytes. El archivo se divide en bloques de ese tamaño para copiarlo al buffer.

### 10.2 ¿Qué es `/proc/PID/maps`?

Un archivo virtual del kernel que muestra las regiones de memoria de un proceso: direcciones inicial y final, permisos, offset, dispositivo, inodo y archivo asociado. Cada línea es un mapeo.

### 10.3 ¿Qué significa `r-xp`?

`r` lectura, `x` ejecución, `p` privado. El programa busca el primer mapeo con `x` y ruta absoluta, porque ese es el segmento ejecutable respaldado por el binario.

### 10.4 ¿Por qué se usa `stat`?

Porque la ruta de `maps` podría no existir, haber sido borrada o no ser un archivo regular. `stat` confirma el tamaño real y el tipo antes de dividir en bloques.

### 10.5 ¿Por qué el buffer máximo puede ser mayor que la RAM disponible?

Porque Linux usa *overcommit*: `malloc` reserva espacio virtual y las páginas físicas se asignan cuando se tocan. El programa solo toca las páginas que copia, no todo el buffer.

### 10.6 ¿Por qué se muestra solo una parte del contenido?

Porque un binario puede ser grande y la terminal no es un visor hexadecimal. Los primeros 256 bytes bastan para identificar el archivo y comprobar que se cargó; el programa sí copia todos los bloques al buffer.

## 11. Conclusión

El programa integra los tres temas del parcial: reserva de memoria, paginación y análisis de procesos. Primero obtiene el tamaño de página y el buffer máximo; después lee `/proc/PID/maps` para encontrar el archivo ejecutable asociado a un rango de direcciones; finalmente divide ese archivo en páginas, lo copia al buffer y muestra su nombre y contenido. La salida real confirma que el ejecutable se carga completo y que el rango mostrado pertenece a un mapeo `r-xp` del proceso analizado.

## 12. Anexo A - Comandos usados

```bash
cd programs
gcc -O2 -Wall -Wextra -o program-6 program-6.c
./program-6
sleep 30 &
./program-6 $!
```

## 13. Bitácora de prompts

- Se solicitó continuar con el programa 6 después de cerrar el programa 5.
- Se implementó la integración de buffer máximo, tamaño de página, bloques y `/proc/PID/maps`.
- Se eligió analizar el proceso propio por defecto y aceptar un PID opcional para evitar ejecutar binarios arbitrarios.
- Se compiló con `gcc -O2 -Wall -Wextra` sin errores ni advertencias.
- Se probó con el proceso propio y con `/usr/bin/sleep`; en ambos casos se mostraron rango, archivo, bloques y contenido.
