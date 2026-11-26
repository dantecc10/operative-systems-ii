# Programa 5 — Código y referencia de funciones

El código mostrado es copia exacta de `programs/program-5.c` (509 líneas).

## 1. Código completo

```c
   1 | #include <stdio.h>
   2 | #include <stdlib.h>
   3 | #include <stdint.h>
   4 | #include <string.h>
   5 | #include <fcntl.h>
   6 | #include <unistd.h>
   7 | #include <sys/stat.h>
   8 | #include <ext2fs/ext2_fs.h>
   9 | 
  10 | /* Constantes de ext4 que no estan en ext2_fs.h */
  11 | #ifndef EXT4_FEATURE_INCOMPAT_64BIT
  12 | #define EXT4_FEATURE_INCOMPAT_64BIT 0x00000080U
  13 | #endif
  14 | #ifndef EXT4_FEATURE_INCOMPAT_EXTENTS
  15 | #define EXT4_FEATURE_INCOMPAT_EXTENTS 0x00000040U
  16 | #endif
  17 | #ifndef EXT4_EXTENTS_FL
  18 | #define EXT4_EXTENTS_FL 0x00080000U
  19 | #endif
  20 | #ifndef EXT2_ROOT_INO
  21 | #define EXT2_ROOT_INO 2U
  22 | #endif
  23 | 
  24 | #define EXT4_SUPERBLOCK_OFFSET 1024U
  25 | #define SUPERBLOQUE_BYTES 1024U
  26 | #define DESC_SIZE_LEGACY 32U
  27 | #define MAX_BLOQUES_DIR 4096
  28 | #define MAX_EXTENTS 4096
  29 | #define TIPO_DESCONOCIDO 0
  30 | 
  31 | /* Descodificacion explicita little-endian (x86_64) */
  32 | static uint16_t le16(const uint8_t *p) {
  33 |     return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
  34 | }
  35 | 
  36 | static uint32_t le32(const uint8_t *p) {
  37 |     return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
  38 |            ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
  39 | }
  40 | 
  41 | /* Direccion de un bloque en bytes */
  42 | static off_t direccion_bloque(uint64_t bloque, unsigned block_size) {
  43 |     return (off_t)(bloque * (uint64_t)block_size);
  44 | }
  45 | 
  46 | /* Lee un bloque completo en el buffer (block_size <= 4096 en este programa) */
  47 | static int leer_bloque(int fd, uint64_t bloque, unsigned block_size, uint8_t *buf) {
  48 |     if (lseek(fd, direccion_bloque(bloque, block_size), SEEK_SET) < 0)
  49 |         return -1;
  50 |     if (read(fd, buf, block_size) != (ssize_t)block_size)
  51 |         return -1;
  52 |     return 0;
  53 | }
  54 | 
  55 | /* Lee el superbloque desde el byte 1024 y valida el magic */
  56 | static int leer_superbloque(int fd, uint8_t sb[SUPERBLOQUE_BYTES]) {
  57 |     if (lseek(fd, EXT4_SUPERBLOCK_OFFSET, SEEK_SET) < 0)
  58 |         return -1;
  59 |     if (read(fd, sb, SUPERBLOQUE_BYTES) != (ssize_t)SUPERBLOQUE_BYTES)
  60 |         return -1;
  61 |     if (le16(sb + 0x38) != EXT2_SUPER_MAGIC)
  62 |         return -2;
  63 |     return 0;
  64 | }
  65 | 
  66 | static unsigned tamano_bloque(const uint8_t sb[SUPERBLOQUE_BYTES]) {
  67 |     return 1024U << le32(sb + 0x18);
  68 | }
  69 | 
  70 | /* UUID en texto: 4-2-2-2-6 bytes en hexadecimal */
  71 | static void imprimir_uuid(const uint8_t sb[SUPERBLOQUE_BYTES]) {
  72 |     static const unsigned grupos[5] = { 4, 2, 2, 2, 6 };
  73 |     unsigned desplazamiento = 0;
  74 |     unsigned i, j;
  75 | 
  76 |     for (i = 0; i < 5; i++) {
  77 |         if (i > 0)
  78 |             putchar('-');
  79 |         for (j = 0; j < grupos[i]; j++)
  80 |             printf("%02x", sb[0x68 + desplazamiento + j]);
  81 |         desplazamiento += grupos[i];
  82 |     }
  83 |     putchar('\n');
  84 | }
  85 | 
  86 | /* Imprime un campo de 16 bytes como cadena, sin suponer terminador */
  87 | static void imprimir_campo16(const uint8_t *campo) {
  88 |     char texto[17];
  89 |     size_t n = 0;
  90 | 
  91 |     while (n < 16 && campo[n] != '\0')
  92 |         n++;
  93 |     memcpy(texto, campo, n);
  94 |     texto[n] = '\0';
  95 |     printf("%s\n", texto);
  96 | }
  97 | 
  98 | /* Imprime todos los campos relevantes del superbloque */
  99 | static void imprimir_superbloque(const uint8_t sb[SUPERBLOQUE_BYTES], unsigned block_size) {
 100 |     uint64_t bloques = (uint64_t)le32(sb + 0x04);
 101 |     uint64_t libres = (uint64_t)le32(sb + 0x0C);
 102 | 
 103 |     if (le32(sb + 0x150) != 0) {
 104 |         bloques |= (uint64_t)le32(sb + 0x150) << 32;
 105 |         libres |= (uint64_t)le32(sb + 0x158) << 32;
 106 |     }
 107 | 
 108 |     printf("\n--- SUPERBLOQUE COMPLETO ---\n");
 109 |     printf("Magic Number          : 0x%X (EXT2/3/4)\n", le16(sb + 0x38));
 110 |     printf("Total de inodos       : %u\n", le32(sb + 0x00));
 111 |     printf("Total de bloques      : %llu\n", (unsigned long long)bloques);
 112 |     printf("Bloques reservados    : %u\n", le32(sb + 0x08));
 113 |     printf("Bloques libres        : %llu\n", (unsigned long long)libres);
 114 |     printf("Inodos libres         : %u\n", le32(sb + 0x10));
 115 |     printf("Primer bloque de datos: %u\n", le32(sb + 0x14));
 116 |     printf("s_log_block_size      : %u\n", le32(sb + 0x18));
 117 |     printf("Tamaño de bloque      : %u bytes\n", block_size);
 118 |     printf("Bloques por grupo     : %u\n", le32(sb + 0x20));
 119 |     printf("Inodos por grupo      : %u\n", le32(sb + 0x28));
 120 |     printf("Ultimo montaje (epoch): %u\n", le32(sb + 0x2C));
 121 |     printf("Ultima escritura      : %u\n", le32(sb + 0x30));
 122 |     printf("Numero de montajes    : %u de %u\n", le16(sb + 0x34), le16(sb + 0x36));
 123 |     printf("Estado / errores      : 0x%X / 0x%X\n", le16(sb + 0x3A), le16(sb + 0x3C));
 124 |     printf("Revision level        : %u (minor %u)\n", le32(sb + 0x4C), le16(sb + 0x3E));
 125 |     printf("Ultima verificacion   : %u (cada %u s)\n", le32(sb + 0x40), le32(sb + 0x44));
 126 |     printf("Sistema creador       : %u\n", le32(sb + 0x48));
 127 |     printf("Primer inodo normal   : %u\n", le32(sb + 0x54));
 128 |     printf("Tamaño de inodo       : %u bytes\n", le16(sb + 0x58));
 129 |     printf("Numero de grupo       : %u\n", le16(sb + 0x5A));
 130 |     printf("Characteristicas      : 0x%08X\n", le32(sb + 0x5C));
 131 |     printf("Incompatibles         : 0x%08X (64BIT=%s, EXTENTS=%s)\n",
 132 |            le32(sb + 0x60),
 133 |            (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) ? "si" : "no",
 134 |            (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_EXTENTS) ? "si" : "no");
 135 |     printf("Solo lectura compat.  : 0x%08X\n", le32(sb + 0x64));
 136 |     printf("UUID                  : ");
 137 |     imprimir_uuid(sb);
 138 |     printf("Nombre del volumen    : ");
 139 |     imprimir_campo16(sb + 0x78);
 140 |     printf("Ultimo punto montaje  : ");
 141 |     imprimir_campo16(sb + 0x88);
 142 |     printf("Journal inodo / device: %u / %u\n", le32(sb + 0xE0), le32(sb + 0xE4));
 143 |     printf("Tamano de descriptor  : %u bytes\n",
 144 |            (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) && le16(sb + 0xFE)
 145 |                ? le16(sb + 0xFE) : DESC_SIZE_LEGACY);
 146 |     printf("Flags del superbloque : 0x%08X\n", le32(sb + 0x160));
 147 | }
 148 | 
 149 | /* Numero de grupos y tamaño de descriptor */
 150 | static unsigned numero_grupos(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 151 |     uint64_t bloques = (uint64_t)le32(sb + 0x04) |
 152 |                        ((uint64_t)le32(sb + 0x150) << 32);
 153 |     uint64_t primero = le32(sb + 0x14);
 154 |     uint32_t por_grupo = le32(sb + 0x20);
 155 | 
 156 |     if (por_grupo == 0)
 157 |         return 1;
 158 |     return (unsigned)((bloques - primero + por_grupo - 1) / por_grupo);
 159 | }
 160 | 
 161 | static unsigned tamano_descriptor(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 162 |     uint16_t desc = le16(sb + 0xFE);
 163 |     if ((le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) && desc >= DESC_SIZE_LEGACY)
 164 |         return desc;
 165 |     return DESC_SIZE_LEGACY;
 166 | }
 167 | 
 168 | /* Direccion de la GDT (despues del superbloque) */
 169 | static uint64_t direccion_gdt(const uint8_t sb[SUPERBLOQUE_BYTES]) {
 170 |     return (uint64_t)(le32(sb + 0x14) + 1U);
 171 | }
 172 | 
 173 | /* Numero de bloques que ocupa la tabla de inodos de un grupo */
 174 | static uint64_t bloques_tabla_inodos(const uint8_t sb[SUPERBLOQUE_BYTES], unsigned grupo) {
 175 |     uint32_t por_grupo = le32(sb + 0x28);
 176 |     uint32_t total = le32(sb + 0x00);
 177 |     uint64_t inodos = por_grupo;
 178 |     uint64_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
 179 |     uint64_t block_size = 1024U << le32(sb + 0x18);
 180 | 
 181 |     if ((uint64_t)grupo * por_grupo < total) {
 182 |         uint64_t restantes = total - (uint64_t)grupo * por_grupo;
 183 |         if (restantes < inodos)
 184 |             inodos = restantes;
 185 |     }
 186 |     return (inodos * inode_size + block_size - 1) / block_size;
 187 | }
 188 | 
 189 | /* Lee la GDT completa e imprime las direcciones de cada seccion */
 190 | static int leer_gdt(int fd, const uint8_t sb[SUPERBLOQUE_BYTES], unsigned block_size,
 191 |                     uint8_t **tabla, unsigned *num_grupos, unsigned *desc_size) {
 192 |     uint64_t gdt_bloque = direccion_gdt(sb);
 193 |     unsigned grupos = numero_grupos(sb);
 194 |     unsigned desc = tamano_descriptor(sb);
 195 |     uint64_t bytes = (uint64_t)grupos * desc;
 196 |     uint64_t bloques = (bytes + block_size - 1) / block_size;
 197 |     uint8_t *buf;
 198 |     unsigned i;
 199 | 
 200 |     *tabla = NULL;
 201 |     *num_grupos = grupos;
 202 |     *desc_size = desc;
 203 | 
 204 |     buf = (uint8_t *)malloc((size_t)(bloques * block_size));
 205 |     if (buf == NULL)
 206 |         return -1;
 207 | 
 208 |     if (lseek(fd, direccion_bloque(gdt_bloque, block_size), SEEK_SET) < 0 ||
 209 |         read(fd, buf, (size_t)(bloques * block_size)) != (ssize_t)(bloques * block_size)) {
 210 |         free(buf);
 211 |         return -1;
 212 |     }
 213 | 
 214 |     printf("\n--- DIRECCIONES DE SECCIONES ---\n");
 215 |     printf("Boot block            : byte 0 - %u\n", block_size - 1);
 216 |     printf("Superbloque           : byte %u - %u\n",
 217 |            EXT4_SUPERBLOCK_OFFSET, EXT4_SUPERBLOCK_OFFSET + SUPERBLOQUE_BYTES - 1);
 218 |     printf("GDT                   : bloque %llu (byte %llu), %u bytes/descriptor, %u grupos\n",
 219 |            (unsigned long long)gdt_bloque,
 220 |            (unsigned long long)(gdt_bloque * block_size), desc, grupos);
 221 | 
 222 |     for (i = 0; i < grupos; i++) {
 223 |         const uint8_t *d = buf + (size_t)i * desc;
 224 |         uint64_t bitmap_bloques = le32(d);
 225 |         uint64_t bitmap_inodos = le32(d + 4);
 226 |         uint64_t tabla_inodos = le32(d + 8);
 227 |         uint64_t primero = le32(sb + 0x14) + (uint64_t)i * le32(sb + 0x20);
 228 |         uint64_t fin = primero + le32(sb + 0x20) - 1;
 229 |         uint64_t total = (uint64_t)le32(sb + 0x04) |
 230 |                          ((uint64_t)le32(sb + 0x150) << 32);
 231 |         uint64_t datos;
 232 | 
 233 |         if (desc == 64) {
 234 |             bitmap_bloques |= (uint64_t)le32(d + 0x20) << 32;
 235 |             bitmap_inodos |= (uint64_t)le32(d + 0x24) << 32;
 236 |             tabla_inodos |= (uint64_t)le32(d + 0x28) << 32;
 237 |         }
 238 |         /* Los datos empiezan justo despues de la tabla de inodos del grupo */
 239 |         datos = tabla_inodos + bloques_tabla_inodos(sb, i);
 240 |         if (fin >= total)
 241 |             fin = total - 1;
 242 |         if (datos > fin)
 243 |             datos = fin;
 244 | 
 245 |         printf("  Grupo %-3u: block bitmap=%llu, inode bitmap=%llu, inode table=%llu, "
 246 |                "data blocks=%llu..%llu\n",
 247 |                i, (unsigned long long)bitmap_bloques, (unsigned long long)bitmap_inodos,
 248 |                (unsigned long long)tabla_inodos, (unsigned long long)datos,
 249 |                (unsigned long long)fin);
 250 |     }
 251 | 
 252 |     *tabla = buf;
 253 |     return 0;
 254 | }
 255 | 
 256 | /* Direccion en disco del inodo solicitado */
 257 | static uint64_t direccion_inodo(const uint8_t sb[SUPERBLOQUE_BYTES],
 258 |                                 const uint8_t *desc, unsigned desc_size,
 259 |                                 uint32_t ino) {
 260 |     uint32_t por_grupo = le32(sb + 0x28);
 261 |     uint32_t grupo = (ino - 1) / por_grupo;
 262 |     uint32_t indice = (ino - 1) % por_grupo;
 263 |     uint32_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
 264 |     uint32_t block_size = 1024U << le32(sb + 0x18);
 265 |     uint64_t tabla = le32(desc + (size_t)grupo * desc_size + 8);
 266 |     uint64_t desplazamiento = (uint64_t)indice * inode_size;
 267 |     uint64_t bloque = tabla + desplazamiento / block_size;
 268 | 
 269 |     (void)desc_size;
 270 |     return bloque * block_size + desplazamiento % block_size;
 271 | }
 272 | 
 273 | /* Lee el inodo raiz en un buffer de 256 bytes */
 274 | static int leer_inodo(int fd, const uint8_t sb[SUPERBLOQUE_BYTES],
 275 |                       const uint8_t *gdt, unsigned desc_size,
 276 |                       uint32_t ino, uint8_t inodo[256]) {
 277 |     uint32_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
 278 |     uint64_t offset = direccion_inodo(sb, gdt, desc_size, ino);
 279 | 
 280 |     if (inode_size > 256)
 281 |         inode_size = 256;
 282 |     if (lseek(fd, (off_t)offset, SEEK_SET) < 0)
 283 |         return -1;
 284 |     if (read(fd, inodo, inode_size) != (ssize_t)inode_size)
 285 |         return -1;
 286 |     return 0;
 287 | }
 288 | 
 289 | /* Recorre un nodo del arbol de extents y acumula bloques fisicos */
 290 | static void recorrer_extents(int fd, const uint8_t *nodo, unsigned block_size,
 291 |                              uint32_t *salida, int *n, int max) {
 292 |     uint16_t magic = le16(nodo);
 293 |     uint16_t entradas = le16(nodo + 2);
 294 |     uint16_t profundidad = le16(nodo + 6);
 295 |     uint16_t max_entradas = (uint16_t)((block_size - 12U) / 12U);
 296 |     uint16_t i, j;
 297 | 
 298 |     if (magic != 0xF30A || entradas > max_entradas || *n >= max)
 299 |         return;
 300 | 
 301 |     for (i = 0; i < entradas && *n < max; i++) {
 302 |         const uint8_t *e = nodo + 12 + (size_t)i * 12;
 303 |         uint16_t longitud;
 304 | 
 305 |         if (profundidad == 0) {
 306 |             uint64_t inicio = (uint64_t)le32(e + 8) | ((uint64_t)le16(e + 6) << 32);
 307 |             longitud = le16(e + 4);
 308 |             if (longitud > 32768)
 309 |                 longitud -= 32768; /* extent inicializado */
 310 |             for (j = 0; j < longitud && *n < max; j++)
 311 |                 salida[(*n)++] = (uint32_t)(inicio + j);
 312 |         } else {
 313 |             uint64_t hoja = (uint64_t)le32(e + 4) | ((uint64_t)le16(e + 8) << 32);
 314 |             uint8_t buf[4096];
 315 |             if (block_size > sizeof(buf))
 316 |                 continue;
 317 |             if (leer_bloque(fd, hoja, block_size, buf) != 0)
 318 |                 continue;
 319 |             recorrer_extents(fd, buf, block_size, salida, n, max);
 320 |         }
 321 |     }
 322 | }
 323 | 
 324 | /* Agrega bloques de una tabla indirecta de punteros */
 325 | static void agregar_indirectos(int fd, uint32_t bloque_indirecto, unsigned block_size,
 326 |                                uint32_t *salida, int *n, int max) {
 327 |     uint8_t buf[4096];
 328 |     uint32_t i;
 329 | 
 330 |     if (bloque_indirecto == 0 || block_size > sizeof(buf) || *n >= max)
 331 |         return;
 332 |     if (leer_bloque(fd, bloque_indirecto, block_size, buf) != 0)
 333 |         return;
 334 |     for (i = 0; i < block_size / 4 && *n < max; i++) {
 335 |         uint32_t ptr = le32(buf + (size_t)i * 4);
 336 |         if (ptr != 0)
 337 |             salida[(*n)++] = ptr;
 338 |     }
 339 | }
 340 | 
 341 | /* Resuelve todos los bloques de datos del inodo (extents o directos) */
 342 | static int resolver_bloques(int fd, const uint8_t sb[SUPERBLOQUE_BYTES],
 343 |                             const uint8_t inodo[256], unsigned block_size,
 344 |                             uint32_t *salida, int max) {
 345 |     uint32_t flags = le32(inodo + 0x20);
 346 |     int n = 0;
 347 |     int i;
 348 | 
 349 |     if (flags & EXT4_EXTENTS_FL) {
 350 |         recorrer_extents(fd, inodo + 0x28, block_size, salida, &n, max);
 351 |         return n;
 352 |     }
 353 | 
 354 |     for (i = 0; i < 12 && n < max; i++) {
 355 |         uint32_t ptr = le32(inodo + 0x28 + (size_t)i * 4);
 356 |         if (ptr != 0)
 357 |             salida[n++] = ptr;
 358 |     }
 359 |     if (n < max)
 360 |         agregar_indirectos(fd, le32(inodo + 0x28 + 12 * 4), block_size, salida, &n, max);
 361 |     if (n < max) {
 362 |         uint8_t buf[4096];
 363 |         uint32_t doble = le32(inodo + 0x28 + 13 * 4);
 364 |         uint32_t k;
 365 |         if (doble != 0 && block_size <= sizeof(buf) &&
 366 |             leer_bloque(fd, doble, block_size, buf) == 0) {
 367 |             for (k = 0; k < block_size / 4 && n < max; k++)
 368 |                 agregar_indirectos(fd, le32(buf + (size_t)k * 4), block_size, salida, &n, max);
 369 |         }
 370 |     }
 371 |     (void)sb;
 372 |     return n;
 373 | }
 374 | 
 375 | /* Nombre deltipo de entrada de directorio */
 376 | static const char *nombre_tipo(uint8_t tipo) {
 377 |     switch (tipo) {
 378 |         case 1: return "file";
 379 |         case 2: return "dir";
 380 |         case 3: return "chrdev";
 381 |         case 4: return "blkdev";
 382 |         case 5: return "fifo";
 383 |         case 6: return "sock";
 384 |         case 7: return "symlink";
 385 |         default: return "unknown";
 386 |     }
 387 | }
 388 | 
 389 | /* Recorre TODOS los bloques del directorio raiz sin opendir/readdir */
 390 | static void imprimir_directorio(int fd, unsigned block_size,
 391 |                                 const uint32_t *bloques, int total) {
 392 |     uint8_t buf[4096];
 393 |     int b;
 394 | 
 395 |     printf("\n--- CONTENIDO DEL DIRECTORIO RAIZ ---\n");
 396 |     printf("%-10s %-9s %-9s %-9s %s\n", "Inodo", "RecLen", "NameLen", "Tipo", "Nombre");
 397 |     printf("------------------------------------------------------------\n");
 398 | 
 399 |     for (b = 0; b < total; b++) {
 400 |         uint32_t pos = 0;
 401 | 
 402 |         if (block_size > sizeof(buf) || leer_bloque(fd, bloques[b], block_size, buf) != 0) {
 403 |             printf("[!] No se pudo leer el bloque %u\n", bloques[b]);
 404 |             continue;
 405 |         }
 406 | 
 407 |         while ((size_t)pos + 8 <= block_size) {
 408 |             uint32_t ino = le32(buf + pos);
 409 |             uint16_t rec_len = le16(buf + pos + 4);
 410 |             uint8_t name_len = buf[pos + 6];
 411 |             uint8_t tipo = buf[pos + 7];
 412 |             char nombre[EXT2_NAME_LEN + 1];
 413 |             uint16_t copia;
 414 | 
 415 |             if (rec_len < 8 || (size_t)pos + rec_len > block_size)
 416 |                 break;
 417 | 
 418 |             if (ino != 0) {
 419 |                 copia = name_len;
 420 |                 if (copia > EXT2_NAME_LEN)
 421 |                     copia = EXT2_NAME_LEN;
 422 |                 memcpy(nombre, buf + pos + 8, copia);
 423 |                 nombre[copia] = '\0';
 424 |                 printf("%-10u %-9u %-9u %-9s %s\n", ino, rec_len, name_len,
 425 |                        nombre_tipo(tipo), nombre);
 426 |             }
 427 |             pos += rec_len;
 428 |         }
 429 |     }
 430 |     printf("------------------------------------------------------------\n");
 431 |     printf("Bloques de directorio recorridos: %d\n", total);
 432 | }
 433 | 
 434 | int main(int argc, char *argv[]) {
 435 |     const char *device;
 436 |     struct stat st;
 437 |     uint8_t sb[SUPERBLOQUE_BYTES];
 438 |     uint8_t *gdt = NULL;
 439 |     uint8_t inodo[256];
 440 |     uint32_t bloques[MAX_BLOQUES_DIR];
 441 |     unsigned block_size, desc_size, grupos;
 442 |     int fd, total;
 443 |     uint64_t offset_inodo;
 444 | 
 445 |     if (argc < 2) {
 446 |         fprintf(stderr, "Uso: %s <unidad_ext4>\n", argv[0]);
 447 |         fprintf(stderr, "Ejemplo: sudo %s /dev/nvme0n1p1\n", argv[0]);
 448 |         return 1;
 449 |     }
 450 |     device = argv[1];
 451 | 
 452 |     if (stat(device, &st) != 0) {
 453 |         perror("Error al consultar la unidad");
 454 |         return 1;
 455 |     }
 456 |     if (!S_ISBLK(st.st_mode)) {
 457 |         fprintf(stderr, "Error: %s no es una unidad de bloque real.\n", device);
 458 |         fprintf(stderr, "Este programa solo acepta la unidad ext4 real, no imagenes.\n");
 459 |         return 1;
 460 |     }
 461 | 
 462 |     fd = open(device, O_RDONLY);
 463 |     if (fd < 0) {
 464 |         perror("Error al abrir el dispositivo (asegurate de ejecutar con sudo/permisos)");
 465 |         return 1;
 466 |     }
 467 | 
 468 |     if (leer_superbloque(fd, sb) != 0) {
 469 |         fprintf(stderr, "Error: no es ext2/ext3/ext4 (magic: 0x%X)\n", le16(sb + 0x38));
 470 |         close(fd);
 471 |         return 1;
 472 |     }
 473 | 
 474 |     block_size = tamano_bloque(sb);
 475 |     imprimir_superbloque(sb, block_size);
 476 | 
 477 |     if (leer_gdt(fd, sb, block_size, &gdt, &grupos, &desc_size) != 0) {
 478 |         perror("Error al leer la tabla de descriptores de grupo");
 479 |         close(fd);
 480 |         return 1;
 481 |     }
 482 | 
 483 |     offset_inodo = direccion_inodo(sb, gdt, desc_size, EXT2_ROOT_INO);
 484 |     printf("\nInodo raiz (%u): byte %llu\n", EXT2_ROOT_INO,
 485 |            (unsigned long long)offset_inodo);
 486 | 
 487 |     if (leer_inodo(fd, sb, gdt, desc_size, EXT2_ROOT_INO, inodo) != 0) {
 488 |         perror("Error al leer el inodo raiz");
 489 |         free(gdt);
 490 |         close(fd);
 491 |         return 1;
 492 |     }
 493 | 
 494 |     printf("Tamano del directorio raiz: %u bytes\n", le32(inodo + 4));
 495 |     printf("Flags del inodo raiz      : 0x%X (extents=%s)\n", le32(inodo + 0x20),
 496 |            (le32(inodo + 0x20) & EXT4_EXTENTS_FL) ? "si" : "no");
 497 | 
 498 |     total = resolver_bloques(fd, sb, inodo, block_size, bloques, MAX_BLOQUES_DIR);
 499 |     if (total <= 0) {
 500 |         printf("El directorio raiz no tiene bloques de datos legibles.\n");
 501 |     } else {
 502 |         printf("Bloques de datos del directorio raiz: %d\n", total);
 503 |         imprimir_directorio(fd, block_size, bloques, total);
 504 |     }
 505 | 
 506 |     free(gdt);
 507 |     close(fd);
 508 |     return 0;
 509 | }
```

