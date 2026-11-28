# Reporte de Programa 5 - Lectura del superbloque, GDT y directorio raíz de ext4

## 1. Portada

- Materia: Sistemas Operativos II
- Actividad: Programa 5 (sistema de archivos ext4)
- Alumno: Dante Castelán Carpinteyro
- Fecha: 26 de noviembre de 2026
- Lenguaje: C (gcc 13.3.0, Linux)
- Estado del reporte: **actualizado al código actual** (`programs/program-5.c`, **1016 líneas**, **40 funciones propias**). El programa lee los 1024 bytes completos del superbloque desde el byte 1024, imprime **todos sus campos y un volcado hexadecimal**, la GDT completa de todos los grupos, localiza el inodo raíz 2, resuelve **todos** sus bloques de datos (árbol de extents recursivo o punteros directos/indirectos) y recorre **todos** los bloques del directorio raíz validando cada entrada.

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

Todo el código está en `programs/program-5.c` (1016 líneas) y se organiza en **40 funciones propias**: 39 auxiliares `static` y `main`. En lugar de superponer `struct ext2_super_block` sobre la lectura, el programa guarda los bytes crudos en `uint8_t sb[1024]` y decodifica cada campo con `le16()` / `le32()` / `le64()`. Eso permite leer campos de 64 bits y descriptores de 64 bytes sin depender de la versión de la cabecera `ext2_fs.h`.

### 5.0 Cabeceras, constantes y macros

```c
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#include <ext2fs/ext2_fs.h>
```

| Cabecera | Uso concreto |
|----------|--------------|
| `<stdio.h>` | `printf`, `fprintf`, `perror`, `putchar` |
| `<stdlib.h>` | `malloc`, `free` |
| `<stdint.h>` | `uint8_t`, `uint16_t`, `uint32_t`, `uint64_t` |
| `<string.h>` | `memcpy` para campos de texto y nombres |
| `<fcntl.h>` | `open` con `O_RDONLY` |
| `<unistd.h>` | `lseek`, `read`, `close` |
| `<sys/stat.h>` | `stat` y la macro `S_ISBLK` |
| `<ext2fs/ext2_fs.h>` | `EXT2_SUPER_MAGIC`, `EXT2_NAME_LEN` y constantes de ext2/ext3/ext4 |
| `<time.h>` | `gmtime` y `strftime` para las fechas de los campos de tiempo |

```c
#define EXT4_SUPERBLOCK_OFFSET 1024U   /* byte donde empieza el superbloque */
#define SUPERBLOQUE_BYTES      1024U   /* tamaño del área leída en crudo */
#define DESC_SIZE_LEGACY       32U     /* descriptor clásico de ext2 */
#define MAX_BLOQUES_DIR        4096    /* tope de bloques del directorio */
#define MAX_EXTENTS            4096    /* tope de extents acumulados */
#define TIPO_DESCONOCIDO       0
```

Además, con `#ifndef` se definen `EXT4_FEATURE_INCOMPAT_64BIT` (`0x80`), `EXT4_FEATURE_INCOMPAT_EXTENTS` (`0x40`), `EXT4_EXTENTS_FL` (`0x00080000`) y `EXT2_ROOT_INO` (`2`), entre otras constantes de características, estados y errores, para que el código no dependa de la versión de la cabecera del sistema. Se añade `<time.h>` para `gmtime()`/`strftime()` y las cuatro tablas `flags_compat[]`, `flags_incompat[]`, `flags_ro[]` y `flags_sb[]` traducen las máscaras a nombres.

#### `le16()`

- **Apartado:** 5.1.
- **Línea:** 191.
- **Propósito:** decodificar un entero de 16 bits little-endian desde un buffer de bytes.
- **Parámetros:** `const uint8_t *p`, puntero al byte de menor peso.
- **Retorno:** `uint16_t`, `p[0] | (p[1] << 8)`.
- **Papel concreto:** interpretar todos los campos de 16 bits en disco: magic (`sb+0x38`), `s_state`, `s_errors`, revisión menor, `s_inode_size`, `s_desc_size`, `ee_len`, `ee_start_hi` y `rec_len`. Es la base de la decodificación explícita de todo el programa.

#### `le32()`

- **Apartado:** 5.2.
- **Línea:** 195.
- **Propósito:** decodificar un entero de 32 bits little-endian desde cuatro bytes consecutivos.
- **Parámetros:** `const uint8_t *p`, puntero al byte de menor peso.
- **Retorno:** `uint32_t` con los cuatro bytes desplazados 0, 8, 16 y 24 bits.
- **Papel concreto:** leer contadores del superbloque, `bg_block_bitmap`/`bg_inode_bitmap`/`bg_inode_table` de la GDT, `ee_start_lo`, punteros indirectos y el campo `inode` de cada entrada de directorio.

#### `le64()`

- **Propósito:** decodificar un entero de 64 bits little-endian desde ocho bytes consecutivos.
- **Parámetros:** `const uint8_t *p`, puntero al byte de menor peso.
- **Retorno:** `uint64_t`, `le32(p) | ((uint64_t)le32(p + 4) << 32)`.
- **Papel concreto:** leer `s_mmp_block`, `s_kbytes_written`, `s_snapshot_r_blocks_count`, `s_first_error_block` y `s_last_error_block`.

#### `campo_u8()`

- **Propósito:** imprimir un campo de 8 bits con nombre y offset.
- **Parámetros:** `const char *nombre`, `unsigned off`, `uint8_t valor`.
- **Retorno:** `void`.
- **Papel concreto:** campos como `s_prealloc_blocks`, `s_encryption_level` o los bytes `hi` de `0x274`–`0x27B`.

#### `campo_u16()`

- **Propósito:** imprimir un campo de 16 bits con nombre y offset.
- **Parámetros:** `const char *nombre`, `unsigned off`, `uint16_t valor`.
- **Retorno:** `void`.
- **Papel concreto:** `s_mnt_count`, `s_inode_size`, `s_desc_size`, `s_encoding`, etc.

#### `campo_i16()`

- **Propósito:** imprimir un campo con signo de 16 bits con nombre y offset.
- **Parámetros:** `const char *nombre`, `unsigned off`, `int16_t valor`.
- **Retorno:** `void`.
- **Papel concreto:** `s_max_mnt_count`, que admite `-1`.

