#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
#include <time.h>
#include <ext2fs/ext2_fs.h>

/* Constantes de ext4 que no estan en ext2_fs.h */
#ifndef EXT4_FEATURE_INCOMPAT_64BIT
#define EXT4_FEATURE_INCOMPAT_64BIT 0x00000080U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_EXTENTS
#define EXT4_FEATURE_INCOMPAT_EXTENTS 0x00000040U
#endif
#ifndef EXT4_EXTENTS_FL
#define EXT4_EXTENTS_FL 0x00080000U
#endif
#ifndef EXT2_ROOT_INO
#define EXT2_ROOT_INO 2U
#endif

/* Constantes adicionales necesarias para interpretar todos los campos */
#ifndef EXT2_VALID_FS
#define EXT2_VALID_FS 0x0001U
#endif
#ifndef EXT2_ERROR_FS
#define EXT2_ERROR_FS 0x0002U
#endif
#ifndef EXT2_ERRORS_CONTINUE
#define EXT2_ERRORS_CONTINUE 1U
#endif
#ifndef EXT2_ERRORS_RO
#define EXT2_ERRORS_RO 2U
#endif
#ifndef EXT2_ERRORS_PANIC
#define EXT2_ERRORS_PANIC 3U
#endif
#ifndef EXT2_GOOD_OLD_REV
#define EXT2_GOOD_OLD_REV 0U
#endif
#ifndef EXT2_DYNAMIC_REV
#define EXT2_DYNAMIC_REV 1U
#endif
#ifndef EXT2_OBSO_OS_MASIX
#define EXT2_OBSO_OS_MASIX 2U
#endif
#ifndef EXT2_CRC32C_CHKSUM
#define EXT2_CRC32C_CHKSUM 1U
#endif
#ifndef EXT2_FEATURE_COMPAT_DIR_PREALLOC
#define EXT2_FEATURE_COMPAT_DIR_PREALLOC 0x0001U
#endif
#ifndef EXT2_FEATURE_COMPAT_IMAGIC_INODES
#define EXT2_FEATURE_COMPAT_IMAGIC_INODES 0x0002U
#endif
#ifndef EXT3_FEATURE_COMPAT_HAS_JOURNAL
#define EXT3_FEATURE_COMPAT_HAS_JOURNAL 0x0004U
#endif
#ifndef EXT2_FEATURE_COMPAT_EXT_ATTR
#define EXT2_FEATURE_COMPAT_EXT_ATTR 0x0008U
#endif
#ifndef EXT2_FEATURE_COMPAT_RESIZE_INODE
#define EXT2_FEATURE_COMPAT_RESIZE_INODE 0x0010U
#endif
#ifndef EXT2_FEATURE_COMPAT_DIR_INDEX
#define EXT2_FEATURE_COMPAT_DIR_INDEX 0x0020U
#endif
#ifndef EXT2_FEATURE_COMPAT_LAZY_BG
#define EXT2_FEATURE_COMPAT_LAZY_BG 0x0040U
#endif
#ifndef EXT2_FEATURE_COMPAT_EXCLUDE_BITMAP
#define EXT2_FEATURE_COMPAT_EXCLUDE_BITMAP 0x0100U
#endif
#ifndef EXT4_FEATURE_COMPAT_SPARSE_SUPER2
#define EXT4_FEATURE_COMPAT_SPARSE_SUPER2 0x0200U
#endif
#ifndef EXT4_FEATURE_COMPAT_FAST_COMMIT
#define EXT4_FEATURE_COMPAT_FAST_COMMIT 0x0400U
#endif
#ifndef EXT4_FEATURE_COMPAT_STABLE_INODES
#define EXT4_FEATURE_COMPAT_STABLE_INODES 0x0800U
#endif
#ifndef EXT4_FEATURE_COMPAT_ORPHAN_FILE
#define EXT4_FEATURE_COMPAT_ORPHAN_FILE 0x1000U
#endif
#ifndef EXT2_FEATURE_INCOMPAT_COMPRESSION
#define EXT2_FEATURE_INCOMPAT_COMPRESSION 0x0001U
#endif
#ifndef EXT2_FEATURE_INCOMPAT_FILETYPE
#define EXT2_FEATURE_INCOMPAT_FILETYPE 0x0002U
#endif
#ifndef EXT3_FEATURE_INCOMPAT_RECOVER
#define EXT3_FEATURE_INCOMPAT_RECOVER 0x0004U
#endif
#ifndef EXT3_FEATURE_INCOMPAT_JOURNAL_DEV
#define EXT3_FEATURE_INCOMPAT_JOURNAL_DEV 0x0008U
#endif
#ifndef EXT2_FEATURE_INCOMPAT_META_BG
#define EXT2_FEATURE_INCOMPAT_META_BG 0x0010U
#endif
#ifndef EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER
#define EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER 0x0001U
#endif
#ifndef EXT2_FEATURE_RO_COMPAT_LARGE_FILE
#define EXT2_FEATURE_RO_COMPAT_LARGE_FILE 0x0002U
#endif
#ifndef EXT2_FEATURE_RO_COMPAT_BTREE_DIR
#define EXT2_FEATURE_RO_COMPAT_BTREE_DIR 0x0004U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_HUGE_FILE
#define EXT4_FEATURE_RO_COMPAT_HUGE_FILE 0x0008U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_GDT_CSUM
#define EXT4_FEATURE_RO_COMPAT_GDT_CSUM 0x0010U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_DIR_NLINK
#define EXT4_FEATURE_RO_COMPAT_DIR_NLINK 0x0020U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_EXTRA_ISIZE
#define EXT4_FEATURE_RO_COMPAT_EXTRA_ISIZE 0x0040U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_HAS_SNAPSHOT
#define EXT4_FEATURE_RO_COMPAT_HAS_SNAPSHOT 0x0080U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_QUOTA
#define EXT4_FEATURE_RO_COMPAT_QUOTA 0x0100U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_BIGALLOC
#define EXT4_FEATURE_RO_COMPAT_BIGALLOC 0x0200U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_METADATA_CSUM
#define EXT4_FEATURE_RO_COMPAT_METADATA_CSUM 0x0400U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_REPLICA
#define EXT4_FEATURE_RO_COMPAT_REPLICA 0x0800U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_READONLY
#define EXT4_FEATURE_RO_COMPAT_READONLY 0x1000U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_PROJECT
#define EXT4_FEATURE_RO_COMPAT_PROJECT 0x2000U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_SHARED_BLOCKS
#define EXT4_FEATURE_RO_COMPAT_SHARED_BLOCKS 0x4000U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_VERITY
#define EXT4_FEATURE_RO_COMPAT_VERITY 0x8000U
#endif
#ifndef EXT4_FEATURE_RO_COMPAT_ORPHAN_PRESENT
#define EXT4_FEATURE_RO_COMPAT_ORPHAN_PRESENT 0x10000U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_MMP
#define EXT4_FEATURE_INCOMPAT_MMP 0x0100U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_FLEX_BG
#define EXT4_FEATURE_INCOMPAT_FLEX_BG 0x0200U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_EA_INODE
#define EXT4_FEATURE_INCOMPAT_EA_INODE 0x0400U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_DIRDATA
#define EXT4_FEATURE_INCOMPAT_DIRDATA 0x1000U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_CSUM_SEED
#define EXT4_FEATURE_INCOMPAT_CSUM_SEED 0x2000U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_LARGEDIR
#define EXT4_FEATURE_INCOMPAT_LARGEDIR 0x4000U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_INLINE_DATA
#define EXT4_FEATURE_INCOMPAT_INLINE_DATA 0x8000U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_ENCRYPT
#define EXT4_FEATURE_INCOMPAT_ENCRYPT 0x10000U
#endif
#ifndef EXT4_FEATURE_INCOMPAT_CASEFOLD
#define EXT4_FEATURE_INCOMPAT_CASEFOLD 0x20000U
#endif