## 2. Funciones propias

Se describen las veintidós funciones definidas en el archivo, en orden de aparición. El número de línea es el de la declaración en `program-5.c`.

#### `le16()`
- Línea: 32.
- Propósito: decodificar un entero de 16 bits almacenado en little-endian a partir de un buffer de bytes.
- Parámetros: `const uint8_t *p`, puntero al byte de menor peso.
- Retorno: `uint16_t` igual a `p[0] | (p[1] << 8)`.
- Papel concreto: interpretar todos los campos de 16 bits en disco (magic, tamaños, desplazamientos altos de extents, `rec_len`, etc.) sin depender del orden de bytes de la máquina host.

#### `le32()`
- Línea: 36.
- Propósito: decodificar un entero de 32 bits little-endian desde cuatro bytes consecutivos.
- Parámetros: `const uint8_t *p`, puntero al byte de menor peso.
- Retorno: `uint32_t` con la combinación de los cuatro bytes desplazados 0, 8, 16 y 24 bits.
- Papel concreto: leer contadores del superbloque, punteros de la GDT, números de bloque físico de los extents y el campo `inode` de cada entrada de directorio.

#### `direccion_bloque()`
- Línea: 42.
- Propósito: convertir un número de bloque del sistema de archivos en un offset de bytes del dispositivo.
- Parámetros: `uint64_t bloque` (número lógico de bloque) y `unsigned block_size` (tamaño de bloque en bytes).
- Retorno: `off_t` con el producto `bloque * block_size`, calculado en 64 bits.
- Papel concreto: preparar los argumentos de `lseek` en `leer_bloque()` y `leer_gdt()`; evita el desbordamiento de `int` en imágenes grandes.

