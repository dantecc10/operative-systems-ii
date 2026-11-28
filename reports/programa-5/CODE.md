# Programa 5 — Código y referencia de funciones

El código mostrado es copia exacta de `programs/program-5.c` (1016 líneas).

## 1. Código completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <stdint.h>
   4 | #include <string.h>
   5 | #include <fcntl.h>
   6 | #include <unistd.h>
   7 | #include <sys/stat.h>
   8 | #include <time.h>
   9 | #include <ext2fs/ext2_fs.h>
  10 | 
  11 | /* Constantes de ext4 que no estan en ext2_fs.h */
  12 | #ifndef EXT4_FEATURE_INCOMPAT_64BIT
  13 | #define EXT4_FEATURE_INCOMPAT_64BIT 0x00000080U
  14 | #endif
  15 | #ifndef EXT4_FEATURE_INCOMPAT_EXTENTS
  16 | #define EXT4_FEATURE_INCOMPAT_EXTENTS 0x00000040U
  17 | #endif
  18 | #ifndef EXT4_EXTENTS_FL
  19 | #define EXT4_EXTENTS_FL 0x00080000U
  20 | #endif
  21 | #ifndef EXT2_ROOT_INO
  22 | #define EXT2_ROOT_INO 2U
  23 | #endif
  24 | 
  25 | /* Constantes adicionales necesarias para interpretar todos los campos */
  26 | #ifndef EXT2_VALID_FS
  27 | #define EXT2_VALID_FS 0x0001U
  28 | #endif
  29 | #ifndef EXT2_ERROR_FS
  30 | #define EXT2_ERROR_FS 0x0002U
  31 | #endif
  32 | #ifndef EXT2_ERRORS_CONTINUE
  33 | #define EXT2_ERRORS_CONTINUE 1U
  34 | #endif
  35 | #ifndef EXT2_ERRORS_RO
  36 | #define EXT2_ERRORS_RO 2U
  37 | #endif
  38 | #ifndef EXT2_ERRORS_PANIC
  39 | #define EXT2_ERRORS_PANIC 3U
  40 | #endif
  41 | #ifndef EXT2_GOOD_OLD_REV
  42 | #define EXT2_GOOD_OLD_REV 0U
  43 | #endif
  44 | #ifndef EXT2_DYNAMIC_REV
  45 | #define EXT2_DYNAMIC_REV 1U
  46 | #endif
  47 | #ifndef EXT2_OBSO_OS_MASIX
  48 | #define EXT2_OBSO_OS_MASIX 2U
  49 | #endif
  50 | #ifndef EXT2_CRC32C_CHKSUM
  51 | #define EXT2_CRC32C_CHKSUM 1U
  52 | #endif
  53 | #ifndef EXT2_FEATURE_COMPAT_DIR_PREALLOC
  54 | #define EXT2_FEATURE_COMPAT_DIR_PREALLOC 0x0001U
  55 | #endif
  56 | #ifndef EXT2_FEATURE_COMPAT_IMAGIC_INODES
  57 | #define EXT2_FEATURE_COMPAT_IMAGIC_INODES 0x0002U
  58 | #endif
  59 | #ifndef EXT3_FEATURE_COMPAT_HAS_JOURNAL
  60 | #define EXT3_FEATURE_COMPAT_HAS_JOURNAL 0x0004U
  61 | #endif
  62 | #ifndef EXT2_FEATURE_COMPAT_EXT_ATTR
  63 | #define EXT2_FEATURE_COMPAT_EXT_ATTR 0x0008U
  64 | #endif
  65 | #ifndef EXT2_FEATURE_COMPAT_RESIZE_INODE
  66 | #define EXT2_FEATURE_COMPAT_RESIZE_INODE 0x0010U
  67 | #endif
  68 | #ifndef EXT2_FEATURE_COMPAT_DIR_INDEX
  69 | #define EXT2_FEATURE_COMPAT_DIR_INDEX 0x0020U
  70 | #endif
  71 | #ifndef EXT2_FEATURE_COMPAT_LAZY_BG
  72 | #define EXT2_FEATURE_COMPAT_LAZY_BG 0x0040U
  73 | #endif
  74 | #ifndef EXT2_FEATURE_COMPAT_EXCLUDE_BITMAP
  75 | #define EXT2_FEATURE_COMPAT_EXCLUDE_BITMAP 0x0100U
  76 | #endif
  77 | #ifndef EXT4_FEATURE_COMPAT_SPARSE_SUPER2
  78 | #define EXT4_FEATURE_COMPAT_SPARSE_SUPER2 0x0200U
  79 | #endif
  80 | #ifndef EXT4_FEATURE_COMPAT_FAST_COMMIT
  81 | #define EXT4_FEATURE_COMPAT_FAST_COMMIT 0x0400U
  82 | #endif
  83 | #ifndef EXT4_FEATURE_COMPAT_STABLE_INODES
  84 | #define EXT4_FEATURE_COMPAT_STABLE_INODES 0x0800U
  85 | #endif
  86 | #ifndef EXT4_FEATURE_COMPAT_ORPHAN_FILE
  87 | #define EXT4_FEATURE_COMPAT_ORPHAN_FILE 0x1000U
  88 | #endif
  89 | #ifndef EXT2_FEATURE_INCOMPAT_COMPRESSION
  90 | #define EXT2_FEATURE_INCOMPAT_COMPRESSION 0x0001U
  91 | #endif
  92 | #ifndef EXT2_FEATURE_INCOMPAT_FILETYPE
  93 | #define EXT2_FEATURE_INCOMPAT_FILETYPE 0x0002U
  94 | #endif
  95 | #ifndef EXT3_FEATURE_INCOMPAT_RECOVER
  96 | #define EXT3_FEATURE_INCOMPAT_RECOVER 0x0004U
  97 | #endif
  98 | #ifndef EXT3_FEATURE_INCOMPAT_JOURNAL_DEV
  99 | #define EXT3_FEATURE_INCOMPAT_JOURNAL_DEV 0x0008U
 100 | #endif
 101 | #ifndef EXT2_FEATURE_INCOMPAT_META_BG
 102 | #define EXT2_FEATURE_INCOMPAT_META_BG 0x0010U
 103 | #endif
 104 | #ifndef EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER
 105 | #define EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER 0x0001U
 106 | #endif
 107 | #ifndef EXT2_FEATURE_RO_COMPAT_LARGE_FILE
 108 | #define EXT2_FEATURE_RO_COMPAT_LARGE_FILE 0x0002U
 109 | #endif
 110 | #ifndef EXT2_FEATURE_RO_COMPAT_BTREE_DIR
 111 | #define EXT2_FEATURE_RO_COMPAT_BTREE_DIR 0x0004U
 112 | #endif
 113 | #ifndef EXT4_FEATURE_RO_COMPAT_HUGE_FILE
 114 | #define EXT4_FEATURE_RO_COMPAT_HUGE_FILE 0x0008U
 115 | #endif
 116 | #ifndef EXT4_FEATURE_RO_COMPAT_GDT_CSUM
 117 | #define EXT4_FEATURE_RO_COMPAT_GDT_CSUM 0x0010U
 118 | #endif
 119 | #ifndef EXT4_FEATURE_RO_COMPAT_DIR_NLINK
 120 | #define EXT4_FEATURE_RO_COMPAT_DIR_NLINK 0x0020U
 121 | #endif
 122 | #ifndef EXT4_FEATURE_RO_COMPAT_EXTRA_ISIZE
 123 | #define EXT4_FEATURE_RO_COMPAT_EXTRA_ISIZE 0x0040U
 124 | #endif
 125 | #ifndef EXT4_FEATURE_RO_COMPAT_HAS_SNAPSHOT
 126 | #define EXT4_FEATURE_RO_COMPAT_HAS_SNAPSHOT 0x0080U
 127 | #endif
 128 | #ifndef EXT4_FEATURE_RO_COMPAT_QUOTA
 129 | #define EXT4_FEATURE_RO_COMPAT_QUOTA 0x0100U
 130 | #endif
 131 | #ifndef EXT4_FEATURE_RO_COMPAT_BIGALLOC
 132 | #define EXT4_FEATURE_RO_COMPAT_BIGALLOC 0x0200U
 133 | #endif
 134 | #ifndef EXT4_FEATURE_RO_COMPAT_METADATA_CSUM
 135 | #define EXT4_FEATURE_RO_COMPAT_METADATA_CSUM 0x0400U
 136 | #endif
 137 | #ifndef EXT4_FEATURE_RO_COMPAT_REPLICA
 138 | #define EXT4_FEATURE_RO_COMPAT_REPLICA 0x0800U
 139 | #endif
 140 | #ifndef EXT4_FEATURE_RO_COMPAT_READONLY
 141 | #define EXT4_FEATURE_RO_COMPAT_READONLY 0x1000U
 142 | #endif
 143 | #ifndef EXT4_FEATURE_RO_COMPAT_PROJECT
 144 | #define EXT4_FEATURE_RO_COMPAT_PROJECT 0x2000U
 145 | #endif
 146 | #ifndef EXT4_FEATURE_RO_COMPAT_SHARED_BLOCKS
 147 | #define EXT4_FEATURE_RO_COMPAT_SHARED_BLOCKS 0x4000U
 148 | #endif
 149 | #ifndef EXT4_FEATURE_RO_COMPAT_VERITY
 150 | #define EXT4_FEATURE_RO_COMPAT_VERITY 0x8000U
 151 | #endif
 152 | #ifndef EXT4_FEATURE_RO_COMPAT_ORPHAN_PRESENT
 153 | #define EXT4_FEATURE_RO_COMPAT_ORPHAN_PRESENT 0x10000U
 154 | #endif
 155 | #ifndef EXT4_FEATURE_INCOMPAT_MMP
 156 | #define EXT4_FEATURE_INCOMPAT_MMP 0x0100U
 157 | #endif
 158 | #ifndef EXT4_FEATURE_INCOMPAT_FLEX_BG
 159 | #define EXT4_FEATURE_INCOMPAT_FLEX_BG 0x0200U
 160 | #endif
 161 | #ifndef EXT4_FEATURE_INCOMPAT_EA_INODE
 162 | #define EXT4_FEATURE_INCOMPAT_EA_INODE 0x0400U
 163 | #endif
 164 | #ifndef EXT4_FEATURE_INCOMPAT_DIRDATA
 165 | #define EXT4_FEATURE_INCOMPAT_DIRDATA 0x1000U
 166 | #endif
 167 | #ifndef EXT4_FEATURE_INCOMPAT_CSUM_SEED
 168 | #define EXT4_FEATURE_INCOMPAT_CSUM_SEED 0x2000U
 169 | #endif
 170 | #ifndef EXT4_FEATURE_INCOMPAT_LARGEDIR
 171 | #define EXT4_FEATURE_INCOMPAT_LARGEDIR 0x4000U
 172 | #endif
 173 | #ifndef EXT4_FEATURE_INCOMPAT_INLINE_DATA
 174 | #define EXT4_FEATURE_INCOMPAT_INLINE_DATA 0x8000U
 175 | #endif
 176 | #ifndef EXT4_FEATURE_INCOMPAT_ENCRYPT
 177 | #define EXT4_FEATURE_INCOMPAT_ENCRYPT 0x10000U
 178 | #endif
 179 | #ifndef EXT4_FEATURE_INCOMPAT_CASEFOLD
 180 | #define EXT4_FEATURE_INCOMPAT_CASEFOLD 0x20000U
 181 | #endif
 182 | 
 183 | #define EXT4_SUPERBLOCK_OFFSET 1024U
 184 | #define SUPERBLOQUE_BYTES 1024U
 185 | #define DESC_SIZE_LEGACY 32U
 186 | #define MAX_BLOQUES_DIR 4096
 187 | #define MAX_EXTENTS 4096
 188 | #define TIPO_DESCONOCIDO 0
 189 | 
 190 | /* Decodificación explícita little-endian (x86_64) */
 191 | static uint16_t le16(const uint8_t *p) {
 192 |     return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
 193 | }
 194 | 
 195 | static uint32_t le32(const uint8_t *p) {
 196 |     return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
 197 |            ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
 198 | }
 199 | 
 200 | static uint64_t le64(const uint8_t *p) {
 201 |     return (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32);
 202 | }
 203 | 
 204 | /* Tablas para traducir las mascaras de caracteristicas a nombres */
 205 | struct flag_info {
 206 |     uint32_t mask;
 207 |     const char *name;
 208 | };
 209 | 
 210 | static const struct flag_info flags_compat[] = {
 211 |     { EXT2_FEATURE_COMPAT_DIR_PREALLOC,    "DIR_PREALLOC" },
 212 |     { EXT2_FEATURE_COMPAT_IMAGIC_INODES,   "IMAGIC_INODES" },
 213 |     { EXT3_FEATURE_COMPAT_HAS_JOURNAL,     "HAS_JOURNAL" },
 214 |     { EXT2_FEATURE_COMPAT_EXT_ATTR,        "EXT_ATTR" },
 215 |     { EXT2_FEATURE_COMPAT_RESIZE_INODE,    "RESIZE_INODE" },
 216 |     { EXT2_FEATURE_COMPAT_DIR_INDEX,       "DIR_INDEX" },
 217 |     { EXT2_FEATURE_COMPAT_LAZY_BG,         "LAZY_BG" },
 218 |     { EXT2_FEATURE_COMPAT_EXCLUDE_BITMAP,  "EXCLUDE_BITMAP" },
 219 |     { EXT4_FEATURE_COMPAT_SPARSE_SUPER2,   "SPARSE_SUPER2" },
 220 |     { EXT4_FEATURE_COMPAT_FAST_COMMIT,     "FAST_COMMIT" },
 221 |     { EXT4_FEATURE_COMPAT_STABLE_INODES,   "STABLE_INODES" },
 222 |     { EXT4_FEATURE_COMPAT_ORPHAN_FILE,     "ORPHAN_FILE" }
 223 | };
 224 | 
 225 | static const struct flag_info flags_incompat[] = {
 226 |     { EXT2_FEATURE_INCOMPAT_COMPRESSION,   "COMPRESSION" },
 227 |     { EXT2_FEATURE_INCOMPAT_FILETYPE,      "FILETYPE" },
 228 |     { EXT3_FEATURE_INCOMPAT_RECOVER,       "RECOVER" },
 229 |     { EXT3_FEATURE_INCOMPAT_JOURNAL_DEV,   "JOURNAL_DEV" },
 230 |     { EXT2_FEATURE_INCOMPAT_META_BG,       "META_BG" },
 231 |     { EXT4_FEATURE_INCOMPAT_EXTENTS,       "EXTENTS" },
 232 |     { EXT4_FEATURE_INCOMPAT_64BIT,         "64BIT" },
 233 |     { EXT4_FEATURE_INCOMPAT_MMP,           "MMP" },
 234 |     { EXT4_FEATURE_INCOMPAT_FLEX_BG,       "FLEX_BG" },
 235 |     { EXT4_FEATURE_INCOMPAT_EA_INODE,      "EA_INODE" },
 236 |     { EXT4_FEATURE_INCOMPAT_DIRDATA,       "DIRDATA" },
 237 |     { EXT4_FEATURE_INCOMPAT_CSUM_SEED,     "CSUM_SEED" },
 238 |     { EXT4_FEATURE_INCOMPAT_LARGEDIR,      "LARGEDIR" },
 239 |     { EXT4_FEATURE_INCOMPAT_INLINE_DATA,   "INLINE_DATA" },
 240 |     { EXT4_FEATURE_INCOMPAT_ENCRYPT,       "ENCRYPT" },
 241 |     { EXT4_FEATURE_INCOMPAT_CASEFOLD,      "CASEFOLD" }
 242 | };
 243 | 
 244 | static const struct flag_info flags_ro[] = {
 245 |     { EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER,  "SPARSE_SUPER" },
 246 |     { EXT2_FEATURE_RO_COMPAT_LARGE_FILE,    "LARGE_FILE" },
 247 |     { EXT2_FEATURE_RO_COMPAT_BTREE_DIR,     "BTREE_DIR" },
 248 |     { EXT4_FEATURE_RO_COMPAT_HUGE_FILE,     "HUGE_FILE" },
 249 |     { EXT4_FEATURE_RO_COMPAT_GDT_CSUM,      "GDT_CSUM" },
 250 |     { EXT4_FEATURE_RO_COMPAT_DIR_NLINK,     "DIR_NLINK" },
 251 |     { EXT4_FEATURE_RO_COMPAT_EXTRA_ISIZE,   "EXTRA_ISIZE" },
 252 |     { EXT4_FEATURE_RO_COMPAT_HAS_SNAPSHOT,  "HAS_SNAPSHOT" },
 253 |     { EXT4_FEATURE_RO_COMPAT_QUOTA,         "QUOTA" },
 254 |     { EXT4_FEATURE_RO_COMPAT_BIGALLOC,      "BIGALLOC" },
 255 |     { EXT4_FEATURE_RO_COMPAT_METADATA_CSUM, "METADATA_CSUM" },
 256 |     { EXT4_FEATURE_RO_COMPAT_REPLICA,       "REPLICA" },
 257 |     { EXT4_FEATURE_RO_COMPAT_READONLY,      "READONLY" },
 258 |     { EXT4_FEATURE_RO_COMPAT_PROJECT,       "PROJECT" },
 259 |     { EXT4_FEATURE_RO_COMPAT_SHARED_BLOCKS, "SHARED_BLOCKS" },
 260 |     { EXT4_FEATURE_RO_COMPAT_VERITY,        "VERITY" },
 261 |     { EXT4_FEATURE_RO_COMPAT_ORPHAN_PRESENT,"ORPHAN_PRESENT" }
 262 | };
 263 | 
 264 | static const struct flag_info flags_sb[] = {
 265 |     { 0x0001U, "SIGNED_HASH" },
 266 |     { 0x0002U, "UNSIGNED_HASH" },
 267 |     { 0x0004U, "TEST_FILESYS" },
 268 |     { 0x0010U, "IS_SNAPSHOT" },
 269 |     { 0x0020U, "FIX_SNAPSHOT" },
 270 |     { 0x0040U, "FIX_EXCLUDE" }
 271 | };
 272 | 
 273 | /* Impresores de campos: siempre muestran nombre, offset y valor */
 274 | static void campo_u8(const char *nombre, unsigned off, uint8_t valor) {
 275 |     printf("  %-30s [@0x%03X] : %u\n", nombre, off, (unsigned)valor);
 276 | }
 277 | 
 278 | static void campo_u16(const char *nombre, unsigned off, uint16_t valor) {
 279 |     printf("  %-30s [@0x%03X] : %u\n", nombre, off, (unsigned)valor);
 280 | }
 281 | 
 282 | static void campo_i16(const char *nombre, unsigned off, int16_t valor) {
 283 |     printf("  %-30s [@0x%03X] : %d\n", nombre, off, (int)valor);
 284 | }
 285 | 
 286 | static void campo_u32(const char *nombre, unsigned off, uint32_t valor) {
 287 |     printf("  %-30s [@0x%03X] : %u\n", nombre, off, valor);
 288 | }
 289 | 
 290 | static void campo_u64(const char *nombre, unsigned off, uint64_t valor) {
 291 |     printf("  %-30s [@0x%03X] : %llu\n", nombre, off, (unsigned long long)valor);
 292 | }
 293 | 
 294 | static void campo_texto(const char *nombre, unsigned off, const uint8_t *campo, size_t n) {
 295 |     char texto[65];
 296 |     size_t len = 0;
 297 | 
 298 |     while (len < n && campo[len] != '\0')
 299 |         len++;
 300 |     if (len > sizeof(texto) - 1)
 301 |         len = sizeof(texto) - 1;
 302 |     memcpy(texto, campo, len);
 303 |     texto[len] = '\0';
 304 |     printf("  %-30s [@0x%03X] : \"%s\"\n", nombre, off, texto);
 305 | }
 306 | 
 307 | static void campo_hex(const char *nombre, unsigned off, const uint8_t *p, unsigned n) {
 308 |     unsigned i;
 309 | 
 310 |     printf("  %-30s [@0x%03X] : ", nombre, off);
 311 |     for (i = 0; i < n; i++)
 312 |         printf("%s%02X", i ? " " : "", p[i]);
 313 |     putchar('\n');
 314 | }
 315 | 
 316 | static void campo_hex32(const char *nombre, unsigned off, const uint8_t *p, unsigned n) {
 317 |     unsigned i;
 318 | 
 319 |     printf("  %-30s [@0x%03X] : ", nombre, off);
 320 |     for (i = 0; i < n; i++)
 321 |         printf("%s0x%08X", i ? " " : "", le32(p + (size_t)i * 4));
 322 |     putchar('\n');
 323 | }
 324 | 
 325 | static void campo_tiempo(const char *nombre, unsigned off, uint64_t epoch) {
 326 |     char buf[32];
 327 |     time_t seg = (time_t)epoch;
 328 |     struct tm *tmv = gmtime(&seg);
 329 | 
 330 |     if (tmv != NULL && strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tmv) != 0)
 331 |         printf("  %-30s [@0x%03X] : %llu (%s UTC)\n",
 332 |                nombre, off, (unsigned long long)epoch, buf);
 333 |     else
 334 |         printf("  %-30s [@0x%03X] : %llu\n", nombre, off, (unsigned long long)epoch);
 335 | }
 336 | 
 337 | static void campo_flags(const char *nombre, unsigned off, uint32_t valor,
 338 |                         const struct flag_info *tabla, size_t n) {
 339 |     size_t i;
 340 |     uint32_t conocidos = 0, resto;
 341 | 
 342 |     printf("  %-30s [@0x%03X] : 0x%08X (", nombre, off, valor);
 343 |     for (i = 0; i < n; i++) {
 344 |         if (valor & tabla[i].mask) {
 345 |             printf("%s%s", conocidos ? ", " : "", tabla[i].name);
 346 |             conocidos |= tabla[i].mask;
 347 |         }
 348 |     }
 349 |     resto = valor & ~conocidos;
 350 |     if (resto)
 351 |         printf("%s0x%X", conocidos ? ", " : "", resto);
 352 |     if (!conocidos && !resto)
 353 |         putchar('-');
 354 |     printf(")\n");
 355 | }
 356 | 
 357 | /* Dirección de un bloque en bytes */
 358 | static off_t direccion_bloque(uint64_t bloque, unsigned block_size) {
 359 |     return (off_t)(bloque * (uint64_t)block_size);
 360 | }
 361 | 
 362 | /* Lee un bloque completo en el buffer (block_size <= 4096 en este programa) */
 363 | static int leer_bloque(int fd, uint64_t bloque, unsigned block_size, uint8_t *buf) {
 364 |     if (lseek(fd, direccion_bloque(bloque, block_size), SEEK_SET) < 0)
 365 |         return -1;
 366 |     if (read(fd, buf, block_size) != (ssize_t)block_size)
 367 |         return -1;
 368 |     return 0;
 369 | }
 370 | 
 371 | /* Lee el superbloque desde el byte 1024 y valida el magic */
 372 | static int leer_superbloque(int fd, uint8_t sb[SUPERBLOQUE_BYTES]) {
 373 |     if (lseek(fd, EXT4_SUPERBLOCK_OFFSET, SEEK_SET) < 0)
 374 |         return -1;
 375 |     if (read(fd, sb, SUPERBLOQUE_BYTES) != (ssize_t)SUPERBLOQUE_BYTES)
 376 |         return -1;
 377 |     if (le16(sb + 0x38) != EXT2_SUPER_MAGIC)
 378 |         return -2;
 379 |     return 0;
 380 | }
 381 | 
 382 | static unsigned tamano_bloque(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 383 |     return 1024U << le32(sb + 0x18);
 384 | }
 385 | 
 386 | /* UUID en texto: 4-2-2-2-6 bytes en hexadecimal */
 387 | static void imprimir_uuid(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 388 |     static const unsigned grupos[5] = { 4, 2, 2, 2, 6 };
 389 |     unsigned desplazamiento = 0;
 390 |     unsigned i, j;
 391 | 
 392 |     for (i = 0; i < 5; i++) {
 393 |         if (i > 0)
 394 |             putchar('-');
 395 |         for (j = 0; j < grupos[i]; j++)
 396 |             printf("%02x", sb[0x68 + desplazamiento + j]);
 397 |         desplazamiento += grupos[i];
 398 |     }
 399 |     putchar('\n');
 400 | }
 401 | 
 402 | /* Nombres simbolicos de algunos campos enumerados */
 403 | static const char *nombre_estado(uint16_t v) {
 404 |     if (v & EXT2_ERROR_FS)
 405 |         return "ERROR_FS";
 406 |     if (v & EXT2_VALID_FS)
 407 |         return "VALID_FS, limpio";
 408 |     return "desconocido";
 409 | }
 410 | 
 411 | static const char *nombre_error(uint16_t v) {
 412 |     switch (v) {
 413 |         case EXT2_ERRORS_CONTINUE: return "CONTINUE";
 414 |         case EXT2_ERRORS_RO: return "REMOUNT_RO";
 415 |         case EXT2_ERRORS_PANIC: return "PANIC";
 416 |         default: return "desconocido";
 417 |     }
 418 | }
 419 | 
 420 | static const char *nombre_os(uint32_t v) {
 421 |     switch (v) {
 422 |         case 0: return "Linux";
 423 |         case 1: return "HURD";
 424 |         case EXT2_OBSO_OS_MASIX: return "MASIX (obsoleto)";
 425 |         case 3: return "FreeBSD";
 426 |         case 4: return "Lites";
 427 |         default: return "desconocido";
 428 |     }
 429 | }
 430 | 
 431 | static const char *nombre_revision(uint32_t v) {
 432 |     if (v == EXT2_GOOD_OLD_REV)
 433 |         return "GOOD_OLD_REV";
 434 |     if (v == EXT2_DYNAMIC_REV)
 435 |         return "DYNAMIC_REV";
 436 |     return "desconocido";
 437 | }
 438 | 
 439 | static const char *nombre_hash(uint8_t v) {
 440 |     switch (v) {
 441 |         case 0: return "legacy";
 442 |         case 1: return "half_md4";
 443 |         case 2: return "tea";
 444 |         case 6: return "siphash";
 445 |         default: return "desconocido";
 446 |     }
 447 | }
 448 | 
 449 | static const char *nombre_checksum(uint8_t v) {
 450 |     if (v == 0)
 451 |         return "ninguno";
 452 |     if (v == EXT2_CRC32C_CHKSUM)
 453 |         return "crc32c";
 454 |     return "desconocido";
 455 | }
 456 | 
 457 | /* s_reserved[94] son 94 enteros de 32 bits: se resume y se muestra en el volcado */
 458 | static void campo_reservado(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 459 |     unsigned i, n = 0, no_cero = 0;
 460 | 
 461 |     for (i = 0; i < 94; i++)
 462 |         if (le32(sb + 0x284 + (size_t)i * 4) != 0)
 463 |             no_cero++;
 464 | 
 465 |     printf("  %-30s [@0x284] : 94 x u32 (376 bytes), %u palabras no nulas",
 466 |            "s_reserved[94]", no_cero);
 467 |     if (no_cero) {
 468 |         printf("; ");
 469 |         for (i = 0; i < 94 && n < 8; i++) {
 470 |             uint32_t v = le32(sb + 0x284 + (size_t)i * 4);
 471 |             if (v) {
 472 |                 printf("%s0x%08X", n ? " " : "", v);
 473 |                 n++;
 474 |             }
 475 |         }
 476 |         if (no_cero > n)
 477 |             printf(" ...");
 478 |     }
 479 |     putchar('\n');
 480 | }
 481 | 
 482 | /* Imprime TODOS los campos del superbloque, agrupados por rango de offset */
 483 | static void imprimir_superbloque(const uint8_t sb[SUPERBLOQUE_BYTES], unsigned block_size) {
 484 |     uint64_t bloques = (uint64_t)le32(sb + 0x04) | ((uint64_t)le32(sb + 0x150) << 32);
 485 |     uint64_t reservados = (uint64_t)le32(sb + 0x08) | ((uint64_t)le32(sb + 0x154) << 32);
 486 |     uint64_t libres = (uint64_t)le32(sb + 0x0C) | ((uint64_t)le32(sb + 0x158) << 32);
 487 |     uint32_t log_cluster = le32(sb + 0x1C);
 488 |     uint16_t desc = le16(sb + 0xFE);
 489 | 
 490 |     printf("\n--- SUPERBLOQUE COMPLETO (1024 bytes, 0x000-0x3FF) ---\n");
 491 | 
 492 |     printf("\n[0x000-0x04F] Contadores y campos basicos\n");
 493 |     campo_u32("s_inodes_count", 0x000, le32(sb + 0x00));
 494 |     campo_u32("s_blocks_count", 0x004, le32(sb + 0x04));
 495 |     campo_u32("s_r_blocks_count", 0x008, le32(sb + 0x08));
 496 |     campo_u32("s_free_blocks_count", 0x00C, le32(sb + 0x0C));
 497 |     campo_u32("s_free_inodes_count", 0x010, le32(sb + 0x10));
 498 |     campo_u32("s_first_data_block", 0x014, le32(sb + 0x14));
 499 |     campo_u32("s_log_block_size", 0x018, le32(sb + 0x18));
 500 |     printf("  %-30s [@0x018] : %u bytes\n", "-> tamano de bloque", block_size);
 501 |     campo_u32("s_log_cluster_size", 0x01C, log_cluster);
 502 |     printf("  %-30s [@0x01C] : %u bytes\n", "-> tamano de cluster",
 503 |            log_cluster < 24 ? 1024U << log_cluster : 0U);
 504 |     campo_u32("s_blocks_per_group", 0x020, le32(sb + 0x20));
 505 |     campo_u32("s_clusters_per_group", 0x024, le32(sb + 0x24));
 506 |     campo_u32("s_inodes_per_group", 0x028, le32(sb + 0x28));
 507 |     campo_tiempo("s_mtime", 0x02C,
 508 |                  (uint64_t)le32(sb + 0x2C) | ((uint64_t)sb[0x275] << 32));
 509 |     campo_tiempo("s_wtime", 0x030,
 510 |                  (uint64_t)le32(sb + 0x30) | ((uint64_t)sb[0x274] << 32));
 511 |     campo_u16("s_mnt_count", 0x034, le16(sb + 0x34));
 512 |     campo_i16("s_max_mnt_count", 0x036, (int16_t)le16(sb + 0x36));
 513 |     printf("  %-30s [@0x038] : 0x%04X (EXT2/3/4)\n", "s_magic", le16(sb + 0x38));
 514 |     printf("  %-30s [@0x03A] : 0x%04X (%s)\n", "s_state", le16(sb + 0x3A),
 515 |            nombre_estado(le16(sb + 0x3A)));
 516 |     printf("  %-30s [@0x03C] : %u (%s)\n", "s_errors", le16(sb + 0x3C),
 517 |            nombre_error(le16(sb + 0x3C)));
 518 |     campo_u16("s_minor_rev_level", 0x03E, le16(sb + 0x3E));
 519 |     campo_tiempo("s_lastcheck", 0x040,
 520 |                  (uint64_t)le32(sb + 0x40) | ((uint64_t)sb[0x277] << 32));
 521 |     campo_u32("s_checkinterval", 0x044, le32(sb + 0x44));
 522 |     printf("  %-30s [@0x048] : %u (%s)\n", "s_creator_os", le32(sb + 0x48),
 523 |            nombre_os(le32(sb + 0x48)));
 524 |     printf("  %-30s [@0x04C] : %u (%s)\n", "s_rev_level", le32(sb + 0x4C),
 525 |            nombre_revision(le32(sb + 0x4C)));
 526 |     campo_u16("s_def_resuid", 0x050, le16(sb + 0x50));
 527 |     campo_u16("s_def_resgid", 0x052, le16(sb + 0x52));
 528 | 
 529 |     printf("\n[0x054-0x0FF] Inodos, caracteristicas y diario\n");
 530 |     campo_u32("s_first_ino", 0x054, le32(sb + 0x54));
 531 |     campo_u16("s_inode_size", 0x058, le16(sb + 0x58));
 532 |     campo_u16("s_block_group_nr", 0x05A, le16(sb + 0x5A));
 533 |     campo_flags("s_feature_compat", 0x05C, le32(sb + 0x5C),
 534 |                 flags_compat, sizeof(flags_compat) / sizeof(flags_compat[0]));
 535 |     campo_flags("s_feature_incompat", 0x060, le32(sb + 0x60),
 536 |                 flags_incompat, sizeof(flags_incompat) / sizeof(flags_incompat[0]));
 537 |     campo_flags("s_feature_ro_compat", 0x064, le32(sb + 0x64),
 538 |                 flags_ro, sizeof(flags_ro) / sizeof(flags_ro[0]));
 539 |     printf("  %-30s [@0x068] : ", "s_uuid[16]");
 540 |     imprimir_uuid(sb);
 541 |     campo_texto("s_volume_name[16]", 0x078, sb + 0x78, 16);
 542 |     campo_texto("s_last_mounted[64]", 0x088, sb + 0x88, 64);
 543 |     campo_u32("s_algorithm_usage_bitmap", 0x0C8, le32(sb + 0xC8));
 544 |     campo_u8("s_prealloc_blocks", 0x0CC, sb[0xCC]);
 545 |     campo_u8("s_prealloc_dir_blocks", 0x0CD, sb[0xCD]);
 546 |     campo_u16("s_reserved_gdt_blocks", 0x0CE, le16(sb + 0xCE));
 547 |     campo_hex("s_journal_uuid[16]", 0x0D0, sb + 0xD0, 16);
 548 |     campo_u32("s_journal_inum", 0x0E0, le32(sb + 0xE0));
 549 |     campo_u32("s_journal_dev", 0x0E4, le32(sb + 0xE4));
 550 |     campo_u32("s_last_orphan", 0x0E8, le32(sb + 0xE8));
 551 |     campo_hex32("s_hash_seed[4]", 0x0EC, sb + 0xEC, 4);
 552 |     printf("  %-30s [@0x0FC] : %u (%s)\n", "s_def_hash_version", sb[0xFC],
 553 |            nombre_hash(sb[0xFC]));
 554 |     campo_u8("s_jnl_backup_type", 0x0FD, sb[0xFD]);
 555 |     campo_u16("s_desc_size", 0x0FE, desc);
 556 |     printf("  %-30s [@0x0FE] : %u bytes\n", "-> descriptor efectivo",
 557 |            (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) && desc >= DESC_SIZE_LEGACY
 558 |                ? desc : DESC_SIZE_LEGACY);
 559 | 
 560 |     printf("\n[0x100-0x1FF] Opciones, journal backup, 64 bits y errores\n");
 561 |     campo_u32("s_default_mount_opts", 0x100, le32(sb + 0x100));
 562 |     campo_u32("s_first_meta_bg", 0x104, le32(sb + 0x104));
 563 |     campo_tiempo("s_mkfs_time", 0x108,
 564 |                  (uint64_t)le32(sb + 0x108) | ((uint64_t)sb[0x276] << 32));
 565 |     campo_hex32("s_jnl_blocks[17]", 0x10C, sb + 0x10C, 17);
 566 |     campo_u32("s_blocks_count_hi", 0x150, le32(sb + 0x150));
 567 |     printf("  %-30s [@0x004+0x150] : %llu\n", "-> s_blocks_count total",
 568 |            (unsigned long long)bloques);
 569 |     campo_u32("s_r_blocks_count_hi", 0x154, le32(sb + 0x154));
 570 |     printf("  %-30s [@0x008+0x154] : %llu\n", "-> s_r_blocks_count total",
 571 |            (unsigned long long)reservados);
 572 |     campo_u32("s_free_blocks_hi", 0x158, le32(sb + 0x158));
 573 |     printf("  %-30s [@0x00C+0x158] : %llu\n", "-> s_free_blocks_count total",
 574 |            (unsigned long long)libres);
 575 |     campo_u16("s_min_extra_isize", 0x15C, le16(sb + 0x15C));
 576 |     campo_u16("s_want_extra_isize", 0x15E, le16(sb + 0x15E));
 577 |     campo_flags("s_flags", 0x160, le32(sb + 0x160),
 578 |                 flags_sb, sizeof(flags_sb) / sizeof(flags_sb[0]));
 579 |     campo_u16("s_raid_stride", 0x162, le16(sb + 0x162));
 580 |     campo_u16("s_mmp_update_interval", 0x164, le16(sb + 0x164));
 581 |     campo_u64("s_mmp_block", 0x166, le64(sb + 0x166));
 582 |     campo_u32("s_raid_stripe_width", 0x170, le32(sb + 0x170));
 583 |     campo_u8("s_log_groups_per_flex", 0x174, sb[0x174]);
 584 |     printf("  %-30s [@0x175] : %u (%s)\n", "s_checksum_type", sb[0x175],
 585 |            nombre_checksum(sb[0x175]));
 586 |     campo_u8("s_encryption_level", 0x176, sb[0x176]);
 587 |     campo_u8("s_reserved_pad", 0x177, sb[0x177]);
 588 |     campo_u64("s_kbytes_written", 0x178, le64(sb + 0x178));
 589 |     campo_u32("s_snapshot_inum", 0x180, le32(sb + 0x180));
 590 |     campo_u32("s_snapshot_id", 0x184, le32(sb + 0x184));
 591 |     campo_u64("s_snapshot_r_blocks_count", 0x188, le64(sb + 0x188));
 592 |     campo_u32("s_snapshot_list", 0x190, le32(sb + 0x190));
 593 |     campo_u32("s_error_count", 0x194, le32(sb + 0x194));
 594 |     campo_tiempo("s_first_error_time", 0x198,
 595 |                  (uint64_t)le32(sb + 0x198) | ((uint64_t)sb[0x278] << 32));
 596 |     campo_u32("s_first_error_ino", 0x19C, le32(sb + 0x19C));
 597 |     campo_u64("s_first_error_block", 0x1A0, le64(sb + 0x1A0));
 598 |     campo_texto("s_first_error_func[32]", 0x1A8, sb + 0x1A8, 32);
 599 |     campo_u32("s_first_error_line", 0x1C8, le32(sb + 0x1C8));
 600 |     campo_tiempo("s_last_error_time", 0x1CC,
 601 |                  (uint64_t)le32(sb + 0x1CC) | ((uint64_t)sb[0x279] << 32));
 602 |     campo_u32("s_last_error_ino", 0x1D0, le32(sb + 0x1D0));
 603 |     campo_u32("s_last_error_line", 0x1D4, le32(sb + 0x1D4));
 604 |     campo_u64("s_last_error_block", 0x1D8, le64(sb + 0x1D8));
 605 |     campo_texto("s_last_error_func[32]", 0x1E0, sb + 0x1E0, 32);
 606 | 
 607 |     printf("\n[0x200-0x2FF] Opciones de montaje, cuotas y cifrado\n");
 608 |     campo_texto("s_mount_opts[64]", 0x200, sb + 0x200, 64);
 609 |     campo_u32("s_usr_quota_inum", 0x240, le32(sb + 0x240));
 610 |     campo_u32("s_grp_quota_inum", 0x244, le32(sb + 0x244));
 611 |     campo_u32("s_overhead_clusters", 0x248, le32(sb + 0x248));
 612 |     campo_hex32("s_backup_bgs[2]", 0x24C, sb + 0x24C, 2);
 613 |     campo_hex("s_encrypt_algos[4]", 0x254, sb + 0x254, 4);
 614 |     campo_hex("s_encrypt_pw_salt[16]", 0x258, sb + 0x258, 16);
 615 |     campo_u32("s_lpf_ino", 0x268, le32(sb + 0x268));
 616 |     campo_u32("s_prj_quota_inum", 0x26C, le32(sb + 0x26C));
 617 |     campo_u32("s_checksum_seed", 0x270, le32(sb + 0x270));
 618 |     campo_u8("s_wtime_hi", 0x274, sb[0x274]);
 619 |     campo_u8("s_mtime_hi", 0x275, sb[0x275]);
 620 |     campo_u8("s_mkfs_time_hi", 0x276, sb[0x276]);
 621 |     campo_u8("s_lastcheck_hi", 0x277, sb[0x277]);
 622 |     campo_u8("s_first_error_time_hi", 0x278, sb[0x278]);
 623 |     campo_u8("s_last_error_time_hi", 0x279, sb[0x279]);
 624 |     campo_u8("s_first_error_errcode", 0x27A, sb[0x27A]);
 625 |     campo_u8("s_last_error_errcode", 0x27B, sb[0x27B]);
 626 |     campo_u16("s_encoding", 0x27C, le16(sb + 0x27C));
 627 |     campo_u16("s_encoding_flags", 0x27E, le16(sb + 0x27E));
 628 |     campo_u32("s_orphan_file_inum", 0x280, le32(sb + 0x280));
 629 | 
 630 |     printf("\n[0x284-0x3FF] Reservado y checksum\n");
 631 |     campo_reservado(sb);
 632 |     campo_u32("s_checksum", 0x3FC, le32(sb + 0x3FC));
 633 | }
 634 | 
 635 | /* Volcado crudo de los 1024 bytes: offset, hexadecimal y ASCII */
 636 | static void imprimir_dump_superbloque(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 637 |     unsigned i, j;
 638 | 
 639 |     printf("\n--- VOLCADO CRUDO DEL SUPERBLOQUE (1024 bytes) ---\n");
 640 |     printf("Offset   Hex                                                               ASCII\n");
 641 |     printf("--------------------------------------------------------------------------------\n");
 642 |     for (i = 0; i < SUPERBLOQUE_BYTES; i += 16) {
 643 |         printf("0x%03X  ", i);
 644 |         for (j = 0; j < 16; j++)
 645 |             printf("%02X ", sb[i + j]);
 646 |         printf(" |");
 647 |         for (j = 0; j < 16; j++) {
 648 |             int c = sb[i + j];
 649 |             putchar(c >= 0x20 && c <= 0x7E ? c : '.');
 650 |         }
 651 |         printf("|\n");
 652 |     }
 653 | }
 654 | 
 655 | /* Numero de grupos y tamaño de descriptor */
 656 | static unsigned numero_grupos(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 657 |     uint64_t bloques = (uint64_t)le32(sb + 0x04) |
 658 |                        ((uint64_t)le32(sb + 0x150) << 32);
 659 |     uint64_t primero = le32(sb + 0x14);
 660 |     uint32_t por_grupo = le32(sb + 0x20);
 661 | 
 662 |     if (por_grupo == 0)
 663 |         return 1;
 664 |     return (unsigned)((bloques - primero + por_grupo - 1) / por_grupo);
 665 | }
 666 | 
 667 | static unsigned tamano_descriptor(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 668 |     uint16_t desc = le16(sb + 0xFE);
 669 |     if ((le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) && desc >= DESC_SIZE_LEGACY)
 670 |         return desc;
 671 |     return DESC_SIZE_LEGACY;
 672 | }
 673 | 
 674 | /* Direccion de la GDT (despues del superbloque) */
 675 | static uint64_t direccion_gdt(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 676 |     return (uint64_t)(le32(sb + 0x14) + 1U);
 677 | }
 678 | 
 679 | /* Numero de bloques que ocupa la tabla de inodos de un grupo */
 680 | static uint64_t bloques_tabla_inodos(const uint8_t sb[SUPERBLOQUE_BYTES], unsigned grupo) {
 681 |     uint32_t por_grupo = le32(sb + 0x28);
 682 |     uint32_t total = le32(sb + 0x00);
 683 |     uint64_t inodos = por_grupo;
 684 |     uint64_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
 685 |     uint64_t block_size = 1024U << le32(sb + 0x18);
 686 | 
 687 |     if ((uint64_t)grupo * por_grupo < total) {
 688 |         uint64_t restantes = total - (uint64_t)grupo * por_grupo;
 689 |         if (restantes < inodos)
 690 |             inodos = restantes;
 691 |     }
 692 |     return (inodos * inode_size + block_size - 1) / block_size;
 693 | }
 694 | 
 695 | /* Lee la GDT completa e imprime las direcciones de cada seccion */
 696 | static int leer_gdt(int fd, const uint8_t sb[SUPERBLOQUE_BYTES], unsigned block_size,
 697 |                     uint8_t **tabla, unsigned *num_grupos, unsigned *desc_size) {
 698 |     uint64_t gdt_bloque = direccion_gdt(sb);
 699 |     unsigned grupos = numero_grupos(sb);
 700 |     unsigned desc = tamano_descriptor(sb);
 701 |     uint64_t bytes = (uint64_t)grupos * desc;
 702 |     uint64_t bloques = (bytes + block_size - 1) / block_size;
 703 |     uint8_t *buf;
 704 |     unsigned i;
 705 | 
 706 |     *tabla = NULL;
 707 |     *num_grupos = grupos;
 708 |     *desc_size = desc;
 709 | 
 710 |     buf = (uint8_t *)malloc((size_t)(bloques * block_size));
 711 |     if (buf == NULL)
 712 |         return -1;
 713 | 
 714 |     if (lseek(fd, direccion_bloque(gdt_bloque, block_size), SEEK_SET) < 0 ||
 715 |         read(fd, buf, (size_t)(bloques * block_size)) != (ssize_t)(bloques * block_size)) {
 716 |         free(buf);
 717 |         return -1;
 718 |     }
 719 | 
 720 |     printf("\n--- DIRECCIONES DE SECCIONES ---\n");
 721 |     printf("Boot block            : byte 0 - %u\n", block_size - 1);
 722 |     printf("Superbloque           : byte %u - %u\n",
 723 |            EXT4_SUPERBLOCK_OFFSET, EXT4_SUPERBLOCK_OFFSET + SUPERBLOQUE_BYTES - 1);
 724 |     printf("GDT                   : bloque %llu (byte %llu), %u bytes/descriptor, %u grupos\n",
 725 |            (unsigned long long)gdt_bloque,
 726 |            (unsigned long long)(gdt_bloque * block_size), desc, grupos);
 727 | 
 728 |     for (i = 0; i < grupos; i++) {
 729 |         const uint8_t *d = buf + (size_t)i * desc;
 730 |         uint64_t bitmap_bloques = le32(d);
 731 |         uint64_t bitmap_inodos = le32(d + 4);
 732 |         uint64_t tabla_inodos = le32(d + 8);
 733 |         uint64_t primero = le32(sb + 0x14) + (uint64_t)i * le32(sb + 0x20);
 734 |         uint64_t fin = primero + le32(sb + 0x20) - 1;
 735 |         uint64_t total = (uint64_t)le32(sb + 0x04) |
 736 |                          ((uint64_t)le32(sb + 0x150) << 32);
 737 |         uint64_t datos;
 738 | 
 739 |         if (desc == 64) {
 740 |             bitmap_bloques |= (uint64_t)le32(d + 0x20) << 32;
 741 |             bitmap_inodos |= (uint64_t)le32(d + 0x24) << 32;
 742 |             tabla_inodos |= (uint64_t)le32(d + 0x28) << 32;
 743 |         }
 744 |         /* Los datos empiezan justo despues de la tabla de inodos del grupo */
 745 |         datos = tabla_inodos + bloques_tabla_inodos(sb, i);
 746 |         if (fin >= total)
 747 |             fin = total - 1;
 748 |         if (datos > fin)
 749 |             datos = fin;
 750 | 
 751 |         printf("  Grupo %-3u: block bitmap=%llu, inode bitmap=%llu, inode table=%llu, "
 752 |                "data blocks=%llu..%llu\n",
 753 |                i, (unsigned long long)bitmap_bloques, (unsigned long long)bitmap_inodos,
 754 |                (unsigned long long)tabla_inodos, (unsigned long long)datos,
 755 |                (unsigned long long)fin);
 756 |     }
 757 | 
 758 |     *tabla = buf;
 759 |     return 0;
 760 | }
 761 | 
 762 | /* Direccion en disco del inodo solicitado */
 763 | static uint64_t direccion_inodo(const uint8_t sb[SUPERBLOQUE_BYTES],
 764 |                                 const uint8_t *desc, unsigned desc_size,
 765 |                                 uint32_t ino) {
 766 |     uint32_t por_grupo = le32(sb + 0x28);
 767 |     uint32_t grupo = (ino - 1) / por_grupo;
 768 |     uint32_t indice = (ino - 1) % por_grupo;
 769 |     uint32_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
 770 |     uint32_t block_size = 1024U << le32(sb + 0x18);
 771 |     uint64_t tabla = le32(desc + (size_t)grupo * desc_size + 8);
 772 |     uint64_t desplazamiento = (uint64_t)indice * inode_size;
 773 |     uint64_t bloque = tabla + desplazamiento / block_size;
 774 | 
 775 |     (void)desc_size;
 776 |     return bloque * block_size + desplazamiento % block_size;
 777 | }
 778 | 
 779 | /* Lee el inodo raiz en un buffer de 256 bytes */
 780 | static int leer_inodo(int fd, const uint8_t sb[SUPERBLOQUE_BYTES],
 781 |                       const uint8_t *gdt, unsigned desc_size,
 782 |                       uint32_t ino, uint8_t inodo[256]) {
 783 |     uint32_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
 784 |     uint64_t offset = direccion_inodo(sb, gdt, desc_size, ino);
 785 | 
 786 |     if (inode_size > 256)
 787 |         inode_size = 256;
 788 |     if (lseek(fd, (off_t)offset, SEEK_SET) < 0)
 789 |         return -1;
 790 |     if (read(fd, inodo, inode_size) != (ssize_t)inode_size)
 791 |         return -1;
 792 |     return 0;
 793 | }
 794 | 
 795 | /* Recorre un nodo del arbol de extents y acumula bloques fisicos */
 796 | static void recorrer_extents(int fd, const uint8_t *nodo, unsigned block_size,
 797 |                              uint32_t *salida, int *n, int max) {
 798 |     uint16_t magic = le16(nodo);
 799 |     uint16_t entradas = le16(nodo + 2);
 800 |     uint16_t profundidad = le16(nodo + 6);
 801 |     uint16_t max_entradas = (uint16_t)((block_size - 12U) / 12U);
 802 |     uint16_t i, j;
 803 | 
 804 |     if (magic != 0xF30A || entradas > max_entradas || *n >= max)
 805 |         return;
 806 | 
 807 |     for (i = 0; i < entradas && *n < max; i++) {
 808 |         const uint8_t *e = nodo + 12 + (size_t)i * 12;
 809 |         uint16_t longitud;
 810 | 
 811 |         if (profundidad == 0) {
 812 |             uint64_t inicio = (uint64_t)le32(e + 8) | ((uint64_t)le16(e + 6) << 32);
 813 |             longitud = le16(e + 4);
 814 |             if (longitud > 32768)
 815 |                 longitud -= 32768; /* extent inicializado */
 816 |             for (j = 0; j < longitud && *n < max; j++)
 817 |                 salida[(*n)++] = (uint32_t)(inicio + j);
 818 |         } else {
 819 |             uint64_t hoja = (uint64_t)le32(e + 4) | ((uint64_t)le16(e + 8) << 32);
 820 |             uint8_t buf[4096];
 821 |             if (block_size > sizeof(buf))
 822 |                 continue;
 823 |             if (leer_bloque(fd, hoja, block_size, buf) != 0)
 824 |                 continue;
 825 |             recorrer_extents(fd, buf, block_size, salida, n, max);
 826 |         }
 827 |     }
 828 | }
 829 | 
 830 | /* Agrega bloques de una tabla indirecta de punteros */
 831 | static void agregar_indirectos(int fd, uint32_t bloque_indirecto, unsigned block_size,
 832 |                                uint32_t *salida, int *n, int max) {
 833 |     uint8_t buf[4096];
 834 |     uint32_t i;
 835 | 
 836 |     if (bloque_indirecto == 0 || block_size > sizeof(buf) || *n >= max)
 837 |         return;
 838 |     if (leer_bloque(fd, bloque_indirecto, block_size, buf) != 0)
 839 |         return;
 840 |     for (i = 0; i < block_size / 4 && *n < max; i++) {
 841 |         uint32_t ptr = le32(buf + (size_t)i * 4);
 842 |         if (ptr != 0)
 843 |             salida[(*n)++] = ptr;
 844 |     }
 845 | }
 846 | 
 847 | /* Resuelve todos los bloques de datos del inodo (extents o directos) */
 848 | static int resolver_bloques(int fd, const uint8_t sb[SUPERBLOQUE_BYTES],
 849 |                             const uint8_t inodo[256], unsigned block_size,
 850 |                             uint32_t *salida, int max) {
 851 |     uint32_t flags = le32(inodo + 0x20);
 852 |     int n = 0;
 853 |     int i;
 854 | 
 855 |     if (flags & EXT4_EXTENTS_FL) {
 856 |         recorrer_extents(fd, inodo + 0x28, block_size, salida, &n, max);
 857 |         return n;
 858 |     }
 859 | 
 860 |     for (i = 0; i < 12 && n < max; i++) {
 861 |         uint32_t ptr = le32(inodo + 0x28 + (size_t)i * 4);
 862 |         if (ptr != 0)
 863 |             salida[n++] = ptr;
 864 |     }
 865 |     if (n < max)
 866 |         agregar_indirectos(fd, le32(inodo + 0x28 + 12 * 4), block_size, salida, &n, max);
 867 |     if (n < max) {
 868 |         uint8_t buf[4096];
 869 |         uint32_t doble = le32(inodo + 0x28 + 13 * 4);
 870 |         uint32_t k;
 871 |         if (doble != 0 && block_size <= sizeof(buf) &&
 872 |             leer_bloque(fd, doble, block_size, buf) == 0) {
 873 |             for (k = 0; k < block_size / 4 && n < max; k++)
 874 |                 agregar_indirectos(fd, le32(buf + (size_t)k * 4), block_size, salida, &n, max);
 875 |         }
 876 |     }
 877 |     (void)sb;
 878 |     return n;
 879 | }
 880 | 
 881 | /* Nombre deltipo de entrada de directorio */
 882 | static const char *nombre_tipo(uint8_t tipo) {
 883 |     switch (tipo) {
 884 |         case 1: return "file";
 885 |         case 2: return "dir";
 886 |         case 3: return "chrdev";
 887 |         case 4: return "blkdev";
 888 |         case 5: return "fifo";
 889 |         case 6: return "sock";
 890 |         case 7: return "symlink";
 891 |         default: return "unknown";
 892 |     }
 893 | }
 894 | 
 895 | /* Recorre TODOS los bloques del directorio raiz sin opendir/readdir */
 896 | static void imprimir_directorio(int fd, unsigned block_size,
 897 |                                 const uint32_t *bloques, int total) {
 898 |     uint8_t buf[4096];
 899 |     int b;
 900 | 
 901 |     printf("\n--- CONTENIDO DEL DIRECTORIO RAIZ ---\n");
 902 |     printf("%-10s %-9s %-9s %-9s %s\n", "Inodo", "RecLen", "NameLen", "Tipo", "Nombre");
 903 |     printf("------------------------------------------------------------\n");
 904 | 
 905 |     for (b = 0; b < total; b++) {
 906 |         uint32_t pos = 0;
 907 | 
 908 |         if (block_size > sizeof(buf) || leer_bloque(fd, bloques[b], block_size, buf) != 0) {
 909 |             printf("[!] No se pudo leer el bloque %u\n", bloques[b]);
 910 |             continue;
 911 |         }
 912 | 
 913 |         while ((size_t)pos + 8 <= block_size) {
 914 |             uint32_t ino = le32(buf + pos);
 915 |             uint16_t rec_len = le16(buf + pos + 4);
 916 |             uint8_t name_len = buf[pos + 6];
 917 |             uint8_t tipo = buf[pos + 7];
 918 |             char nombre[EXT2_NAME_LEN + 1];
 919 |             uint16_t copia;
 920 | 
 921 |             if (rec_len < 8 || (size_t)pos + rec_len > block_size)
 922 |                 break;
 923 | 
 924 |             if (ino != 0) {
 925 |                 copia = name_len;
 926 |                 if (copia > EXT2_NAME_LEN)
 927 |                     copia = EXT2_NAME_LEN;
 928 |                 memcpy(nombre, buf + pos + 8, copia);
 929 |                 nombre[copia] = '\0';
 930 |                 printf("%-10u %-9u %-9u %-9s %s\n", ino, rec_len, name_len,
 931 |                        nombre_tipo(tipo), nombre);
 932 |             }
 933 |             pos += rec_len;
 934 |         }
 935 |     }
 936 |     printf("------------------------------------------------------------\n");
 937 |     printf("Bloques de directorio recorridos: %d\n", total);
 938 | }
 939 | 
 940 | int main(int argc, char *argv[]) {
 941 |     const char *device;
 942 |     struct stat st;
 943 |     uint8_t sb[SUPERBLOQUE_BYTES];
 944 |     uint8_t *gdt = NULL;
 945 |     uint8_t inodo[256];
 946 |     uint32_t bloques[MAX_BLOQUES_DIR];
 947 |     unsigned block_size, desc_size, grupos;
 948 |     int fd, total;
 949 |     uint64_t offset_inodo;
 950 | 
 951 |     if (argc < 2) {
 952 |         fprintf(stderr, "Uso: %s <unidad_ext4>\n", argv[0]);
 953 |         fprintf(stderr, "Ejemplo: sudo %s /dev/nvme0n1p1\n", argv[0]);
 954 |         return 1;
 955 |     }
 956 |     device = argv[1];
 957 | 
 958 |     if (stat(device, &st) != 0) {
 959 |         perror("Error al consultar la unidad");
 960 |         return 1;
 961 |     }
 962 |     if (!S_ISBLK(st.st_mode)) {
 963 |         fprintf(stderr, "Error: %s no es una unidad de bloque real.\n", device);
 964 |         fprintf(stderr, "Este programa solo acepta la unidad ext4 real, no imagenes.\n");
 965 |         return 1;
 966 |     }
 967 | 
 968 |     fd = open(device, O_RDONLY);
 969 |     if (fd < 0) {
 970 |         perror("Error al abrir el dispositivo (asegurate de ejecutar con sudo/permisos)");
 971 |         return 1;
 972 |     }
 973 | 
 974 |     if (leer_superbloque(fd, sb) != 0) {
 975 |         fprintf(stderr, "Error: no es ext2/ext3/ext4 (magic: 0x%X)\n", le16(sb + 0x38));
 976 |         close(fd);
 977 |         return 1;
 978 |     }
 979 | 
 980 |     block_size = tamano_bloque(sb);
 981 |     imprimir_superbloque(sb, block_size);
 982 |     imprimir_dump_superbloque(sb);
 983 | 
 984 |     if (leer_gdt(fd, sb, block_size, &gdt, &grupos, &desc_size) != 0) {
 985 |         perror("Error al leer la tabla de descriptores de grupo");
 986 |         close(fd);
 987 |         return 1;
 988 |     }
 989 | 
 990 |     offset_inodo = direccion_inodo(sb, gdt, desc_size, EXT2_ROOT_INO);
 991 |     printf("\nInodo raiz (%u): byte %llu\n", EXT2_ROOT_INO,
 992 |            (unsigned long long)offset_inodo);
 993 | 
 994 |     if (leer_inodo(fd, sb, gdt, desc_size, EXT2_ROOT_INO, inodo) != 0) {
 995 |         perror("Error al leer el inodo raiz");
 996 |         free(gdt);
 997 |         close(fd);
 998 |         return 1;
 999 |     }
1000 | 
1001 |     printf("Tamano del directorio raiz: %u bytes\n", le32(inodo + 4));
1002 |     printf("Flags del inodo raiz      : 0x%X (extents=%s)\n", le32(inodo + 0x20),
1003 |            (le32(inodo + 0x20) & EXT4_EXTENTS_FL) ? "si" : "no");
1004 | 
1005 |     total = resolver_bloques(fd, sb, inodo, block_size, bloques, MAX_BLOQUES_DIR);
1006 |     if (total <= 0) {
1007 |         printf("El directorio raiz no tiene bloques de datos legibles.\n");
1008 |     } else {
1009 |         printf("Bloques de datos del directorio raiz: %d\n", total);
1010 |         imprimir_directorio(fd, block_size, bloques, total);
1011 |     }
1012 | 
1013 |     free(gdt);
1014 |     close(fd);
1015 |     return 0;
1016 | }

