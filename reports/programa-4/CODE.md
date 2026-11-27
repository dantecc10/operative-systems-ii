# Programa 4 — Código y referencia de funciones

El código mostrado es copia exacta de `programs/program-4.c`.

## 1. Código completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <string.h>
   4 | #include <dirent.h>
   5 | #include <ctype.h>
   6 | #include <unistd.h>
   7 | 
   8 | /* Colores ANSI */
   9 | #define RESET    "\033[0m"
  10 | #define ROJO     "\033[31m"
  11 | #define VERDE    "\033[32m"
  12 | #define AMARILLO "\033[33m"
  13 | #define AZUL     "\033[34m"
  14 | #define MAGENTA  "\033[35m"
  15 | #define CIAN     "\033[36m"
  16 | #define GRIS     "\033[90m"
  17 | 
  18 | /* Verifica si una cadena es solo numeros */
  19 | int es_numero(const char *s) {
  20 |     int i;
  21 |     if (s[0] == '\0') return 0;
  22 |     for (i = 0; s[i] != '\0'; i++) {
  23 |         if (!isdigit((unsigned char)s[i]))
  24 |             return 0;
  25 |     }
  26 |     return 1;
  27 | }
  28 | 
  29 | /* Convierte bytes a formato legible (KB, MB, GB) */
  30 | void formato_tamano(unsigned long bytes, char *buf, size_t bufsz) {
  31 |     if (bytes >= 1073741824UL)
  32 |         snprintf(buf, bufsz, "%.2f GB", (double)bytes / 1073741824.0);
  33 |     else if (bytes >= 1048576UL)
  34 |         snprintf(buf, bufsz, "%.2f MB", (double)bytes / 1048576.0);
  35 |     else if (bytes >= 1024UL)
  36 |         snprintf(buf, bufsz, "%.2f KB", (double)bytes / 1024.0);
  37 |     else
  38 |         snprintf(buf, bufsz, "%lu B", bytes);
  39 | }
  40 | 
  41 | /* Muestra la informacion basica de un proceso */
  42 | void mostrar_info_proceso(const char *pid) {
  43 |     char ruta[256];
  44 |     FILE *f;
  45 |     char linea[512];
  46 |     long paginas_total, paginas_residentes;
  47 |     long pagina_sz;
  48 | 
  49 |     pagina_sz = sysconf(_SC_PAGESIZE);
  50 |     if (pagina_sz < 1) pagina_sz = 4096;
  51 | 
  52 |     /* Leer statm */
  53 |     snprintf(ruta, sizeof(ruta), "/proc/%s/statm", pid);
  54 |     f = fopen(ruta, "r");
  55 |     if (f) {
  56 |         if (fgets(linea, sizeof(linea), f)) {
  57 |             sscanf(linea, "%ld %ld", &paginas_total, &paginas_residentes);
  58 |             printf(CIAN "\n--- Informacion del Proceso PID %s ---\n" RESET, pid);
  59 |             printf("Tamano de pagina del sistema: %ld bytes (%.1f KB)\n",
  60 |                    pagina_sz, (double)pagina_sz / 1024.0);
  61 |             printf("Tamanio total: %ld paginas (%lu bytes)\n",
  62 |                    paginas_total, (unsigned long)(paginas_total * pagina_sz));
  63 |             printf("Residente:     %ld paginas (%lu bytes)\n",
  64 |                    paginas_residentes, (unsigned long)(paginas_residentes * pagina_sz));
  65 |         }
  66 |         fclose(f);
  67 |     }
  68 | 
  69 |     /* Leer status (nombre del proceso) */
  70 |     snprintf(ruta, sizeof(ruta), "/proc/%s/status", pid);
  71 |     f = fopen(ruta, "r");
  72 |     if (f) {
  73 |         while (fgets(linea, sizeof(linea), f)) {
  74 |             if (strncmp(linea, "Name:", 5) == 0) {
  75 |                 linea[strcspn(linea, "\n")] = '\0';
  76 |                 printf("Proceso:       %s\n", linea + 6);
  77 |                 break;
  78 |             }
  79 |         }
  80 |         fclose(f);
  81 |     }
  82 | }
  83 | 
  84 | /* Analiza y muestra el mapa de memoria de un proceso */
  85 | void analizar_mapa_memoria(const char *pid) {
  86 |     char ruta[256];
  87 |     FILE *f;
  88 |     char linea[1024];
  89 |     unsigned long dir_inicio, dir_fin, tamano, total = 0;
  90 |     int perm[4] = {0, 0, 0, 0}; /* r, w, x, p */
  91 |     int num_mapeos = 0;
  92 |     char nombre_arch[256];
  93 |     char tamano_str[32];
  94 |     unsigned long pagina_sz;
  95 | 
  96 |     pagina_sz = sysconf(_SC_PAGESIZE);
  97 |     if (pagina_sz < 1) pagina_sz = 4096;
  98 | 
  99 |     snprintf(ruta, sizeof(ruta), "/proc/%s/maps", pid);
 100 |     f = fopen(ruta, "r");
 101 |     if (f == NULL) {
 102 |         printf(ROJO "[!] No se pudo abrir %s\n" RESET, ruta);
 103 |         printf("    Asegurese de que el PID %s existe y tiene permisos.\n", pid);
 104 |         return;
 105 |     }
 106 | 
 107 |     printf(CIAN "\n--- Mapa de Memoria del Proceso PID %s ---\n" RESET, pid);
 108 |     printf("Pagina del sistema: %lu bytes (%.1f KB)\n\n", pagina_sz, (double)pagina_sz / 1024.0);
 109 | 
 110 |     printf(AMARILLO "%-18s %-18s %-8s %-6s %-10s %s\n" RESET,
 111 |            "Direccion Inicio", "Direccion Fin", "Tamano", "Perms", "Paginas", "Nombre/Tipo");
 112 |     printf(GRIS "---------------------------------------------------------------------------------------------------\n" RESET);
 113 | 
 114 |     while (fgets(linea, sizeof(linea), f)) {
 115 |         /* Parsear: inicio-fin perms offset dev inode [nombre] */
 116 |         nombre_arch[0] = '\0';
 117 | 
 118 |         /* Intentar leer con nombre */
 119 |         if (sscanf(linea, "%lx-%lx %*s %*s %*s %*s %255[^\n]",
 120 |                    &dir_inicio, &dir_fin, nombre_arch) < 2) {
 121 |             /* Intentar sin nombre */
 122 |             if (sscanf(linea, "%lx-%lx %*s", &dir_inicio, &dir_fin) < 2)
 123 |                 continue;
 124 |             nombre_arch[0] = '\0';
 125 |         }
 126 | 
 127 |         tamano = dir_fin - dir_inicio;
 128 |         total += tamano;
 129 | 
 130 |         /* Extraer permisos */
 131 |         char perms[5] = "----";
 132 |         if (sscanf(linea, "%*s %4s", perms) >= 1) {
 133 |             perm[0] += (perms[0] == 'r');
 134 |             perm[1] += (perms[1] == 'w');
 135 |             perm[2] += (perms[2] == 'x');
 136 |             perm[3] += (perms[3] == 'p');
 137 |         }
 138 | 
 139 |         /* Calcular paginas de este mapeo */
 140 |         unsigned long num_paginas = tamano / pagina_sz;
 141 |         if (tamano % pagina_sz != 0) num_paginas++;
 142 | 
 143 |         formato_tamano(tamano, tamano_str, sizeof(tamano_str));
 144 | 
 145 |         /* Color segun tipo */
 146 |         const char *color = GRIS;
 147 |         const char *tipo = "";
 148 |         char nombre_limpio[256] = "";
 149 | 
 150 |         /* Limpiar nombre */
 151 |         {
 152 |             int j = 0, k = 0;
 153 |             while (nombre_arch[j] && j < 255) {
 154 |                 if (nombre_arch[j] != ' ' && nombre_arch[j] != '\t' &&
 155 |                     nombre_arch[j] != '\n') {
 156 |                     nombre_limpio[k++] = nombre_arch[j];
 157 |                 }
 158 |                 j++;
 159 |             }
 160 |             nombre_limpio[k] = '\0';
 161 |         }
 162 | 
 163 |         if (strstr(nombre_limpio, "[heap]")) {
 164 |             color = VERDE;
 165 |             tipo = "[heap]";
 166 |         } else if (strstr(nombre_limpio, "[stack]")) {
 167 |             color = ROJO;
 168 |             tipo = "[stack]";
 169 |         } else if (strstr(nombre_limpio, "[vdso]")) {
 170 |             color = MAGENTA;
 171 |             tipo = "[vdso]";
 172 |         } else if (strstr(nombre_limpio, "[vvar]")) {
 173 |             color = MAGENTA;
 174 |             tipo = "[vvar]";
 175 |         } else if (strstr(nombre_limpio, ".so")) {
 176 |             color = CIAN;
 177 |             tipo = "libreria";
 178 |         } else if (strstr(nombre_limpio, ".a")) {
 179 |             color = CIAN;
 180 |             tipo = "estatica";
 181 |         } else if (nombre_limpio[0] != '\0') {
 182 |             color = AMARILLO;
 183 |             tipo = "ejecutable";
 184 |         } else {
 185 |             color = GRIS;
 186 |             tipo = "anonimo";
 187 |         }
 188 | 
 189 |         /* Imprime una linea del mapa de memoria */
 190 |         printf("%s", GRIS);
 191 |         printf("%016lx-%016lx ", dir_inicio, dir_fin);
 192 |         printf("%s%-8s ", color, perms);
 193 |         printf("%s%-10s ", AMARILLO, tamano_str);
 194 |         printf("%s%lu ", CIAN, num_paginas);
 195 |         printf("%s%-10s ", color, tipo);
 196 |         printf("%s", nombre_limpio[0] ? nombre_limpio : "(anonimo)");
 197 |         printf("%s\n", RESET);
 198 |     }
 199 | 
 200 |     fclose(f);
 201 | 
 202 |     /* Resumen */
 203 |     formato_tamano(total, tamano_str, sizeof(tamano_str));
 204 |     printf(GRIS "---------------------------------------------------------------------------------------------------\n" RESET);
 205 |     printf("\nResumen:\n");
 206 |     printf("  Total de mapeos:    %d\n", num_mapeos);
 207 |     printf("  Memoria total:      %s (%lu bytes)\n", tamano_str, total);
 208 |     printf("  Paginas del sistema: %lu bytes\n", pagina_sz);
 209 |     printf("  Memoria en paginas:  %lu paginas\n", total / pagina_sz);
 210 | 
 211 |     printf("\nPermisos acumulados:\n");
 212 |     printf("  Lectura (r):   %d mapeos\n", perm[0]);
 213 |     printf("  Escritura (w): %d mapeos\n", perm[1]);
 214 |     printf("  Ejecucion (x): %d mapeos\n", perm[2]);
 215 |     printf("  Privados (p):  %d mapeos\n", perm[3]);
 216 | }
 217 | 
 218 | /* Lista todos los procesos disponibles */
 219 | void listar_procesos(void) {
 220 |     DIR *dir;
 221 |     struct dirent *entrada;
 222 |     int count = 0;
 223 | 
 224 |     dir = opendir("/proc");
 225 |     if (dir == NULL) {
 226 |         perror("No se pudo abrir /proc");
 227 |         return;
 228 |     }
 229 | 
 230 |     printf(CIAN "\n--- Procesos Disponibles ---\n\n" RESET);
 231 |     printf(AMARILLO "%-8s %s\n" RESET, "PID", "Nombre");
 232 |     printf(GRIS "-----------------------------------\n" RESET);
 233 | 
 234 |     while ((entrada = readdir(dir)) != NULL) {
 235 |         if (es_numero(entrada->d_name)) {
 236 |             char ruta[512], nombre[256] = "?";
 237 |             FILE *f;
 238 | 
 239 |             snprintf(ruta, sizeof(ruta), "/proc/%s/comm", entrada->d_name);
 240 |             f = fopen(ruta, "r");
 241 |             if (f) {
 242 |                 if (fgets(nombre, sizeof(nombre), f)) {
 243 |                     nombre[strcspn(nombre, "\n")] = '\0';
 244 |                 }
 245 |                 fclose(f);
 246 |             }
 247 | 
 248 |             printf("%-8s %s\n", entrada->d_name, nombre);
 249 |             count++;
 250 |         }
 251 |     }
 252 | 
 253 |     closedir(dir);
 254 |     printf(GRIS "-----------------------------------\n" RESET);
 255 |     printf("Total: %d procesos\n", count);
 256 | }
 257 | 
 258 | /* Analiza los mapas y estadisticas del propio proceso (getpid) */
 259 | static void analizar_proceso_actual(void) {
 260 |     char pid_str[16];
 261 | 
 262 |     snprintf(pid_str, sizeof(pid_str), "%ld", (long)getpid());
 263 |     printf("[+] PID de este proceso: %s\n", pid_str);
 264 |     mostrar_info_proceso(pid_str);
 265 |     analizar_mapa_memoria(pid_str);
 266 | }
 267 | 
 268 | /* Uso del programa */
 269 | void uso(const char *prog) {
 270 |     fprintf(stderr,
 271 |         "Uso: %s [opcion] [PID]\n\n"
 272 |         "Sin opcion: analiza su propio PID (comportamiento por defecto).\n\n"
 273 |         "Opciones:\n"
 274 |         "  1 <PID>   Analizar mapa de memoria de un proceso\n"
 275 |         "  2         Listar procesos activos\n"
 276 |         "  3         Mostrar ayuda\n"
 277 |         "  4         Analizar este proceso (usar su propio PID)\n"
 278 |         "\n"
 279 |         "Ejemplo:\n"
 280 |         "  %s              # Analizar el PID de este programa\n"
 281 |         "  %s 1 1234       # Analizar proceso PID 1234\n"
 282 |         "  %s 2            # Ver todos los procesos\n"
 283 |         "  %s 4            # Analizar el PID de este programa\n",
 284 |         prog, prog, prog, prog, prog);
 285 | }
 286 | 
 287 | int main(int argc, char **argv) {
 288 |     if (argc < 2) {
 289 |         analizar_proceso_actual();
 290 |         return 0;
 291 |     }
 292 | 
 293 |     switch (atoi(argv[1])) {
 294 |         case 1:
 295 |             if (argc < 3) {
 296 |                 printf("[!] Falta el PID. Use: %s 1 <PID>\n", argv[0]);
 297 |                 return 1;
 298 |             }
 299 |             if (!es_numero(argv[2])) {
 300 |                 printf("[!] PID invalido: %s\n", argv[2]);
 301 |                 return 1;
 302 |             }
 303 |             mostrar_info_proceso(argv[2]);
 304 |             analizar_mapa_memoria(argv[2]);
 305 |             break;
 306 | 
 307 |         case 2:
 308 |             listar_procesos();
 309 |             break;
 310 | 
 311 |         case 3:
 312 |             uso(argv[0]);
 313 |             break;
 314 | 
 315 |         case 4:
 316 |             analizar_proceso_actual();
 317 |             break;
 318 | 
 319 |         default:
 320 |             uso(argv[0]);
 321 |             return 1;
 322 |     }
 323 | 
 324 |     return 0;
 325 | }