#define EXT4_SUPERBLOCK_OFFSET 1024U
#define SUPERBLOQUE_BYTES 1024U
#define DESC_SIZE_LEGACY 32U
#define MAX_BLOQUES_DIR 4096
#define MAX_EXTENTS 4096
#define TIPO_DESCONOCIDO 0

/* Decodificación explícita little-endian (x86_64) */
static uint16_t le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint64_t le64(const uint8_t *p) {
    return (uint64_t)le32(p) | ((uint64_t)le32(p + 4) << 32);
}

/* Tablas para traducir las mascaras de caracteristicas a nombres */
struct flag_info {
    uint32_t mask;
    const char *name;
};

static const struct flag_info flags_compat[] = {
    { EXT2_FEATURE_COMPAT_DIR_PREALLOC,    "DIR_PREALLOC" },
    { EXT2_FEATURE_COMPAT_IMAGIC_INODES,   "IMAGIC_INODES" },
    { EXT3_FEATURE_COMPAT_HAS_JOURNAL,     "HAS_JOURNAL" },
    { EXT2_FEATURE_COMPAT_EXT_ATTR,        "EXT_ATTR" },
    { EXT2_FEATURE_COMPAT_RESIZE_INODE,    "RESIZE_INODE" },
    { EXT2_FEATURE_COMPAT_DIR_INDEX,       "DIR_INDEX" },
    { EXT2_FEATURE_COMPAT_LAZY_BG,         "LAZY_BG" },
    { EXT2_FEATURE_COMPAT_EXCLUDE_BITMAP,  "EXCLUDE_BITMAP" },
    { EXT4_FEATURE_COMPAT_SPARSE_SUPER2,   "SPARSE_SUPER2" },
    { EXT4_FEATURE_COMPAT_FAST_COMMIT,     "FAST_COMMIT" },
    { EXT4_FEATURE_COMPAT_STABLE_INODES,   "STABLE_INODES" },
    { EXT4_FEATURE_COMPAT_ORPHAN_FILE,     "ORPHAN_FILE" }
};

static const struct flag_info flags_incompat[] = {
    { EXT2_FEATURE_INCOMPAT_COMPRESSION,   "COMPRESSION" },
    { EXT2_FEATURE_INCOMPAT_FILETYPE,      "FILETYPE" },
    { EXT3_FEATURE_INCOMPAT_RECOVER,       "RECOVER" },
    { EXT3_FEATURE_INCOMPAT_JOURNAL_DEV,   "JOURNAL_DEV" },
    { EXT2_FEATURE_INCOMPAT_META_BG,       "META_BG" },
    { EXT4_FEATURE_INCOMPAT_EXTENTS,       "EXTENTS" },
    { EXT4_FEATURE_INCOMPAT_64BIT,         "64BIT" },
    { EXT4_FEATURE_INCOMPAT_MMP,           "MMP" },
    { EXT4_FEATURE_INCOMPAT_FLEX_BG,       "FLEX_BG" },
    { EXT4_FEATURE_INCOMPAT_EA_INODE,      "EA_INODE" },
    { EXT4_FEATURE_INCOMPAT_DIRDATA,       "DIRDATA" },
    { EXT4_FEATURE_INCOMPAT_CSUM_SEED,     "CSUM_SEED" },
    { EXT4_FEATURE_INCOMPAT_LARGEDIR,      "LARGEDIR" },
    { EXT4_FEATURE_INCOMPAT_INLINE_DATA,   "INLINE_DATA" },
    { EXT4_FEATURE_INCOMPAT_ENCRYPT,       "ENCRYPT" },
    { EXT4_FEATURE_INCOMPAT_CASEFOLD,      "CASEFOLD" }
};