```

## 2. Funciones propias

Se describen las cuarenta funciones definidas en el archivo, en orden de aparición. El número de línea es el de la declaración en `program-5.c`.

#### `le16()`
- Línea: 191.
- Línea: 191.
- Propósito: decodificar un entero de 16 bits almacenado en little-endian a partir de un buffer de bytes.
- Parámetros: `const uint8_t *p`, puntero al byte de menor peso.
- Retorno: `uint16_t` igual a `p[0] | (p[1] << 8)`.
- Papel concreto: interpretar todos los campos de 16 bits en disco (magic, tamaños, desplazamientos altos de extents, `rec_len`, etc.) sin depender del orden de bytes de la máquina host.

#### `le32()`
- Línea: 195.
- Línea: 195.
- Propósito: decodificar un entero de 32 bits little-endian desde cuatro bytes consecutivos.
- Parámetros: `const uint8_t *p`, puntero al byte de menor peso.
- Retorno: `uint32_t` con la combinación de los cuatro bytes desplazados 0, 8, 16 y 24 bits.
- Papel concreto: leer contadores del superbloque, punteros de la GDT, números de bloque físico de los extents y el campo `inode` de cada entrada de directorio.

#### `le64()`
- Línea: 200.
Propósito: decodificar un entero de 64 bits little-endian desde ocho bytes consecutivos.
Parámetros: `const uint8_t *p`, puntero al byte de menor peso.
Retorno: `uint64_t`, `le32(p) | ((uint64_t)le32(p + 4) << 32)`.
Papel concreto: leer `s_mmp_block`, `s_kbytes_written`, `s_snapshot_r_blocks_count`, `s_first_error_block` y `s_last_error_block`.

#### `campo_u8()`
- Línea: 274.
Propósito: imprimir un campo de 8 bits con nombre y offset.
Parámetros: `const char *nombre`, `unsigned off`, `uint8_t valor`.
Retorno: `void`.
Papel concreto: campos como `s_prealloc_blocks`, `s_encryption_level` o los bytes `hi` de `0x274`–`0x27B`.

#### `campo_u16()`
- Línea: 278.
Propósito: imprimir un campo de 16 bits con nombre y offset.
Parámetros: `const char *nombre`, `unsigned off`, `uint16_t valor`.
Retorno: `void`.
Papel concreto: `s_mnt_count`, `s_inode_size`, `s_desc_size`, `s_encoding`, etc.

#### `campo_i16()`
- Línea: 282.
Propósito: imprimir un campo con signo de 16 bits con nombre y offset.
Parámetros: `const char *nombre`, `unsigned off`, `int16_t valor`.
Retorno: `void`.
Papel concreto: `s_max_mnt_count`, que admite `-1`.

#### `campo_u32()`
- Línea: 286.
Propósito: imprimir un campo de 32 bits con nombre y offset.
Parámetros: `const char *nombre`, `unsigned off`, `uint32_t valor`.
Retorno: `void`.
Papel concreto: la mayoría de los contadores y punteros del superbloque.

#### `campo_u64()`
- Línea: 290.
Propósito: imprimir un campo de 64 bits con nombre y offset.
Parámetros: `const char *nombre`, `unsigned off`, `uint64_t valor`.
Retorno: `void`.
Papel concreto: campos leídos con `le64()`: MMP, escrituras acumuladas, snapshot y bloques de error.

#### `campo_texto()`
- Línea: 294.
Propósito: imprimir un campo de texto del superbloque sin suponer terminador `'\0'`.
Parámetros: `const char *nombre`, `unsigned off`, `const uint8_t *campo`, `size_t n`.
Retorno: `void`.
Papel concreto: sustituye a `imprimir_campo16()` y sirve para longitudes 16, 32 y 64 (`s_volume_name`, `s_last_mounted`, `s_mount_opts`, funciones de error).

#### `campo_hex()`
- Línea: 307.
Propósito: imprimir un arreglo de bytes en hexadecimal separado por espacios.
Parámetros: `const char *nombre`, `unsigned off`, `const uint8_t *p`, `unsigned n`.
Retorno: `void`.
Papel concreto: `s_journal_uuid`, `s_encrypt_algos` y `s_encrypt_pw_salt`.

#### `campo_hex32()`
- Línea: 316.
Propósito: imprimir un arreglo de enteros de 32 bits en hexadecimal.
Parámetros: `const char *nombre`, `unsigned off`, `const uint8_t *p`, `unsigned n`.
Retorno: `void`.
Papel concreto: `s_hash_seed[4]`, `s_jnl_blocks[17]` y `s_backup_bgs[2]`.

#### `campo_tiempo()`
- Línea: 325.
Propósito: imprimir un campo de tiempo como epoch y fecha UTC legible.
Parámetros: `const char *nombre`, `unsigned off`, `uint64_t epoch`.
Retorno: `void`.
Papel concreto: usa `gmtime()` y `strftime("%Y-%m-%d %H:%M:%S")`; combina los bytes `hi` de `0x274`–`0x279` con los timestamps de 32 bits.

#### `campo_flags()`
- Línea: 337.
Propósito: decodificar una máscara de características bit a bit.
Parámetros: `const char *nombre`, `unsigned off`, `uint32_t valor`, `const struct flag_info *tabla`, `size_t n`.
Retorno: `void`.
Papel concreto: imprime el valor en hexadecimal y los nombres de los bits activos; los bits desconocidos se muestran como `0xX`.

#### `direccion_bloque()`
- Línea: 358.
- Línea: 358.
- Propósito: convertir un número de bloque del sistema de archivos en un offset de bytes del dispositivo.
- Parámetros: `uint64_t bloque` (número lógico de bloque) y `unsigned block_size` (tamaño de bloque en bytes).
- Retorno: `off_t` con el producto `bloque * block_size`, calculado en 64 bits.
- Papel concreto: preparar los argumentos de `lseek` en `leer_bloque()` y `leer_gdt()`; evita el desbordamiento de `int` en imágenes grandes.

#### `leer_bloque()`
- Línea: 363.
- Línea: 363.
- Propósito: leer un bloque completo del dispositivo en un buffer ya reservado.
- Parámetros: `int fd` (descriptor), `uint64_t bloque`, `unsigned block_size` y `uint8_t *buf` (buffer de salida).
- Retorno: `int`, `0` si la lectura fue completa y `-1` si falló `lseek` o `read`.
- Papel concreto: primitiva de lectura compartida por el recorrido recursivo de extents, los punteros indirectos, la tabla indirecta doble y el barrido del directorio. El buffer local de 4096 bytes de sus llamadores impone `block_size <= 4096`.

#### `leer_superbloque()`
- Línea: 372.
- Línea: 372.
- Propósito: leer los 1024 bytes crudos del superbloque desde el byte 1024 y comprobar su firma.
- Parámetros: `int fd` y `uint8_t sb[SUPERBLOQUE_BYTES]` (buffer de 1024 bytes).
- Retorno: `int`, `0` si es válido, `-1` si falla la E/S y `-2` si el magic no es `EXT2_SUPER_MAGIC`.
- Papel concreto: fija la base de todos los offsets posteriores; el programa interpreta los campos con `le16`/`le32` en lugar de usar `struct ext2_super_block`, porque así puede atender también la parte alta de 64 bits.

#### `tamano_bloque()`
- Línea: 382.
- Línea: 382.
- Propósito: obtener el tamaño de bloque a partir del logaritmo guardado en el superbloque.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `unsigned` con `1024U << le32(sb + 0x18)`.
- Papel concreto: produce el `block_size` que usan `imprimir_superbloque()`, `leer_gdt()`, `leer_inodo()`, `resolver_bloques()` e `imprimir_directorio()`; en la imagen verificada `s_log_block_size = 0`, luego 1024 bytes.

#### `imprimir_uuid()`
- Línea: 387.
- Línea: 387.
- Propósito: formatear los 16 bytes del UUID como texto hexadecimal con guiones.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]` (el UUID está en `sb + 0x68`).
- Retorno: `void`; escribe en `stdout`.
- Papel concreto: muestra los grupos 4-2-2-2-6 bytes con `printf("%02x")` y `putchar('-')`, terminando con una nueva línea.

