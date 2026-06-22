#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/mman.h>
#include <elf.h>

char debug_mode;

struct elf_file {
    int fd;
    void *map_start;
    off_t size;
    char name[128];
};
struct elf_file files[2] = {{-1, NULL, 0, ""}, {-1, NULL, 0, ""}};

struct fun_desc {
    char *name;
    char index;
    void (*fun)();
};

void toggle_debug_mode() {
    if (debug_mode == 0) {
        debug_mode = 1;
        fprintf(stderr, "Debug flag now on\n");
    } else {
        debug_mode = 0;
        fprintf(stderr, "Debug flag now off\n");
    }
}

void examine_elf() {
    int slot = -1;
    for (int i = 0; i < 2; i++)
        if (files[i].fd == -1) {
            slot = i;
            break;
        }
    if (slot == -1) {
        printf("Already have 2 ELF files open\n");
        return;
    }

    char name[128];
    printf("Enter ELF file name:\n");
    if (fgets(name, sizeof(name), stdin) == NULL)
        return;
    name[strcspn(name, "\n")] = '\0';

    int fd = open(name, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return;
    }

    off_t size = lseek(fd, 0, SEEK_END);
    if (size < 0) {
        perror("lseek");
        close(fd);
        return;
    }

    void *map_start = mmap(NULL, size, PROT_READ, MAP_PRIVATE, fd, 0);
    if (map_start == MAP_FAILED) {
        perror("mmap");
        close(fd);
        return;
    }

    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)map_start;
    if (memcmp(ehdr->e_ident, ELFMAG, SELFMAG) != 0) {
        printf("Not an ELF file\n");
        munmap(map_start, size);
        close(fd);
        return;
    }

    files[slot].fd = fd;
    files[slot].map_start = map_start;
    files[slot].size = size;
    strcpy(files[slot].name, name);

    printf("Magic: %c%c%c\n",
           ehdr->e_ident[EI_MAG1], ehdr->e_ident[EI_MAG2], ehdr->e_ident[EI_MAG3]);
    char *enc;
    if (ehdr->e_ident[EI_DATA] == ELFDATA2LSB)
        enc = "2's complement, little endian";
    else if (ehdr->e_ident[EI_DATA] == ELFDATA2MSB)
        enc = "2's complement, big endian";
    else
        enc = "none";
    printf("Data: %s\n", enc);
    printf("Entry point address: 0x%x\n", ehdr->e_entry);
    printf("Start of section headers: %d (bytes into file)\n", ehdr->e_shoff);
    printf("Number of section headers: %d\n", ehdr->e_shnum);
    printf("Size of section headers: %d (bytes)\n", ehdr->e_shentsize);
    printf("Start of program headers: %d (bytes into file)\n", ehdr->e_phoff);
    printf("Number of program headers: %d\n", ehdr->e_phnum);
    printf("Size of program headers: %d (bytes)\n", ehdr->e_phentsize);
}

void print_section_names() {
    int any = 0;
    for (int s = 0; s < 2; s++) {
        if (files[s].fd == -1)
            continue;
        any = 1;
        void *map = files[s].map_start;
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *)map;
        Elf32_Shdr *shdr = (Elf32_Shdr *)((char *)map + ehdr->e_shoff);
        char *shstrtab = (char *)map + shdr[ehdr->e_shstrndx].sh_offset;

        if (debug_mode)
            fprintf(stderr, "shstrndx=%d shstrtab offset=0x%x\n",
                    ehdr->e_shstrndx, shdr[ehdr->e_shstrndx].sh_offset);

        printf("File %s sections:\n", files[s].name);
        printf("[index] section_name section_address section_offset section_size  section_type\n");
        for (int i = 0; i < ehdr->e_shnum; i++) {
            char *sname = shstrtab + shdr[i].sh_name;
            if (debug_mode)
                fprintf(stderr, "  [%d] sh_name offset=0x%x\n", i, shdr[i].sh_name);
            printf("[%d] %s 0x%x 0x%x 0x%x %d\n",
                   i, sname,
                   shdr[i].sh_addr, shdr[i].sh_offset,
                   shdr[i].sh_size, shdr[i].sh_type);
        }
    }
    if (!any)
        printf("No ELF file open\n");
}

