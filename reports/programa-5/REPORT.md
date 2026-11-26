# Reporte de Programa 5 - Lectura del superbloque, GDT y directorio raíz de ext4

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 5 (sistema de archivos ext4)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 26 de noviembre de 2026
- Lenguaje: C (gcc 13.3.0, Linux)
- Estado del reporte: **actualizado al código actual** (`programs/program-5.c`, **509 líneas**, **22 funciones propias**). El programa lee los 1024 bytes completos del superbloque desde el byte 1024, la GDT completa de todos los grupos, localiza el inodo raíz 2, resuelve **todos** sus bloques de datos (árbol de extents recursivo o punteros directos/indirectos) y recorre **todos** los bloques del directorio raíz validando cada entrada.

## 2. Objetivo

Desarrollar un programa en C que lea directamente las estructuras del sistema de archivos ext4 desde la unidad de bloque indicada por el usuario, sin utilizar `opendir()` ni `readdir()`, y que cubra los dos requerimientos de la actividad:

1. **Requisito 5 — superbloque y GDT:** leer el superbloque a partir del byte `1024` del dispositivo y/o la tabla de descriptores de grupo (GDT), almacenar lo leído en estructuras de datos propias del programa e imprimir en pantalla el contenido completo de dichas estructuras.
2. **Requisito 6 — directorio raíz:** mostrar el contenido del directorio raíz (`root`, `bin`, `sbin`, ...) navegando directamente por las estructuras en disco (superbloque → GDT → inodo raíz → extents o punteros → entradas de directorio). Queda prohibido usar `opendir()` y `readdir()`.

El recorrido implementado es:

```text
stat + S_ISBLK → open(O_RDONLY) → superbloque (1024 B en crudo)
  → GDT completa (todos los grupos, desc_size y campos altos 64BIT)
  → inodo 2 → resolver TODOS los bloques (extents recursivos / directos e indirectos)
  → recorrer TODOS los bloques del directorio (inode, rec_len, name_len, file_type, nombre)
```

El programa solo acepta una unidad de bloque real: valida la ruta con `stat()` y el modo con `S_ISBLK`; una imagen o un archivo regular se rechaza antes de abrir. Las suposiciones reales de la implementación se detallan en la sección 6.

## 3. Instrucciones de la actividad

> **1. Descripción general**
>
> Desarrollar un programa que lea el superbloque del sistema de archivos de Linux, el cual empieza a partir de la dirección de bytes 1024, almacenando la información en estructuras de datos adecuadas para posteriormente mostrar todos sus campos y datos.
>
> **2. Requerimientos funcionales**
>
> **Lectura del superbloque y GDT:** leer el superbloque (a partir del byte 1024) y/o la tabla de descriptores de grupo (GDT - Group Descriptor Table), o una combinación de ambos. Almacenar los datos leídos en estructuras de datos definidas en el programa. Imprimir en pantalla el contenido completo de dicha estructura de datos.
>
> **Lectura del directorio raíz:** mostrar el contenido del directorio raíz (e.g., root, bin, sbin). **Restricción estricta:** queda prohibido el uso de las funciones estándar de C/POSIX `opendir()` y `readdir()`. La información debe obtenerse navegando directamente a través de las estructuras del sistema de archivos (superbloque, GDT, inodos, etc.).

## 4. Requisitos y entorno

- Sistema operativo: Linux con sistema de archivos **ext4**. En el equipo, `findmnt -no SOURCE,FSTYPE,TARGET /` reporta `/dev/nvme0n1p1 ext4 /`.
- Compilador: `gcc` con las cabeceras de `e2fsprogs` (`ext2fs/ext2_fs.h`). El código compila sin advertencias con `gcc -O2 -Wall -Wextra -std=c11`.
- Permisos: lectura del dispositivo de bloque (normalmente requiere `sudo`). El programa abre la unidad en modo **solo lectura** (`O_RDONLY`), por lo que no modifica el sistema de archivos.
- Alcance: el código está escrito para una unidad ext4 real; rechaza imágenes y archivos regulares con `stat()` + `S_ISBLK`.
- Dependencias: solo biblioteca estándar de C y `ext2fs/ext2_fs.h`; no se enlaza `libext2fs`.
- Endianness: la decodificación explícita con `le16()` y `le32()` fija little-endian, que es el formato en disco de ext4 y el de x86_64.

Compilación:

```bash
cd programs
gcc -O2 -Wall -Wextra -std=c11 -o program-5 program-5.c
```

Ejecución sobre la unidad real (requiere permisos):

```bash
sudo ./program-5 /dev/nvme0n1p1
```

Si el argumento no es una unidad de bloque, el programa termina con:

```text
Error: <ruta> no es una unidad de bloque real.
Este programa solo acepta la unidad ext4 real, no imagenes.
```

**Nota de verificación:** no se dispuso de acceso a `/dev/nvme0n1p1` (el usuario no pertenece al grupo `disk` y `sudo` no es posible sin contraseña), por lo que la ejecución real se hizo sobre imágenes ext4 creadas con `mke2fs` y se contrastó con `dumpe2fs`. Para ejecutar sobre la unidad del equipo hace falta `sudo`; la sección 8 explica el procedimiento y muestra las salidas obtenidas.

## 5. Implementación realizada

Todo el código está en `programs/program-5.c` (509 líneas) y se organiza en **22 funciones propias**: 21 auxiliares `static` y `main`. En lugar de superponer `struct ext2_super_block` sobre la lectura, el programa guarda los bytes crudos en `uint8_t sb[1024]` y decodifica cada campo con `le16()` / `le32()`. Eso permite leer campos de 64 bits (parte alta en `+0x150` y `+0x158`) y descriptores de 64 bytes sin depender de la versión de la cabecera `ext2_fs.h`.

### 5.0 Cabeceras, constantes y macros

```c
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <ext2fs/ext2_fs.h>
```

| Cabecera | Uso concreto |
|----------|--------------|
| `<stdio.h>` | `printf`, `fprintf`, `perror`, `putchar` |
| `<stdlib.h>` | `malloc`, `free` |
| `<stdint.h>` | `uint8_t`, `uint16_t`, `uint32_t`, `uint64_t` |
| `<string.h>` | `memcpy` para campos de 16 bytes y nombres |
| `<fcntl.h>` | `open` con `O_RDONLY` |
| `<unistd.h>` | `lseek`, `read`, `close` |
| `<sys/stat.h>` | `stat` y la macro `S_ISBLK` |
| `<ext2fs/ext2_fs.h>` | `EXT2_SUPER_MAGIC`, `EXT2_NAME_LEN` y constantes de ext2/ext3/ext4 |

```c
#define EXT4_SUPERBLOCK_OFFSET 1024U   /* byte donde empieza el superbloque */
#define SUPERBLOQUE_BYTES      1024U   /* tamaño del área leída en crudo */
#define DESC_SIZE_LEGACY       32U     /* descriptor clásico de ext2 */
#define MAX_BLOQUES_DIR        4096    /* tope de bloques del directorio */
#define MAX_EXTENTS            4096    /* tope de extents acumulados */
#define TIPO_DESCONOCIDO       0
```

Además, con `#ifndef` se definen `EXT4_FEATURE_INCOMPAT_64BIT` (`0x80`), `EXT4_FEATURE_INCOMPAT_EXTENTS` (`0x40`), `EXT4_EXTENTS_FL` (`0x00080000`) y `EXT2_ROOT_INO` (`2`), para que el código no dependa de que la cabecera del sistema los incluya.

#### `le16()`

- **Apartado:** 5.1.
- **Línea:** 32.
- **Propósito:** decodificar un entero de 16 bits little-endian desde un buffer de bytes.
- **Parámetros:** `const uint8_t *p`, puntero al byte de menor peso.
- **Retorno:** `uint16_t`, `p[0] | (p[1] << 8)`.
- **Papel concreto:** interpretar todos los campos de 16 bits en disco: magic (`sb+0x38`), `s_state`, `s_errors`, revisión menor, `s_inode_size`, `s_desc_size`, `ee_len`, `ee_start_hi` y `rec_len`. Es la base de la decodificación explícita de todo el programa.

#### `le32()`

- **Apartado:** 5.2.
- **Línea:** 36.
- **Propósito:** decodificar un entero de 32 bits little-endian desde cuatro bytes consecutivos.
- **Parámetros:** `const uint8_t *p`, puntero al byte de menor peso.
- **Retorno:** `uint32_t` con los cuatro bytes desplazados 0, 8, 16 y 24 bits.
- **Papel concreto:** leer contadores del superbloque, `bg_block_bitmap`/`bg_inode_bitmap`/`bg_inode_table` de la GDT, `ee_start_lo`, punteros indirectos y el campo `inode` de cada entrada de directorio.