#### `nombre_estado()`
- Línea: 403.
Propósito: traducir `s_state` a texto.
Parámetros: `uint16_t v`.
Retorno: `const char *`, `ERROR_FS`, `VALID_FS, limpio` o `desconocido`.
Papel concreto: usado por `imprimir_superbloque()` en el offset `0x3A`.

#### `nombre_error()`
- Línea: 411.
Propósito: traducir `s_errors` a texto.
Parámetros: `uint16_t v`.
Retorno: `const char *`, `CONTINUE`, `REMOUNT_RO`, `PANIC` o `desconocido`.
Papel concreto: usado en el offset `0x3C`.

#### `nombre_os()`
- Línea: 420.
Propósito: traducir `s_creator_os` a texto.
Parámetros: `uint32_t v`.
Retorno: `const char *`, `Linux`, `HURD`, `MASIX`, `FreeBSD`, `Lites` o `desconocido`.
Papel concreto: usado en el offset `0x48`.

#### `nombre_revision()`
- Línea: 431.
Propósito: traducir `s_rev_level` a texto.
Parámetros: `uint32_t v`.
Retorno: `const char *`, `GOOD_OLD_REV`, `DYNAMIC_REV` o `desconocido`.
Papel concreto: usado en el offset `0x4C`.

#### `nombre_hash()`
- Línea: 439.
Propósito: traducir `s_def_hash_version` a texto.
Parámetros: `uint8_t v`.
Retorno: `const char *`, `legacy`, `half_md4`, `tea`, `siphash` o `desconocido`.
Papel concreto: usado en el offset `0xFC`.