#### `campo_u32()`

- **Propósito:** imprimir un campo de 32 bits con nombre y offset.
- **Parámetros:** `const char *nombre`, `unsigned off`, `uint32_t valor`.
- **Retorno:** `void`.
- **Papel concreto:** la mayoría de los contadores y punteros del superbloque.

#### `campo_u64()`

- **Propósito:** imprimir un campo de 64 bits con nombre y offset.
- **Parámetros:** `const char *nombre`, `unsigned off`, `uint64_t valor`.
- **Retorno:** `void`.
- **Papel concreto:** campos leídos con `le64()`: MMP, escrituras acumuladas, snapshot y bloques de error.

#### `campo_texto()`

- **Propósito:** imprimir un campo de texto del superbloque sin suponer terminador `'\0'`.
- **Parámetros:** `const char *nombre`, `unsigned off`, `const uint8_t *campo`, `size_t n`.
- **Retorno:** `void`.
- **Papel concreto:** sustituye a `imprimir_campo16()` y sirve para longitudes 16, 32 y 64 (`s_volume_name`, `s_last_mounted`, `s_mount_opts`, funciones de error).

#### `campo_hex()`

- **Propósito:** imprimir un arreglo de bytes en hexadecimal separado por espacios.
- **Parámetros:** `const char *nombre`, `unsigned off`, `const uint8_t *p`, `unsigned n`.
- **Retorno:** `void`.
- **Papel concreto:** `s_journal_uuid`, `s_encrypt_algos` y `s_encrypt_pw_salt`.

#### `campo_hex32()`

- **Propósito:** imprimir un arreglo de enteros de 32 bits en hexadecimal.
- **Parámetros:** `const char *nombre`, `unsigned off`, `const uint8_t *p`, `unsigned n`.
- **Retorno:** `void`.
- **Papel concreto:** `s_hash_seed[4]`, `s_jnl_blocks[17]` y `s_backup_bgs[2]`.

#### `campo_tiempo()`

- **Propósito:** imprimir un campo de tiempo como epoch y fecha UTC legible.
- **Parámetros:** `const char *nombre`, `unsigned off`, `uint64_t epoch`.
- **Retorno:** `void`.
- **Papel concreto:** usa `gmtime()` y `strftime("%Y-%m-%d %H:%M:%S")`; combina los bytes `hi` de `0x274`–`0x279` con los timestamps de 32 bits.

#### `campo_flags()`

- **Propósito:** decodificar una máscara de características bit a bit.
- **Parámetros:** `const char *nombre`, `unsigned off`, `uint32_t valor`, `const struct flag_info *tabla`, `size_t n`.
- **Retorno:** `void`.
- **Papel concreto:** imprime el valor en hexadecimal y los nombres de los bits activos; los bits desconocidos se muestran como `0xX`.

#### `direccion_bloque()`

- **Apartado:** 5.14.
- **Línea:** 358.
- **Propósito:** convertir un número de bloque en un offset de bytes del dispositivo.
- **Parámetros:** `uint64_t bloque` y `unsigned block_size`.
- **Retorno:** `off_t` con `bloque * block_size`, calculado en 64 bits para evitar desbordamientos.
- **Papel concreto:** prepara los offsets de `lseek` en `leer_bloque()` y `leer_gdt()`. Es el único punto donde se multiplica un número de bloque por el tamaño de bloque.

#### `leer_bloque()`

- **Apartado:** 5.15.
- **Línea:** 363.
- **Propósito:** leer un bloque completo en un buffer ya reservado.
- **Parámetros:** `int fd`, `uint64_t bloque`, `unsigned block_size`, `uint8_t *buf`.
- **Retorno:** `int`, `0` si la lectura es completa, `-1` si falla `lseek` o `read` (se compara el resultado con `(ssize_t)block_size`).
- **Papel concreto:** primitiva de lectura compartida por `recorrer_extents()`, `agregar_indirectos()`, `resolver_bloques()` e `imprimir_directorio()`. Los buffers locales de esas funciones son de 4096 bytes, por lo que el código está preparado para bloques de hasta 4 KiB.

#### `leer_superbloque()`

- **Apartado:** 5.16.
- **Línea:** 372.
- **Propósito:** leer los 1024 bytes crudos del superbloque y validar su firma.
- **Parámetros:** `int fd` y `uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `int`, `0` si es válido, `-1` si falla la E/S y `-2` si el magic no es `EXT2_SUPER_MAGIC`.
- **Papel concreto:** hace `lseek(fd, 1024, SEEK_SET)` y `read(fd, sb, 1024)`. El superbloque empieza en el byte 1024 porque el bloque 0 se reserva para el arranque; esa posición es fija y no depende del tamaño de bloque. Todos los offsets que aparecen después son **relativos al inicio de `sb`**, es decir, al byte `1024 + offset` del dispositivo.

#### `tamano_bloque()`

- **Apartado:** 5.17.
- **Línea:** 382.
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

En las imágenes verificadas vale `0` o `2` (bloques de 1 KiB o 4 KiB). Toda conversión de bloque a byte pasa por `direccion_bloque()`.

#### `imprimir_uuid()`

- **Apartado:** 5.18.
- **Línea:** 387.
- **Propósito:** formatear los 16 bytes del UUID como hexadecimal separado por guiones.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`; el UUID está en `sb + 0x68`.
- **Retorno:** `void`; escribe en `stdout`.
- **Papel concreto:** recorre los grupos `{4, 2, 2, 2, 6}` con `printf("%02x")`, inserta `putchar('-')` entre grupos y termina con `putchar('\n')`. Produce, por ejemplo, `5e3875bf-fe6d-4c93-842b-35d42f6958e3`.

#### `nombre_estado()`

- **Propósito:** traducir `s_state` a texto.
- **Parámetros:** `uint16_t v`.
- **Retorno:** `const char *`, `ERROR_FS`, `VALID_FS, limpio` o `desconocido`.
- **Papel concreto:** usado por `imprimir_superbloque()` en el offset `0x3A`.

#### `nombre_error()`