static const struct flag_info flags_ro[] = {
    { EXT2_FEATURE_RO_COMPAT_SPARSE_SUPER,  "SPARSE_SUPER" },
    { EXT2_FEATURE_RO_COMPAT_LARGE_FILE,    "LARGE_FILE" },
    { EXT2_FEATURE_RO_COMPAT_BTREE_DIR,     "BTREE_DIR" },
    { EXT4_FEATURE_RO_COMPAT_HUGE_FILE,     "HUGE_FILE" },
    { EXT4_FEATURE_RO_COMPAT_GDT_CSUM,      "GDT_CSUM" },
    { EXT4_FEATURE_RO_COMPAT_DIR_NLINK,     "DIR_NLINK" },
    { EXT4_FEATURE_RO_COMPAT_EXTRA_ISIZE,   "EXTRA_ISIZE" },
    { EXT4_FEATURE_RO_COMPAT_HAS_SNAPSHOT,  "HAS_SNAPSHOT" },
    { EXT4_FEATURE_RO_COMPAT_QUOTA,         "QUOTA" },
    { EXT4_FEATURE_RO_COMPAT_BIGALLOC,      "BIGALLOC" },
    { EXT4_FEATURE_RO_COMPAT_METADATA_CSUM, "METADATA_CSUM" },
    { EXT4_FEATURE_RO_COMPAT_REPLICA,       "REPLICA" },
    { EXT4_FEATURE_RO_COMPAT_READONLY,      "READONLY" },
    { EXT4_FEATURE_RO_COMPAT_PROJECT,       "PROJECT" },
    { EXT4_FEATURE_RO_COMPAT_SHARED_BLOCKS, "SHARED_BLOCKS" },
    { EXT4_FEATURE_RO_COMPAT_VERITY,        "VERITY" },
    { EXT4_FEATURE_RO_COMPAT_ORPHAN_PRESENT,"ORPHAN_PRESENT" }
};

static const struct flag_info flags_sb[] = {
    { 0x0001U, "SIGNED_HASH" },
    { 0x0002U, "UNSIGNED_HASH" },
    { 0x0004U, "TEST_FILESYS" },
    { 0x0010U, "IS_SNAPSHOT" },
    { 0x0020U, "FIX_SNAPSHOT" },
    { 0x0040U, "FIX_EXCLUDE" }
};

/* Impresores de campos: siempre muestran nombre, offset y valor */
static void campo_u8(const char *nombre, unsigned off, uint8_t valor) {
    printf("  %-30s [@0x%03X] : %u\n", nombre, off, (unsigned)valor);
}

static void campo_u16(const char *nombre, unsigned off, uint16_t valor) {
    printf("  %-30s [@0x%03X] : %u\n", nombre, off, (unsigned)valor);
}

static void campo_i16(const char *nombre, unsigned off, int16_t valor) {
    printf("  %-30s [@0x%03X] : %d\n", nombre, off, (int)valor);
}

static void campo_u32(const char *nombre, unsigned off, uint32_t valor) {
    printf("  %-30s [@0x%03X] : %u\n", nombre, off, valor);
}

static void campo_u64(const char *nombre, unsigned off, uint64_t valor) {
    printf("  %-30s [@0x%03X] : %llu\n", nombre, off, (unsigned long long)valor);
}

static void campo_texto(const char *nombre, unsigned off, const uint8_t *campo, size_t n) {
    char texto[65];
    size_t len = 0;

    while (len < n && campo[len] != '\0')
        len++;
    if (len > sizeof(texto) - 1)
        len = sizeof(texto) - 1;
    memcpy(texto, campo, len);
    texto[len] = '\0';
    printf("  %-30s [@0x%03X] : \"%s\"\n", nombre, off, texto);
}

static void campo_hex(const char *nombre, unsigned off, const uint8_t *p, unsigned n) {
    unsigned i;

    printf("  %-30s [@0x%03X] : ", nombre, off);
    for (i = 0; i < n; i++)
        printf("%s%02X", i ? " " : "", p[i]);
    putchar('\n');
}

static void campo_hex32(const char *nombre, unsigned off, const uint8_t *p, unsigned n) {
    unsigned i;

    printf("  %-30s [@0x%03X] : ", nombre, off);
    for (i = 0; i < n; i++)
        printf("%s0x%08X", i ? " " : "", le32(p + (size_t)i * 4));
    putchar('\n');
}

static void campo_tiempo(const char *nombre, unsigned off, uint64_t epoch) {
    char buf[32];
    time_t seg = (time_t)epoch;
    struct tm *tmv = gmtime(&seg);

    if (tmv != NULL && strftime(buf, sizeof(buf), "%Y-%m-%d %H:%M:%S", tmv) != 0)
        printf("  %-30s [@0x%03X] : %llu (%s UTC)\n",
               nombre, off, (unsigned long long)epoch, buf);
    else
        printf("  %-30s [@0x%03X] : %llu\n", nombre, off, (unsigned long long)epoch);
}

static void campo_flags(const char *nombre, unsigned off, uint32_t valor,
                        const struct flag_info *tabla, size_t n) {
    size_t i;
    uint32_t conocidos = 0, resto;

    printf("  %-30s [@0x%03X] : 0x%08X (", nombre, off, valor);
    for (i = 0; i < n; i++) {
        if (valor & tabla[i].mask) {
            printf("%s%s", conocidos ? ", " : "", tabla[i].name);
            conocidos |= tabla[i].mask;
        }
    }
    resto = valor & ~conocidos;
    if (resto)
        printf("%s0x%X", conocidos ? ", " : "", resto);
    if (!conocidos && !resto)
        putchar('-');
    printf(")\n");
}

/* Dirección de un bloque en bytes */
static off_t direccion_bloque(uint64_t bloque, unsigned block_size) {
    return (off_t)(bloque * (uint64_t)block_size);
}

/* Lee un bloque completo en el buffer (block_size <= 4096 en este programa) */
static int leer_bloque(int fd, uint64_t bloque, unsigned block_size, uint8_t *buf) {
    if (lseek(fd, direccion_bloque(bloque, block_size), SEEK_SET) < 0)
        return -1;
    if (read(fd, buf, block_size) != (ssize_t)block_size)
        return -1;
    return 0;
}

/* Lee el superbloque desde el byte 1024 y valida el magic */
static int leer_superbloque(int fd, uint8_t sb[SUPERBLOQUE_BYTES]) {
    if (lseek(fd, EXT4_SUPERBLOCK_OFFSET, SEEK_SET) < 0)
        return -1;
    if (read(fd, sb, SUPERBLOQUE_BYTES) != (ssize_t)SUPERBLOQUE_BYTES)
        return -1;
    if (le16(sb + 0x38) != EXT2_SUPER_MAGIC)
        return -2;
    return 0;
}

static unsigned tamano_bloque(const uint8_t sb[SUPERBLOQUE_BYTES]) {
    return 1024U << le32(sb + 0x18);
}

