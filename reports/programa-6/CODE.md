# Código y funciones del Programa 6

El código mostrado es copia exacta del archivo fuente `programs/program-6.c`.

## 1. Código completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <string.h>
   4 | #include <stdint.h>
   5 | #include <limits.h>
   6 | #include <unistd.h>
   7 | #include <sys/types.h>
   8 | #include <sys/stat.h>
   9 | 
  10 | #define TAM_RUTA 4096
  11 | #define TAM_LINEA 8192
  12 | #define BYTES_CONTENIDO 256
  13 | #define MAX_BLOQUES_MOSTRAR 24
  14 | 
  15 | typedef struct
  16 | {
  17 |     unsigned long inicio;
  18 |     unsigned long fin;
  19 |     char permisos[5];
  20 |     unsigned long offset;
  21 |     char ruta[TAM_RUTA];
  22 | } Mapeo;
  23 | 
  24 | static size_t memoria_fisica(void)
  25 | {
  26 |     long paginas = sysconf(_SC_PHYS_PAGES);
  27 |     long pagina = sysconf(_SC_PAGE_SIZE);
  28 | 
  29 |     if (paginas < 1 || pagina < 1)
  30 |         return 0;
  31 | 
  32 |     return (size_t)paginas * (size_t)pagina;
  33 | }
  34 | 
  35 | static int se_puede(size_t tamano)
  36 | {
  37 |     void *p;
  38 | 
  39 |     if (tamano == 0)
  40 |         return 0;
  41 | 
  42 |     p = malloc(tamano);
  43 |     if (p == NULL)
  44 |         return 0;
  45 | 
  46 |     free(p);
  47 |     return 1;
  48 | }
  49 | 
  50 | static size_t buscar_maximo(size_t tope)
  51 | {
  52 |     size_t lo;
  53 |     size_t hi;
  54 |     size_t mid;
  55 | 
  56 |     if (tope == SIZE_MAX)
  57 |     {
  58 |         size_t n = 1;
  59 | 
  60 |         while (1)
  61 |         {
  62 |             if (se_puede(n))
  63 |             {
  64 |                 if (n > SIZE_MAX / 2)
  65 |                 {
  66 |                     lo = n;
  67 |                     hi = SIZE_MAX;
  68 |                     break;
  69 |                 }
  70 |                 n *= 2;
  71 |             }
  72 |             else
  73 |             {
  74 |                 lo = n / 2;
  75 |                 hi = n;
  76 |                 break;
  77 |             }
  78 |         }
  79 |     }
  80 |     else
  81 |     {
  82 |         lo = 0;
  83 |         hi = tope;
  84 |     }
  85 | 
  86 |     while (lo < hi)
  87 |     {
  88 |         mid = lo + (hi - lo + 1) / 2;
  89 | 
  90 |         if (se_puede(mid))
  91 |             lo = mid;
  92 |         else
  93 |             hi = mid - 1;
  94 |     }
  95 | 
  96 |     return lo;
  97 | }
  98 | 
  99 | static void uso(const char *prog)
 100 | {
 101 |     fprintf(stderr,
 102 |             "Uso: %s [PID]\n"
 103 |             "  Sin PID se analiza el proceso actual.\n"
 104 |             "  PID debe ser visible en /proc/PID/maps.\n",
 105 |             prog);
 106 | }
 107 | 
 108 | static int leer_pid(const char *texto, pid_t *pid)
 109 | {
 110 |     char *fin = NULL;
 111 |     long valor;
 112 | 
 113 |     valor = strtol(texto, &fin, 10);
 114 |     if (fin == texto || *fin != '\0' || valor <= 0 || valor > INT_MAX)
 115 |         return 0;
 116 | 
 117 |     *pid = (pid_t)valor;
 118 |     return 1;
 119 | }
 120 | 
 121 | static void recortar_ruta(char *ruta)
 122 | {
 123 |     char *inicio = ruta;
 124 |     char *deleted;
 125 |     size_t largo;
 126 | 
 127 |     while (*inicio == ' ' || *inicio == '\t')
 128 |         inicio++;
 129 | 
 130 |     if (inicio != ruta)
 131 |         memmove(ruta, inicio, strlen(inicio) + 1);
 132 | 
 133 |     largo = strlen(ruta);
 134 |     while (largo > 0 &&
 135 |            (ruta[largo - 1] == ' ' || ruta[largo - 1] == '\t' ||
 136 |             ruta[largo - 1] == '\r'))
 137 |         ruta[--largo] = '\0';
 138 | 
 139 |     deleted = strstr(ruta, " (deleted)");
 140 |     if (deleted != NULL)
 141 |         *deleted = '\0';
 142 | }
 143 | 
 144 | static int leer_mapeo_ejecutable(pid_t pid, Mapeo *salida)
 145 | {
 146 |     char ruta[TAM_RUTA];
 147 |     char linea[TAM_LINEA];
 148 |     FILE *f;
 149 | 
 150 |     snprintf(ruta, sizeof(ruta), "/proc/%ld/maps", (long)pid);
 151 |     f = fopen(ruta, "r");
 152 |     if (f == NULL)
 153 |     {
 154 |         perror(ruta);
 155 |         return 0;
 156 |     }
 157 | 
 158 |     while (fgets(linea, sizeof(linea), f) != NULL)
 159 |     {
 160 |         Mapeo m;
 161 |         int campos;
 162 | 
 163 |         memset(&m, 0, sizeof(m));
 164 |         campos = sscanf(linea, "%lx-%lx %4s %lx %*s %*s %4095[^\n]",
 165 |                         &m.inicio, &m.fin, m.permisos, &m.offset, m.ruta);
 166 |         if (campos < 4)
 167 |             continue;
 168 | 
 169 |         recortar_ruta(m.ruta);
 170 | 
 171 |         if (m.permisos[2] == 'x' && m.ruta[0] == '/')
 172 |         {
 173 |             *salida = m;
 174 |             fclose(f);
 175 |             return 1;
 176 |         }
 177 |     }
 178 | 
 179 |     fclose(f);
 180 |     return 0;
 181 | }
 182 | 
 183 | static void mostrar_contenido(const unsigned char *datos, size_t cantidad)
 184 | {
 185 |     size_t i;
 186 | 
 187 |     for (i = 0; i < cantidad; i += 16)
 188 |     {
 189 |         size_t j;
 190 | 
 191 |         printf("  %08zx  ", i);
 192 |         for (j = 0; j < 16; j++)
 193 |         {
 194 |             if (i + j < cantidad)
 195 |                 printf("%02x ", datos[i + j]);
 196 |             else
 197 |                 printf("   ");
 198 |         }
 199 | 
 200 |         printf(" |");
 201 |         for (j = 0; j < 16 && i + j < cantidad; j++)
 202 |         {
 203 |             unsigned char c = datos[i + j];
 204 |             putchar((c >= 32 && c < 127) ? c : '.');
 205 |         }
 206 |         printf("|\n");
 207 |     }
 208 | }
 209 | 
 210 | static size_t cargar_bloques(const char *ruta, unsigned char *buffer,
 211 |                              size_t capacidad, size_t pagina)
 212 | {
 213 |     FILE *f;
 214 |     size_t bloque = 0;
 215 |     size_t usado = 0;
 216 | 
 217 |     f = fopen(ruta, "rb");
 218 |     if (f == NULL)
 219 |     {
 220 |         perror(ruta);
 221 |         return 0;
 222 |     }
 223 | 
 224 |     while (usado < capacidad)
 225 |     {
 226 |         size_t a_leer = pagina;
 227 |         size_t leido;
 228 | 
 229 |         if (a_leer > capacidad - usado)
 230 |             a_leer = capacidad - usado;
 231 | 
 232 |         leido = fread(buffer + usado, 1, a_leer, f);
 233 |         if (leido == 0)
 234 |             break;
 235 | 
 236 |         if (bloque < MAX_BLOQUES_MOSTRAR)
 237 |         {
 238 |             printf("  Bloque %3zu: offset %10zu  bytes %8zu  buffer %p\n",
 239 |                    bloque, usado, leido, (void *)(buffer + usado));
 240 |         }
 241 |         else if (bloque == MAX_BLOQUES_MOSTRAR)
 242 |         {
 243 |             printf("  ... bloques restantes omitidos en pantalla ...\n");
 244 |         }
 245 | 
 246 |         usado += leido;
 247 |         bloque++;
 248 | 
 249 |         if (leido < a_leer)
 250 |             break;
 251 |     }
 252 | 
 253 |     fclose(f);
 254 |     return bloque;
 255 | }
 256 | 
 257 | int main(int argc, char **argv)
 258 | {
 259 |     pid_t pid = getpid();
 260 |     long pagina_larga;
 261 |     size_t pagina;
 262 |     Mapeo mapeo;
 263 |     struct stat st;
 264 |     size_t total_bloques;
 265 |     size_t tope;
 266 |     size_t buffer_tam;
 267 |     unsigned char *buffer;
 268 |     size_t bloques;
 269 |     size_t a_mostrar;
 270 | 
 271 |     if (argc > 2)
 272 |     {
 273 |         uso(argv[0]);
 274 |         return 1;
 275 |     }
 276 | 
 277 |     if (argc == 2 && !leer_pid(argv[1], &pid))
 278 |     {
 279 |         fprintf(stderr, "PID invalido: %s\n", argv[1]);
 280 |         uso(argv[0]);
 281 |         return 1;
 282 |     }
 283 | 
 284 |     pagina_larga = sysconf(_SC_PAGESIZE);
 285 |     if (pagina_larga < 1)
 286 |         pagina_larga = 4096;
 287 |     pagina = (size_t)pagina_larga;
 288 | 
 289 |     printf("=== PROGRAMA 6: BUFFER, PAGINAS Y /proc/PID ===\n\n");
 290 |     printf("PID analizado        : %ld\n", (long)pid);
 291 |     printf("Tamano de pagina     : %zu bytes\n", pagina);
 292 |     printf("Memoria fisica       : %zu bytes\n", memoria_fisica());
 293 | 
 294 |     if (!leer_mapeo_ejecutable(pid, &mapeo))
 295 |     {
 296 |         fprintf(stderr, "No se encontro un mapeo ejecutable con archivo en /proc/%ld/maps\n",
 297 |                 (long)pid);
 298 |         return 1;
 299 |     }
 300 | 
 301 |     printf("Rango de direcciones : 0x%lx - 0x%lx\n", mapeo.inicio, mapeo.fin);
 302 |     printf("Tamano del rango     : %lu bytes\n", mapeo.fin - mapeo.inicio);
 303 |     printf("Permisos             : %s\n", mapeo.permisos);
 304 |     printf("Offset en el archivo : 0x%lx\n", mapeo.offset);
 305 |     printf("Archivo mapeado      : %s\n", mapeo.ruta);
 306 | 
 307 |     if (stat(mapeo.ruta, &st) != 0)
 308 |     {
 309 |         perror(mapeo.ruta);
 310 |         return 1;
 311 |     }
 312 | 
 313 |     if (!S_ISREG(st.st_mode) || st.st_size <= 0)
 314 |     {
 315 |         fprintf(stderr, "El mapeo no corresponde a un archivo regular con contenido.\n");
 316 |         return 1;
 317 |     }
 318 | 
 319 |     total_bloques = (size_t)((st.st_size + (off_t)pagina - 1) / (off_t)pagina);
 320 | 
 321 |     printf("Tamano del archivo   : %lld bytes\n", (long long)st.st_size);
 322 |     printf("Bloques del archivo  : %zu bloques de %zu bytes\n",
 323 |            total_bloques, pagina);
 324 | 
 325 |     printf("\nCalculando el buffer maximo con malloc...\n");
 326 |     fflush(stdout);
 327 | 
 328 |     tope = memoria_fisica();
 329 |     buffer_tam = buscar_maximo(tope);
 330 |     if (buffer_tam == 0)
 331 |     {
 332 |         fprintf(stderr, "No se pudo reservar memoria.\n");
 333 |         return 1;
 334 |     }
 335 | 
 336 |     buffer = (unsigned char *)malloc(buffer_tam);
 337 |     if (buffer == NULL)
 338 |     {
 339 |         perror("malloc");
 340 |         return 1;
 341 |     }
 342 | 
 343 |     printf("Buffer reservado     : %zu bytes (%.2f GiB) en %p\n",
 344 |            buffer_tam, (double)buffer_tam / (1024.0 * 1024.0 * 1024.0),
 345 |            (void *)buffer);
 346 | 
 347 |     printf("\nCopiando el archivo bloque por bloque al buffer...\n");
 348 |     bloques = cargar_bloques(mapeo.ruta, buffer, buffer_tam, pagina);
 349 | 
 350 |     printf("\nBloques cargados     : %zu de %zu\n", bloques, total_bloques);
 351 |     if ((uintmax_t)st.st_size > (uintmax_t)buffer_tam)
 352 |         printf("Estado               : carga parcial por limite del buffer\n");
 353 |     else
 354 |         printf("Estado               : archivo completo dentro del buffer\n");
 355 | 
 356 |     a_mostrar = (size_t)st.st_size;
 357 |     if (a_mostrar > BYTES_CONTENIDO)
 358 |         a_mostrar = BYTES_CONTENIDO;
 359 | 
 360 |     printf("\nPrimeros %zu bytes del contenido de %s:\n", a_mostrar, mapeo.ruta);
 361 |     mostrar_contenido(buffer, a_mostrar);
 362 | 
 363 |     free(buffer);
 364 |     return 0;
 365 | }