- **Propósito:** traducir `s_errors` a texto.
- **Parámetros:** `uint16_t v`.
- **Retorno:** `const char *`, `CONTINUE`, `REMOUNT_RO`, `PANIC` o `desconocido`.
- **Papel concreto:** usado en el offset `0x3C`.

#### `nombre_os()`

- **Propósito:** traducir `s_creator_os` a texto.
- **Parámetros:** `uint32_t v`.
- **Retorno:** `const char *`, `Linux`, `HURD`, `MASIX`, `FreeBSD`, `Lites` o `desconocido`.
- **Papel concreto:** usado en el offset `0x48`.

#### `nombre_revision()`

- **Propósito:** traducir `s_rev_level` a texto.
- **Parámetros:** `uint32_t v`.
- **Retorno:** `const char *`, `GOOD_OLD_REV`, `DYNAMIC_REV` o `desconocido`.
- **Papel concreto:** usado en el offset `0x4C`.

#### `nombre_hash()`

- **Propósito:** traducir `s_def_hash_version` a texto.
- **Parámetros:** `uint8_t v`.
- **Retorno:** `const char *`, `legacy`, `half_md4`, `tea`, `siphash` o `desconocido`.
- **Papel concreto:** usado en el offset `0xFC`.

#### `nombre_checksum()`

- **Propósito:** traducir `s_checksum_type` a texto.
- **Parámetros:** `uint8_t v`.
- **Retorno:** `const char *`, `ninguno`, `crc32c` o `desconocido`.
- **Papel concreto:** usado en el offset `0x175`.

#### `campo_reservado()`

- **Propósito:** resumir el arreglo `s_reserved[94]` (94 enteros de 32 bits).
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `void`.
- **Papel concreto:** cuenta las palabras no nulas y muestra hasta ocho valores; el contenido íntegro queda en el volcado hexadecimal.

#### `imprimir_superbloque()`