/* UUID en texto: 4-2-2-2-6 bytes en hexadecimal */
static void imprimir_uuid(const uint8_t sb[SUPERBLOQUE_BYTES]) {
    static const unsigned grupos[5] = { 4, 2, 2, 2, 6 };
    unsigned desplazamiento = 0;
    unsigned i, j;

    for (i = 0; i < 5; i++) {
        if (i > 0)
            putchar('-');
        for (j = 0; j < grupos[i]; j++)
            printf("%02x", sb[0x68 + desplazamiento + j]);
        desplazamiento += grupos[i];
    }
    putchar('\n');
}

/* Nombres simbolicos de algunos campos enumerados */
static const char *nombre_estado(uint16_t v) {
    if (v & EXT2_ERROR_FS)
        return "ERROR_FS";
    if (v & EXT2_VALID_FS)
        return "VALID_FS, limpio";
    return "desconocido";
}

static const char *nombre_error(uint16_t v) {
    switch (v) {
        case EXT2_ERRORS_CONTINUE: return "CONTINUE";
        case EXT2_ERRORS_RO: return "REMOUNT_RO";
        case EXT2_ERRORS_PANIC: return "PANIC";
        default: return "desconocido";
    }
}

static const char *nombre_os(uint32_t v) {
    switch (v) {
        case 0: return "Linux";
        case 1: return "HURD";
        case EXT2_OBSO_OS_MASIX: return "MASIX (obsoleto)";
        case 3: return "FreeBSD";
        case 4: return "Lites";
        default: return "desconocido";
    }
}

static const char *nombre_revision(uint32_t v) {
    if (v == EXT2_GOOD_OLD_REV)
        return "GOOD_OLD_REV";
    if (v == EXT2_DYNAMIC_REV)
        return "DYNAMIC_REV";
    return "desconocido";
}

static const char *nombre_hash(uint8_t v) {
    switch (v) {
        case 0: return "legacy";
        case 1: return "half_md4";
        case 2: return "tea";
        case 6: return "siphash";
        default: return "desconocido";
    }
}

static const char *nombre_checksum(uint8_t v) {
    if (v == 0)
        return "ninguno";
    if (v == EXT2_CRC32C_CHKSUM)
        return "crc32c";
    return "desconocido";
}

/* s_reserved[94] son 94 enteros de 32 bits: se resume y se muestra en el volcado */
static void campo_reservado(const uint8_t sb[SUPERBLOQUE_BYTES]) {
    unsigned i, n = 0, no_cero = 0;

    for (i = 0; i < 94; i++)
        if (le32(sb + 0x284 + (size_t)i * 4) != 0)
            no_cero++;

    printf("  %-30s [@0x284] : 94 x u32 (376 bytes), %u palabras no nulas",
           "s_reserved[94]", no_cero);
    if (no_cero) {
        printf("; ");
        for (i = 0; i < 94 && n < 8; i++) {
            uint32_t v = le32(sb + 0x284 + (size_t)i * 4);
            if (v) {
                printf("%s0x%08X", n ? " " : "", v);
                n++;
            }
        }
        if (no_cero > n)
            printf(" ...");
    }
    putchar('\n');
}

