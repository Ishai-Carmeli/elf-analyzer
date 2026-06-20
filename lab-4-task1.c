#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdint.h>

char debug_mode;
char file_name[128];
int unit_size = 1;
unsigned char mem_buf[10000];
size_t mem_count;
char display_mode;

void toggle_debug_mode();
void set_file_name();
void set_unit_size();
void load_into_memory();
void toggle_display_mode();
void memory_display();
void save_into_file();
void memory_modify();
void quit();

struct fun_desc {
    char *name;
    char index;
    void (*fun)();
};

struct fun_desc menu[] = {
    {"Toggle <D>ebug Mode", 'D', toggle_debug_mode},
    {"Set <F>ile Name", 'F', set_file_name},
    {"Set <U>nit Size", 'U', set_unit_size},
    {"<L>oad Into Memory", 'L', load_into_memory},
    {"<T>oggle Display Mode", 'T', toggle_display_mode},
    {"<M>emory Display", 'M', memory_display},
    {"<S>ave Into File", 'S', save_into_file},
    {"Memory Modif<y>", 'y', memory_modify},
    {"<Q>uit", 'Q', quit},
    {NULL, 0, NULL}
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

void set_file_name() {
    printf("Enter file name:\n");
    if (fgets(file_name, sizeof(file_name), stdin) == NULL) {
        return;
    }
    file_name[strcspn(file_name, "\n")] = '\0';
    if (debug_mode) {
        fprintf(stderr, "Debug: file name set to '%s'\n", file_name);
    }
}

void set_unit_size() {
    char buf[128];
    int size;
    printf("Enter unit size (1, 2, or 4):\n");
    if (fgets(buf, sizeof(buf), stdin) == NULL) {
        return;
    }
    if (sscanf(buf, "%d", &size) != 1) {
        printf("Invalid input\n");
        return;
    }
    if (size == 1 || size == 2 || size == 4) {
        unit_size = size;
        if (debug_mode) {
            fprintf(stderr, "Debug: set size to %d\n", size);
        }
    } else {
        printf("Invalid unit size, must be 1, 2, or 4\n");
    }
}

void load_into_memory() {
    char line[128];
    int location;
    int length;

    if (file_name[0] == '\0') {
        printf("Error: file name is empty\n");
        return;
    }

    printf("Please enter <location> <length>\n");
    if (fgets(line, sizeof(line), stdin) == NULL) return;
    if (sscanf(line, "%x %d", &location, &length) != 2) {
        printf("Invalid input\n");
        return;
    }

    if (debug_mode) {
        fprintf(stderr, "file_name: %s, location: 0x%x, length: %d\n",
                file_name, location, length);
    }

    int fd = open(file_name, O_RDONLY);
    if (fd < 0) {
        perror("open");
        return;
    }

    if (lseek(fd, location, SEEK_SET) < 0) {
        perror("lseek");
        close(fd);
        return;
    }

    ssize_t nread = read(fd, mem_buf, length * unit_size);
    if (nread < 0) {
        perror("read");
        close(fd);
        return;
    }

    mem_count = nread;
    close(fd);

    printf("Loaded %d units into memory\n", (int)(nread / unit_size));
}

void toggle_display_mode() {
    if (display_mode == 0) {
        display_mode = 1;
        printf("Decimal display flag now on, decimal representation\n");
    } else {
        display_mode = 0;
        printf("Decimal display flag now off, hexadecimal representation\n");
    }
}

void memory_display() {
    static char* hex_formats[] = {"%#hhx\n", "%#hx\n", "No such unit", "%#x\n"};
    static char* dec_formats[] = {"%#hhd\n", "%#hd\n", "No such unit", "%#d\n"};
    char line[128];
    unsigned int addr;
    int u;

    printf("Enter address and length\n");
    if (fgets(line, sizeof(line), stdin) == NULL) return;
    if (sscanf(line, "%x %d", &addr, &u) != 2) {
        printf("Invalid input\n");
        return;
    }

    unsigned char *p = addr ? (unsigned char *)addr : mem_buf;

    char *fmt = display_mode ? dec_formats[unit_size - 1]
                             : hex_formats[unit_size - 1];

    if (display_mode) {
        printf("Decimal\n=======\n");
    } else { 
        printf("Hexadecimal\n===========\n");
    }

    for (int i = 0; i < u; i++) {
        unsigned int val = 0;
        memcpy(&val, p, unit_size);
        printf(fmt, val);
        p += unit_size;
    }
}

void save_into_file() {
    char line[128];
    unsigned int source_addr;
    unsigned int target_loc;
    int length;

    if (file_name[0] == '\0') {
        printf("Error: file name is empty\n");
        return;
    }

    printf("Please enter <source-address> <target-location> <length>\n");
    if (fgets(line, sizeof(line), stdin) == NULL) return;
    if (sscanf(line, "%x %x %d", &source_addr, &target_loc, &length) != 3) {
        printf("Invalid input\n");
        return;
    }

    if (debug_mode) {
        fprintf(stderr, "source-address: 0x%x, target-location: 0x%x, length: %d\n",
                source_addr, target_loc, length);
    }

    unsigned char *src = source_addr ? (unsigned char *)source_addr : mem_buf;

    int fd = open(file_name, O_WRONLY);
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

    if ((off_t)target_loc > size) {
        printf("Error: target-location 0x%x is beyond end of file (size 0x%lx)\n",
               target_loc, (long)size);
        close(fd);
        return;
    }

    if (lseek(fd, target_loc, SEEK_SET) < 0) {
        perror("lseek");
        close(fd);
        return;
    }

    ssize_t nwritten = write(fd, src, length * unit_size);
    if (nwritten < 0) {
        perror("write");
        close(fd);
        return;
    }

    close(fd);
    printf("Saved %d units into file\n", (int)(nwritten / unit_size));
}

void memory_modify() {
    char line[128];
    unsigned int location;
    unsigned int val;

    printf("Please enter <location> <val>\n");
    if (fgets(line, sizeof(line), stdin) == NULL) return;
    if (sscanf(line, "%x %x", &location, &val) != 2) {
        printf("Invalid input\n");
        return;
    }

    if (debug_mode) {
        fprintf(stderr, "location: 0x%x, val: 0x%x\n", location, val);
    }

    if (location + unit_size > mem_count) {
        printf("Error: location out of bounds\n");
        return;
    }

    memcpy(mem_buf + location, &val, unit_size);
}

void quit() {
    if (debug_mode) {
        fprintf(stderr, "quitting\n");
    }
    exit(0);
}

int main() {
    char input[128];
    while (1) {
        if (debug_mode) {
            fprintf(stderr, "unit_size: %d, file_name: '%s', mem_count: %zu\n",
                    unit_size, file_name, mem_count);
        }
        printf("Choose action:\n");
        for (int i = 0; menu[i].name != NULL; i++) {
            printf("%s\n", menu[i].name);
        }
        if (fgets(input, sizeof(input), stdin) == NULL) {
            break;
        }
        int found = 0;
        for (int j = 0; menu[j].name != NULL; j++) {
            if (menu[j].index == input[0]) {
                menu[j].fun();
                found = 1;
                break;
            }
        }
        if (!found) {
            printf("function not supported\n");
        }
    }
    return 0;
}