#### `nombre_checksum()`
- Línea: 449.
Propósito: traducir `s_checksum_type` a texto.
Parámetros: `uint8_t v`.
Retorno: `const char *`, `ninguno`, `crc32c` o `desconocido`.
Papel concreto: usado en el offset `0x175`.

#### `campo_reservado()`
- Línea: 458.
Propósito: resumir el arreglo `s_reserved[94]` (94 enteros de 32 bits).
Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
Retorno: `void`.
Papel concreto: cuenta las palabras no nulas y muestra hasta ocho valores; el contenido íntegro queda en el volcado hexadecimal.

#### `imprimir_superbloque()`
- Línea: 483.
Propósito: imprimir TODOS los campos del superbloque, agrupados por rango de offset.
Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned block_size`.
Retorno: `void`.
Papel concreto: cinco secciones (`0x000-0x04F`, `0x054-0x0FF`, `0x100-0x1FF`, `0x200-0x2FF`, `0x284-0x3FF`) cubren los ~100 campos de `struct ext2_super_block`, incluidos contadores de 64 bits, máscaras de características decodificadas, tiempos en UTC, journal, cuotas, cifrado, errores, reservado y checksum.
- Campos emitidos:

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
- Línea: 636.
Propósito: volcar los 1024 bytes completos del superbloque.
Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
Retorno: `void`.
Papel concreto: 64 líneas con `offset`, 16 bytes en hexadecimal y su representación ASCII, de modo que también se vean los bytes de relleno.

#### `numero_grupos()`
- Línea: 656.
- Línea: 656.
- Propósito: calcular cuántos descriptores de grupo existen.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `unsigned` con `ceil((bloques - s_first_data_block) / s_blocks_per_group)`, o `1` si `s_blocks_per_group` es cero.
- Papel concreto: dimensiona la asignación y el bucle de `leer_gdt()`; `bloques` incluye los 32 bits altos de `+0x150`.

#### `tamano_descriptor()`
- Línea: 667.
- Línea: 667.
- Propósito: decidir el tamaño de cada entrada de la GDT.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `unsigned`, el valor de `s_desc_size` (`+0xFE`) si la característica `64BIT` está activa y el valor es al menos 32; en caso contrario `DESC_SIZE_LEGACY` (32).
- Papel concreto: entrega el `stride` con el que `leer_gdt()` recorre los descriptores y con el que `direccion_inodo()` indexa la tabla.

#### `direccion_gdt()`
- Línea: 675.
- Línea: 675.
- Propósito: localizar el bloque donde comienza la tabla de descriptores de grupo.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `uint64_t` con `le32(sb + 0x14) + 1`, es decir, `s_first_data_block + 1` **en unidades de bloque**, no en bytes.
- Papel concreto: `leer_gdt()` convierte este número a bytes mediante `direccion_bloque()` antes de `lseek`; con bloques de 1 KiB y `s_first_data_block = 1` la GDT queda en el bloque 2 (byte 2048).

#### `bloques_tabla_inodos()`
- Línea: 680.
- Línea: 680.
- Propósito: calcular cuántos bloques ocupa la tabla de inodos de un grupo.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned grupo`.
- Retorno: `uint64_t` con `(inodos * inode_size + block_size - 1) / block_size`, ajustando `inodos` si es el último grupo.
- Papel concreto: permite estimar el primer data block de cada grupo como `bg_inode_table + bloques_tabla_inodos()`.