/* Imprime TODOS los campos del superbloque, agrupados por rango de offset */
static void imprimir_superbloque(const uint8_t sb[SUPERBLOQUE_BYTES], unsigned block_size) {
    uint64_t bloques = (uint64_t)le32(sb + 0x04) | ((uint64_t)le32(sb + 0x150) << 32);
    uint64_t reservados = (uint64_t)le32(sb + 0x08) | ((uint64_t)le32(sb + 0x154) << 32);
    uint64_t libres = (uint64_t)le32(sb + 0x0C) | ((uint64_t)le32(sb + 0x158) << 32);
    uint32_t log_cluster = le32(sb + 0x1C);
    uint16_t desc = le16(sb + 0xFE);

    printf("\n--- SUPERBLOQUE COMPLETO (1024 bytes, 0x000-0x3FF) ---\n");

    printf("\n[0x000-0x04F] Contadores y campos basicos\n");
    campo_u32("s_inodes_count", 0x000, le32(sb + 0x00));
    campo_u32("s_blocks_count", 0x004, le32(sb + 0x04));
    campo_u32("s_r_blocks_count", 0x008, le32(sb + 0x08));
    campo_u32("s_free_blocks_count", 0x00C, le32(sb + 0x0C));
    campo_u32("s_free_inodes_count", 0x010, le32(sb + 0x10));
    campo_u32("s_first_data_block", 0x014, le32(sb + 0x14));
    campo_u32("s_log_block_size", 0x018, le32(sb + 0x18));
    printf("  %-30s [@0x018] : %u bytes\n", "-> tamano de bloque", block_size);
    campo_u32("s_log_cluster_size", 0x01C, log_cluster);
    printf("  %-30s [@0x01C] : %u bytes\n", "-> tamano de cluster",
           log_cluster < 24 ? 1024U << log_cluster : 0U);
    campo_u32("s_blocks_per_group", 0x020, le32(sb + 0x20));
    campo_u32("s_clusters_per_group", 0x024, le32(sb + 0x24));
    campo_u32("s_inodes_per_group", 0x028, le32(sb + 0x28));
    campo_tiempo("s_mtime", 0x02C,
                 (uint64_t)le32(sb + 0x2C) | ((uint64_t)sb[0x275] << 32));
    campo_tiempo("s_wtime", 0x030,
                 (uint64_t)le32(sb + 0x30) | ((uint64_t)sb[0x274] << 32));
    campo_u16("s_mnt_count", 0x034, le16(sb + 0x34));
    campo_i16("s_max_mnt_count", 0x036, (int16_t)le16(sb + 0x36));
    printf("  %-30s [@0x038] : 0x%04X (EXT2/3/4)\n", "s_magic", le16(sb + 0x38));
    printf("  %-30s [@0x03A] : 0x%04X (%s)\n", "s_state", le16(sb + 0x3A),
           nombre_estado(le16(sb + 0x3A)));
    printf("  %-30s [@0x03C] : %u (%s)\n", "s_errors", le16(sb + 0x3C),
           nombre_error(le16(sb + 0x3C)));
    campo_u16("s_minor_rev_level", 0x03E, le16(sb + 0x3E));
    campo_tiempo("s_lastcheck", 0x040,
                 (uint64_t)le32(sb + 0x40) | ((uint64_t)sb[0x277] << 32));
    campo_u32("s_checkinterval", 0x044, le32(sb + 0x44));
    printf("  %-30s [@0x048] : %u (%s)\n", "s_creator_os", le32(sb + 0x48),
           nombre_os(le32(sb + 0x48)));
    printf("  %-30s [@0x04C] : %u (%s)\n", "s_rev_level", le32(sb + 0x4C),
           nombre_revision(le32(sb + 0x4C)));
    campo_u16("s_def_resuid", 0x050, le16(sb + 0x50));
    campo_u16("s_def_resgid", 0x052, le16(sb + 0x52));

    printf("\n[0x054-0x0FF] Inodos, caracteristicas y diario\n");
    campo_u32("s_first_ino", 0x054, le32(sb + 0x54));
    campo_u16("s_inode_size", 0x058, le16(sb + 0x58));
    campo_u16("s_block_group_nr", 0x05A, le16(sb + 0x5A));
    campo_flags("s_feature_compat", 0x05C, le32(sb + 0x5C),
                flags_compat, sizeof(flags_compat) / sizeof(flags_compat[0]));
    campo_flags("s_feature_incompat", 0x060, le32(sb + 0x60),
                flags_incompat, sizeof(flags_incompat) / sizeof(flags_incompat[0]));
    campo_flags("s_feature_ro_compat", 0x064, le32(sb + 0x64),
                flags_ro, sizeof(flags_ro) / sizeof(flags_ro[0]));
    printf("  %-30s [@0x068] : ", "s_uuid[16]");
    imprimir_uuid(sb);
    campo_texto("s_volume_name[16]", 0x078, sb + 0x78, 16);
    campo_texto("s_last_mounted[64]", 0x088, sb + 0x88, 64);
    campo_u32("s_algorithm_usage_bitmap", 0x0C8, le32(sb + 0xC8));
    campo_u8("s_prealloc_blocks", 0x0CC, sb[0xCC]);
    campo_u8("s_prealloc_dir_blocks", 0x0CD, sb[0xCD]);
    campo_u16("s_reserved_gdt_blocks", 0x0CE, le16(sb + 0xCE));
    campo_hex("s_journal_uuid[16]", 0x0D0, sb + 0xD0, 16);
    campo_u32("s_journal_inum", 0x0E0, le32(sb + 0xE0));
    campo_u32("s_journal_dev", 0x0E4, le32(sb + 0xE4));
    campo_u32("s_last_orphan", 0x0E8, le32(sb + 0xE8));
    campo_hex32("s_hash_seed[4]", 0x0EC, sb + 0xEC, 4);
    printf("  %-30s [@0x0FC] : %u (%s)\n", "s_def_hash_version", sb[0xFC],
           nombre_hash(sb[0xFC]));
    campo_u8("s_jnl_backup_type", 0x0FD, sb[0xFD]);
    campo_u16("s_desc_size", 0x0FE, desc);
    printf("  %-30s [@0x0FE] : %u bytes\n", "-> descriptor efectivo",
           (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) && desc >= DESC_SIZE_LEGACY
               ? desc : DESC_SIZE_LEGACY);

    printf("\n[0x100-0x1FF] Opciones, journal backup, 64 bits y errores\n");
    campo_u32("s_default_mount_opts", 0x100, le32(sb + 0x100));
    campo_u32("s_first_meta_bg", 0x104, le32(sb + 0x104));
    campo_tiempo("s_mkfs_time", 0x108,
                 (uint64_t)le32(sb + 0x108) | ((uint64_t)sb[0x276] << 32));
    campo_hex32("s_jnl_blocks[17]", 0x10C, sb + 0x10C, 17);
    campo_u32("s_blocks_count_hi", 0x150, le32(sb + 0x150));
    printf("  %-30s [@0x004+0x150] : %llu\n", "-> s_blocks_count total",
           (unsigned long long)bloques);
    campo_u32("s_r_blocks_count_hi", 0x154, le32(sb + 0x154));
    printf("  %-30s [@0x008+0x154] : %llu\n", "-> s_r_blocks_count total",
           (unsigned long long)reservados);
    campo_u32("s_free_blocks_hi", 0x158, le32(sb + 0x158));
    printf("  %-30s [@0x00C+0x158] : %llu\n", "-> s_free_blocks_count total",
           (unsigned long long)libres);
    campo_u16("s_min_extra_isize", 0x15C, le16(sb + 0x15C));
    campo_u16("s_want_extra_isize", 0x15E, le16(sb + 0x15E));
    campo_flags("s_flags", 0x160, le32(sb + 0x160),
                flags_sb, sizeof(flags_sb) / sizeof(flags_sb[0]));
    campo_u16("s_raid_stride", 0x162, le16(sb + 0x162));
    campo_u16("s_mmp_update_interval", 0x164, le16(sb + 0x164));
    campo_u64("s_mmp_block", 0x166, le64(sb + 0x166));
    campo_u32("s_raid_stripe_width", 0x170, le32(sb + 0x170));
    campo_u8("s_log_groups_per_flex", 0x174, sb[0x174]);
    printf("  %-30s [@0x175] : %u (%s)\n", "s_checksum_type", sb[0x175],
           nombre_checksum(sb[0x175]));
    campo_u8("s_encryption_level", 0x176, sb[0x176]);
    campo_u8("s_reserved_pad", 0x177, sb[0x177]);
    campo_u64("s_kbytes_written", 0x178, le64(sb + 0x178));
    campo_u32("s_snapshot_inum", 0x180, le32(sb + 0x180));
    campo_u32("s_snapshot_id", 0x184, le32(sb + 0x184));
    campo_u64("s_snapshot_r_blocks_count", 0x188, le64(sb + 0x188));
    campo_u32("s_snapshot_list", 0x190, le32(sb + 0x190));
    campo_u32("s_error_count", 0x194, le32(sb + 0x194));
    campo_tiempo("s_first_error_time", 0x198,
                 (uint64_t)le32(sb + 0x198) | ((uint64_t)sb[0x278] << 32));
    campo_u32("s_first_error_ino", 0x19C, le32(sb + 0x19C));
    campo_u64("s_first_error_block", 0x1A0, le64(sb + 0x1A0));
    campo_texto("s_first_error_func[32]", 0x1A8, sb + 0x1A8, 32);
    campo_u32("s_first_error_line", 0x1C8, le32(sb + 0x1C8));
    campo_tiempo("s_last_error_time", 0x1CC,
                 (uint64_t)le32(sb + 0x1CC) | ((uint64_t)sb[0x279] << 32));
    campo_u32("s_last_error_ino", 0x1D0, le32(sb + 0x1D0));
    campo_u32("s_last_error_line", 0x1D4, le32(sb + 0x1D4));
    campo_u64("s_last_error_block", 0x1D8, le64(sb + 0x1D8));
    campo_texto("s_last_error_func[32]", 0x1E0, sb + 0x1E0, 32);

    printf("\n[0x200-0x2FF] Opciones de montaje, cuotas y cifrado\n");
    campo_texto("s_mount_opts[64]", 0x200, sb + 0x200, 64);
    campo_u32("s_usr_quota_inum", 0x240, le32(sb + 0x240));
    campo_u32("s_grp_quota_inum", 0x244, le32(sb + 0x244));
    campo_u32("s_overhead_clusters", 0x248, le32(sb + 0x248));
    campo_hex32("s_backup_bgs[2]", 0x24C, sb + 0x24C, 2);
    campo_hex("s_encrypt_algos[4]", 0x254, sb + 0x254, 4);
    campo_hex("s_encrypt_pw_salt[16]", 0x258, sb + 0x258, 16);
    campo_u32("s_lpf_ino", 0x268, le32(sb + 0x268));
    campo_u32("s_prj_quota_inum", 0x26C, le32(sb + 0x26C));
    campo_u32("s_checksum_seed", 0x270, le32(sb + 0x270));
    campo_u8("s_wtime_hi", 0x274, sb[0x274]);
    campo_u8("s_mtime_hi", 0x275, sb[0x275]);
    campo_u8("s_mkfs_time_hi", 0x276, sb[0x276]);
    campo_u8("s_lastcheck_hi", 0x277, sb[0x277]);
    campo_u8("s_first_error_time_hi", 0x278, sb[0x278]);
    campo_u8("s_last_error_time_hi", 0x279, sb[0x279]);
    campo_u8("s_first_error_errcode", 0x27A, sb[0x27A]);
    campo_u8("s_last_error_errcode", 0x27B, sb[0x27B]);
    campo_u16("s_encoding", 0x27C, le16(sb + 0x27C));
    campo_u16("s_encoding_flags", 0x27E, le16(sb + 0x27E));
    campo_u32("s_orphan_file_inum", 0x280, le32(sb + 0x280));

    printf("\n[0x284-0x3FF] Reservado y checksum\n");
    campo_reservado(sb);
    campo_u32("s_checksum", 0x3FC, le32(sb + 0x3FC));
}