- **Propósito:** imprimir TODOS los campos del superbloque, agrupados por rango de offset.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned block_size`.
- **Retorno:** `void`.
- **Papel concreto:** cinco secciones (`0x000-0x04F`, `0x054-0x0FF`, `0x100-0x1FF`, `0x200-0x2FF`, `0x284-0x3FF`) cubren los ~100 campos de `struct ext2_super_block`, incluidos contadores de 64 bits, máscaras de características decodificadas, tiempos en UTC, journal, cuotas, cifrado, errores, reservado y checksum.
- **Campos emitidos:**

| Offset | Campo | Tipo |
|:--|:--|:--|
| `0x000` | `s_inodes_count` | u32 |
| `0x004` | `s_blocks_count` | u32 |
| `0x008` | `s_r_blocks_count` | u32 |
| `0x00C` | `s_free_blocks_count` | u32 |
| `0x010` | `s_free_inodes_count` | u32 |
| `0x014` | `s_first_data_block` | u32 |
| `0x018` | `s_log_block_size` | u32 |
| `0x01C` | `s_log_cluster_size` | u32 |
| `0x020` | `s_blocks_per_group` | u32 |
| `0x024` | `s_clusters_per_group` | u32 |
| `0x028` | `s_inodes_per_group` | u32 |
| `0x02C` | `s_mtime` | u32+u8 |
| `0x030` | `s_wtime` | u32+u8 |
| `0x034` | `s_mnt_count` | u16 |
| `0x036` | `s_max_mnt_count` | i16 |
| `0x03E` | `s_minor_rev_level` | u16 |
| `0x040` | `s_lastcheck` | u32+u8 |
| `0x044` | `s_checkinterval` | u32 |
| `0x050` | `s_def_resuid` | u16 |
| `0x052` | `s_def_resgid` | u16 |
| `0x054` | `s_first_ino` | u32 |
| `0x058` | `s_inode_size` | u16 |
| `0x05A` | `s_block_group_nr` | u16 |
| `0x05C` | `s_feature_compat` | u32 |
| `0x060` | `s_feature_incompat` | u32 |
| `0x064` | `s_feature_ro_compat` | u32 |
| `0x078` | `s_volume_name[16]` | texto |
| `0x088` | `s_last_mounted[64]` | texto |
| `0x0C8` | `s_algorithm_usage_bitmap` | u32 |
| `0x0CC` | `s_prealloc_blocks` | u8 |
| `0x0CD` | `s_prealloc_dir_blocks` | u8 |
| `0x0CE` | `s_reserved_gdt_blocks` | u16 |
| `0x0D0` | `s_journal_uuid[16]` | u8[] |
| `0x0E0` | `s_journal_inum` | u32 |
| `0x0E4` | `s_journal_dev` | u32 |
| `0x0E8` | `s_last_orphan` | u32 |
| `0x0EC` | `s_hash_seed[4]` | u32[] |
| `0x0FD` | `s_jnl_backup_type` | u8 |
| `0x0FE` | `s_desc_size` | u16 |
| `0x100` | `s_default_mount_opts` | u32 |
| `0x104` | `s_first_meta_bg` | u32 |
| `0x108` | `s_mkfs_time` | u32+u8 |
| `0x10C` | `s_jnl_blocks[17]` | u32[] |
| `0x150` | `s_blocks_count_hi` | u32 |
| `0x154` | `s_r_blocks_count_hi` | u32 |
| `0x158` | `s_free_blocks_hi` | u32 |
| `0x15C` | `s_min_extra_isize` | u16 |
| `0x15E` | `s_want_extra_isize` | u16 |
| `0x160` | `s_flags` | u32 |
| `0x162` | `s_raid_stride` | u16 |
| `0x164` | `s_mmp_update_interval` | u16 |
| `0x166` | `s_mmp_block` | u64 |
| `0x170` | `s_raid_stripe_width` | u32 |
| `0x174` | `s_log_groups_per_flex` | u8 |
| `0x176` | `s_encryption_level` | u8 |
| `0x177` | `s_reserved_pad` | u8 |
| `0x178` | `s_kbytes_written` | u64 |
| `0x180` | `s_snapshot_inum` | u32 |
| `0x184` | `s_snapshot_id` | u32 |
| `0x188` | `s_snapshot_r_blocks_count` | u64 |
| `0x190` | `s_snapshot_list` | u32 |
| `0x194` | `s_error_count` | u32 |
| `0x198` | `s_first_error_time` | u32+u8 |
| `0x19C` | `s_first_error_ino` | u32 |
| `0x1A0` | `s_first_error_block` | u64 |
| `0x1A8` | `s_first_error_func[32]` | texto |
| `0x1C8` | `s_first_error_line` | u32 |
| `0x1CC` | `s_last_error_time` | u32+u8 |
| `0x1D0` | `s_last_error_ino` | u32 |
| `0x1D4` | `s_last_error_line` | u32 |
| `0x1D8` | `s_last_error_block` | u64 |
| `0x1E0` | `s_last_error_func[32]` | texto |
| `0x200` | `s_mount_opts[64]` | texto |
| `0x240` | `s_usr_quota_inum` | u32 |
| `0x244` | `s_grp_quota_inum` | u32 |
| `0x248` | `s_overhead_clusters` | u32 |
| `0x24C` | `s_backup_bgs[2]` | u32[] |
| `0x254` | `s_encrypt_algos[4]` | u8[] |
| `0x258` | `s_encrypt_pw_salt[16]` | u8[] |
| `0x268` | `s_lpf_ino` | u32 |
| `0x26C` | `s_prj_quota_inum` | u32 |
| `0x270` | `s_checksum_seed` | u32 |
| `0x274` | `s_wtime_hi` | u8 |
| `0x275` | `s_mtime_hi` | u8 |
| `0x276` | `s_mkfs_time_hi` | u8 |
| `0x277` | `s_lastcheck_hi` | u8 |
| `0x278` | `s_first_error_time_hi` | u8 |
| `0x279` | `s_last_error_time_hi` | u8 |
| `0x27A` | `s_first_error_errcode` | u8 |
| `0x27B` | `s_last_error_errcode` | u8 |
| `0x27C` | `s_encoding` | u16 |
| `0x27E` | `s_encoding_flags` | u16 |
| `0x280` | `s_orphan_file_inum` | u32 |
| `0x3FC` | `s_checksum` | u32 |
| `0x038` | `s_magic` | u16 |
| `0x03A` | `s_state` | u16 |
| `0x03C` | `s_errors` | u16 |
| `0x048` | `s_creator_os` | u32 |
| `0x04C` | `s_rev_level` | u32 |
| `0x068` | `s_uuid[16]` | u8[16] |
| `0x0FC` | `s_def_hash_version` | u8 |
| `0x175` | `s_checksum_type` | u8 |
| `0x284` | `s_reserved[94]` | u32[94] |
| `0x3FC` | `s_checksum` | u32 |
| `0x004+0x150` | `s_blocks_count total` | u64 (derivado) |
| `0x008+0x154` | `s_r_blocks_count total` | u64 (derivado) |
| `0x00C+0x158` | `s_free_blocks_count total` | u64 (derivado) |
| `0x018` | `-> tamaño de bloque` | derivado |
| `0x01C` | `-> tamaño de cluster` | derivado |
| `0x0FE` | `-> descriptor efectivo` | derivado |
|:--|:--|:--|

#### `imprimir_dump_superbloque()`

- **Propósito:** volcar los 1024 bytes completos del superbloque.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `void`.
- **Papel concreto:** 64 líneas con `offset`, 16 bytes en hexadecimal y su representación ASCII, de modo que también se vean los bytes de relleno.

#### `numero_grupos()`

- **Apartado:** 5.28.
- **Línea:** 656.
- **Propósito:** calcular el número de descriptores de grupo.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `unsigned`, `ceil((bloques - s_first_data_block) / s_blocks_per_group)`, o `1` si `s_blocks_per_group` fuera cero.
- **Papel concreto:** dimensiona la asignación de memoria de la GDT y el bucle que imprime cada grupo. En la imagen de 65536 bloques, con `s_first_data_block = 1` y 8192 bloques por grupo, devuelve `8`.

#### `tamano_descriptor()`

- **Apartado:** 5.29.
- **Línea:** 667.
- **Propósito:** decidir el tamaño de cada entrada de la GDT.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `unsigned`: `s_desc_size` (`+0xFE`) si `64BIT` está activo y el valor es al menos 32; si no, `DESC_SIZE_LEGACY` (32).
- **Papel concreto:** entrega el `stride` correcto para recorrer la tabla de descriptores. En las imágenes verificadas devuelve `64`, valor que coincide con `Group descriptor size: 64` de `dumpe2fs`.

#### `direccion_gdt()`

- **Apartado:** 5.30.
- **Línea:** 675.
- **Propósito:** localizar el bloque de inicio de la GDT.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- **Retorno:** `uint64_t` con `le32(sb + 0x14) + 1`, es decir **`s_first_data_block + 1` en bloques**.
- **Papel concreto:** la GDT ocupa el bloque inmediatamente posterior al superbloque. La conversión a bytes no se hace aquí: `leer_gdt()` llama a `direccion_bloque(gdt_bloque, block_size)` antes de `lseek`. Con bloques de 1 KiB y `s_first_data_block = 1`, el resultado es el bloque 2, byte 2048; con bloques de 4 KiB y `s_first_data_block = 0`, sería el bloque 1, byte 4096. Expresar el resultado en bloques evita mezclar unidades y funciona para ambos casos.

#### `bloques_tabla_inodos()`

- **Apartado:** 5.31.
- **Línea:** 680.
- **Propósito:** calcular cuántos bloques ocupa la tabla de inodos de un grupo.
- **Parámetros:** `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned grupo`.
- **Retorno:** `uint64_t` con `(inodos * inode_size + block_size - 1) / block_size`, recortando `inodos` al número real si es el último grupo.
- **Papel concreto:** con 2048 inodos por grupo y 256 bytes por inodo, la tabla mide 512 bloques de 1 KiB; por eso el grupo 0 tiene su tabla en 275–786 y los datos desde 787. Ese cálculo se usa en `leer_gdt()` para imprimir el inicio de los data blocks de cada grupo.

#### `leer_gdt()`

- **Apartado:** 5.32.
- **Línea:** 696.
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

- **Apartado:** 5.33.
- **Línea:** 763.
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

- **Apartado:** 5.34.
- **Línea:** 780.
- **Propósito:** leer un inodo desde su offset en disco.
- **Parámetros:** `int fd`, `sb`, `const uint8_t *gdt`, `unsigned desc_size`, `uint32_t ino` y `uint8_t inodo[256]`.
- **Retorno:** `int`, `0` si se leyó, `-1` si falla `lseek` o `read`.
- **Papel concreto:** delega el cálculo del offset en `direccion_inodo()`, limita `inode_size` a 256 bytes (el buffer del programa) y lee exactamente ese número de bytes. Se usa con `EXT2_ROOT_INO` (2) en `main()`.

#### `recorrer_extents()`

- **Apartado:** 5.35.
- **Línea:** 796.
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

- **Apartado:** 5.36.
- **Línea:** 831.
- **Propósito:** agregar los punteros de una tabla indirecta simple a la lista de bloques.
- **Parámetros:** `int fd`, `uint32_t bloque_indirecto`, `unsigned block_size`, `uint32_t *salida`, `int *n` e `int max`.
- **Retorno:** `void`.
- **Papel concreto:** si el bloque es distinto de cero, lo lee con `leer_bloque()` y recorre `block_size / 4` punteros de 4 bytes; cada puntero no nulo se agrega a `salida` mientras `*n < max`. Es el mecanismo de respaldo para inodos que no usan extents.

#### `resolver_bloques()`

- **Apartado:** 5.37.
- **Línea:** 848.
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

- **Apartado:** 5.38.
- **Línea:** 882.
- **Propósito:** traducir el byte `file_type` de una entrada de directorio a una cadena legible.
- **Parámetros:** `uint8_t tipo`, leído del byte `+7` de la entrada.
- **Retorno:** `const char *`: `file` (1), `dir` (2), `chrdev` (3), `blkdev` (4), `fifo` (5), `sock` (6), `symlink` (7) y `unknown` en cualquier otro caso.
- **Papel concreto:** llena la columna `Tipo` de la tabla que imprime `imprimir_directorio()`; permite distinguir, por ejemplo, `lost+found` (`dir`) de `archivo` (`file`).

#### `imprimir_directorio()`

- **Apartado:** 5.39.
- **Línea:** 896.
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

- **Apartado:** 5.40.
- **Línea:** 940.
- **Propósito:** validar la entrada, abrir la unidad y coordinar todas las etapas de lectura.
- **Parámetros:** `int argc` y `char *argv[]`; la ruta de la unidad es `argv[1]`.
- **Retorno:** `int`, `0` si termina correctamente y `1` ante un error de argumento, validación o E/S.
- **Papel concreto:** valida que el argumento sea una unidad de bloque, abre en solo lectura, imprime el superbloque y su volcado, localiza la GDT y el inodo raíz, resuelve sus bloques y recorre el directorio.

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

### 5.41 Funciones del sistema utilizadas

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
- **Uso concreto:** copiar hasta 64 bytes en `campo_texto()` y copiar el nombre de cada entrada (longitud `name_len`) en `imprimir_directorio()`.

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

#### `gmtime()`

- **Línea:** 328.
- **Propósito:** convertir un `time_t` en `struct tm` en hora UTC.
- **Parámetros:** `const time_t *timer`.
- **Retorno:** `struct tm *` estático, o `NULL` si falla.
- **Papel concreto:** usado por `campo_tiempo()` para formatear los timestamps del superbloque.

#### `strftime()`

- **Línea:** 330.
- **Propósito:** formatear una `struct tm` como cadena.
- **Parámetros:** `char *s`, `size_t maxsize`, `const char *format`, `const struct tm *timptr`.
- **Retorno:** `size_t`, número de bytes escritos.
- **Papel concreto:** produce `YYYY-MM-DD HH:MM:SS` para `campo_tiempo()`.

### 5.42 Funciones auxiliares (propias) — resumen

| # | Función | Línea | Papel en una frase |
|:-:|---------|:-:|--------------------|
| 1 | `le16()` | 191 | Lee un `u16` little-endian. |
| 2 | `le32()` | 195 | Lee un `u32` little-endian. |
| 3 | `le64()` | 200 | Lee un `u64` little-endian (dos `le32`). |
| 4 | `campo_u8()` | 274 | Imprime un campo `u8` con su offset. |
| 5 | `campo_u16()` | 278 | Imprime un campo `u16` con su offset. |
| 6 | `campo_i16()` | 282 | Imprime un campo `i16` con su offset. |
| 7 | `campo_u32()` | 286 | Imprime un campo `u32` con su offset. |
| 8 | `campo_u64()` | 290 | Imprime un campo `u64` con su offset. |
| 9 | `campo_texto()` | 294 | Imprime un campo de texto con longitud maxima. |
| 10 | `campo_hex()` | 307 | Imprime un arreglo de bytes en hexadecimal. |
| 11 | `campo_hex32()` | 316 | Imprime un arreglo de `u32` en hexadecimal. |
| 12 | `campo_tiempo()` | 325 | Imprime epoch y fecha UTC de un campo de tiempo. |
| 13 | `campo_flags()` | 337 | Decodifica una mascara de bits a nombres. |
| 14 | `direccion_bloque()` | 358 | Convierte bloque a byte (`bloque * block_size`). |
| 15 | `leer_bloque()` | 363 | Lee un bloque completo en un buffer. |
| 16 | `leer_superbloque()` | 372 | Lee 1024 B desde el byte 1024 y valida el magic. |
| 17 | `tamano_bloque()` | 382 | Calcula `1024 << s_log_block_size`. |
| 18 | `imprimir_uuid()` | 387 | Formatea el UUID en grupos 4-2-2-2-6. |
| 19 | `nombre_estado()` | 403 | Traduce `s_state` a texto. |
| 20 | `nombre_error()` | 411 | Traduce `s_errors` a texto. |
| 21 | `nombre_os()` | 420 | Traduce `s_creator_os` a texto. |
| 22 | `nombre_revision()` | 431 | Traduce `s_rev_level` a texto. |
| 23 | `nombre_hash()` | 439 | Traduce `s_def_hash_version` a texto. |
| 24 | `nombre_checksum()` | 449 | Traduce `s_checksum_type` a texto. |
| 25 | `campo_reservado()` | 458 | Resume los 94 enteros de `s_reserved`. |
| 26 | `imprimir_superbloque()` | 483 | Imprime los ~100 campos del superbloque agrupados por offset. |
| 27 | `imprimir_dump_superbloque()` | 636 | Vuelca los 1024 bytes en hexadecimal y ASCII. |
| 28 | `numero_grupos()` | 656 | Calcula cuantos grupos hay. |
| 29 | `tamano_descriptor()` | 667 | Elige 32 o `s_desc_size` (64). |
| 30 | `direccion_gdt()` | 675 | Devuelve `s_first_data_block + 1` en bloques. |
| 31 | `bloques_tabla_inodos()` | 680 | Bloques que ocupa la tabla de inodos de un grupo. |
| 32 | `leer_gdt()` | 696 | Lee toda la GDT e imprime las direcciones por grupo. |
| 33 | `direccion_inodo()` | 763 | Convierte un numero de inodo a offset de bytes. |
| 34 | `leer_inodo()` | 780 | Lee el inodo (raiz) desde el disco. |
| 35 | `recorrer_extents()` | 796 | Recorre el arbol de extents de forma recursiva. |
| 36 | `agregar_indirectos()` | 831 | Agrega punteros de una tabla indirecta. |
| 37 | `resolver_bloques()` | 848 | Resuelve todos los bloques del inodo. |
| 38 | `nombre_tipo()` | 882 | Traduce `file_type` a texto. |
| 39 | `imprimir_directorio()` | 896 | Recorre todos los bloques del directorio e imprime entradas. |
| 40 | `main()` | 940 | Valida, abre, imprime el superbloque y coordina el recorrido. |

## 6. Alcance y suposiciones reales

El programa realiza la lectura completa descrita en el objetivo: superbloque, GDT de todos los grupos, inodo raíz, todos sus bloques de datos y todas las entradas del directorio. Aun así, hay suposiciones concretas que conviene explicar en una defensa:

- **Endianness fijo:** `le16()`, `le32()` y `le64()` decodifican little-endian de forma explícita. Es el formato en disco de ext2/ext3/ext4 y coincide con x86_64; en una arquitectura big-endian estas funciones seguirían siendo correctas porque no interpretan la estructura del host.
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
    P --> P2["imprimir_dump_superbloque: 1024 B en hexadecimal y ASCII"]
    P2 --> Q["leer_gdt: numero_grupos, tamano_descriptor y malloc"]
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

No hubo acceso al dispositivo real `/dev/nvme0n1p1`: el usuario no pertenece al grupo `disk` y no es posible usar `sudo` sin contraseña. Para verificar el programa se crearon imágenes ext4 reales con `mke2fs` y se cotejaron sus campos con `dumpe2fs` (y el árbol de extents del inodo raíz con `debugfs`). El ejecutable desplegado exige una unidad de bloque; para correrlo sobre imágenes se empleó una copia de prueba con la comprobación `S_ISBLK` sustituida, sin modificar `programs/program-5.c`. Las capturas y la tabla de las secciones 8.2 a 8.4 corresponden a la versión anterior del programa (salida resumida del superbloque); la salida actual, con todos los campos y el volcado crudo, se muestra en la sección 8.5. Para ejecutar sobre la unidad real basta:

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

### 8.5 Imagen ext4 de 4 KiB por bloque: superbloque completo y volcado

Imagen creada con `mke2fs -t ext4 -F -O ^64bit p5ext4.img` (64 MiB). Salida real capturada en `/tmp/opencode/p5_final_out.txt`; los campos coinciden con `dumpe2fs -h p5ext4.img` (inodos 16384, bloques 16384, reservados 819, libres 14323, UUID, features, hash seed y checksum `0x41800cfe`). El volcado coincide con `xxd -s 1024 -l 1024 p5ext4.img`.

```text