#### `leer_gdt()`
- Línea: 696.
- Línea: 696.
- Propósito: leer la GDT completa y mostrar la dirección de cada sección de cada grupo.
- Parámetros: `int fd`, `const uint8_t sb[SUPERBLOQUE_BYTES]`, `unsigned block_size`, `uint8_t **tabla` (salida del buffer), `unsigned *num_grupos` y `unsigned *desc_size`.
- Retorno: `int`, `0` si se leyó todo y `-1` si falló `malloc`, `lseek` o `read`.
- Papel concreto: reserva `grupos * desc_size` redondeado a bloques completos, imprime boot block (bytes `0 .. block_size-1`), superbloque (bytes `1024 .. 2047`) y GDT (bloque y byte de inicio), y para cada grupo imprime block bitmap, inode bitmap, inode table y el rango de data blocks. Con descriptores de 64 bytes combina los campos altos `+0x20`, `+0x24` y `+0x28` (`bg_block_bitmap_hi`, `bg_inode_bitmap_hi`, `bg_inode_table_hi`) con los bajos `+0x00`, `+0x04` y `+0x08`.

#### `direccion_inodo()`
- Línea: 763.
- Línea: 763.
- Propósito: convertir un número de inodo en un offset de bytes dentro del dispositivo.
- Parámetros: `sb`, `const uint8_t *desc` (GDT completa), `unsigned desc_size` y `uint32_t ino`.
- Retorno: `uint64_t` con el offset en bytes del inodo.
- Papel concreto: aplica `grupo = (ino - 1) / s_inodes_per_group` e `indice = (ino - 1) % s_inodes_per_group`, toma `bg_inode_table` del descriptor (`desc + grupo * desc_size + 8`) y calcula `tabla * block_size + indice * inode_size` descomponiendo el desplazamiento en bloque entero y resto.