/* Volcado crudo de los 1024 bytes: offset, hexadecimal y ASCII */
static void imprimir_dump_superbloque(const uint8_t sb[SUPERBLOQUE_BYTES]) {
    unsigned i, j;

    printf("\n--- VOLCADO CRUDO DEL SUPERBLOQUE (1024 bytes) ---\n");
    printf("Offset   Hex                                                               ASCII\n");
    printf("--------------------------------------------------------------------------------\n");
    for (i = 0; i < SUPERBLOQUE_BYTES; i += 16) {
        printf("0x%03X  ", i);
        for (j = 0; j < 16; j++)
            printf("%02X ", sb[i + j]);
        printf(" |");
        for (j = 0; j < 16; j++) {
            int c = sb[i + j];
            putchar(c >= 0x20 && c <= 0x7E ? c : '.');
        }
        printf("|\n");
    }
}

/* Numero de grupos y tamaño de descriptor */
static unsigned numero_grupos(const uint8_t sb[SUPERBLOQUE_BYTES]) {
    uint64_t bloques = (uint64_t)le32(sb + 0x04) |
                       ((uint64_t)le32(sb + 0x150) << 32);
    uint64_t primero = le32(sb + 0x14);
    uint32_t por_grupo = le32(sb + 0x20);

    if (por_grupo == 0)
        return 1;
    return (unsigned)((bloques - primero + por_grupo - 1) / por_grupo);
}

static unsigned tamano_descriptor(const uint8_t sb[SUPERBLOQUE_BYTES]) {
    uint16_t desc = le16(sb + 0xFE);
    if ((le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) && desc >= DESC_SIZE_LEGACY)
        return desc;
    return DESC_SIZE_LEGACY;
}

/* Direccion de la GDT (despues del superbloque) */
static uint64_t direccion_gdt(const uint8_t sb[SUPERBLOQUE_BYTES]) {
    return (uint64_t)(le32(sb + 0x14) + 1U);
}

/* Numero de bloques que ocupa la tabla de inodos de un grupo */
static uint64_t bloques_tabla_inodos(const uint8_t sb[SUPERBLOQUE_BYTES], unsigned grupo) {
    uint32_t por_grupo = le32(sb + 0x28);
    uint32_t total = le32(sb + 0x00);
    uint64_t inodos = por_grupo;
    uint64_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
    uint64_t block_size = 1024U << le32(sb + 0x18);

    if ((uint64_t)grupo * por_grupo < total) {
        uint64_t restantes = total - (uint64_t)grupo * por_grupo;
        if (restantes < inodos)
            inodos = restantes;
    }
    return (inodos * inode_size + block_size - 1) / block_size;
}