#### `direccion_bloque()`

- **Apartado:** 5.3.
- **Línea:** 42.
- **Propósito:** convertir un número de bloque en un offset de bytes del dispositivo.
- **Parámetros:** `uint64_t bloque` y `unsigned block_size`.
- **Retorno:** `off_t` con `bloque * block_size`, calculado en 64 bits para evitar desbordamientos.
- **Papel concreto:** prepara los offsets de `lseek` en `leer_bloque()` y `leer_gdt()`. Es el único punto donde se multiplica un número de bloque por el tamaño de bloque.

#### `leer_bloque()`

- **Apartado:** 5.4.
- **Línea:** 47.
- **Propósito:** leer un bloque completo en un buffer ya reservado.
- **Parámetros:** `int fd`, `uint64_t bloque`, `unsigned block_size`, `uint8_t *buf`.
- **Retorno:** `int`, `0` si la lectura es completa, `-1` si falla `lseek` o `read` (se compara el resultado con `(ssize_t)block_size`).
- **Papel concreto:** primitiva de lectura compartida por `recorrer_extents()`, `agregar_indirectos()`, `resolver_bloques()` e `imprimir_directorio()`. Los buffers locales de esas funciones son de 4096 bytes, por lo que el código está preparado para bloques de hasta 4 KiB.

#### `leer_superbloque()`

- **Apartado:** 5.5.
- **Línea:** 56.
- **Propósito:** leer los 1024 bytes crudos del superbloque y validar su firma.
- **Parámetros:** `int fd` y `uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `int`, `0` si es válido, `-1` si falla la E/S y `-2` si el magic no es `EXT2_SUPER_MAGIC`.
- **Papel concreto:** hace `lseek(fd, 1024, SEEK_SET)` y `read(fd, sb, 1024)`. El superbloque empieza en el byte 1024 porque el bloque 0 se reserva para el arranque; esa posición es fija y no depende del tamaño de bloque. Todos los offsets que aparecen después son **relativos al inicio de `sb`**, es decir, al byte `1024 + offset` del dispositivo.

#### `tamano_bloque()`

- **Apartado:** 5.6.
- **Línea:** 66.
- **Propósito:** derivar el tamaño de bloque del logaritmo almacenado en el superbloque.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `unsigned`, `1024U << le32(sb + 0x18)`.
- **Papel concreto:** el superbloque guarda `s_log_block_size`, no el tamaño directamente:

| `s_log_block_size` | `block_size` |
|:-:|:-:|
| 0 | 1024 bytes |
| 1 | 2048 bytes |
| 2 | 4096 bytes |
| 3 | 8192 bytes |

En las imágenes verificadas vale `0` (bloques de 1 KiB). Toda conversión de bloque a byte pasa por `direccion_bloque()`.

#### `imprimir_uuid()`

- **Apartado:** 5.7.
- **Línea:** 71.
- **Propósito:** formatear los 16 bytes del UUID como hexadecimal separado por guiones.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`; el UUID está en `sb + 0x68`.
- **Retorno:** `void`; escribe en `stdout`.
- **Papel concreto:** recorre los grupos `{4, 2, 2, 2, 6}` con `printf("%02x")`, inserta `putchar('-')` entre grupos y termina con `putchar('\n')`. Produce, por ejemplo, `5e3875bf-fe6d-4c93-842b-35d42f6958e3`.

#### `imprimir_campo16()`

- **Apartado:** 5.8.
- **Línea:** 87.
- **Propósito:** imprimir un campo de 16 bytes sin suponer que tiene terminador `'\0'`.
- **Parámetros:** `const uint8_t *campo`, inicio del campo en el superbloque (`+0x78` para `s_volume_name`, `+0x88` para `s_last_mounted`).
- **Retorno:** `void`.
- **Papel concreto:** cuenta hasta 16 bytes o hasta el primero cero, copia con `memcpy` a `char texto[17]`, añade `texto[n] = '\0'` y lo imprime con `%s`. Evita el problema de los campos `__nonstring` de `ext2_fs.h`.

#### `imprimir_superbloque()`

- **Apartado:** 5.9.
- **Línea:** 99.
- **Propósito:** imprimir el contenido completo de los campos relevantes del superbloque.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned block_size`.
- **Retorno:** `void`.
- **Papel concreto:** cumple el requisito de "imprimir toda la estructura". Los offsets usados, relativos al byte 1024, son:

| Offset | Campo | Tipo | Uso en la impresión |
|:-:|-------|------|---------------------|
| `0x00` | `s_inodes_count` | u32 | Total de inodos |
| `0x04` | `s_blocks_count_lo` | u32 | Total de bloques (parte baja) |
| `0x08` | `s_r_blocks_count_lo` | u32 | Bloques reservados |
| `0x0C` | `s_free_blocks_count_lo` | u32 | Bloques libres (parte baja) |
| `0x10` | `s_free_inodes_count` | u32 | Inodos libres |
| `0x14` | `s_first_data_block` | u32 | Primer bloque de datos |
| `0x18` | `s_log_block_size` | u32 | Log2 del tamaño de bloque |
| `0x20` | `s_blocks_per_group` | u32 | Bloques por grupo |
| `0x28` | `s_inodes_per_group` | u32 | Inodos por grupo |
| `0x2C` / `0x30` | `s_mtime` / `s_wtime` | u32 | Último montaje / última escritura |
| `0x34` / `0x36` | `s_mnt_count` / `s_max_mnt_count` | u16 | Número de montajes |
| `0x38` | `s_magic` | u16 | `0xEF53` |
| `0x3A` / `0x3C` / `0x3E` | `s_state` / `s_errors` / `s_minor_rev_level` | u16 | Estado, errores, revisión menor |
| `0x40` / `0x44` / `0x48` | `s_lastcheck` / `s_checkinterval` / `s_creator_os` | u32 | Verificación y creador |
| `0x4C` / `0x54` / `0x58` / `0x5A` | `s_rev_level` / `s_first_ino` / `s_inode_size` / `s_block_group_nr` | u32/u16/u16/u16 | Revisión y geometría de inodos |
| `0x5C` / `0x60` / `0x64` | `s_feature_compat` / `s_feature_incompat` / `s_feature_ro_compat` | u32 | Características; en `0x60` se comprueban `64BIT` y `EXTENTS` |
| `0x68` | `s_uuid[16]` | u8[16] | UUID (lo formatea `imprimir_uuid()`) |
| `0x78` / `0x88` | `s_volume_name` / `s_last_mounted` | char[16]/char[64] | Se imprimen con `imprimir_campo16()` |
| `0xE0` / `0xE4` | `s_journal_inum` / `s_journal_dev` | u32 | Journal |
| `0x150` / `0x158` | `s_blocks_count_hi` / `s_free_blocks_count_hi` | u32 | Parte alta de los contadores de 64 bits |
| `0xFE` | `s_desc_size` | u16 | Tamaño de descriptor (si `64BIT`) |
| `0x160` | `s_flags` | u32 | Flags del superbloque |

Cuando `le32(sb + 0x150)` no es cero, los totales de 32 bits se amplían a 64 con `bloques |= le32(sb+0x150) << 32` y `libres |= le32(sb+0x158) << 32`. La impresión declara explícitamente `64BIT=si/no` y `EXTENTS=si/no` según `s_feature_incompat`.

#### `numero_grupos()`

- **Apartado:** 5.10.
- **Línea:** 150.
- **Propósito:** calcular el número de descriptores de grupo.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `unsigned`, `ceil((bloques - s_first_data_block) / s_blocks_per_group)`, o `1` si `s_blocks_per_group` fuera cero.
- **Papel concreto:** dimensiona la asignación de memoria de la GDT y el bucle que imprime cada grupo. En la imagen de 65536 bloques, con `s_first_data_block = 1` y 8192 bloques por grupo, devuelve `8`.

#### `tamano_descriptor()`

- **Apartado:** 5.11.
- **Línea:** 161.
- **Propósito:** decidir el tamaño de cada entrada de la GDT.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `unsigned`: `s_desc_size` (`+0xFE`) si `64BIT` está activo y el valor es al menos 32; si no, `DESC_SIZE_LEGACY` (32).
- **Papel concreto:** entrega el `stride` correcto para recorrer la tabla de descriptores. En las imágenes verificadas devuelve `64`, valor que coincide con `Group descriptor size: 64` de `dumpe2fs`.

#### `direccion_gdt()`

- **Apartado:** 5.12.
- **Línea:** 169.
- **Propósito:** localizar el bloque de inicio de la GDT.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `uint64_t` con `le32(sb + 0x14) + 1`, es decir **`s_first_data_block + 1` en bloques**.
- **Papel concreto:** la GDT ocupa el bloque inmediatamente posterior al superbloque. La conversión a bytes no se hace aquí: `leer_gdt()` llama a `direccion_bloque(gdt_bloque, block_size)` antes de `lseek`. Con bloques de 1 KiB y `s_first_data_block = 1`, el resultado es el bloque 2, byte 2048; con bloques de 4 KiB y `s_first_data_block = 0`, sería el bloque 1, byte 4096. Expresar el resultado en bloques evita mezclar unidades y funciona para ambos casos.

#### `bloques_tabla_inodos()`

- **Apartado:** 5.13.
- **Línea:** 174.
- **Propósito:** calcular cuántos bloques ocupa la tabla de inodos de un grupo.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned grupo`.
- **Retorno:** `uint64_t` con `(inodos * inode_size + block_size - 1) / block_size`, recortando `inodos` al número real si es el último grupo.
- **Papel concreto:** con 2048 inodos por grupo y 256 bytes por inodo, la tabla mide 512 bloques de 1 KiB; por eso el grupo 0 tiene su tabla en 275–786 y los datos desde 787. Ese cálculo se usa en `leer_gdt()` para imprimir el inicio de los data blocks de cada grupo.