--- SUPERBLOQUE COMPLETO (1024 bytes, 0x000-0x3FF) ---

[0x000-0x04F] Contadores y campos basicos
  s_inodes_count                 [@0x000] : 16384
  s_blocks_count                 [@0x004] : 16384
  s_r_blocks_count               [@0x008] : 819
  s_free_blocks_count            [@0x00C] : 14323
  s_free_inodes_count            [@0x010] : 16373
  s_first_data_block             [@0x014] : 0
  s_log_block_size               [@0x018] : 2
  -> tamano de bloque            [@0x018] : 4096 bytes
  s_log_cluster_size             [@0x01C] : 2
  -> tamano de cluster           [@0x01C] : 4096 bytes
  s_blocks_per_group             [@0x020] : 32768
  s_clusters_per_group           [@0x024] : 32768
  s_inodes_per_group             [@0x028] : 16384
  s_mtime                        [@0x02C] : 0 (1970-01-01 00:00:00 UTC)
  s_wtime                        [@0x030] : 1795804372 (2026-11-27 18:32:52 UTC)
  s_mnt_count                    [@0x034] : 0
  s_max_mnt_count                [@0x036] : -1
  s_magic                        [@0x038] : 0xEF53 (EXT2/3/4)
  s_state                        [@0x03A] : 0x0001 (VALID_FS, limpio)
  s_errors                       [@0x03C] : 1 (CONTINUE)
  s_minor_rev_level              [@0x03E] : 0
  s_lastcheck                    [@0x040] : 1795804372 (2026-11-27 18:32:52 UTC)
  s_checkinterval                [@0x044] : 0
  s_creator_os                   [@0x048] : 0 (Linux)
  s_rev_level                    [@0x04C] : 1 (DYNAMIC_REV)
  s_def_resuid                   [@0x050] : 0
  s_def_resgid                   [@0x052] : 0

