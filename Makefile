# Uso en Linux/macOS/MSYS2:  make         -> compila las dos versiones
#                            make probar  -> corre las 3 pruebas en cada una
#                            make limpiar -> borra binarios y archivos generados
# Requiere: g++, gcc, flex y bison  (sudo apt install build-essential flex bison)
CXX ?= g++
CC  ?= gcc

MODULOS = semantica.c tabla_simbolos.c
HEADERS = semantica.h tabla_simbolos.h

all: analizador analizador_bison

# Módulos en C compartidos por las dos versiones
semantica.o: semantica.c $(HEADERS)
	$(CC) -Wall -Wextra -c semantica.c

tabla_simbolos.o: tabla_simbolos.c $(HEADERS)
	$(CC) -Wall -Wextra -c tabla_simbolos.c

# Versión C++ (descenso recursivo)
analizador: analizador.cpp semantica.o tabla_simbolos.o $(HEADERS)
	$(CXX) -std=c++17 -O2 -Wall -Wextra analizador.cpp semantica.o tabla_simbolos.o -o analizador

# Versión flex/bison
analizador_bison: flex_bison/lexer.l flex_bison/parser.y $(MODULOS) $(HEADERS)
	cd flex_bison && bison -d parser.y && flex lexer.l && $(CC) -I.. parser.tab.c lex.yy.c ../semantica.c ../tabla_simbolos.c -o ../analizador_bison

probar: all
	@for v in ./analizador ./analizador_bison; do \
	  echo "################ $$v"; \
	  for f in prueba prueba_errores prueba_sintaxis; do \
	    echo "=== $$f.c"; $$v $$f.c; echo "(codigo de salida: $$?)"; \
	  done; \
	done

limpiar:
	rm -f analizador analizador_bison *.o flex_bison/lex.yy.c flex_bison/parser.tab.c flex_bison/parser.tab.h