#### `leer_gdt()`

- **Apartado:** 5.14.
- **Línea:** 190.
- **Propósito:** leer la GDT completa e imprimir la dirección de cada sección de cada grupo.
- **Parámetros:** `int fd`, `const uint8_t sb[SUPERBLOQUE_BYTES]`, `unsigned block_size`, `uint8_t **tabla` (buffer de salida), `unsigned *num_grupos` y `unsigned *desc_size`.
- **Retorno:** `int`, `0` si se leyeron todos los descriptores, `-1` si falla `malloc`, `lseek` o `read`.
- **Papel concreto:** calcula `bytes = grupos * desc_size`, redondea a bloques completos, reserva con `malloc` y lee desde `direccion_bloque(direccion_gdt(sb), block_size)`. Luego imprime:

```text
Boot block  : bytes 0 .. block_size-1
Superbloque : bytes 1024 .. 2047
GDT         : bloque (s_first_data_block + 1), byte (s_first_data_block + 1) * block_size
```

y, para cada grupo `i`, block bitmap, inode bitmap, inode table y rango de data blocks. El formato de descriptor queda cubierto en ambos casos:

| Campo | Descriptor de 32 bytes (ext2 clásico) | Descriptor de 64 bytes (ext4 `64BIT`) |
|-------|----------------------------------------|----------------------------------------|
| `bg_block_bitmap` | `le32(d + 0x00)` | `le32(d + 0x00) \| le32(d + 0x20) << 32` |
| `bg_inode_bitmap` | `le32(d + 0x04)` | `le32(d + 0x04) \| le32(d + 0x24) << 32` |
| `bg_inode_table` | `le32(d + 0x08)` | `le32(d + 0x08) \| le32(d + 0x28) << 32` |
| Otros contadores | `+0x0C .. +0x1F` | `+0x0C .. +0x1F` más campos de checksum y libres altos hasta `+0x3F` |

El código aplica la parte alta solo cuando `desc == 64`, tal como exige la característica `64BIT`. El primer data block del grupo se estima como `tabla_inodos + bloques_tabla_inodos(sb, i)` y el último como `s_first_data_block + i * s_blocks_per_group + s_blocks_per_group - 1`, limitado al total de bloques.

#### `direccion_inodo()`

- **Apartado:** 5.15.
- **Línea:** 257.
- **Propósito:** convertir un número de inodo en un offset de bytes del dispositivo.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`, `const uint8_t *desc` (GDT completa), `unsigned desc_size` y `uint32_t ino`.
- **Retorno:** `uint64_t` con el offset en bytes del inodo.
- **Papel concreto:** aplica la fórmula

```text
grupo   = (ino - 1) / s_inodes_per_group
indice  = (ino - 1) % s_inodes_per_group
tabla   = le32(desc + grupo * desc_size + 8)      /* bg_inode_table */
offset  = (tabla + indice * inode_size / block_size) * block_size
        + (indice * inode_size) % block_size