[0x054-0x0FF] Inodos, caracteristicas y diario
  s_first_ino                    [@0x054] : 11
  s_inode_size                   [@0x058] : 256
  s_block_group_nr               [@0x05A] : 0
  s_feature_compat               [@0x05C] : 0x0000003C (HAS_JOURNAL, EXT_ATTR, RESIZE_INODE, DIR_INDEX)
  s_feature_incompat             [@0x060] : 0x00000242 (FILETYPE, EXTENTS, FLEX_BG)
  s_feature_ro_compat            [@0x064] : 0x0000046B (SPARSE_SUPER, LARGE_FILE, HUGE_FILE, DIR_NLINK, EXTRA_ISIZE, METADATA_CSUM)
  s_uuid[16]                     [@0x068] : 8ed2baa8-d29f-40e4-af47-817667dfbe33
  s_volume_name[16]              [@0x078] : ""
  s_last_mounted[64]             [@0x088] : ""
  s_algorithm_usage_bitmap       [@0x0C8] : 0
  s_prealloc_blocks              [@0x0CC] : 0
  s_prealloc_dir_blocks          [@0x0CD] : 0
  s_reserved_gdt_blocks          [@0x0CE] : 3
  s_journal_uuid[16]             [@0x0D0] : 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
  s_journal_inum                 [@0x0E0] : 8
  s_journal_dev                  [@0x0E4] : 0
  s_last_orphan                  [@0x0E8] : 0
  s_hash_seed[4]                 [@0x0EC] : 0x31F20678 0x564D9269 0xD2D35288 0x9B6C3EEA
  s_def_hash_version             [@0x0FC] : 1 (half_md4)
  s_jnl_backup_type              [@0x0FD] : 1
  s_desc_size                    [@0x0FE] : 0
  -> descriptor efectivo         [@0x0FE] : 32 bytes

