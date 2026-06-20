all: myELF

myELF: myELF.c
	gcc -g -Wall -m32 myELF.c -o myELF

.PHONY: clean

clean:
	rm -f myELF out.ro