void print_symbols() {
    int any_file = 0;
    for (int s = 0; s < 2; s++) {
        if (files[s].fd == -1)
            continue;
        any_file = 1;
        void *map = files[s].map_start;
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *)map;
        Elf32_Shdr *shdr = (Elf32_Shdr *)((char *)map + ehdr->e_shoff);
        char *shstrtab = (char *)map + shdr[ehdr->e_shstrndx].sh_offset;

        int has_syms = 0;
        for (int i = 0; i < ehdr->e_shnum; i++)
            if (shdr[i].sh_type == SHT_SYMTAB || shdr[i].sh_type == SHT_DYNSYM)
                has_syms = 1;
        if (!has_syms) {
            printf("File %s has no symbols\n", files[s].name);
            continue;
        }

        printf("File %s symbols:\n", files[s].name);
        printf("[index] value section_index section_name symbol_name\n");
        for (int i = 0; i < ehdr->e_shnum; i++) {
            if (shdr[i].sh_type != SHT_SYMTAB && shdr[i].sh_type != SHT_DYNSYM)
                continue;
            Elf32_Sym *syms = (Elf32_Sym *)((char *)map + shdr[i].sh_offset);
            const char *strname = (shdr[i].sh_type == SHT_DYNSYM) ? ".dynstr" : ".strtab";
            char *strtab = NULL;
            for (int k = 0; k < ehdr->e_shnum; k++)
                if (strcmp(shstrtab + shdr[k].sh_name, strname) == 0) {
                    strtab = (char *)map + shdr[k].sh_offset;
                    break;
                }
            int n = shdr[i].sh_size / sizeof(Elf32_Sym);
            if (debug_mode)
                fprintf(stderr, "%s (section %d) size=0x%x count=%d\n",
                        shstrtab + shdr[i].sh_name, i, shdr[i].sh_size, n);
            for (int j = 0; j < n; j++) {
                char *sname = strtab + syms[j].st_name;
                if (sname[0] == '\0')
                    sname = "-";
                Elf32_Half shndx = syms[j].st_shndx;
                char *secname;
                if (shndx >= ehdr->e_shnum)
                    secname = "-";
                else {
                    secname = shstrtab + shdr[shndx].sh_name;
                    if (secname[0] == '\0')
                        secname = "-";
                }
                printf("[%d] 0x%x %d %s %s\n",
                       j, syms[j].st_value, shndx, secname, sname);
            }
        }
    }
    if (!any_file)
        printf("No ELF file open\n");
}

void print_relocations() {
    int any_file = 0;
    for (int s = 0; s < 2; s++) {
        if (files[s].fd == -1)
            continue;
        any_file = 1;
        void *map = files[s].map_start;
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *)map;
        Elf32_Shdr *shdr = (Elf32_Shdr *)((char *)map + ehdr->e_shoff);
        char *shstrtab = (char *)map + shdr[ehdr->e_shstrndx].sh_offset;

        int has_rel = 0;
        for (int i = 0; i < ehdr->e_shnum; i++)
            if (shdr[i].sh_type == SHT_REL)
                has_rel = 1;
        if (!has_rel) {
            printf("File %s: No relocations\n", files[s].name);
            continue;
        }

        printf("File %s relocations:\n", files[s].name);
        printf("[index] location related_symbol_name type\n");
        for (int i = 0; i < ehdr->e_shnum; i++) {
            if (shdr[i].sh_type != SHT_REL)
                continue;
            Elf32_Rel *rel = (Elf32_Rel *)((char *)map + shdr[i].sh_offset);
            int n = shdr[i].sh_size / sizeof(Elf32_Rel);

            Elf32_Shdr *symsec = &shdr[shdr[i].sh_link];
            Elf32_Sym *syms = (Elf32_Sym *)((char *)map + symsec->sh_offset);
            const char *strname = (symsec->sh_type == SHT_DYNSYM) ? ".dynstr" : ".strtab";
            char *strtab = NULL;
            for (int k = 0; k < ehdr->e_shnum; k++)
                if (strcmp(shstrtab + shdr[k].sh_name, strname) == 0) {
                    strtab = (char *)map + shdr[k].sh_offset;
                    break;
                }

            if (debug_mode)
                fprintf(stderr, "%s (section %d) size=0x%x count=%d\n",
                        shstrtab + shdr[i].sh_name, i, shdr[i].sh_size, n);

            for (int j = 0; j < n; j++) {
                int symidx = ELF32_R_SYM(rel[j].r_info);
                int type = ELF32_R_TYPE(rel[j].r_info);
                char *sname = strtab + syms[symidx].st_name;
                if (sname[0] == '\0') {
                    Elf32_Half shndx = syms[symidx].st_shndx;
                    if (shndx < ehdr->e_shnum)
                        sname = shstrtab + shdr[shndx].sh_name;
                    else
                        sname = "-";
                }
                printf("[%d] 0x%x %s %d\n", j, rel[j].r_offset, sname, type);
            }
        }
    }
    if (!any_file)
        printf("No ELF file open\n");
}