[0x100-0x1FF] Opciones, journal backup, 64 bits y errores
  s_default_mount_opts           [@0x100] : 12
  s_first_meta_bg                [@0x104] : 0
  s_mkfs_time                    [@0x108] : 1795804372 (2026-11-27 18:32:52 UTC)
  s_jnl_blocks[17]               [@0x10C] : 0x0003F30A 0x00000004 0x00000000 0x00000000 0x0000000A 0x0000000B 0x0000000A 0x0000000F 0x00000016 0x00000019 0x000003E7 0x00000426 0x00000000 0x00000000 0x00000000 0x00000000 0x00400000
  s_blocks_count_hi              [@0x150] : 0
  -> s_blocks_count total        [@0x004+0x150] : 16384
  s_r_blocks_count_hi            [@0x154] : 0
  -> s_r_blocks_count total      [@0x008+0x154] : 819
  s_free_blocks_hi               [@0x158] : 0
  -> s_free_blocks_count total   [@0x00C+0x158] : 14323
  s_min_extra_isize              [@0x15C] : 32
  s_want_extra_isize             [@0x15E] : 32
  s_flags                        [@0x160] : 0x00000001 (SIGNED_HASH)
  s_raid_stride                  [@0x162] : 0
  s_mmp_update_interval          [@0x164] : 0
  s_mmp_block                    [@0x166] : 0
  s_raid_stripe_width            [@0x170] : 0
  s_log_groups_per_flex          [@0x174] : 4
  s_checksum_type                [@0x175] : 1 (crc32c)
  s_encryption_level             [@0x176] : 0
  s_reserved_pad                 [@0x177] : 0
  s_kbytes_written               [@0x178] : 25
  s_snapshot_inum                [@0x180] : 0
  s_snapshot_id                  [@0x184] : 0
  s_snapshot_r_blocks_count      [@0x188] : 0
  s_snapshot_list                [@0x190] : 0
  s_error_count                  [@0x194] : 0
  s_first_error_time             [@0x198] : 0 (1970-01-01 00:00:00 UTC)
  s_first_error_ino              [@0x19C] : 0
  s_first_error_block            [@0x1A0] : 0
  s_first_error_func[32]         [@0x1A8] : ""
  s_first_error_line             [@0x1C8] : 0
  s_last_error_time              [@0x1CC] : 0 (1970-01-01 00:00:00 UTC)
  s_last_error_ino               [@0x1D0] : 0
  s_last_error_line              [@0x1D4] : 0
  s_last_error_block             [@0x1D8] : 0
  s_last_error_func[32]          [@0x1E0] : ""

[0x200-0x2FF] Opciones de montaje, cuotas y cifrado
  s_mount_opts[64]               [@0x200] : ""
  s_usr_quota_inum               [@0x240] : 0
  s_grp_quota_inum               [@0x244] : 0
  s_overhead_clusters            [@0x248] : 2055
  s_backup_bgs[2]                [@0x24C] : 0x00000000 0x00000000
  s_encrypt_algos[4]             [@0x254] : 00 00 00 00
  s_encrypt_pw_salt[16]          [@0x258] : 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00
  s_lpf_ino                      [@0x268] : 0
  s_prj_quota_inum               [@0x26C] : 0
  s_checksum_seed                [@0x270] : 0
  s_wtime_hi                     [@0x274] : 0
  s_mtime_hi                     [@0x275] : 0
  s_mkfs_time_hi                 [@0x276] : 0
  s_lastcheck_hi                 [@0x277] : 0
  s_first_error_time_hi          [@0x278] : 0
  s_last_error_time_hi           [@0x279] : 0
  s_first_error_errcode          [@0x27A] : 0
  s_last_error_errcode           [@0x27B] : 0
  s_encoding                     [@0x27C] : 0
  s_encoding_flags               [@0x27E] : 0
  s_orphan_file_inum             [@0x280] : 0

[0x284-0x3FF] Reservado y checksum
  s_reserved[94]                 [@0x284] : 94 x u32 (376 bytes), 0 palabras no nulas
  s_checksum                     [@0x3FC] : 1098910974