#### `leer_inodo()`
- Línea: 780.
- Línea: 780.
- Propósito: leer un inodo desde su offset en disco.
- Parámetros: `int fd`, `sb`, `const uint8_t *gdt`, `unsigned desc_size`, `uint32_t ino` y `uint8_t inodo[256]` (buffer de salida).
- Retorno: `int`, `0` si se leyó y `-1` si falló la E/S.
- Papel concreto: obtiene el offset con `direccion_inodo()`, limita `inode_size` a 256 bytes y hace `lseek` + `read` del inodo; se usa para el inodo raíz 2.

#### `recorrer_extents()`
- Línea: 796.
- Línea: 796.
- Propósito: recorrer recursivamente el árbol de extents y acumular bloques físicos.
- Parámetros: `int fd`, `const uint8_t *nodo` (nodo actual de 12 bytes de cabecera más entradas), `unsigned block_size`, `uint32_t *salida`, `int *n` (contador acumulado) e `int max` (tope de `salida`).
- Retorno: `void`; actualiza `salida` y `*n` por referencia.
- Papel concreto: valida la firma `0xF30A` y que `eh_entries` no exceda `(block_size - 12) / 12`; para cada entrada de 12 bytes en `nodo + 12 + i * 12`, si `eh_depth == 0` toma `ee_start_lo` (`+8`) con `ee_start_hi` (`+6`) como parte alta de 48 bits, ajusta `ee_len` restando 32768 cuando está activo el bit de extent inicializado y agrega cada bloque del rango; si la profundidad es mayor, interpreta `ei_leaf_lo`/`ei_leaf_hi` (`+4`/`+8`) como el bloque del nodo hijo, lo lee con `leer_bloque()` y se llama a sí misma. El buffer local de 4096 bytes descarta bloques mayores.