```

Los inodos se numeran desde 1, por eso se resta 1. El `stride` `desc_size` garantiza que el descriptor del grupo correcto se lea aunque la GDT sea de 64 bytes. Para el inodo 2 con 2048 inodos por grupo: `grupo = 0`, `indice = 1`, y con `bg_inode_table = 275` se obtiene `275 * 1024 + 256 = 281856`.

#### `leer_inodo()`

- **Apartado:** 5.16.
- **Línea:** 274.
- **Propósito:** leer un inodo desde su offset en disco.
- **Parámetros:** `int fd`, `sb`, `const uint8_t *gdt`, `unsigned desc_size`, `uint32_t ino` y `uint8_t inodo[256]`.
- **Retorno:** `int`, `0` si se leyó, `-1` si falla `lseek` o `read`.
- **Papel concreto:** delega el cálculo del offset en `direccion_inodo()`, limita `inode_size` a 256 bytes (el buffer del programa) y lee exactamente ese número de bytes. Se usa con `EXT2_ROOT_INO` (2) en `main()`.

#### `recorrer_extents()`

- **Apartado:** 5.17.
- **Línea:** 290.
- **Propósito:** recorrer **recursivamente** el árbol de extents y acumular todos los bloques físicos.
- **Parámetros:** `int fd`, `const uint8_t *nodo` (nodo actual), `unsigned block_size`, `uint32_t *salida` (array de bloques), `int *n` (contador acumulado) e `int max` (tope).
- **Retorno:** `void`; actualiza `salida` y `*n` por referencia.
- **Papel concreto:** cada nodo empieza con una cabecera de 12 bytes (`eh_magic` `+0`, `eh_entries` `+2`, `eh_max` `+4`, `eh_depth` `+6`, `eh_generation` `+8`) y continúa con entradas de 12 bytes:

| Offset en la entrada | En una hoja (`ext4_extent`) | En un nodo índice (`ext4_extent_idx`) |
|:-:|---|---|
| `+0` | `ee_block`, bloque lógico inicial | `ei_block`, bloque lógico |
| `+4` | `ee_len`, longitud del rango | `ei_leaf_lo`, parte baja del bloque hijo |
| `+6` | `ee_start_hi`, parte alta del físico | Sin uso en el recorrido del código |
| `+8` | `ee_start_lo`, parte baja del físico | `ei_leaf_hi`, parte alta del bloque hijo |

La función valida la firma `0xF30A` y que `eh_entries <= (block_size - 12) / 12`. Si `eh_depth == 0` (hoja), reconstruye el inicio físico como `le32(e+8) | (le16(e+6) << 32)`, resta 32768 a `ee_len` cuando el bit de "extent inicializado" está activo y agrega cada bloque del rango `inicio .. inicio + ee_len - 1`. Si `eh_depth > 0` (nodo interno), lee el bloque hijo indicado por `le32(e+4) | (le16(e+8) << 32)` con `leer_bloque()` y **se llama a sí misma**. El tope `max = 4096` y el buffer local de 4096 bytes limitan el trabajo a bloques de hasta 4 KiB.

Este recorrido es el que permite manejar el directorio raíz grande verificado: `debugfs -R 'stat <2>'` muestra un nodo índice `(ETB0):4721` y diez bloques hoja; el programa sigue el índice y encuentra los 10 bloques de datos.

#### `agregar_indirectos()`

- **Apartado:** 5.18.
- **Línea:** 325.
- **Propósito:** agregar los punteros de una tabla indirecta simple a la lista de bloques.
- **Parámetros:** `int fd`, `uint32_t bloque_indirecto`, `unsigned block_size`, `uint32_t *salida`, `int *n` e `int max`.
- **Retorno:** `void`.
- **Papel concreto:** si el bloque es distinto de cero, lo lee con `leer_bloque()` y recorre `block_size / 4` punteros de 4 bytes; cada puntero no nulo se agrega a `salida` mientras `*n < max`. Es el mecanismo de respaldo para inodos que no usan extents.

#### `resolver_bloques()`

- **Apartado:** 5.19.
- **Línea:** 342.
- **Propósito:** obtener la lista completa de bloques de datos del inodo raíz.
- **Parámetros:** `int fd`, `const uint8_t sb[SUPERBLOQUE_BYTES]`, `const uint8_t inodo[256]`, `unsigned block_size`, `uint32_t *salida` e `int max`.
- **Retorno:** `int` con la cantidad de bloques resueltos.
- **Papel concreto:** decide entre dos esquemas según `i_flags` (`inodo + 0x20`):

| Caso | Acción |
|------|--------|
| `EXT4_EXTENTS_FL` activo | `recorrer_extents(fd, inodo + 0x28, ...)` sobre el árbol contenido en `i_block[]` |
| Sin extents | 12 punteros directos `i_block[0..11]` (`inodo + 0x28 + i*4`), indirecto simple `i_block[12]`, e indirecto doble: se lee la tabla de `i_block[13]` y se llama a `agregar_indirectos()` por cada entrada |

Así, el directorio raíz puede estar en un solo extent, en muchos extents repartidos en varios niveles del árbol, o en punteros indirectos clásicos de ext2/ext3. El parámetro `sb` se recibe por uniformidad de interfaz y no se usa en el cuerpo (`(void)sb`).

#### `nombre_tipo()`

- **Apartado:** 5.20.
- **Línea:** 376.
- **Propósito:** traducir el byte `file_type` de una entrada de directorio a una cadena legible.
- **Parámetros:** `uint8_t tipo`, leído del byte `+7` de la entrada.
- **Retorno:** `const char *`: `file` (1), `dir` (2), `chrdev` (3), `blkdev` (4), `fifo` (5), `sock` (6), `symlink` (7) y `unknown` en cualquier otro caso.
- **Papel concreto:** llena la columna `Tipo` de la tabla que imprime `imprimir_directorio()`; permite distinguir, por ejemplo, `lost+found` (`dir`) de `archivo` (`file`).

#### `imprimir_directorio()`

- **Apartado:** 5.21.
- **Línea:** 390.
- **Propósito:** recorrer **todos** los bloques del directorio raíz e imprimir cada entrada, sin `opendir()` ni `readdir()`.
- **Parámetros:** `int fd`, `unsigned block_size`, `const uint32_t *bloques` (lista devuelta por `resolver_bloques()`) e `int total` (cantidad de bloques).
- **Retorno:** `void`.
- **Papel concreto:** imprime la cabecera `Inodo | RecLen | NameLen | Tipo | Nombre` y, para cada bloque de la lista, lo lee en `uint8_t buf[4096]` con `leer_bloque()`. Dentro del bloque itera con `pos` desde 0 mientras quepan 8 bytes:

| Offset relativo a `pos` | Campo | Longitud |
|:-:|-------|:-:|
| `+0` | `inode` (le32) | 4 bytes |
| `+4` | `rec_len` (le16) | 2 bytes |
| `+6` | `name_len` | **1 byte** |
| `+7` | `file_type` | **1 byte** |
| `+8` | `name[]` | `name_len` bytes (no terminado en cero) |

La función valida `rec_len >= 8` y `pos + rec_len <= block_size`; si `inode != 0`, copia `name_len` bytes (limitados a `EXT2_NAME_LEN`) desde `pos + 8`, añade `'\0'` e imprime la fila usando `nombre_tipo()`. El avance siempre es `pos += rec_len`, nunca `sizeof(struct ext2_dir_entry_2)`, porque las entradas tienen longitud variable. Al final informa `Bloques de directorio recorridos: %d`. Las únicas apariciones de las palabras `opendir`/`readdir` en el archivo están en el comentario de la línea 389; no se invocan en ningún momento.

#### `main()`

- **Apartado:** 5.22.
- **Línea:** 434.
- **Propósito:** validar la entrada, abrir la unidad y coordinar todas las etapas de lectura.
- **Parámetros:** `int argc` y `char *argv[]`; la ruta de la unidad es `argv[1]`.
- **Retorno:** `int`, `0` si termina correctamente y `1` ante un error de argumento, validación o E/S.
- **Papel concreto:** secuencia completa:

1. Si `argc < 2`, imprime el uso en `stderr` con `fprintf` y devuelve `1`.
2. `stat(device, &st)`; si falla, `perror` y `1`.
3. `S_ISBLK(st.st_mode)`; si es falso, mensaje de error y `1`. Las imágenes y los archivos regulares se rechazan aquí.
4. `open(device, O_RDONLY)`; si falla, `perror` y `1`.
5. `leer_superbloque()`; si falla, `perror`/`fprintf`, `close` y `1`.
6. `tamano_bloque()` e `imprimir_superbloque()`.
7. `leer_gdt()`; si falla, `perror`, `close` y `1`.
8. `direccion_inodo()` para imprimir el byte del inodo raíz; `leer_inodo()`; impresión del tamaño y flags del directorio raíz.
9. `resolver_bloques()` e `imprimir_directorio()` si hay bloques.
10. `free(gdt)`, `close(fd)` y `0`.

### 5.23 Funciones del sistema utilizadas

Se listan las trece funciones o macros nativos presentes en el código, con la cabecera que las declara y su uso concreto.

#### `S_ISBLK`
- **Cabecera:** `<sys/stat.h>` (macro POSIX).
- **Propósito:** comprobar si `st_mode` describe un dispositivo de bloque.
- **Parámetros:** una expresión de modo de archivo; en el código `st.st_mode`.
- **Retorno:** entero distinto de cero si el modo corresponde a un dispositivo de bloque.
- **Uso concreto:** en `main()` (línea 456) rechaza imágenes y archivos regulares antes de abrir la unidad.

#### `close`
- **Cabecera:** `<unistd.h>`.
- **Propósito:** cerrar un descriptor de archivo abierto.
- **Parámetros:** `int fd`, el descriptor devuelto por `open()`.
- **Retorno:** `int`, `0` si se logra y `-1` en caso de error.
- **Uso concreto:** se llama en cada ruta de error y al final de `main()` para liberar el descriptor de la unidad.

#### `fprintf`
- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir salida formateada en un flujo arbitrario.
- **Parámetros:** `FILE *stream`, `const char *formato` y argumentos variables.
- **Retorno:** `int` con el número de caracteres escritos, o negativo si hay error.
- **Uso concreto:** imprime el modo de uso y los mensajes de error en `stderr` dentro de `main()`.

#### `free`
- **Cabecera:** `<stdlib.h>`.
- **Propósito:** liberar memoria dinámica reservada previamente.
- **Parámetros:** `void *ptr`, el puntero devuelto por `malloc()`.
- **Retorno:** `void`.
- **Uso concreto:** libera el buffer de la GDT al fallar la lectura del inodo raíz y al terminar correctamente.

#### `lseek`
- **Cabecera:** `<unistd.h>`.
- **Propósito:** reposicionar el puntero de lectura de un descriptor.
- **Parámetros:** `int fd`, `off_t offset` y `int whence` (`SEEK_SET` en el programa).
- **Retorno:** `off_t` con la nueva posición, o `-1` si falla.
- **Uso concreto:** ubicar el superbloque en el byte 1024, la GDT, el inodo raíz y cada bloque de datos leído.

#### `malloc`
- **Cabecera:** `<stdlib.h>`.
- **Propósito:** reservar un bloque de memoria dinámica.
- **Parámetros:** `size_t bytes`, la cantidad solicitada.
- **Retorno:** puntero `void *` a la memoria, o `NULL` si no hay espacio.
- **Uso concreto:** en `leer_gdt()` reserva el buffer que contendrá todos los descriptores de grupo (`grupos * desc_size` redondeado a bloques).

#### `memcpy`
- **Cabecera:** `<string.h>`.
- **Propósito:** copiar `n` bytes de un buffer a otro.
- **Parámetros:** `void *destino`, `const void *origen` y `size_t n`.
- **Retorno:** puntero al destino.
- **Uso concreto:** copiar hasta 16 bytes en `imprimir_campo16()` y copiar el nombre de cada entrada (longitud `name_len`) en `imprimir_directorio()`.

#### `open`
- **Cabecera:** `<fcntl.h>`.
- **Propósito:** abrir una ruta y obtener un descriptor de archivo.
- **Parámetros:** `const char *path` y `int flags`; en el código `O_RDONLY`.
- **Retorno:** `int` con el descriptor, o `-1` si falla.
- **Uso concreto:** `open(device, O_RDONLY)` en `main()`, garantizando acceso de solo lectura a la unidad.

#### `perror`
- **Cabecera:** `<stdio.h>`.
- **Propósito:** imprimir en `stderr` un mensaje seguido de la descripción del `errno` actual.
- **Parámetros:** `const char *mensaje`, texto previo.
- **Retorno:** `void`.
- **Uso concreto:** reportar fallos de `stat()`, `open()`, `lseek()` y `read()` durante la ejecución.

#### `printf`
- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir salida formateada en `stdout`.
- **Parámetros:** `const char *formato` y argumentos variables.
- **Retorno:** `int` con el número de caracteres escritos.
- **Uso concreto:** imprime el superbloque completo, las direcciones de las secciones, el offset del inodo raíz, los flags y la tabla de entradas del directorio.

#### `putchar`
- **Cabecera:** `<stdio.h>`.
- **Propósito:** escribir un carácter en `stdout`.
- **Parámetros:** `int c`, el carácter a escribir.
- **Retorno:** `int` con el carácter escrito, o `EOF` si hay error.
- **Uso concreto:** separar con guiones los grupos del UUID y emitir el salto de línea final en `imprimir_uuid()`.

#### `read`
- **Cabecera:** `<unistd.h>`.
- **Propósito:** leer bytes desde un descriptor en un buffer.
- **Parámetros:** `int fd`, `void *buf` y `size_t count`.
- **Retorno:** `ssize_t` con el número de bytes leídos, `0` al final y `-1` si hay error.
- **Uso concreto:** leer los 1024 bytes del superbloque, la GDT completa, el inodo raíz y cada bloque del árbol de extents o del directorio; se compara siempre con la cantidad esperada.

#### `stat`
- **Cabecera:** `<sys/stat.h>`.
- **Propósito:** obtener los metadatos de una ruta sin abrirla.
- **Parámetros:** `const char *ruta` y `struct stat *buf` donde se escriben los atributos.
- **Retorno:** `int`, `0` si la consulta tiene éxito y `-1` si la ruta no existe o no es accesible.
- **Uso concreto:** en `main()` valida la ruta indicada antes de aplicar `S_ISBLK` y abrir el dispositivo.

### 5.24 Funciones auxiliares (propias) — resumen

| # | Función | Línea | Papel en una frase |
|:-:|---------|:-:|--------------------|
| 1 | `le16()` | 32 | Lee un `u16` little-endian. |
| 2 | `le32()` | 36 | Lee un `u32` little-endian. |
| 3 | `direccion_bloque()` | 42 | Convierte bloque a byte (`bloque * block_size`). |
| 4 | `leer_bloque()` | 47 | Lee un bloque completo en un buffer. |
| 5 | `leer_superbloque()` | 56 | Lee 1024 B desde el byte 1024 y valida el magic. |
| 6 | `tamano_bloque()` | 66 | Calcula `1024 << s_log_block_size`. |
| 7 | `imprimir_uuid()` | 71 | Formatea el UUID en grupos 4-2-2-2-6. |
| 8 | `imprimir_campo16()` | 87 | Imprime campos de 16 bytes sin terminador garantizado. |
| 9 | `imprimir_superbloque()` | 99 | Imprime todos los campos del superbloque. |
| 10 | `numero_grupos()` | 150 | Calcula cuántos grupos hay. |
| 11 | `tamano_descriptor()` | 161 | Elige 32 o `s_desc_size` (64). |
| 12 | `direccion_gdt()` | 169 | Devuelve `s_first_data_block + 1` en bloques. |
| 13 | `bloques_tabla_inodos()` | 174 | Bloques que ocupa la tabla de inodos de un grupo. |
| 14 | `leer_gdt()` | 190 | Lee toda la GDT e imprime las direcciones por grupo. |
| 15 | `direccion_inodo()` | 257 | Convierte un número de inodo a offset de bytes. |
| 16 | `leer_inodo()` | 274 | Lee el inodo (raíz) desde el disco. |
| 17 | `recorrer_extents()` | 290 | Recorre el árbol de extents de forma recursiva. |
| 18 | `agregar_indirectos()` | 325 | Agrega punteros de una tabla indirecta. |
| 19 | `resolver_bloques()` | 342 | Resuelve todos los bloques del inodo. |
| 20 | `nombre_tipo()` | 376 | Traduce `file_type` a texto. |
| 21 | `imprimir_directorio()` | 390 | Recorre todos los bloques del directorio e imprime entradas. |
| 22 | `main()` | 434 | Valida, abre, coordina y libera recursos. |

## 6. Alcance y suposiciones reales

El programa realiza la lectura completa descrita en el objetivo: superbloque, GDT de todos los grupos, inodo raíz, todos sus bloques de datos y todas las entradas del directorio. Aun así, hay suposiciones concretas que conviene explicar en una defensa:

- **Endianness fijo:** `le16()` y `le32()` decodifican little-endian de forma explícita. Es el formato en disco de ext2/ext3/ext4 y coincide con x86_64; en una arquitectura big-endian estas funciones seguirían siendo correctas porque no interpretan la estructura del host.
- **Tamaño de bloque:** los buffers auxiliares son de 4096 bytes, por lo que el código admite bloques de hasta 4 KiB. El superbloque se lee siempre en 1024 bytes crudos, posición fija independiente del tamaño de bloque.
- **Bitmaps y tabla de inodos:** no se asume un solo bloque de bitmap. Las direcciones de block bitmap, inode bitmap e inode table se leen de cada descriptor de la GDT (con parte alta si el descriptor mide 64 bytes). El inicio de los data blocks se calcula desde la GDT como `bg_inode_table + bloques_tabla_inodos(grupo)`, y el final se limita al último bloque del grupo y al total de bloques del sistema de archivos.
- **Descriptores:** el `stride` de la GDT es `s_desc_size` cuando la característica `64BIT` está activa (64 bytes en los sistemas verificados) y 32 bytes en caso contrario; los campos altos `bg_*_hi` se combinan con los bajos solo en el formato de 64 bytes.
- **Parte alta de `bg_inode_table`:** `direccion_inodo()` toma `bg_inode_table` de 32 bits del descriptor. El inodo raíz es el número 2 y pertenece al grupo 0, donde ese valor alto es cero en los sistemas verificados; por eso el cálculo del inodo raíz no necesita la parte alta.
- **Extents:** se recorren todas las entradas y todos los niveles del árbol, con `ee_start_hi` para direcciones físicas de 48 bits y el ajuste del bit de extent inicializado en `ee_len`. El tope es `MAX_EXTENTS`/`MAX_BLOQUES_DIR` (4096 bloques) y el buffer de trabajo es de 4 KiB.
- **Punteros indirectos:** si el inodo no usa extents se atienden los 12 punteros directos, el indirecto simple y el indirecto doble. El indirecto triple (`i_block[15]`) no se implementa; no hace falta para el directorio raíz verificado.
- **Validación de entradas:** `imprimir_directorio()` comprueba `rec_len >= 8` y que la entrada no se salga del bloque, y limita `name_len` a `EXT2_NAME_LEN` antes de copiar el nombre.
- **Unidad real:** el programa rechaza explícitamente imágenes y archivos regulares mediante `stat()` + `S_ISBLK`, y abre la unidad con `O_RDONLY`; leer el dispositivo real requiere permisos (`sudo` o pertenencia al grupo `disk`).

## 7. Diagramas de flujo

### 7.1 Flujo completo de `main()`

```mermaid
flowchart TD
    A["Inicio main(argc, argv)"] --> B{"argc menor que 2"}
    B -->|"Si"| C["fprintf de uso en stderr y return 1"]
    B -->|"No"| D["device = argv[1]"]
    D --> E["stat(device, st)"]
    E --> F{"stat fallo"}
    F -->|"Si"| G["perror y return 1"]
    F -->|"No"| H{"S_ISBLK de st_mode"}
    H -->|"Falso"| I["Error de unidad no bloque y return 1"]
    H -->|"Verdadero"| J["open(device, O_RDONLY)"]
    J --> K{"fd menor que 0"}
    K -->|"Si"| L["perror y return 1"]
    K -->|"No"| M["leer_superbloque: lseek 1024 y read 1024 B"]
    M --> N{"magic y lectura validos"}
    N -->|"No"| O["Error no ext, close y return 1"]
    N -->|"Si"| P["tamano_bloque e imprimir_superbloque"]
    P --> Q["leer_gdt: numero_grupos, tamano_descriptor y malloc"]
    Q --> R["Lectura de TODOS los bloques de la GDT"]
    R --> S{"GDT leida"}
    S -->|"No"| T["perror, close y return 1"]
    S -->|"Si"| U["Imprimir direcciones de boot, superbloque, GDT y cada grupo"]
    U --> V["direccion_inodo del inodo 2"]
    V --> W["leer_inodo y mostrar tamano y flags"]
    W --> X{"Lectura del inodo valida"}
    X -->|"No"| Y["perror, free(gdt), close y return 1"]
    X -->|"Si"| Z["resolver_bloques: extents o directos e indirectos"]
    Z --> AA{"total de bloques mayor que 0"}
    AA -->|"No"| AB["Avisar directorio sin bloques legibles"]
    AA -->|"Si"| AC["imprimir_directorio sobre TODOS los bloques"]
    AB --> AD["free(gdt), close(fd) y return 0"]
    AC --> AD