#### `leer_bloque()`
- Línea: 47.
- Propósito: leer un bloque completo del dispositivo en un buffer ya reservado.
- Parámetros: `int fd` (descriptor), `uint64_t bloque`, `unsigned block_size` y `uint8_t *buf` (buffer de salida).
- Retorno: `int`, `0` si la lectura fue completa y `-1` si falló `lseek` o `read`.
- Papel concreto: primitiva de lectura compartida por el recorrido recursivo de extents, los punteros indirectos, la tabla indirecta doble y el barrido del directorio. El buffer local de 4096 bytes de sus llamadores impone `block_size <= 4096`.

#### `leer_superbloque()`
- Línea: 56.
- Propósito: leer los 1024 bytes crudos del superbloque desde el byte 1024 y comprobar su firma.
- Parámetros: `int fd` y `uint8_t sb[SUPERBLOQUE_BYTES]` (buffer de 1024 bytes).
- Retorno: `int`, `0` si es válido, `-1` si falla la E/S y `-2` si el magic no es `EXT2_SUPER_MAGIC`.
- Papel concreto: fija la base de todos los offsets posteriores; el programa interpreta los campos con `le16`/`le32` en lugar de usar `struct ext2_super_block`, porque así puede atender también la parte alta de 64 bits.

#### `tamano_bloque()`
- Línea: 66.
- Propósito: obtener el tamaño de bloque a partir del logaritmo guardado en el superbloque.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `unsigned` con `1024U << le32(sb + 0x18)`.
- Papel concreto: produce el `block_size` que usan `imprimir_superbloque()`, `leer_gdt()`, `leer_inodo()`, `resolver_bloques()` e `imprimir_directorio()`; en la imagen verificada `s_log_block_size = 0`, luego 1024 bytes.