Elf32_Shdr *get_section_header_table(void *map_start) {
    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)map_start;
    return (Elf32_Shdr *)((char *)map_start + ehdr->e_shoff);
}

char *get_section_name(void *map_start, int index) {
    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)map_start;
    Elf32_Shdr *section_headers = get_section_header_table(map_start);
    return (char *)map_start
         + section_headers[ehdr->e_shstrndx].sh_offset
         + section_headers[index].sh_name;
}

int find_section_by_name(void *map_start, const char *target_name) {
    Elf32_Ehdr *ehdr = (Elf32_Ehdr *)map_start;
    for (int i = 0; i < ehdr->e_shnum; i++)
        if (strcmp(get_section_name(map_start, i), target_name) == 0)
            return i;
    return -1;
}

Elf32_Sym *get_symbol_table(void *map_start) {
    int index = find_section_by_name(map_start, ".symtab");
    if (index < 0)
        return NULL;
    return (Elf32_Sym *)((char *)map_start + get_section_header_table(map_start)[index].sh_offset);
}

int get_symbol_count(void *map_start) {
    int index = find_section_by_name(map_start, ".symtab");
    if (index < 0)
        return 0;
    return get_section_header_table(map_start)[index].sh_size / sizeof(Elf32_Sym);
}

char *get_symbol_string_table(void *map_start) {
    int index = find_section_by_name(map_start, ".strtab");
    return (char *)map_start + get_section_header_table(map_start)[index].sh_offset;
}

Elf32_Sym *find_symbol_by_name(void *map_start, const char *target_name) {
    Elf32_Sym *symbols = get_symbol_table(map_start);
    if (symbols == NULL)
        return NULL;
    int symbol_count = get_symbol_count(map_start);
    char *string_table = get_symbol_string_table(map_start);
    for (int j = 0; j < symbol_count; j++)
        if (strcmp(string_table + symbols[j].st_name, target_name) == 0)
            return &symbols[j];
    return NULL;
}

void check_one_way(void *map_a, void *map_b) {
    Elf32_Sym *symbols = get_symbol_table(map_a);
    int symbol_count = get_symbol_count(map_a);
    char *string_table = get_symbol_string_table(map_a);
    for (int j = 1; j < symbol_count; j++) {
        char *name = string_table + symbols[j].st_name;
        if (name[0] == '\0')
            continue;
        int defined_in_a = symbols[j].st_shndx != SHN_UNDEF;
        Elf32_Sym *other = find_symbol_by_name(map_b, name);
        int defined_in_b = other != NULL && other->st_shndx != SHN_UNDEF;
        if (!defined_in_a && !defined_in_b)
            printf("Symbol %s undefined\n", name);
        else if (defined_in_a && defined_in_b)
            printf("Symbol %s multiply defined\n", name);
    }
}

