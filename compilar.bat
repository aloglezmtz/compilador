@echo off
chcp 65001 >nul
gcc -Wall -Wextra -c semantica.c tabla_simbolos.c
if errorlevel 1 (echo [ERROR] No se pudieron compilar los modulos en C. Revisa que gcc este en el PATH. & exit /b 1)
g++ -std=c++17 -O2 analizador.cpp semantica.o tabla_simbolos.o -o analizador.exe
if errorlevel 1 (echo [ERROR] No se pudo compilar. Revisa que g++ este en el PATH. & exit /b 1)
echo [OK] Compilado: analizador.exe