#### `agregar_indirectos()`
- Línea: 831.
- Línea: 831.
- Propósito: incorporar a la lista los punteros de una tabla indirecta simple.
- Parámetros: `int fd`, `uint32_t bloque_indirecto`, `unsigned block_size`, `uint32_t *salida`, `int *n` e `int max`.
- Retorno: `void`.
- Papel concreto: si el bloque no es cero, lo lee con `leer_bloque()` y agrega cada puntero de 4 bytes distinto de cero, hasta `block_size / 4` entradas o el tope `max`. Es el respaldo para inodos sin extents.

#### `resolver_bloques()`
- Línea: 848.
- Línea: 848.
- Propósito: obtener la lista completa de bloques de datos de un inodo.
- Parámetros: `int fd`, `const uint8_t sb[SUPERBLOQUE_BYTES]`, `const uint8_t inodo[256]`, `unsigned block_size`, `uint32_t *salida` e `int max`.
- Retorno: `int` con la cantidad de bloques resueltos.
- Papel concreto: si `i_flags` (`inodo + 0x20`) tiene `EXT4_EXTENTS_FL`, delega en `recorrer_extents()` sobre `i_block` (`inodo + 0x28`); en caso contrario agrega los 12 punteros directos `i_block[0..11]`, el indirecto simple `i_block[12]` y, leyendo la tabla de `i_block[13]`, cada indirecto doble mediante `agregar_indirectos()`.