```

## 2. Funciones propias

#### `es_numero()`

- **Línea de inicio:** 19
- **Propósito:** comprobar que una cadena no esté vacía y que todos sus caracteres sean dígitos decimales.
- **Parámetros:** `const char *s` — cadena a validar.
- **Valor de retorno:** `int` — `1` si la cadena es no vacía y solo contiene dígitos; `0` en caso contrario.
- **Papel concreto en el programa:** valida el PID introducido por el usuario en `main()` (línea 299) y filtra en `listar_procesos()` (línea 235) las entradas de `/proc` para quedarse únicamente con los directorios cuyo nombre es numérico.

#### `formato_tamano()`

- **Línea de inicio:** 30
- **Propósito:** convertir una cantidad de bytes en una cadena legible con sufijo `B`, `KB`, `MB` o `GB` según su magnitud.
- **Parámetros:** `unsigned long bytes` — tamaño en bytes; `char *buf` — buffer de salida; `size_t bufsz` — capacidad de ese buffer.
- **Valor de retorno:** `void` — el resultado se escribe en `buf` mediante `snprintf()`.
- **Papel concreto en el programa:** formatea el tamaño de cada mapeo individual (línea 143) y la memoria total del resumen (línea 203) en la tabla del mapa de memoria.

#### `mostrar_info_proceso()`

- **Línea de inicio:** 42
- **Propósito:** mostrar los datos básicos de un proceso: tamaño de página del sistema, páginas totales y residentes, y nombre legible del proceso.
- **Parámetros:** `const char *pid` — identificador del proceso a consultar.
- **Valor de retorno:** `void` — no devuelve valor; simplemente imprime por salida estándar.
- **Papel concreto en el programa:** constituye la primera parte de la opción 1. Consulta el tamaño de página con `sysconf(_SC_PAGESIZE)` (línea 49), lee `/proc/[pid]/statm` para página totales/residentes (líneas 53-67) y busca el campo `Name:` en `/proc/[pid]/status` (líneas 70-81).

#### `analizar_mapa_memoria()`

- **Línea de inicio:** 85
- **Propósito:** recorrer `/proc/[pid]/maps` y presentar una tabla con dirección de inicio y fin, permisos, tamaño, número de páginas y nombre/tipo de cada región, seguida de un resumen de totales y permisos acumulados.
- **Parámetros:** `const char *pid` — identificador del proceso cuyo mapa se analiza.
- **Valor de retorno:** `void` — termina anticipadamente con un `return` (línea 104) si no puede abrir el archivo de mapas.
- **Papel concreto en el programa:** constituye la segunda parte de la opción 1. Parsea cada línea con `sscanf()`, clasifica la región según su nombre (`[heap]`, `[stack]`, `[vdso]`, `[vvar]`, librerías, ejecutable o anónimo), delega el formato de tamaños en `formato_tamano()` y contabiliza cuántos mapeos tienen cada permiso.

#### `listar_procesos()`

- **Línea de inicio:** 219
- **Propósito:** enumerar todos los procesos visibles abriendo `/proc` como directorio e imprimiendo el PID y el nombre de cada uno.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `void` — no devuelve valor; imprime el listado y el total de procesos.
- **Papel concreto en el programa:** implementa la opción 2. Usa `opendir()`/`readdir()` para recorrer `/proc`, descarta entradas no numéricas con `es_numero()`, obtiene el nombre de `/proc/[pid]/comm` y cierra el directorio con `closedir()` antes de mostrar el total.

#### `analizar_proceso_actual()`

- **Línea de inicio:** 259
- **Propósito:** analizar el mapa de memoria y las estadísticas del propio proceso, usando su PID real obtenido con `getpid()`, sin depender de que el usuario proporcione un PID externo.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `void` — no devuelve valor; imprime por salida estándar.
- **Papel concreto en el programa:** implementa el modo por defecto (sin argumentos, desde `main()` línea 289) y la opción 4 (línea 316). Convierte el PID a cadena con `snprintf()` (línea 262), imprime `[+] PID de este proceso: ...` (línea 263) y reutiliza `mostrar_info_proceso()` y `analizar_mapa_memoria()` (líneas 264-265) sobre ese PID.

#### `uso()`

- **Línea de inicio:** 269
- **Propósito:** imprimir por la salida de error estándar el mensaje de uso del programa con las cuatro opciones disponibles, la nota sobre el comportamiento por defecto (analizar el propio PID) y ejemplos de invocación.
- **Parámetros:** `const char *prog` — nombre del ejecutable, insertado en los ejemplos.
- **Valor de retorno:** `void` — no devuelve valor.
- **Papel concreto en el programa:** se invoca cuando el usuario pide ayuda con la opción 3 (línea 312) y ante una opción no reconocida (línea 320), acompañándola en este último caso de un código de salida de error (línea 321). Ya no se llama al omitir argumentos: en ese caso `main()` llama directamente a `analizar_proceso_actual()`.

#### `main()`

- **Línea de inicio:** 287
- **Propósito:** punto de entrada del programa; comprueba los argumentos, interpreta la opción y coordina la ejecución de las distintas funciones.
- **Parámetros:** `int argc` — número de argumentos; `char **argv` — vector de argumentos.
- **Valor de retorno:** `int` — `0` cuando la operación termina correctamente (incluidos el modo por defecto y la opción 4) y `1` cuando el PID no es válido o la opción no existe.
- **Papel concreto en el programa:** si no hay argumentos (`argc < 2`, línea 288) llama a `analizar_proceso_actual()` y retorna 0. Convierte la opción con `atoi()` (línea 293) y despacha: opción 1 valida el PID y llama a `mostrar_info_proceso()` y `analizar_mapa_memoria()`; opción 2 llama a `listar_procesos()`; opción 3 llama a `uso()`; opción 4 llama a `analizar_proceso_actual()`; el caso por defecto llama a `uso()` y retorna 1.

## 3. Funciones del sistema

#### `sysconf()`

- **Cabecera requerida:** `<unistd.h>` (junto con la constante `_SC_PAGESIZE`).
- **Propósito:** consultar valores de configuración del sistema en tiempo de ejecución; con `_SC_PAGESIZE` devuelve el tamaño de una página de memoria.
- **Parámetros:** `int name` — identificador de la propiedad solicitada, aquí `_SC_PAGESIZE`.
- **Valor de retorno:** `long` — el tamaño de página en bytes, o `-1` si la consulta falla.
- **Uso concreto en este programa:** se llama en las líneas 49 y 96 para obtener el tamaño de página; si el resultado es menor que 1 se aplica el valor por defecto de 4096 bytes.

#### `getpid()`

- **Cabecera requerida:** `<unistd.h>`.
- **Propósito:** devolver el identificador de proceso (PID) del proceso que realiza la llamada.
- **Parámetros:** `void` — no recibe parámetros.
- **Valor de retorno:** `pid_t` — el PID del proceso actual (aquí se convierte a `long` para poder formatearlo).
- **Uso concreto en este programa:** se llama en la línea 262, dentro de `analizar_proceso_actual()`, para obtener el PID del propio programa y convertirlo a cadena con `snprintf()`; es la base del modo por defecto (sin argumentos) y de la opción 4.

#### `opendir()`

- **Cabecera requerida:** `<dirent.h>`.
- **Propósito:** abrir un directorio y crear un flujo (`DIR *`) para poder recorrer sus entradas.
- **Parámetros:** `const char *name` — ruta del directorio, aquí `"/proc"`.
- **Valor de retorno:** `DIR *` — puntero al flujo de directorio, o `NULL` si no se puede abrir.
- **Uso concreto en este programa:** se invoca en la línea 224 desde `listar_procesos()`; si devuelve `NULL`, se informa con `perror()` y la función termina.

#### `readdir()`

- **Cabecera requerida:** `<dirent.h>`.
- **Propósito:** leer la siguiente entrada de un directorio abierto.
- **Parámetros:** `DIR *dirp` — flujo de directorio obtenido con `opendir()`.
- **Valor de retorno:** `struct dirent *` — puntero a la siguiente entrada, o `NULL` cuando se alcanza el final (o hay error).
- **Uso concreto en este programa:** se usa en el bucle de la línea 234 para recorrer `/proc`; cada entrada se filtra con `es_numero()` y, si es numérica, se trata como PID de un proceso.

#### `closedir()`

- **Cabecera requerida:** `<dirent.h>`.
- **Propósito:** cerrar un flujo de directorio previamente abierto y liberar sus recursos.
- **Parámetros:** `DIR *dirp` — flujo de directorio a cerrar.
- **Valor de retorno:** `int` — `0` si tiene éxito, `-1` en caso de error.
- **Uso concreto en este programa:** se llama en la línea 253 al final de `listar_procesos()`, justo antes de imprimir el total de procesos.

#### `fopen()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** abrir un archivo y asociarlo a un flujo `FILE *` con un modo de acceso determinado.
- **Parámetros:** `const char *path` — ruta del archivo; `const char *mode` — modo, siempre `"r"` (lectura) en este programa.
- **Valor de retorno:** `FILE *` — puntero al flujo abierto, o `NULL` si falla la apertura.
- **Uso concreto en este programa:** abre `/proc/[pid]/statm` (línea 54), `/proc/[pid]/status` (línea 71), `/proc/[pid]/maps` (línea 100) y `/proc/[pid]/comm` (línea 240). En `analizar_mapa_memoria()` el fallo se informa con un mensaje propio; en los demás casos simplemente se omite la lectura.

