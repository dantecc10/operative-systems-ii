#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <sys/stat.h>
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

#define EXT4_SUPERBLOCK_OFFSET 1024U
#define SUPERBLOQUE_BYTES 1024U
#define DESC_SIZE_LEGACY 32U
#define MAX_BLOQUES_DIR 4096
#define MAX_EXTENTS 4096
#define TIPO_DESCONOCIDO 0

/* Descodificacion explicita little-endian (x86_64) */
static uint16_t le16(const uint8_t *p) {
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t le32(const uint8_t *p) {
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

/* Direccion de un bloque en bytes */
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

/* Imprime un campo de 16 bytes como cadena, sin suponer terminador */
static void imprimir_campo16(const uint8_t *campo) {
    char texto[17];
    size_t n = 0;

    while (n < 16 && campo[n] != '\0')
        n++;
    memcpy(texto, campo, n);
    texto[n] = '\0';
    printf("%s\n", texto);
}

/* Imprime todos los campos relevantes del superbloque */
static void imprimir_superbloque(const uint8_t sb[SUPERBLOQUE_BYTES], unsigned block_size) {
    uint64_t bloques = (uint64_t)le32(sb + 0x04);
    uint64_t libres = (uint64_t)le32(sb + 0x0C);

    if (le32(sb + 0x150) != 0) {
        bloques |= (uint64_t)le32(sb + 0x150) << 32;
        libres |= (uint64_t)le32(sb + 0x158) << 32;
    }

    printf("\n--- SUPERBLOQUE COMPLETO ---\n");
    printf("Magic Number          : 0x%X (EXT2/3/4)\n", le16(sb + 0x38));
    printf("Total de inodos       : %u\n", le32(sb + 0x00));
    printf("Total de bloques      : %llu\n", (unsigned long long)bloques);
    printf("Bloques reservados    : %u\n", le32(sb + 0x08));
    printf("Bloques libres        : %llu\n", (unsigned long long)libres);
    printf("Inodos libres         : %u\n", le32(sb + 0x10));
    printf("Primer bloque de datos: %u\n", le32(sb + 0x14));
    printf("s_log_block_size      : %u\n", le32(sb + 0x18));
    printf("Tamaño de bloque      : %u bytes\n", block_size);
    printf("Bloques por grupo     : %u\n", le32(sb + 0x20));
    printf("Inodos por grupo      : %u\n", le32(sb + 0x28));
    printf("Ultimo montaje (epoch): %u\n", le32(sb + 0x2C));
    printf("Ultima escritura      : %u\n", le32(sb + 0x30));
    printf("Numero de montajes    : %u de %u\n", le16(sb + 0x34), le16(sb + 0x36));
    printf("Estado / errores      : 0x%X / 0x%X\n", le16(sb + 0x3A), le16(sb + 0x3C));
    printf("Revision level        : %u (minor %u)\n", le32(sb + 0x4C), le16(sb + 0x3E));
    printf("Ultima verificacion   : %u (cada %u s)\n", le32(sb + 0x40), le32(sb + 0x44));
    printf("Sistema creador       : %u\n", le32(sb + 0x48));
    printf("Primer inodo normal   : %u\n", le32(sb + 0x54));
    printf("Tamaño de inodo       : %u bytes\n", le16(sb + 0x58));
    printf("Numero de grupo       : %u\n", le16(sb + 0x5A));
    printf("Characteristicas      : 0x%08X\n", le32(sb + 0x5C));
    printf("Incompatibles         : 0x%08X (64BIT=%s, EXTENTS=%s)\n",
           le32(sb + 0x60),
           (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) ? "si" : "no",
           (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_EXTENTS) ? "si" : "no");
    printf("Solo lectura compat.  : 0x%08X\n", le32(sb + 0x64));
    printf("UUID                  : ");
    imprimir_uuid(sb);
    printf("Nombre del volumen    : ");
    imprimir_campo16(sb + 0x78);
    printf("Ultimo punto montaje  : ");
    imprimir_campo16(sb + 0x88);
    printf("Journal inodo / device: %u / %u\n", le32(sb + 0xE0), le32(sb + 0xE4));
    printf("Tamano de descriptor  : %u bytes\n",
           (le32(sb + 0x60) & EXT4_FEATURE_INCOMPAT_64BIT) && le16(sb + 0xFE)
               ? le16(sb + 0xFE) : DESC_SIZE_LEGACY);
    printf("Flags del superbloque : 0x%08X\n", le32(sb + 0x160));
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