```

### 7.2 Resolución recursiva del árbol de extents y punteros indirectos

```mermaid
flowchart TD
    A["Inicio resolver_bloques"] --> B{"i_flags tiene EXT4_EXTENTS_FL"}
    B -->|"Si"| C["recorrer_extents sobre inodo + 0x28"]
    C --> D{"magic 0xF30A y entradas dentro del bloque"}
    D -->|"No"| E["Nodo descartado"]
    D -->|"Si"| F["Para cada entrada de 12 bytes"]
    F --> G{"eh_depth es cero"}
    G -->|"Si"| H["Inicio fisico = ee_start_lo | ee_start_hi desplazado 32"]
    H --> I["Ajustar ee_len si el bit de inicializado esta activo"]
    I --> J["Agregar todos los bloques del rango"]
    G -->|"No"| K["Leer bloque hijo indicado por +4 y +8"]
    K --> L["Llamada recursiva a recorrer_extents"]
    L --> C
    B -->|"No"| M["Agregar 12 punteros directos i_block 0 a 11"]
    M --> N["Agregar indirecto simple i_block 12"]
    N --> O["Leer tabla i_block 13 y agregar cada indirecto doble"]
    O --> P["Devolver la cantidad de bloques"]
    E --> P
    J --> P
```

### 7.3 Recorrido de todos los bloques del directorio

```mermaid
flowchart TD
    A["Inicio imprimir_directorio"] --> B["Imprimir cabecera de columnas"]
    B --> C{"b menor que total de bloques"}
    C -->|"No"| R["Imprimir bloques recorridos y fin"]
    C -->|"Si"| D["leer_bloque de bloques[b] en buf"]
    D --> E{"Lectura correcta y block_size no mayor que 4096"}
    E -->|"No"| F["Avisar bloque no legible"]
    E -->|"Si"| G["pos = 0"]
    F --> C
    G --> H{"pos mas 8 no excede block_size"}
    H -->|"No"| C
    H -->|"Si"| I["inode = le32(pos), rec_len = le16(pos+4)"]
    I --> J["name_len = buf[pos+6], file_type = buf[pos+7]"]
    J --> K{"rec_len al menos 8 y pos mas rec_len dentro del bloque"}
    K -->|"No"| R
    K -->|"Si"| L{"inode distinto de cero"}
    L -->|"No"| M["pos += rec_len"]
    L -->|"Si"| N["Copiar name_len bytes desde pos+8 y terminar cadena"]
    N --> O["Imprimir inodo, rec_len, name_len, tipo y nombre"]
    O --> M
    M --> H