#### `imprimir_uuid()`
- Línea: 71.
- Propósito: formatear los 16 bytes del UUID como texto hexadecimal con guiones.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]` (el UUID está en `sb + 0x68`).
- Retorno: `void`; escribe en `stdout`.
- Papel concreto: muestra los grupos 4-2-2-2-6 bytes con `printf("%02x")` y `putchar('-')`, terminando con una nueva línea.

#### `imprimir_campo16()`
- Línea: 87.
- Propósito: imprimir un campo de 16 bytes del superbloque sin suponer que termina en cero.
- Parámetros: `const uint8_t *campo`, puntero al inicio del campo (`s_volume_name` en `+0x78`, `s_last_mounted` en `+0x88`).
- Retorno: `void`.
- Papel concreto: copia como máximo 16 bytes en `char texto[17]` con `memcpy`, añade `'\0'` y lo imprime con `%s`.

#### `imprimir_superbloque()`
- Línea: 99.
- Propósito: volcar todos los campos relevantes del superbloque.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned block_size`.
- Retorno: `void`.
- Papel concreto: imprime magic, contadores de inodos y bloques (combinando `+0x04` con la parte alta `+0x150`), reservas, libres (con `+0x158`), primer bloque de datos, log2 del tamaño de bloque, bloques/inodos por grupo, tiempos, montajes, estado/errores, revisión, sistema creador, primer inodo, tamaño de inodo, número de grupo, características compatibles/incompatibles/solo lectura, UUID, nombre del volumen, último montaje, journal, tamaño de descriptor y flags (`+0x160`). Las banderas `64BIT` y `EXTENTS` se comprueban sobre `s_feature_incompat` (`+0x60`).