/* Lee la GDT completa e imprime las direcciones de cada seccion */
static int leer_gdt(int fd, const uint8_t sb[SUPERBLOQUE_BYTES], unsigned block_size,
                    uint8_t **tabla, unsigned *num_grupos, unsigned *desc_size) {
    uint64_t gdt_bloque = direccion_gdt(sb);
    unsigned grupos = numero_grupos(sb);
    unsigned desc = tamano_descriptor(sb);
    uint64_t bytes = (uint64_t)grupos * desc;
    uint64_t bloques = (bytes + block_size - 1) / block_size;
    uint8_t *buf;
    unsigned i;

    *tabla = NULL;
    *num_grupos = grupos;
    *desc_size = desc;

    buf = (uint8_t *)malloc((size_t)(bloques * block_size));
    if (buf == NULL)
        return -1;

    if (lseek(fd, direccion_bloque(gdt_bloque, block_size), SEEK_SET) < 0 ||
        read(fd, buf, (size_t)(bloques * block_size)) != (ssize_t)(bloques * block_size)) {
        free(buf);
        return -1;
    }

    printf("\n--- DIRECCIONES DE SECCIONES ---\n");
    printf("Boot block            : byte 0 - %u\n", block_size - 1);
    printf("Superbloque           : byte %u - %u\n",
           EXT4_SUPERBLOCK_OFFSET, EXT4_SUPERBLOCK_OFFSET + SUPERBLOQUE_BYTES - 1);
    printf("GDT                   : bloque %llu (byte %llu), %u bytes/descriptor, %u grupos\n",
           (unsigned long long)gdt_bloque,
           (unsigned long long)(gdt_bloque * block_size), desc, grupos);

    for (i = 0; i < grupos; i++) {
        const uint8_t *d = buf + (size_t)i * desc;
        uint64_t bitmap_bloques = le32(d);
        uint64_t bitmap_inodos = le32(d + 4);
        uint64_t tabla_inodos = le32(d + 8);
        uint64_t primero = le32(sb + 0x14) + (uint64_t)i * le32(sb + 0x20);
        uint64_t fin = primero + le32(sb + 0x20) - 1;
        uint64_t total = (uint64_t)le32(sb + 0x04) |
                         ((uint64_t)le32(sb + 0x150) << 32);
        uint64_t datos;

        if (desc == 64) {
            bitmap_bloques |= (uint64_t)le32(d + 0x20) << 32;
            bitmap_inodos |= (uint64_t)le32(d + 0x24) << 32;
            tabla_inodos |= (uint64_t)le32(d + 0x28) << 32;
        }
        /* Los datos empiezan justo despues de la tabla de inodos del grupo */
        datos = tabla_inodos + bloques_tabla_inodos(sb, i);
        if (fin >= total)
            fin = total - 1;
        if (datos > fin)
            datos = fin;

        printf("  Grupo %-3u: block bitmap=%llu, inode bitmap=%llu, inode table=%llu, "
               "data blocks=%llu..%llu\n",
               i, (unsigned long long)bitmap_bloques, (unsigned long long)bitmap_inodos,
               (unsigned long long)tabla_inodos, (unsigned long long)datos,
               (unsigned long long)fin);
    }

    *tabla = buf;
    return 0;
}

/* Direccion en disco del inodo solicitado */
static uint64_t direccion_inodo(const uint8_t sb[SUPERBLOQUE_BYTES],
                                const uint8_t *desc, unsigned desc_size,
                                uint32_t ino) {
    uint32_t por_grupo = le32(sb + 0x28);
    uint32_t grupo = (ino - 1) / por_grupo;
    uint32_t indice = (ino - 1) % por_grupo;
    uint32_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
    uint32_t block_size = 1024U << le32(sb + 0x18);
    uint64_t tabla = le32(desc + (size_t)grupo * desc_size + 8);
    uint64_t desplazamiento = (uint64_t)indice * inode_size;
    uint64_t bloque = tabla + desplazamiento / block_size;

    (void)desc_size;
    return bloque * block_size + desplazamiento % block_size;
}

/* Lee el inodo raiz en un buffer de 256 bytes */
static int leer_inodo(int fd, const uint8_t sb[SUPERBLOQUE_BYTES],
                      const uint8_t *gdt, unsigned desc_size,
                      uint32_t ino, uint8_t inodo[256]) {
    uint32_t inode_size = le16(sb + 0x58) ? le16(sb + 0x58) : 128U;
    uint64_t offset = direccion_inodo(sb, gdt, desc_size, ino);

    if (inode_size > 256)
        inode_size = 256;
    if (lseek(fd, (off_t)offset, SEEK_SET) < 0)
        return -1;
    if (read(fd, inodo, inode_size) != (ssize_t)inode_size)
        return -1;
    return 0;
}

/* Recorre un nodo del arbol de extents y acumula bloques fisicos */
static void recorrer_extents(int fd, const uint8_t *nodo, unsigned block_size,
                             uint32_t *salida, int *n, int max) {
    uint16_t magic = le16(nodo);
    uint16_t entradas = le16(nodo + 2);
    uint16_t profundidad = le16(nodo + 6);
    uint16_t max_entradas = (uint16_t)((block_size - 12U) / 12U);
    uint16_t i, j;

    if (magic != 0xF30A || entradas > max_entradas || *n >= max)
        return;

    for (i = 0; i < entradas && *n < max; i++) {
        const uint8_t *e = nodo + 12 + (size_t)i * 12;
        uint16_t longitud;

        if (profundidad == 0) {
            uint64_t inicio = (uint64_t)le32(e + 8) | ((uint64_t)le16(e + 6) << 32);
            longitud = le16(e + 4);
            if (longitud > 32768)
                longitud -= 32768; /* extent inicializado */
            for (j = 0; j < longitud && *n < max; j++)
                salida[(*n)++] = (uint32_t)(inicio + j);
        } else {
            uint64_t hoja = (uint64_t)le32(e + 4) | ((uint64_t)le16(e + 8) << 32);
            uint8_t buf[4096];
            if (block_size > sizeof(buf))
                continue;
            if (leer_bloque(fd, hoja, block_size, buf) != 0)
                continue;
            recorrer_extents(fd, buf, block_size, salida, n, max);
        }
    }
}

/* Agrega bloques de una tabla indirecta de punteros */
static void agregar_indirectos(int fd, uint32_t bloque_indirecto, unsigned block_size,
                               uint32_t *salida, int *n, int max) {
    uint8_t buf[4096];
    uint32_t i;

    if (bloque_indirecto == 0 || block_size > sizeof(buf) || *n >= max)
        return;
    if (leer_bloque(fd, bloque_indirecto, block_size, buf) != 0)
        return;
    for (i = 0; i < block_size / 4 && *n < max; i++) {
        uint32_t ptr = le32(buf + (size_t)i * 4);
        if (ptr != 0)
            salida[(*n)++] = ptr;
    }
}