```

## 8. Ejecución

### 8.1 Contexto de la verificación

No hubo acceso al dispositivo real `/dev/nvme0n1p1`: el usuario no pertenece al grupo `disk` y no es posible usar `sudo` sin contraseña. Para verificar el programa se crearon imágenes ext4 reales con `mke2fs` y se cotejaron sus campos con `dumpe2fs` (y el árbol de extents del inodo raíz con `debugfs`). El ejecutable desplegado exige una unidad de bloque; para correrlo sobre imágenes se empleó una copia de prueba con la comprobación `S_ISBLK` sustituida, sin modificar `programs/program-5.c`. Para ejecutar sobre la unidad real basta:

```bash
sudo /media/darkseid/DATA/Repos/operative-systems-ii/programs/program-5 /dev/nvme0n1p1
```

### 8.2 Imagen ext4 de 1 KiB por bloque, directorio pequeño

Salida real capturada en `/tmp/opencode/p5out.txt`:

```text
--- SUPERBLOQUE COMPLETO ---
Magic Number          : 0xEF53 (EXT2/3/4)
Total de inodos       : 16384
Total de bloques      : 65536
Bloques reservados    : 3276
Bloques libres        : 56021
Inodos libres         : 16371
Primer bloque de datos: 1
s_log_block_size      : 0
Tamaño de bloque      : 1024 bytes
Bloques por grupo     : 8192
Inodos por grupo      : 2048
Ultimo montaje (epoch): 0
Ultima escritura      : 1795711578
Numero de montajes    : 0 de 65535
Estado / errores      : 0x1 / 0x1
Revision level        : 1 (minor 0)
Ultima verificacion   : 1795711578 (cada 0 s)
Sistema creador       : 0
Primer inodo normal   : 11
Tamaño de inodo       : 256 bytes
Numero de grupo       : 0
Characteristicas      : 0x0000003C
Incompatibles         : 0x000002C2 (64BIT=si, EXTENTS=si)
Solo lectura compat.  : 0x0000046B
UUID                  : 5e3875bf-fe6d-4c93-842b-35d42f6958e3
Nombre del volumen    : 
Ultimo punto montaje  : 
Journal inodo / device: 8 / 0
Tamano de descriptor  : 64 bytes
Flags del superbloque : 0x00000001

--- DIRECCIONES DE SECCIONES ---
Boot block            : byte 0 - 1023
Superbloque           : byte 1024 - 2047
GDT                   : bloque 2 (byte 2048), 64 bytes/descriptor, 8 grupos
  Grupo 0  : block bitmap=259, inode bitmap=267, inode table=275, data blocks=787..8192
  Grupo 1  : block bitmap=260, inode bitmap=268, inode table=787, data blocks=1299..16384
  Grupo 2  : block bitmap=261, inode bitmap=269, inode table=1299, data blocks=1811..24576
  Grupo 3  : block bitmap=262, inode bitmap=270, inode table=1811, data blocks=2323..32768
  Grupo 4  : block bitmap=263, inode bitmap=271, inode table=2323, data blocks=2835..40960
  Grupo 5  : block bitmap=264, inode bitmap=272, inode table=2835, data blocks=3347..49152
  Grupo 6  : block bitmap=265, inode bitmap=273, inode table=3347, data blocks=3859..57344
  Grupo 7  : block bitmap=266, inode bitmap=274, inode table=3859, data blocks=4371..65535

Inodo raiz (2): byte 281856
Tamano del directorio raiz: 1024 bytes
Flags del inodo raiz      : 0x80000 (extents=si)
Bloques de datos del directorio raiz: 1

--- CONTENIDO DEL DIRECTORIO RAIZ ---
Inodo      RecLen    NameLen   Tipo      Nombre
------------------------------------------------------------
2          12        1         dir       .
2          12        2         dir       ..
11         20        10        dir       lost+found
12         16        6         dir       prueba
13         952       7         file      archivo
------------------------------------------------------------
Bloques de directorio recorridos: 1
```

Aquí se ven los 30 campos del superbloque, las ocho líneas de direcciones (una por grupo), el offset del inodo raíz y las cinco entradas del directorio con su `file_type`.

### 8.3 Imagen con directorio raíz de 10 bloques y árbol de extents con nodo interno

Después de poblar la misma imagen con cientos de archivos, el inodo raíz pasó a tener 10240 bytes repartidos en 10 bloques. `debugfs -R 'stat <2>'` muestra el nodo índice `(ETB0):4721` y los diez bloques hoja, por lo que esta prueba ejercita la rama recursiva de `recorrer_extents()`. Salida real capturada en `/tmp/opencode/p5big.txt` (recortada):

```text
--- SUPERBLOQUE COMPLETO ---
Magic Number          : 0xEF53 (EXT2/3/4)
Total de inodos       : 16384
Total de bloques      : 65536
Bloques reservados    : 3276
Bloques libres        : 55211
Inodos libres         : 15571
Primer bloque de datos: 1
s_log_block_size      : 0
Tamaño de bloque      : 1024 bytes
Bloques por grupo     : 8192
Inodos por grupo      : 2048
Ultimo montaje (epoch): 0
Ultima escritura      : 1795711745
Numero de montajes    : 0 de 65535
Estado / errores      : 0x1 / 0x1
Revision level        : 1 (minor 0)
Ultima verificacion   : 1795711578 (cada 0 s)
Sistema creador       : 0
Primer inodo normal   : 11
Tamaño de inodo       : 256 bytes
Numero de grupo       : 0
Characteristicas      : 0x0000003C
Incompatibles         : 0x000002C2 (64BIT=si, EXTENTS=si)
Solo lectura compat.  : 0x0000046B
UUID                  : 5e3875bf-fe6d-4c93-842b-35d42f6958e3
Nombre del volumen    : 
Ultimo punto montaje  : 
Journal inodo / device: 8 / 0
Tamano de descriptor  : 64 bytes
Flags del superbloque : 0x00000001