#### `fgets()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** leer una línea de texto de un flujo, como máximo `size - 1` caracteres, y terminarla con `'\0'`.
- **Parámetros:** `char *s` — buffer destino; `int size` — tamaño del buffer; `FILE *stream` — flujo del que se lee.
- **Valor de retorno:** `char *` — el mismo puntero `s` si se leen datos, o `NULL` en caso de fin de archivo o error.
- **Uso concreto en este programa:** lee la línea de `statm` (línea 56), explora `status` buscando `Name:` (línea 73), recorre todas las líneas de `maps` (línea 114) y lee el nombre desde `comm` (línea 242).

#### `fclose()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** cerrar un flujo de archivo, vaciando los buffers y liberando los recursos asociados.
- **Parámetros:** `FILE *stream` — flujo a cerrar.
- **Valor de retorno:** `int` — `0` si tiene éxito, `EOF` en caso de error.
- **Uso concreto en este programa:** cierra los flujos abiertos de `statm` (línea 66), `status` (línea 80), `maps` (línea 200) y `comm` (línea 245).

#### `sscanf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** interpretar datos de una cadena según una cadena de formato y escribir los valores extraídos en las variables indicadas.
- **Parámetros:** `const char *str` — cadena de entrada; `const char *format` — formato de conversión; argumentos adicionales con punteros a las variables de destino (los campos con `*` se leen pero no se almacenan).
- **Valor de retorno:** `int` — número de elementos asignados correctamente, o `EOF` si falla la entrada antes de la primera conversión.
- **Uso concreto en este programa:** extrae las dos primeras cifras de `statm` (línea 57); en `maps` obtiene las direcciones de inicio/fin y el nombre de archivo (líneas 119 y 122, con la variante sin nombre) y posteriormente los cuatro caracteres de permisos (línea 132).

