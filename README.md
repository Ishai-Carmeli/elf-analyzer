# ELF Analyzer

A command-line tool in C that inspects 32-bit ELF files and merges two object files into one.

I built it for the Systems Programming Lab course at Ben-Gurion University, to learn how object files are structured and what a linker does in its first pass.

## What it does

- Prints the ELF header, sections, symbols and relocations, similar to `readelf`.
- Checks two object files for symbols that are undefined or defined twice.
- Merges the `.text`, `.data` and `.rodata` sections of two object files into a new file, `out.ro`.

It maps each file into memory with `mmap` and reads the ELF structures directly from there.

## Build and run

You need Linux, make and GCC with 32-bit support (`gcc-multilib` on Ubuntu).

```bash
make
./myELF
```

The tool shows a menu. Type a letter and press Enter:

| Key | Action |
|---|---|
| `F` | Open an ELF file and print its header (up to two files) |
| `N` | Print sections |
| `S` | Print symbols |
| `R` | Print relocations |
| `C` | Check the two open files for undefined or duplicate symbols |
| `M` | Merge the two open files into `out.ro` |
| `D` | Turn debug output on or off |
| `Q` | Quit |

To try it on your own code, compile two C files into 32-bit object files:

```bash
gcc -m32 -fno-pic -c first.c second.c
```

Then open both with `F`, and use the other options. You can check the result with `readelf -S out.ro`.

## Limitations

- The merge joins the sections but doesn't resolve symbols between the files. If one file uses a function from the other, `out.ro` can't be linked into a program yet.
- The symbol table and relocations in `out.ro` come from the first file only.