--- DIRECCIONES DE SECCIONES ---
Boot block            : byte 0 - 1023
Superbloque           : byte 1024 - 2047
GDT                   : bloque 2 (byte 2048), 64 bytes/descriptor, 8 grupos
  Grupo 0  : block bitmap=259, inode bitmap=267, inode table=275, data blocks=787..8192
  Grupo 1  : block bitmap=260, inode bitmap=268, inode table=787, data blocks=1299..16384
  Grupo 2  : block bitmap=261, inode bitmap=269, inode table=1299, data blocks=1811..24576
  Grupo 3  : block bitmap=262, inode bitmap=270, inode table=1811, data blocks=2323..32768
  Grupo 4  : block bitmap=263, inode bitmap=271, inode table=2323, data blocks=2835..40960
  Grupo 5  : block bitmap=264, inode bitmap=272, inode table=2835, data blocks=3347..49152
  Grupo 6  : block bitmap=265, inode bitmap=273, inode table=3347, data blocks=3859..57344
  Grupo 7  : block bitmap=266, inode bitmap=274, inode table=3859, data blocks=4371..65535

Inodo raiz (2): byte 281856
Tamano del directorio raiz: 10240 bytes
Flags del inodo raiz      : 0x80000 (extents=si)
Bloques de datos del directorio raiz: 10

--- CONTENIDO DEL DIRECTORIO RAIZ ---
Inodo      RecLen    NameLen   Tipo      Nombre
------------------------------------------------------------
2          12        1         dir       .
2          12        2         dir       ..
11         20        10        dir       lost+found
12         16        6         dir       prueba
13         16        7         file      archivo
14         12        4         file      g301
15         12        4         file      g302
16         12        4         file      g303
17         12        4         file      g304
18         12        4         file      g305
```

Se omiten aquí las entradas intermedias (`g306` ... `g1082`) para brevedad; la salida completa de 861 líneas está en `/tmp/opencode/p5big.txt`. El tramo final, también tomado de esa salida real, confirma que se recorrieron los diez bloques:

```text
796        16        5         file      g1083
797        16        5         file      g1084
798        16        5         file      g1085
799        16        5         file      g1086
800        16        5         file      g1087
801        16        5         file      g1088
802        16        5         file      g1089
803        16        5         file      g1090
804        16        5         file      g1091
805        16        5         file      g1092
806        16        5         file      g1093
807        16        5         file      g1094
808        16        5         file      g1095
809        16        5         file      g1096
810        16        5         file      g1097
811        16        5         file      g1098
812        16        5         file      g1099
813        20        5         file      g1100
------------------------------------------------------------
Bloques de directorio recorridos: 10
```

Los recorridos `RecLen` de 12, 16, 20 y hasta 952 bytes muestran que el avance es variable y que se usó `rec_len` y no un tamaño fijo de estructura. Los inodos crecen de forma contigua (14, 15, 16, ...) y el tipo `file`/`dir` sale directamente del byte `+7`.

### 8.4 Contraste con `dumpe2fs`

La imagen final se verificó con `dumpe2fs -h /tmp/opencode/ext4test.img` y con el volcado de grupos del mismo `dumpe2fs`:

```text
Filesystem UUID:          5e3875bf-fe6d-4c93-842b-35d42f6958e3
Inode count:              16384
Block count:              65536
Reserved block count:     3276
Free blocks:              55211
Free inodes:              15571
First block:              1
Block size:               1024
Group descriptor size:    64
Inodes per group:         2048
Inode size:	          256
Journal inode:            8
Filesystem features:      has_journal ext_attr resize_inode dir_index filetype extent 64bit flex_bg sparse_super large_file huge_file dir_nlink extra_isize metadata_csum

Grupo 0: (Bloques 1-8192) csum 0x9d3a [ITABLE_ZEROED]
  Superbloque primario en 1, descriptores de grupo en 2-2
  Mapa de bits de bloques en 259 (+258), csum 0xd3a179f7
  Mapa de bits de nodos-i en 267 (+266), csum 0x827d7bf8
  Tabla de nodos-i en 275-786 (+274)