#### `snprintf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir una cadena formateada en un buffer con un límite de tamaño, evitando desbordamientos.
- **Parámetros:** `char *str` — buffer destino; `size_t size` — tamaño máximo incluido el `'\0'` final; `const char *format` — formato; argumentos adicionales según el formato.
- **Valor de retorno:** `int` — número de caracteres que se habrían escrito si el buffer fuera suficiente (sin contar el `'\0'`).
- **Uso concreto en este programa:** compone los tamaños legibles en `formato_tamano()` (líneas 32, 34, 36 y 38), construye las rutas `/proc/[pid]/statm`, `/proc/[pid]/status`, `/proc/[pid]/maps` y `/proc/[pid]/comm` (líneas 53, 70, 99 y 239) y convierte a cadena el PID del propio proceso devuelto por `getpid()` en `analizar_proceso_actual()` (línea 262).

#### `printf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir una cadena formateada en la salida estándar.
- **Parámetros:** `const char *format` — cadena de formato (en este programa incluye códigos de color ANSI); argumentos adicionales según el formato.
- **Valor de retorno:** `int` — número de caracteres escritos, o un valor negativo si ocurre un error de salida.
- **Uso concreto en este programa:** muestra los encabezados y las filas del mapa de memoria, el resumen y los permisos acumulados, la información del proceso, el listado de procesos, los mensajes de error de las opciones 1 y 2 y el mensaje `[+] PID de este proceso` de `analizar_proceso_actual()` (línea 263).