#### `numero_grupos()`
- Línea: 150.
- Propósito: calcular cuántos descriptores de grupo existen.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `unsigned` con `ceil((bloques - s_first_data_block) / s_blocks_per_group)`, o `1` si `s_blocks_per_group` es cero.
- Papel concreto: dimensiona la asignación y el bucle de `leer_gdt()`; `bloques` incluye los 32 bits altos de `+0x150`.

#### `tamano_descriptor()`
- Línea: 161.
- Propósito: decidir el tamaño de cada entrada de la GDT.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `unsigned`, el valor de `s_desc_size` (`+0xFE`) si la característica `64BIT` está activa y el valor es al menos 32; en caso contrario `DESC_SIZE_LEGACY` (32).
- Papel concreto: entrega el `stride` con el que `leer_gdt()` recorre los descriptores y con el que `direccion_inodo()` indexa la tabla.

#### `direccion_gdt()`
- Línea: 169.
- Propósito: localizar el bloque donde comienza la tabla de descriptores de grupo.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]`.
- Retorno: `uint64_t` con `le32(sb + 0x14) + 1`, es decir, `s_first_data_block + 1` **en unidades de bloque**, no en bytes.
- Papel concreto: `leer_gdt()` convierte este número a bytes mediante `direccion_bloque()` antes de `lseek`; con bloques de 1 KiB y `s_first_data_block = 1` la GDT queda en el bloque 2 (byte 2048).

#### `bloques_tabla_inodos()`
- Línea: 174.
- Propósito: calcular cuántos bloques ocupa la tabla de inodos de un grupo.
- Parámetros: `const uint8_t sb[SUPERBLOQUE_BYTES]` y `unsigned grupo`.
- Retorno: `uint64_t` con `(inodos * inode_size + block_size - 1) / block_size`, ajustando `inodos` si es el último grupo.
- Papel concreto: permite estimar el primer data block de cada grupo como `bg_inode_table + bloques_tabla_inodos()`.

#### `leer_gdt()`
- Línea: 190.
- Propósito: leer la GDT completa y mostrar la dirección de cada sección de cada grupo.
- Parámetros: `int fd`, `const uint8_t sb[SUPERBLOQUE_BYTES]`, `unsigned block_size`, `uint8_t **tabla` (salida del buffer), `unsigned *num_grupos` y `unsigned *desc_size`.
- Retorno: `int`, `0` si se leyó todo y `-1` si falló `malloc`, `lseek` o `read`.
- Papel concreto: reserva `grupos * desc_size` redondeado a bloques completos, imprime boot block (bytes `0 .. block_size-1`), superbloque (bytes `1024 .. 2047`) y GDT (bloque y byte de inicio), y para cada grupo imprime block bitmap, inode bitmap, inode table y el rango de data blocks. Con descriptores de 64 bytes combina los campos altos `+0x20`, `+0x24` y `+0x28` (`bg_block_bitmap_hi`, `bg_inode_bitmap_hi`, `bg_inode_table_hi`) con los bajos `+0x00`, `+0x04` y `+0x08`.

#### `direccion_inodo()`
- Línea: 257.
- Propósito: convertir un número de inodo en un offset de bytes dentro del dispositivo.
- Parámetros: `sb`, `const uint8_t *desc` (GDT completa), `unsigned desc_size` y `uint32_t ino`.
- Retorno: `uint64_t` con el offset en bytes del inodo.
- Papel concreto: aplica `grupo = (ino - 1) / s_inodes_per_group` e `indice = (ino - 1) % s_inodes_per_group`, toma `bg_inode_table` del descriptor (`desc + grupo * desc_size + 8`) y calcula `tabla * block_size + indice * inode_size` descomponiendo el desplazamiento en bloque entero y resto.

#### `leer_inodo()`
- Línea: 274.
- Propósito: leer un inodo desde su offset en disco.
- Parámetros: `int fd`, `sb`, `const uint8_t *gdt`, `unsigned desc_size`, `uint32_t ino` y `uint8_t inodo[256]` (buffer de salida).
- Retorno: `int`, `0` si se leyó y `-1` si falló la E/S.
- Papel concreto: obtiene el offset con `direccion_inodo()`, limita `inode_size` a 256 bytes y hace `lseek` + `read` del inodo; se usa para el inodo raíz 2.

#### `recorrer_extents()`
- Línea: 290.
- Propósito: recorrer recursivamente el árbol de extents y acumular bloques físicos.
- Parámetros: `int fd`, `const uint8_t *nodo` (nodo actual de 12 bytes de cabecera más entradas), `unsigned block_size`, `uint32_t *salida`, `int *n` (contador acumulado) e `int max` (tope de `salida`).
- Retorno: `void`; actualiza `salida` y `*n` por referencia.
- Papel concreto: valida la firma `0xF30A` y que `eh_entries` no exceda `(block_size - 12) / 12`; para cada entrada de 12 bytes en `nodo + 12 + i * 12`, si `eh_depth == 0` toma `ee_start_lo` (`+8`) con `ee_start_hi` (`+6`) como parte alta de 48 bits, ajusta `ee_len` restando 32768 cuando está activo el bit de extent inicializado y agrega cada bloque del rango; si la profundidad es mayor, interpreta `ei_leaf_lo`/`ei_leaf_hi` (`+4`/`+8`) como el bloque del nodo hijo, lo lee con `leer_bloque()` y se llama a sí misma. El buffer local de 4096 bytes descarta bloques mayores.

#### `agregar_indirectos()`
- Línea: 325.
- Propósito: incorporar a la lista los punteros de una tabla indirecta simple.
- Parámetros: `int fd`, `uint32_t bloque_indirecto`, `unsigned block_size`, `uint32_t *salida`, `int *n` e `int max`.
- Retorno: `void`.
- Papel concreto: si el bloque no es cero, lo lee con `leer_bloque()` y agrega cada puntero de 4 bytes distinto de cero, hasta `block_size / 4` entradas o el tope `max`. Es el respaldo para inodos sin extents.

#### `resolver_bloques()`
- Línea: 342.
- Propósito: obtener la lista completa de bloques de datos de un inodo.
- Parámetros: `int fd`, `const uint8_t sb[SUPERBLOQUE_BYTES]`, `const uint8_t inodo[256]`, `unsigned block_size`, `uint32_t *salida` e `int max`.
- Retorno: `int` con la cantidad de bloques resueltos.
- Papel concreto: si `i_flags` (`inodo + 0x20`) tiene `EXT4_EXTENTS_FL`, delega en `recorrer_extents()` sobre `i_block` (`inodo + 0x28`); en caso contrario agrega los 12 punteros directos `i_block[0..11]`, el indirecto simple `i_block[12]` y, leyendo la tabla de `i_block[13]`, cada indirecto doble mediante `agregar_indirectos()`.

#### `nombre_tipo()`
- Línea: 376.
- Propósito: traducir el byte `file_type` de una entrada de directorio a texto.
- Parámetros: `uint8_t tipo`, valor leído del byte `+7` de la entrada.
- Retorno: `const char *` con `file`, `dir`, `chrdev`, `blkdev`, `fifo`, `sock`, `symlink` o `unknown` para el resto.
- Papel concreto: completa la columna `Tipo` de la tabla impresa por `imprimir_directorio()`.

#### `imprimir_directorio()`
- Línea: 390.
- Propósito: recorrer todos los bloques del directorio y mostrar sus entradas sin `opendir()`/`readdir()`.
- Parámetros: `int fd`, `unsigned block_size`, `const uint32_t *bloques` (lista resuelta) e `int total` (número de bloques).
- Retorno: `void`.
- Papel concreto: para cada bloque lo lee en `uint8_t buf[4096]` e itera con `pos`; en `buf + pos` lee `inode = le32(+0)`, `rec_len = le16(+4)`, `name_len = buf[pos + 6]` (un solo byte) y `file_type = buf[pos + 7]`; valida `rec_len >= 8` y `pos + rec_len <= block_size`; si `inode != 0`, copia `name_len` bytes desde `pos + 8` (limitados a `EXT2_NAME_LEN`) y finaliza la cadena antes de imprimir inodo, `rec_len`, `name_len`, tipo y nombre. Al terminar informa cuántos bloques se recorrieron.

#### `main()`
- Línea: 434.
- Propósito: validar la entrada, abrir el dispositivo y coordinar toda la lectura.
- Parámetros: `int argc` y `char *argv[]`, con la ruta de la unidad en `argv[1]`.
- Retorno: `int`, `0` si termina correctamente y `1` ante cualquier error de argumento, validación o E/S.
- Papel concreto: exige un argumento, usa `stat()` y `S_ISBLK` para rechazar imágenes y archivos regulares, abre con `open(device, O_RDONLY)`, llama a `leer_superbloque()`, `tamano_bloque()`, `imprimir_superbloque()`, `leer_gdt()`, `direccion_inodo()`, `leer_inodo()`, `resolver_bloques()` e `imprimir_directorio()`, y libera la GDT y cierra el descriptor en cada salida.

## 3. Funciones del sistema

Se listan las trece funciones o macros nativos que aparecen en el código, con la cabecera que las declara y su uso concreto en este programa.

#### `S_ISBLK`
- Cabecera: `<sys/stat.h>` (macro POSIX).
- Propósito: comprobar si `st_mode` describe un dispositivo de bloque.
- Parámetros: una expresión de modo de archivo, en el código `st.st_mode`.
- Retorno: valor entero distinto de cero cuando el modo corresponde a un dispositivo de bloque.
- Uso concreto: en `main()` (línea 456) rechaza imágenes y archivos regulares antes de abrir el dispositivo.

#### `close`
- Cabecera: `<unistd.h>`.
- Propósito: cerrar un descriptor de archivo abierto.
- Parámetros: `int fd`, el descriptor devuelto por `open()`.
- Retorno: `int`, `0` si se logra y `-1` en caso de error.
- Uso concreto: se llama en cada ruta de error y al final de `main()` para liberar el descriptor de la unidad.

#### `fprintf`
- Cabecera: `<stdio.h>`.
- Propósito: escribir salida formateada en un flujo arbitrario.
- Parámetros: `FILE *stream`, `const char *formato` y argumentos variables.
- Retorno: `int` con el número de caracteres escritos, o negativo si hay error.
- Uso concreto: imprime el modo de uso y los mensajes de error en `stderr` dentro de `main()`.

#### `free`
- Cabecera: `<stdlib.h>`.
- Propósito: liberar memoria动态 reservada previamente.
- Parámetros: `void *ptr`, el puntero devuelto por `malloc()`.
- Retorno: `void`.
- Uso concreto: libera el buffer de la GDT al fallar la lectura del inodo raíz y al terminar correctamente.

#### `lseek`
- Cabecera: `<unistd.h>`.
- Propósito: reposicionar el puntero de lectura/escritura de un descriptor.
- Parámetros: `int fd`, `off_t offset` y `int whence` (`SEEK_SET` en el programa).
- Retorno: `off_t` con la nueva posición, o `-1` si falla.
- Uso concreto: ubicar el superbloque en el byte 1024, la GDT, el inodo raíz y cada bloque de datos leído.

#### `malloc`
- Cabecera: `<stdlib.h>`.
- Propósito: reservar un bloque de memoria dinámica.
- Parámetros: `size_t bytes`, la cantidad solicitada.
- Retorno: puntero `void *` a la memoria, o `NULL` si no hay espacio.
- Uso concreto: en `leer_gdt()` reserva el buffer que contendrá todos los descriptores de grupo (`grupos * desc_size` redondeado a bloques).

#### `memcpy`
- Cabecera: `<string.h>`.
- Propósito: copiar `n` bytes de un buffer a otro.
- Parámetros: `void *destino`, `const void *origen` y `size_t n`.
- Retorno: puntero al destino.
- Uso concreto: copiar hasta 16 bytes en `imprimir_campo16()` y copiar el nombre de cada entrada (longitud `name_len`) en `imprimir_directorio()`.

#### `open`
- Cabecera: `<fcntl.h>`.
- Propósito: abrir una ruta y obtener un descriptor de archivo.
- Parámetros: `const char *path` y `int flags`; en el código `O_RDONLY`.
- Retorno: `int` con el descriptor, o `-1` si falla.
- Uso concreto: `open(device, O_RDONLY)` en `main()`, garantizando acceso de solo lectura a la unidad.

#### `perror`
- Cabecera: `<stdio.h>`.
- Propósito: imprimir en `stderr` un mensaje seguido de la descripción del `errno` actual.
- Parámetros: `const char *mensaje`, texto previo.
- Retorno: `void`.
- Uso concreto: reportar fallos de `stat()`, `open()`, `lseek()` y `read()` durante la ejecución.

#### `printf`
- Cabecera: `<stdio.h>`.
- Propósito: escribir salida formateada en `stdout`.
- Parámetros: `const char *formato` y argumentos variables.
- Retorno: `int` con el número de caracteres escritos.
- Uso concreto: imprime el superbloque completo, las direcciones de las secciones, el offset del inodo raíz, los flags y la tabla de entradas del directorio.

#### `putchar`
- Cabecera: `<stdio.h>`.
- Propósito: escribir un carácter en `stdout`.
- Parámetros: `int c`, el carácter a escribir.
- Retorno: `int` con el carácter escrito, o `EOF` si hay error.
- Uso concreto: separar con guiones los grupos del UUID y emitir el salto de línea final en `imprimir_uuid()`.

#### `read`
- Cabecera: `<unistd.h>`.
- Propósito: leer bytes desde un descriptor en un buffer.
- Parámetros: `int fd`, `void *buf` y `size_t count`.
- Retorno: `ssize_t` con el número de bytes leídos, `0` al final y `-1` si hay error.
- Uso concreto: leer los 1024 bytes del superbloque, la GDT completa, el inodo raíz y cada bloque del árbol de extents o del directorio; se compara siempre con la cantidad esperada.

#### `stat`
- Cabecera: `<sys/stat.h>`.
- Propósito: obtener los metadatos de una ruta sin abrirla.
- Parámetros: `const char *ruta` y `struct stat *buf` donde se escriben los atributos.
- Retorno: `int`, `0` si la consulta tiene éxito y `-1` si la ruta no existe o no es accesible.
- Uso concreto: en `main()` valida la ruta indicada antes de aplicar `S_ISBLK` y abrir el dispositivo.