```

Comparación campo por campo con la salida del programa:

| Campo | `dumpe2fs` | Programa | Coincidencia |
|-------|------------|----------|--------------|
| UUID | `5e3875bf-fe6d-4c93-842b-35d42f6958e3` | `5e3875bf-fe6d-4c93-842b-35d42f6958e3` | Sí |
| Inodos totales | 16384 | 16384 | Sí |
| Bloques totales | 65536 | 65536 | Sí |
| Bloques libres | 55211 | 55211 (en `p5big.txt`) | Sí |
| Inodos libres | 15571 | 15571 (en `p5big.txt`) | Sí |
| Tamaño de bloque | 1024 | 1024 | Sí |
| Primer bloque de datos | 1 | 1 | Sí |
| Tamaño de descriptor | 64 | 64 | Sí |
| Característica `64bit` | presente en `Filesystem features` | `Incompatibles 0x2C2 (64BIT=si)` | Sí |
| Característica `extent` | presente en `Filesystem features` | `Incompatibles 0x2C2 (EXTENTS=si)` | Sí |
| Journal | inode 8 | `Journal inodo / device: 8 / 0` | Sí |
| Tamaño de inodo | 256 | 256 | Sí |
| GDT | descriptores en bloque 2 | `GDT: bloque 2 (byte 2048)` | Sí |
| Grupo 0, bitmap de bloques | 259 | 259 | Sí |
| Grupo 0, bitmap de inodos | 267 | 267 | Sí |
| Grupo 0, tabla de inodos | 275–786 | 275, con `data blocks=787..8192` | Sí |

La captura `p5out.txt` se tomó antes de crear los archivos de prueba, por eso muestra 56021 bloques libres y 16371 inodos libres; los demás campos (UUID, totales, geometría y direcciones del grupo 0) son idénticos a los de la imagen final. El offset del inodo raíz también cuadra: `275 * 1024 + 1 * 256 = 281856`, exactamente el valor impreso.

## 9. Cumplimiento del enunciado

| Requerimiento | Estado | Evidencia en el código |
|---------------|--------|------------------------|
| Leer el superbloque a partir del byte 1024 | **Cumplido** | `leer_superbloque()`: `lseek(fd, 1024, SEEK_SET)` y `read` de 1024 bytes |
| Almacenar lo leído en estructuras propias | **Cumplido** | `uint8_t sb[1024]`, `uint8_t *gdt`, `uint8_t inodo[256]`, `uint32_t bloques[4096]` |
| Imprimir el contenido completo de la estructura | **Cumplido** | `imprimir_superbloque()` cubre magic, contadores de 32/64 bits, tiempos, revisiones, características, UUID, journal y flags |
| Leer la GDT | **Cumplido** | `leer_gdt()` lee todos los grupos con `tamano_descriptor()` y campos altos 64BIT |
| Mostrar direcciones de boot block, GDT, bitmaps, tabla de inodos y data blocks | **Cumplido** | `leer_gdt()` imprime el bloque/byte de cada sección y una línea por grupo |
| Localizar y leer el inodo raíz 2 | **Cumplido** | `direccion_inodo()` + `leer_inodo()` con `EXT2_ROOT_INO` |
| Resolver todos los bloques del inodo | **Cumplido** | `recorrer_extents()` recursivo + `agregar_indirectos()` en `resolver_bloques()` |
| Mostrar el contenido del directorio raíz | **Cumplido** | `imprimir_directorio()` recorre todos los bloques e imprime inodo, `rec_len`, `name_len`, tipo y nombre |
| No usar `opendir()` ni `readdir()` | **Cumplido** | No se invocan; solo aparecen en el comentario de la línea 389 |
| Usar solo la unidad ext4 real | **Cumplido** | `stat()` + `S_ISBLK` rechazan imágenes y archivos regulares antes de `open()` |

Los dos requerimientos de la actividad quedan cubiertos en su totalidad, con verificación real sobre imágenes ext4 contrastadas con `dumpe2fs`.

## 10. Conceptos clave para la defensa

### 10.1 Superbloque

Describe el sistema de archivos completo: inodos, bloques, libres, tamaño de bloque, revisión, UUID y características. Está en el byte 1024 porque el bloque 0 se reserva para el arranque. El programa lee 1024 bytes crudos y decodifica cada campo con `le16`/`le32`, incluidos los contadores altos de 64 bits en `+0x150` y `+0x158`.

### 10.2 GDT

La *Group Descriptor Table* divide el sistema de archivos en grupos y guarda, para cada uno, la dirección de su bitmap de bloques, su bitmap de inodos y su tabla de inodos. Con `64BIT` cada descriptor mide 64 bytes y tres de sus campos tienen parte alta; el programa respeta `s_desc_size` y combina esas mitades.

### 10.3 Direcciones en bloques frente a direcciones en bytes

`s_first_data_block + 1` es un número de bloque; convertirlo a byte requiere multiplicar por `block_size`. `direccion_gdt()` devuelve bloques y `direccion_bloque()` hace la conversión justo antes de `lseek`. Esa separación evita errores cuando el superbloque está en el bloque 1 (1 KiB) o en el bloque 0 (bloques mayores).

### 10.4 Inodo

Representa un archivo o directorio: permisos, tamaño, tiempos y la ubicación de sus datos. El nombre no está en el inodo sino en la entrada del directorio que lo apunta. El inodo raíz siempre es el 2.

### 10.5 Árbol de extents

En ext4, `i_block[]` puede contener un árbol cuyas hojas son rangos contiguos (`ee_start_lo | ee_start_hi << 32`, longitud `ee_len`) y cuyos nodos internos apuntan a otros bloques. La cabecera tiene la firma `0xF30A`; `eh_depth = 0` indica hoja. El programa recursa por todos los niveles, por lo que funciona aunque el directorio esté muy fragmentado.

### 10.6 Punteros indirectos

Sin extents, un inodo guarda 12 punteros directos, uno simple (apunta a una tabla de punteros) y uno doble (apunta a tablas de tablas). `resolver_bloques()` implementa los tres niveles que necesita el directorio raíz.

### 10.7 Entrada de directorio

Registro de longitud variable con `inode` (4 bytes), `rec_len` (2), `name_len` (1), `file_type` (1) y nombre en `+8`. El nombre **no** termina en cero: se copian exactamente `name_len` bytes. El avance es `pos += rec_len`, nunca el `sizeof` de una estructura plantilla.

### 10.8 Por qué no `opendir()`/`readdir()`

La actividad exige demostrar el formato en disco: hay que navegar por superbloque, GDT, inodo y entradas. Las funciones de la biblioteca harían el trabajo de forma opaca y ocultarían justo lo que se pide entender.

## 11. Conclusión

El programa implementa los dos requerimientos completos: lee y muestra el superbloque de 1024 bytes y la GDT de todos los grupos (con descriptores de 32 o 64 bytes y campos altos `64BIT`), calcula e imprime las direcciones de boot block, superbloque, GDT, bitmaps, tabla de inodos y data blocks de cada grupo, localiza el inodo raíz 2, resuelve **todos** sus bloques mediante un recorrido recursivo del árbol de extents o mediante punteros directos e indirectos, y recorre **todos** los bloques del directorio imprimiendo inodo, `rec_len`, `name_len`, tipo y nombre. Acepta únicamente una unidad de bloque real, validada con `stat()` y `S_ISBLK`, y la abre en solo lectura.

La verificación se hizo con imágenes ext4 reales porque no había permisos para `/dev/nvme0n1p1`; los campos del superbloque y las direcciones del grupo 0 coinciden con `dumpe2fs`, y el caso de un directorio raíz de 10 bloques con nodo índice de extents confirmó la rama recursiva. Para ejecutar sobre la unidad del equipo hace falta `sudo`.

## 12. Anexo A - Comandos usados

```bash
# Identificar el sistema de archivos de la raiz del equipo
findmnt -no SOURCE,FSTYPE,TARGET /
lsblk -o NAME,FSTYPE,SIZE,MOUNTPOINTS

# Compilar (sin modificar el sistema de archivos)
cd programs
gcc -O2 -Wall -Wextra -std=c11 -o program-5 program-5.c

# Ejecutar sobre la unidad real (requiere permisos)
sudo ./program-5 /dev/nvme0n1p1

# Verificacion realizada con imagenes ext4 reales
mke2fs -t ext4 -b 1024 -F /tmp/opencode/ext4test.img 64M
dumpe2fs -h /tmp/opencode/ext4test.img
dumpe2fs /tmp/opencode/ext4test.img | grep -A8 'Grupo 0:'
debugfs -R 'stat <2>' /tmp/opencode/ext4test.img

# Comprobar que no se invocan las funciones prohibidas
grep -nE 'opendir\(|readdir\(' programs/program-5.c
```

## 13. Bitácora de prompts

| # | Prompt textual | ¿Sirve? | LLM / Agente |
|:-:|:-:|:-:|:-:|
| 1 | **"¿Dónde se ubica el superbloque de ext4 y por qué en el byte 1024?"** — Conduce a `lseek(fd, 1024, SEEK_SET)` y a la lectura de 1024 bytes crudos en `leer_superbloque()`. | Sí | OpenCode |
| 2 | **"¿Qué campos contiene el superbloque y cómo se calcula el tamaño de bloque?"** — Conduce a la tabla de offsets de `imprimir_superbloque()` y a `1024U << le32(sb+0x18)` en `tamano_bloque()`. | Sí | OpenCode |
| 3 | **"¿Cómo se abre y lee un dispositivo de bloque en C sin modificarlo?"** — Conduce a `open(device, O_RDONLY)`, `lseek`, `read` y `close`. | Sí | OpenCode |
| 4 | **"¿Cómo se localiza la GDT a partir del superbloque, considerando `s_first_data_block`?"** — Conduce a `direccion_gdt()`, que devuelve `s_first_data_block + 1` **en bloques**, y a la conversión a bytes con `direccion_bloque()` antes de `lseek`. | Sí | OpenCode |
| 5 | **"¿Cómo se recorre la GDT completa respetando `s_desc_size` y los campos altos de 64 bits?"** — Conduce a `numero_grupos()`, `tamano_descriptor()` y a la combinación de `bg_*_hi` en descriptores de 64 bytes. | Sí | OpenCode |
| 6 | **"¿Cómo se encuentra en disco el inodo raíz (inodo 2) usando la GDT?"** — Conduce a `direccion_inodo()` con `grupo = (ino-1)/s_inodes_per_group` e `indice = (ino-1)%s_inodes_per_group`. | Sí | OpenCode |
| 7 | **"¿Cómo se recorren todos los extents, incluidos nodos internos y `ee_start_hi`?"** — Conduce a `recorrer_extents()` recursiva, a la firma `0xF30A` y a la reconstrucción del bloque físico de 48 bits. | Sí | OpenCode |
| 8 | **"¿Cómo se da soporte a inodos sin extents mediante punteros directos e indirectos?"** — Conduce a `agregar_indirectos()` y a los tres niveles de `resolver_bloques()`. | Sí | OpenCode |
| 9 | **"¿Cómo se recorre un directorio ext2/ext4 leyendo `rec_len` sin usar `readdir`?"** — Conduce a `imprimir_directorio()` con `inode`, `rec_len`, `name_len` de un byte, `file_type` en `+7` y nombre en `+8`. | Sí | OpenCode |
| 10 | **"¿Cómo garantizar que el programa lea solo la unidad ext4 real y no una imagen?"** — Conduce a validar con `stat()` y `S_ISBLK` antes de abrir, rechazando archivos regulares e imágenes. | Sí | OpenCode |
| 11 | **"¿Cómo verificar la salida si no hay permisos sobre `/dev/nvme0n1p1`?"** — Conduce a crear imágenes con `mke2fs`, contrastar campos con `dumpe2fs` y revisar el árbol de extents con `debugfs`. | Sí | OpenCode |
| 12 | **"¿Cómo documentar cada función con línea, propósito, parámetros, retorno y papel concreto?"** — Conduce a las secciones 5.1–5.24 del reporte y al material autónomo de `CODE.md`. | Sí | OpenCode |