#### `fprintf()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** escribir una cadena formateada en un flujo arbitrario.
- **Parámetros:** `FILE *stream` — flujo de destino, aquí `stderr`; `const char *format` — formato; argumentos adicionales según el formato.
- **Valor de retorno:** `int` — número de caracteres escritos, o un valor negativo si hay error.
- **Uso concreto en este programa:** se emplea una única vez en `uso()` (línea 270) para enviar a `stderr` el mensaje de ayuda con las opciones y los ejemplos de uso.

#### `strncmp()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** comparar los primeros `n` caracteres de dos cadenas.
- **Parámetros:** `const char *s1` — primera cadena (la línea leída); `const char *s2` — segunda cadena (`"Name:"`); `size_t n` — número máximo de caracteres a comparar, aquí 5.
- **Valor de retorno:** `int` — `0` si los `n` caracteres son iguales; distinto de `0` en caso contrario.
- **Uso concreto en este programa:** en la línea 243 detecta la línea del campo `Name:` dentro de `/proc/[pid]/status` para obtener el nombre del proceso.

#### `strstr()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** buscar la primera aparición de una subcadena dentro de otra.
- **Parámetros:** `const char *haystack` — cadena donde se busca (`nombre_limpio`); `const char *needle` — subcadena buscada.
- **Valor de retorno:** `char *` — puntero a la primera aparición, o `NULL` si no se encuentra.
- **Uso concreto en este programa:** clasifica cada mapeo en `analizar_mapa_memoria()` (líneas 163-178) buscando las marcas `[heap]`, `[stack]`, `[vdso]`, `[vvar]`, `.so` y `.a` para asignar color y tipo (`[heap]`, `[stack]`, `[vdso]`, `[vvar]`, librería, estática).