/* Resuelve todos los bloques de datos del inodo (extents o directos) */
static int resolver_bloques(int fd, const uint8_t sb[SUPERBLOQUE_BYTES],
                            const uint8_t inodo[256], unsigned block_size,
                            uint32_t *salida, int max) {
    uint32_t flags = le32(inodo + 0x20);
    int n = 0;
    int i;

    if (flags & EXT4_EXTENTS_FL) {
        recorrer_extents(fd, inodo + 0x28, block_size, salida, &n, max);
        return n;
    }

    for (i = 0; i < 12 && n < max; i++) {
        uint32_t ptr = le32(inodo + 0x28 + (size_t)i * 4);
        if (ptr != 0)
            salida[n++] = ptr;
    }
    if (n < max)
        agregar_indirectos(fd, le32(inodo + 0x28 + 12 * 4), block_size, salida, &n, max);
    if (n < max) {
        uint8_t buf[4096];
        uint32_t doble = le32(inodo + 0x28 + 13 * 4);
        uint32_t k;
        if (doble != 0 && block_size <= sizeof(buf) &&
            leer_bloque(fd, doble, block_size, buf) == 0) {
            for (k = 0; k < block_size / 4 && n < max; k++)
                agregar_indirectos(fd, le32(buf + (size_t)k * 4), block_size, salida, &n, max);
        }
    }
    (void)sb;
    return n;
}

/* Nombre deltipo de entrada de directorio */
static const char *nombre_tipo(uint8_t tipo) {
    switch (tipo) {
        case 1: return "file";
        case 2: return "dir";
        case 3: return "chrdev";
        case 4: return "blkdev";
        case 5: return "fifo";
        case 6: return "sock";
        case 7: return "symlink";
        default: return "unknown";
    }
}

/* Recorre TODOS los bloques del directorio raiz sin opendir/readdir */
static void imprimir_directorio(int fd, unsigned block_size,
                                const uint32_t *bloques, int total) {
    uint8_t buf[4096];
    int b;

    printf("\n--- CONTENIDO DEL DIRECTORIO RAIZ ---\n");
    printf("%-10s %-9s %-9s %-9s %s\n", "Inodo", "RecLen", "NameLen", "Tipo", "Nombre");
    printf("------------------------------------------------------------\n");

    for (b = 0; b < total; b++) {
        uint32_t pos = 0;

        if (block_size > sizeof(buf) || leer_bloque(fd, bloques[b], block_size, buf) != 0) {
            printf("[!] No se pudo leer el bloque %u\n", bloques[b]);
            continue;
        }

        while ((size_t)pos + 8 <= block_size) {
            uint32_t ino = le32(buf + pos);
            uint16_t rec_len = le16(buf + pos + 4);
            uint8_t name_len = buf[pos + 6];
            uint8_t tipo = buf[pos + 7];
            char nombre[EXT2_NAME_LEN + 1];
            uint16_t copia;

            if (rec_len < 8 || (size_t)pos + rec_len > block_size)
                break;

            if (ino != 0) {
                copia = name_len;
                if (copia > EXT2_NAME_LEN)
                    copia = EXT2_NAME_LEN;
                memcpy(nombre, buf + pos + 8, copia);
                nombre[copia] = '\0';
                printf("%-10u %-9u %-9u %-9s %s\n", ino, rec_len, name_len,
                       nombre_tipo(tipo), nombre);
            }
            pos += rec_len;
        }
    }
    printf("------------------------------------------------------------\n");
    printf("Bloques de directorio recorridos: %d\n", total);
}

int main(int argc, char *argv[]) {
    const char *device;
    struct stat st;
    uint8_t sb[SUPERBLOQUE_BYTES];
    uint8_t *gdt = NULL;
    uint8_t inodo[256];
    uint32_t bloques[MAX_BLOQUES_DIR];
    unsigned block_size, desc_size, grupos;
    int fd, total;
    uint64_t offset_inodo;

    if (argc < 2) {
        fprintf(stderr, "Uso: %s <unidad_ext4>\n", argv[0]);
        fprintf(stderr, "Ejemplo: sudo %s /dev/nvme0n1p1\n", argv[0]);
        return 1;
    }
    device = argv[1];

    if (stat(device, &st) != 0) {
        perror("Error al consultar la unidad");
        return 1;
    }
    if (!S_ISBLK(st.st_mode)) {
        fprintf(stderr, "Error: %s no es una unidad de bloque real.\n", device);
        fprintf(stderr, "Este programa solo acepta la unidad ext4 real, no imagenes.\n");
        return 1;
    }

    fd = open(device, O_RDONLY);
    if (fd < 0) {
        perror("Error al abrir el dispositivo (asegurate de ejecutar con sudo/permisos)");
        return 1;
    }

    if (leer_superbloque(fd, sb) != 0) {
        fprintf(stderr, "Error: no es ext2/ext3/ext4 (magic: 0x%X)\n", le16(sb + 0x38));
        close(fd);
        return 1;
    }

    block_size = tamano_bloque(sb);
    imprimir_superbloque(sb, block_size);
    imprimir_dump_superbloque(sb);

    if (leer_gdt(fd, sb, block_size, &gdt, &grupos, &desc_size) != 0) {
        perror("Error al leer la tabla de descriptores de grupo");
        close(fd);
        return 1;
    }

    offset_inodo = direccion_inodo(sb, gdt, desc_size, EXT2_ROOT_INO);
    printf("\nInodo raiz (%u): byte %llu\n", EXT2_ROOT_INO,
           (unsigned long long)offset_inodo);

    if (leer_inodo(fd, sb, gdt, desc_size, EXT2_ROOT_INO, inodo) != 0) {
        perror("Error al leer el inodo raiz");
        free(gdt);
        close(fd);
        return 1;
    }

    printf("Tamano del directorio raiz: %u bytes\n", le32(inodo + 4));
    printf("Flags del inodo raiz      : 0x%X (extents=%s)\n", le32(inodo + 0x20),
           (le32(inodo + 0x20) & EXT4_EXTENTS_FL) ? "si" : "no");

    total = resolver_bloques(fd, sb, inodo, block_size, bloques, MAX_BLOQUES_DIR);
    if (total <= 0) {
        printf("El directorio raiz no tiene bloques de datos legibles.\n");
    } else {
        printf("Bloques de datos del directorio raiz: %d\n", total);
        imprimir_directorio(fd, block_size, bloques, total);
    }

    free(gdt);
    close(fd);
    return 0;
}