--- VOLCADO CRUDO DEL SUPERBLOQUE (1024 bytes) ---
Offset   Hex                                                               ASCII
--------------------------------------------------------------------------------
0x000  00 40 00 00 00 40 00 00 33 03 00 00 F3 37 00 00  |.@...@..3....7..|
0x010  F5 3F 00 00 00 00 00 00 02 00 00 00 02 00 00 00  |.?..............|
0x020  00 80 00 00 00 80 00 00 00 40 00 00 00 00 00 00  |.........@......|
0x030  D4 CC 09 6B 00 00 FF FF 53 EF 01 00 01 00 00 00  |...k....S.......|
0x040  D4 CC 09 6B 00 00 00 00 00 00 00 00 01 00 00 00  |...k............|
0x050  00 00 00 00 0B 00 00 00 00 01 00 00 3C 00 00 00  |............<...|
0x060  42 02 00 00 6B 04 00 00 8E D2 BA A8 D2 9F 40 E4  |B...k.........@.|
0x070  AF 47 81 76 67 DF BE 33 00 00 00 00 00 00 00 00  |.G.vg..3........|
0x080  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x090  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x0A0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x0B0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x0C0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 03 00  |................|
0x0D0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x0E0  08 00 00 00 00 00 00 00 00 00 00 00 78 06 F2 31  |............x..1|
0x0F0  69 92 4D 56 88 52 D3 D2 EA 3E 6C 9B 01 01 00 00  |i.MV.R...>l.....|
0x100  0C 00 00 00 00 00 00 00 D4 CC 09 6B 0A F3 03 00  |...........k....|
0x110  04 00 00 00 00 00 00 00 00 00 00 00 0A 00 00 00  |................|
0x120  0B 00 00 00 0A 00 00 00 0F 00 00 00 16 00 00 00  |................|
0x130  19 00 00 00 E7 03 00 00 26 04 00 00 00 00 00 00  |........&.......|
0x140  00 00 00 00 00 00 00 00 00 00 00 00 00 00 40 00  |..............@.|
0x150  00 00 00 00 00 00 00 00 00 00 00 00 20 00 20 00  |............ . .|
0x160  01 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x170  00 00 00 00 04 01 00 00 19 00 00 00 00 00 00 00  |................|
0x180  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x190  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x1A0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x1B0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x1C0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x1D0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x1E0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x1F0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x200  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x210  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x220  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x230  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x240  00 00 00 00 00 00 00 00 07 08 00 00 00 00 00 00  |................|
0x250  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x260  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x270  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x280  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x290  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x2A0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x2B0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x2C0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x2D0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x2E0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x2F0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x300  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x310  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x320  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x330  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x340  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x350  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x360  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x370  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x380  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x390  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x3A0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x3B0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x3C0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x3D0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x3E0  00 00 00 00 00 00 00 00 00 00 00 00 00 00 00 00  |................|
0x3F0  00 00 00 00 00 00 00 00 00 00 00 00 FE 0C 80 41  |...............A|

--- DIRECCIONES DE SECCIONES ---
Boot block            : byte 0 - 4095
Superbloque           : byte 1024 - 2047
GDT                   : bloque 1 (byte 4096), 32 bytes/descriptor, 1 grupos
  Grupo 0  : block bitmap=5, inode bitmap=21, inode table=37, data blocks=1061..16383

Inodo raiz (2): byte 151808
Tamano del directorio raiz: 4096 bytes
Flags del inodo raiz      : 0x80000 (extents=si)
Bloques de datos del directorio raiz: 1

--- CONTENIDO DEL DIRECTORIO RAIZ ---
Inodo      RecLen    NameLen   Tipo      Nombre
------------------------------------------------------------
2          12        1         dir       .
2          12        2         dir       ..
11         4060      10        dir       lost+found
------------------------------------------------------------
Bloques de directorio recorridos: 1
```

## 9. Cumplimiento del enunciado

| Requerimiento | Estado | Evidencia en el código |
|---------------|--------|------------------------|
| Leer el superbloque a partir del byte 1024 | **Cumplido** | `leer_superbloque()`: `lseek(fd, 1024, SEEK_SET)` y `read` de 1024 bytes |
| Almacenar lo leído en estructuras propias | **Cumplido** | `uint8_t sb[1024]`, `uint8_t *gdt`, `uint8_t inodo[256]`, `uint32_t bloques[4096]` |
| Imprimir el contenido completo de la estructura | **Cumplido** | `imprimir_superbloque()` cubre los ~100 campos del superbloque en cinco secciones por offset, con características y tiempos decodificados; `imprimir_dump_superbloque()` vuelca los 1024 bytes en hexadecimal y ASCII |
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

Describe el sistema de archivos completo: inodos, bloques, libres, tamaño de bloque, revisión, UUID, journal, cuotas, cifrado, errores y características. Está en el byte 1024 porque el bloque 0 se reserva para el arranque. El programa lee 1024 bytes crudos y decodifica **todos** sus campos con `le16`/`le32`/`le64`, incluidos los contadores altos de 64 bits en `+0x150`–`+0x158` y los bytes `hi` de los tiempos en `+0x274`–`+0x279`. Las máscaras de características se traducen a nombres y los tiempos se muestran como epoch y fecha UTC; además se imprime un volcado hexadecimal con ASCII de los 1024 bytes.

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

El programa implementa los dos requerimientos completos: lee y muestra **todos los campos** del superbloque de 1024 bytes junto con su volcado hexadecimal, y la GDT de todos los grupos (con descriptores de 32 o 64 bytes y campos altos `64BIT`), calcula e imprime las direcciones de boot block, superbloque, GDT, bitmaps, tabla de inodos y data blocks de cada grupo, localiza el inodo raíz 2, resuelve **todos** sus bloques mediante un recorrido recursivo del árbol de extents o mediante punteros directos e indirectos, y recorre **todos** los bloques del directorio imprimiendo inodo, `rec_len`, `name_len`, tipo y nombre. Acepta únicamente una unidad de bloque real, validada con `stat()` y `S_ISBLK`, y la abre en solo lectura.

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
mke2fs -t ext4 -F -O ^64bit /tmp/opencode/p5ext4.img 64M
dumpe2fs -h /tmp/opencode/ext4test.img
dumpe2fs /tmp/opencode/ext4test.img | grep -A8 'Grupo 0:'
debugfs -R 'stat <2>' /tmp/opencode/ext4test.img

# Contrastar el volcado del superbloque con el contenido en disco
xxd -s 1024 -l 1024 /tmp/opencode/p5ext4.img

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
| 12 | **"¿Cómo documentar cada función con línea, propósito, parámetros, retorno y papel concreto?"** — Conduce a las secciones 5.1–5.42 del reporte y al material autónomo de `CODE.md`. | Sí | OpenCode |
| 13 | **"Quiero que mostremos todo el contenido de las estructuras del superbloque"** — Conduce a ampliar `imprimir_superbloque()` a los ~100 campos de `struct ext2_super_block`, agrupados por rango de offset, con máscaras de características y tiempos decodificados, y a añadir `imprimir_dump_superbloque()` con el volcado crudo de los 1024 bytes en hexadecimal y ASCII. | Sí | OpenCode |