void check_merge() {
    if (files[0].fd == -1 || files[1].fd == -1) {
        printf("Need two ELF files\n");
        return;
    }
    for (int s = 0; s < 2; s++) {
        Elf32_Ehdr *ehdr = (Elf32_Ehdr *)files[s].map_start;
        Elf32_Shdr *section_headers = get_section_header_table(files[s].map_start);
        int symtab_count = 0;
        for (int i = 0; i < ehdr->e_shnum; i++)
            if (section_headers[i].sh_type == SHT_SYMTAB)
                symtab_count++;
        if (symtab_count != 1) {
            printf("feature not supported\n");
            return;
        }
    }
    check_one_way(files[0].map_start, files[1].map_start);
    check_one_way(files[1].map_start, files[0].map_start);
}

void merge_elf() {
    if (files[0].fd == -1 || files[1].fd == -1) {
        printf("Need two ELF files\n");
        return;
    }
    
    void *m1 = files[0].map_start;
    Elf32_Ehdr *e1 = (Elf32_Ehdr *)m1;

    int out = open("out.ro", O_WRONLY | O_CREAT | O_TRUNC, 0644);
    if (out < 0) {
        perror("open");
        return;
    }

    Elf32_Ehdr out_ehdr = *e1;
    write(out, &out_ehdr, sizeof(out_ehdr));

    void *m2 = files[1].map_start;
    Elf32_Shdr *f1_sht = get_section_header_table(m1);
    int shnum = e1->e_shnum;

    Elf32_Shdr sht[shnum];
    memcpy(sht, f1_sht, shnum * sizeof(Elf32_Shdr));

    int offset = sizeof(out_ehdr);

    for (int i = 0; i < shnum; i++) {
        if (f1_sht[i].sh_type == SHT_NULL)
            continue;

        char *name = get_section_name(m1, i);
        int mergeable = !strcmp(name, ".text") || !strcmp(name, ".data") || !strcmp(name, ".rodata");

        sht[i].sh_offset = offset;
        int len = f1_sht[i].sh_size;
        write(out, (char *)m1 + f1_sht[i].sh_offset, len);

        if (mergeable) {
            int j = find_section_by_name(m2, name);
            if (j >= 0) {
                Elf32_Shdr *f2_sht = get_section_header_table(m2);
                write(out, (char *)m2 + f2_sht[j].sh_offset, f2_sht[j].sh_size);
                len += f2_sht[j].sh_size;
            }
        }

        sht[i].sh_size = len;
        offset += len;
    }

    int shoff = offset;
    write(out, sht, shnum * sizeof(Elf32_Shdr));

    out_ehdr.e_shoff = shoff;
    lseek(out, 0, SEEK_SET);
    write(out, &out_ehdr, sizeof(out_ehdr));

    close(out);
    printf("Merged into out.ro\n");
}

void quit() {
    for (int i = 0; i < 2; i++) {
        if (files[i].map_start != NULL)
            munmap(files[i].map_start, files[i].size);
        if (files[i].fd >= 0)
            close(files[i].fd);
    }
    exit(0);
}

struct fun_desc menu[] = {
    {"Toggle >D<ebug Mode", 'D', toggle_debug_mode},
    {"Examine ELF >F<ile", 'F', examine_elf},
    {"Print Section >N<ames", 'N', print_section_names},
    {"Print >S<ymbols", 'S', print_symbols},
    {"Print >R<elocations", 'R', print_relocations},
    {">C<heck Files for Merge", 'C', check_merge},
    {">M<erge ELF Files", 'M', merge_elf},
    {">Q<uit", 'Q', quit},
    {NULL, 0, NULL}
};

int main() {
    char input[128];
    while (1) {
        printf("Choose action:\n");
        for (int i = 0; menu[i].name != NULL; i++)
            printf("%s\n", menu[i].name);
        if (fgets(input, sizeof(input), stdin) == NULL)
            quit();
        int found = 0;
        for (int j = 0; menu[j].name != NULL; j++) {
            if (menu[j].index == input[0]) {
                menu[j].fun();
                found = 1;
                break;
            }
        }
        if (!found)
            printf("function not supported\n");
    }
    return 0;
}