#### `nombre_tipo()`
- Línea: 882.
- Línea: 882.
- Propósito: traducir el byte `file_type` de una entrada de directorio a texto.
- Parámetros: `uint8_t tipo`, valor leído del byte `+7` de la entrada.
- Retorno: `const char *` con `file`, `dir`, `chrdev`, `blkdev`, `fifo`, `sock`, `symlink` o `unknown` para el resto.
- Papel concreto: completa la columna `Tipo` de la tabla impresa por `imprimir_directorio()`.

#### `imprimir_directorio()`
- Línea: 896.
- Línea: 896.
- Propósito: recorrer todos los bloques del directorio y mostrar sus entradas sin `opendir()`/`readdir()`.
- Parámetros: `int fd`, `unsigned block_size`, `const uint32_t *bloques` (lista resuelta) e `int total` (número de bloques).
- Retorno: `void`.
- Papel concreto: para cada bloque lo lee en `uint8_t buf[4096]` e itera con `pos`; en `buf + pos` lee `inode = le32(+0)`, `rec_len = le16(+4)`, `name_len = buf[pos + 6]` (un solo byte) y `file_type = buf[pos + 7]`; valida `rec_len >= 8` y `pos + rec_len <= block_size`; si `inode != 0`, copia `name_len` bytes desde `pos + 8` (limitados a `EXT2_NAME_LEN`) y finaliza la cadena antes de imprimir inodo, `rec_len`, `name_len`, tipo y nombre. Al terminar informa cuántos bloques se recorrieron.

#### `main()`
- Línea: 940.
- Línea: 940.
- Propósito: validar la entrada, abrir el dispositivo y coordinar toda la lectura.
- Parámetros: `int argc` y `char *argv[]`, con la ruta de la unidad en `argv[1]`.
- Retorno: `int`, `0` si termina correctamente y `1` ante cualquier error de argumento, validación o E/S.
Papel concreto: valida que el argumento sea una unidad de bloque, abre en solo lectura, imprime el superbloque y su volcado, localiza la GDT y el inodo raíz, resuelve sus bloques y recorre el directorio.