```

## 2. Funciones propias

Se describen las diez funciones definidas en el Programa 6, en orden de aparición en el archivo.

#### `memoria_fisica()`
- Línea: 24.
- Propósito: calcular la memoria física total del sistema a partir del número de páginas físicas y del tamaño de página.
- Parámetros: ninguno (`void`).
- Valor de retorno: `size_t` con `paginas * pagina`, o `0` si alguna consulta a `sysconf()` devuelve un valor menor que 1.
- Papel en el programa: se imprime como «Memoria fisica» y entrega el tope de la búsqueda del buffer máximo en `main()`.

#### `se_puede()`
- Línea: 35.
- Propósito: probar si el sistema acepta una reserva `malloc()` del tamaño indicado, liberándola enseguida.
- Parámetros: `size_t tamano`, el tamaño a sondear.
- Valor de retorno: `int`: `1` si la reserva tuvo éxito, `0` si `tamano` es 0 o `malloc()` devuelve `NULL`.
- Papel en el programa: actúa como predicado de éxito para la búsqueda del mayor buffer asignable.

#### `buscar_maximo()`
- Línea: 50.
- Propósito: encontrar el mayor tamaño que `se_puede()` acepta, mediante búsqueda binaria sobre `[0, tope]`; si `tope == SIZE_MAX`, primero duplica tamaños hasta encontrar el intervalo.
- Parámetros: `size_t tope`, cota superior de la búsqueda.
- Valor de retorno: `size_t` con el mayor tamaño reservable encontrado.
- Papel en el programa: produce `buffer_tam`, el tamaño definitivo del buffer; si es 0, `main()` aborta con error.

#### `uso()`
- Línea: 99.
- Propósito: mostrar por `stderr` la sintaxis y las condiciones de uso del programa.
- Parámetros: `const char *prog`, el nombre con el que se invocó el ejecutable.
- Valor de retorno: ninguno (`void`).
- Papel en el programa: se llama al recibir demasiados argumentos o un PID inválido, antes de devolver el código de error.

#### `leer_pid()`
- Línea: 108.
- Propósito: validar y convertir el argumento PID recibido en la línea de comandos.
- Parámetros: `const char *texto` (cadena a convertir) y `pid_t *pid` (donde se escribe el resultado).
- Valor de retorno: `int`: `1` si la cadena es un decimal positivo y no excede `INT_MAX`; `0` en caso contrario.
- Papel en el programa: valida `argv[1]` en `main()` para decidir si analiza otro proceso en vez del propio.

#### `recortar_ruta()`
- Línea: 121.
- Propósito: normalizar la ruta leída de `maps`: quita espacios/tabulares iniciales, espacios/tabulares/`` finales y el sufijo ` (deleted)`.
- Parámetros: `char *ruta`, cadena modificada en el lugar.
- Valor de retorno: ninguno (`void`).
- Papel en el programa: limpia el campo de ruta de cada línea antes de decidir si el mapeo es ejecutable y tiene ruta absoluta.

#### `leer_mapeo_ejecutable()`
- Línea: 144.
- Propósito: abrir `/proc/PID/maps`, analizar sus líneas y localizar el primer mapeo con permiso de ejecución y ruta absoluta.
- Parámetros: `pid_t pid` (proceso a inspeccionar) y `Mapeo *salida` (estructura donde se guarda el mapeo encontrado).
- Valor de retorno: `int`: `1` si encuentra el mapeo, `0` si no puede abrir el archivo o no hay ninguno.
- Papel en el programa: suministra el rango de direcciones, permisos, offset y ruta del archivo que luego se imprimen y se abren.

#### `mostrar_contenido()`
- Línea: 183.
- Propósito: volcar bytes en hexadecimal (16 por línea, con desplazamiento) y su representación ASCII.
- Parámetros: `const unsigned char *datos` (buffer a mostrar) y `size_t cantidad` (número de bytes a imprimir).
- Valor de retorno: ninguno (`void`).
- Papel en el programa: muestra una muestra legible del contenido cargado en el buffer (como máximo 256 bytes).

#### `cargar_bloques()`
- Línea: 210.
- Propósito: abrir el archivo mapeado en modo binario y copiarlo al buffer en bloques de una página, limitados por la capacidad.
- Parámetros: `const char *ruta`, `unsigned char *buffer`, `size_t capacidad` y `size_t pagina`.
- Valor de retorno: `size_t` con el número de bloques copiados (0 si no se pudo abrir el archivo).
- Papel en el programa: llena el buffer reservado y cuenta los bloques para el resumen final; limita a 24 las líneas de progreso impresas.

#### `main()`
- Línea: 257.
- Propósito: coordinar todo el flujo: argumentos, página, mapeo, metadatos, buffer máximo, copia por bloques, muestra y limpieza.
- Parámetros: `int argc` y `char **argv` (argumentos de la línea de comandos).
- Valor de retorno: `int`: `0` si termina correctamente, `1` ante cualquier error validado.
- Papel en el programa: es el punto de entrada que encadena las nueve funciones auxiliares y libera el buffer antes de salir.

## 3. Funciones del sistema

Se incluyen todas las funciones y macros nativas invocadas en el código, con su cabecera, propósito, parámetros, valor de retorno y uso concreto.

#### `getpid()`
- Cabecera: `<unistd.h>` (con `<sys/types.h>` para `pid_t`).
- Propósito: devolver el PID del proceso que llama.
- Parámetros: ninguno.
- Valor de retorno: `pid_t` con el PID del proceso actual.
- Uso concreto: inicializa `pid` en `main()` para analizar el propio proceso cuando no se proporciona argumento.

#### `sysconf()`
- Cabecera: `<unistd.h>`.
- Propósito: consultar parámetros de configuración del sistema en tiempo de ejecución.
- Parámetros: constantes `_SC_PHYS_PAGES`, `_SC_PAGE_SIZE` y `_SC_PAGESIZE`.
- Valor de retorno: `long` con el valor pedido, o `-1` si falla.
- Uso concreto: calcula la RAM física en `memoria_fisica()` y el tamaño de página en `main()` (con respaldo 4096).

#### `malloc()`
- Cabecera: `<stdlib.h>`.
- Propósito: reservar memoria dinámica en el *heap*.
- Parámetros: número de bytes (`size_t`).
- Valor de retorno: `void *` al bloque reservado, o `NULL` si falla.
- Uso concreto: sondea tamaños en `se_puede()` y reserva el buffer definitivo de `buffer_tam` bytes en `main()`.

#### `free()`
- Cabecera: `<stdlib.h>`.
- Propósito: liberar memoria reservada con `malloc()`.
- Parámetros: puntero al bloque a liberar.
- Valor de retorno: ninguno.
- Uso concreto: devuelve los sondeos de `se_puede()` y libera el buffer al final de `main()`.

#### `fopen()`
- Cabecera: `<stdio.h>`.
- Propósito: abrir un archivo como flujo `FILE *`.
- Parámetros: ruta y modo (`"r"` para `maps`, `"rb"` para el ejecutable).
- Valor de retorno: puntero `FILE *`, o `NULL` si falla.
- Uso concreto: abre `/proc/PID/maps` y el archivo ejecutable mapeado para su lectura.

#### `fgets()`
- Cabecera: `<stdio.h>`.
- Propósito: leer una línea desde un flujo de texto.
- Parámetros: buffer, tamaño del buffer y flujo `FILE *`.
- Valor de retorno: el buffer leído, o `NULL` al final del archivo o si hay error.
- Uso concreto: itera línea por línea sobre `/proc/PID/maps` en `leer_mapeo_ejecutable()`.

#### `fread()`
- Cabecera: `<stdio.h>`.
- Propósito: leer datos binarios desde un flujo.
- Parámetros: destino, tamaño de elemento, número de elementos y flujo `FILE *`.
- Valor de retorno: número de elementos leídos (bytes).
- Uso concreto: `cargar_bloques()` copia porciones de una página del ejecutable en `buffer + usado`.

#### `fclose()`
- Cabecera: `<stdio.h>`.
- Propósito: cerrar un flujo abierto.
- Parámetros: puntero `FILE *`.
- Valor de retorno: `0` si se cierra bien, `EOF` si hay error.
- Uso concreto: cierra `maps` al encontrar el mapeo o al terminar las líneas, y cierra el ejecutable tras la carga.

#### `sscanf()`
- Cabecera: `<stdio.h>`.
- Propósito: extraer campos formateados de una cadena.
- Parámetros: cadena de entrada, formato y punteros de destino.
- Valor de retorno: número de campos convertidos; `%*s` descarta un campo sin asignarlo.
- Uso concreto: interpreta inicio, fin, permisos, offset y ruta de cada línea de `maps`, descartando dispositivo e inode.

#### `snprintf()`
- Cabecera: `<stdio.h>`.
- Propósito: formatear texto en un buffer con tamaño acotado.
- Parámetros: buffer, tamaño del buffer, formato y argumentos.
- Valor de retorno: caracteres que se habrían escrito sin el terminador nulo.
- Uso concreto: construye `/proc/%ld/maps` a partir del PID.

#### `stat()`
- Cabecera: `<sys/stat.h>` (con `<sys/types.h>`).
- Propósito: obtener metadatos de un archivo.
- Parámetros: ruta y puntero a `struct stat`.
- Valor de retorno: `0` si tiene éxito, `-1` si falla.
- Uso concreto: obtiene tipo y tamaño del archivo mapeado para validarlo y calcular los bloques.

#### `strtol()`
- Cabecera: `<stdlib.h>`.
- Propósito: convertir una cadena a `long` con detección de caracteres sobrantes.
- Parámetros: cadena, `char **` para el primer carácter no convertido y base (10).
- Valor de retorno: el valor `long` convertido.
- Uso concreto: `leer_pid()` valida que el argumento sea un decimal positivo dentro de `INT_MAX`.

#### `memmove()`
- Cabecera: `<string.h>`.
- Propósito: copiar bytes con solapamiento seguro.
- Parámetros: destino, origen y número de bytes.
- Valor de retorno: puntero al destino.
- Uso concreto: elimina espacios y tabulares iniciales de la ruta en `recortar_ruta()`.

#### `memset()`
- Cabecera: `<string.h>`.
- Propósito: rellenar un bloque de memoria con un byte dado.
- Parámetros: puntero al bloque, valor del byte y tamaño en bytes.
- Valor de retorno: puntero al bloque rellenado.
- Uso concreto: inicializa a cero la estructura `Mapeo m` antes de analizar cada línea.

#### `strlen()`
- Cabecera: `<string.h>`.
- Propósito: calcular la longitud de una cadena sin contar el terminador nulo.
- Parámetros: la cadena.
- Valor de retorno: `size_t` con la longitud.
- Uso concreto: `recortar_ruta()` la emplea para copiar la ruta con su `' '` y para recortar los espacios finales.

#### `strstr()`
- Cabecera: `<string.h>`.
- Propósito: buscar una subcadena dentro de otra.
- Parámetros: cadena donde buscar y subcadena buscada.
- Valor de retorno: puntero a la primera coincidencia, o `NULL`.
- Uso concreto: detecta y elimina el sufijo ` (deleted)` en la ruta del mapeo.

#### `fprintf()`
- Cabecera: `<stdio.h>`.
- Propósito: escribir texto formateado en un flujo dado.
- Parámetros: flujo `FILE *`, formato y argumentos.
- Valor de retorno: caracteres escritos, o valor negativo si hay error.
- Uso concreto: escribe la ayuda y los mensajes de error en `stderr`.

#### `printf()`
- Cabecera: `<stdio.h>`.
- Propósito: escribir texto formateado en `stdout`.
- Parámetros: formato y argumentos.
- Valor de retorno: caracteres impresos, o valor negativo si hay error.
- Uso concreto: imprime PID, página, RAM, datos del mapeo, bloques, resumen del buffer y volcado hexadecimal.

#### `perror()`
- Cabecera: `<stdio.h>`.
- Propósito: imprimir en `stderr` un mensaje basado en `errno`, precedido de un prefijo.
- Parámetros: cadena de prefijo.
- Valor de retorno: ninguno.
- Uso concreto: informa de fallos al abrir `maps`, abrir el ejecutable, hacer `stat()` y reservar el buffer.

#### `fflush()`
- Cabecera: `<stdio.h>`.
- Propósito: vaciar los datos pendientes de un flujo de salida.
- Parámetros: flujo `FILE *` (`stdout`).
- Valor de retorno: `0` si tiene éxito, `EOF` si hay error.
- Uso concreto: asegura que el aviso de cálculo del buffer aparezca antes de la larga búsqueda con `malloc()`.

#### `putchar()`
- Cabecera: `<stdio.h>`.
- Propósito: escribir un carácter en `stdout`.
- Parámetros: carácter a escribir (como `int`).
- Valor de retorno: el carácter escrito, o `EOF` si hay error.
- Uso concreto: dibuja la columna ASCII del volcado, usando `'.'` para bytes no imprimibles.

#### `S_ISREG()`
- Cabecera: `<sys/stat.h>`.
- Propósito: comprobar si un modo de archivo corresponde a un archivo regular.
- Parámetros: campo `st_mode` de `struct stat`.
- Valor de retorno: distinto de cero si es archivo regular, cero en caso contrario.
- Uso concreto: valida que el mapeo corresponda a un archivo regular con contenido antes de copiarlo al buffer.