#### `strcspn()`

- **Cabecera requerida:** `<string.h>`.
- **Propósito:** devolver la longitud del segmento inicial de una cadena que no contiene ningún carácter de un conjunto dado.
- **Parámetros:** `const char *s` — cadena a examinar; `const char *reject` — conjunto de caracteres a rechazar, aquí `"\n"`.
- **Valor de retorno:** `size_t` — longitud del prefijo sin caracteres del conjunto; coincide con la posición del primer carácter rechazado.
- **Uso concreto en este programa:** elimina el salto de línea final de las cadenas leídas en `status` (línea 75) y en `comm` (línea 243), sustituyéndolo por `'\0'`.

#### `perror()`

- **Cabecera requerida:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` un mensaje de error precedido por un texto del PROGRAMADOR y seguido de la descripción del último error del sistema (`errno`).
- **Parámetros:** `const char *s` — mensaje previo, aquí `"No se pudo abrir /proc"`.
- **Valor de retorno:** `void` — no devuelve valor.
- **Uso concreto en este programa:** se invoca en la línea 226 cuando `opendir("/proc")` devuelve `NULL`, para informar del fallo antes de abandonar `listar_procesos()`.

#### `atoi()`

- **Cabecera requerida:** `<stdlib.h>`.
- **Propósito:** convertir una cadena de caracteres a su valor entero decimal.
- **Parámetros:** `const char *nptr` — cadena a convertir, aquí `argv[1]` (la opción elegida).
- **Valor de retorno:** `int` — el valor convertido, o `0` si no se puede realizar la conversión.
- **Uso concreto en este programa:** en la línea 293 determina la opción del `switch` en `main()`, de modo que `"1"`, `"2"`, `"3"` y `"4"` seleccionan las distintas funciones del programa.

#### `isdigit()`

- **Cabecera requerida:** `<ctype.h>`.
- **Propósito:** comprobar si un carácter es un dígito decimal (`'0'` a `'9'`).
- **Parámetros:** `int c` — carácter a evaluar; en este programa se pasa como `(unsigned char)s[i]` para evitar comportamientos indefinidos con caracteres fuera de `unsigned char`.
- **Valor de retorno:** `int` — distinto de `0` si es un dígito; `0` en caso contrario.
- **Uso concreto en este programa:** se usa en la línea 23 dentro de `es_numero()` para verificar carácter a carácter que la cadena recibida represente un número entero válido.
