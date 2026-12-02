// ============================================================================
//  analizador.cpp  -  SlimC: analizador léxico, sintáctico y semántico
//  Compiladores · Universidad de Guadalajara
//
//  Versión en C++ (descenso recursivo, sin flex/bison) EQUIVALENTE a la versión
//  flex/bison de la carpeta flex_bison/: acepta el mismo lenguaje, imprime los
//  mismos mensajes y reutiliza los módulos en C semantica.c y tabla_simbolos.c.
//
//  Compilar (Linux/macOS/MSYS2):
//      gcc -c semantica.c tabla_simbolos.c
//      g++ -std=c++17 -O2 analizador.cpp semantica.o tabla_simbolos.o -o analizador
//  (o simplemente:  make   /   ./compilar_linux.sh   /   compilar.bat)
//
//  Usar:   analizador prueba.c            (análisis + tabla de símbolos + resumen)
//          analizador --tokens prueba.c   (agrega la tabla de tokens)
//          analizador --ui prueba.c       (interfaz completa: código, tokens y análisis)
//          analizador --emoji prueba.c    (usa emojis en los mensajes de error)
//          analizador --sin-color prueba.c
//
//  Importante: el analizador pide el siguiente token solo cuando lo necesita
//  (igual que yylex() en Bison), por eso los errores léxicos y semánticos salen
//  en el mismo orden que en la versión flex/bison.
// ============================================================================
#include <cctype>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <initializer_list>
#include <iostream>
#include <sstream>
#include <string>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#endif

#include "semantica.h"      // tabla de símbolos y reglas semánticas (módulos en C)

using namespace std;

// ---------------------------------------------------------------- tokens ----
// El orden de este enum es el mismo orden de símbolos de parser.y: así la lista
// "expecting ..." de los errores sale en el mismo orden que la de Bison.
enum Tok {
    T_EOF = 0, T_INCLUDE, T_DEFINE, T_LIBRERIA, T_CONST, T_INT, T_DOUBLE, T_MAIN,
    T_RETURN, T_IF, T_ELSE, T_WHILE, T_ID, T_NUM, T_FLOAT, T_STRING,
    T_EQ, T_NE, T_LE, T_GE, T_AND, T_OR,
    T_LT, T_GT, T_PLUS, T_MINUS, T_STAR, T_SLASH, T_NOT,
    T_LPAREN, T_RPAREN, T_ASSIGN, T_SEMI, T_COMMA, T_LBRACE, T_RBRACE,
    T_ERROR_LEX
};

struct Token { Tok t; string lex; int line, col; };

// Nombre del símbolo tal como lo imprime Bison en "unexpected ..." / "expecting ...".
// (Bison deja las comillas dobles cuando el alias contiene un apóstrofo.)
static string simbolo(Tok t) {
    switch (t) {
        case T_EOF:      return "fin de archivo";
        case T_INCLUDE:  return "\"directiva '#include'\"";
        case T_DEFINE:   return "\"directiva '#define'\"";
        case T_LIBRERIA: return "\"librería '<archivo.h>'\"";
        case T_CONST:    return "\"'const'\"";
        case T_INT:      return "\"tipo 'int'\"";
        case T_DOUBLE:   return "\"tipo 'double'\"";
        case T_MAIN:     return "\"'main'\"";
        case T_RETURN:   return "\"'return'\"";
        case T_IF:       return "\"'if'\"";
        case T_ELSE:     return "\"'else'\"";
        case T_WHILE:    return "\"'while'\"";
        case T_ID:       return "identificador";
        case T_NUM:      return "número entero";
        case T_FLOAT:    return "número flotante";
        case T_STRING:   return "cadena";
        case T_EQ:       return "\"'=='\"";
        case T_NE:       return "\"'!='\"";
        case T_LE:       return "\"'<='\"";
        case T_GE:       return "\"'>='\"";
        case T_AND:      return "\"'&&'\"";
        case T_OR:       return "\"'||'\"";
        case T_LT:       return "'<'";
        case T_GT:       return "'>'";
        case T_PLUS:     return "'+'";
        case T_MINUS:    return "'-'";
        case T_STAR:     return "'*'";
        case T_SLASH:    return "'/'";
        case T_NOT:      return "'!'";
        case T_LPAREN:   return "'('";
        case T_RPAREN:   return "')'";
        case T_ASSIGN:   return "'='";
        case T_SEMI:     return "';'";
        case T_COMMA:    return "','";
        case T_LBRACE:   return "'{'";
        case T_RBRACE:   return "'}'";
        default:         return "carácter inválido";
    }
}

static const char* nombreTok(Tok t) {
    static const char* n[] = {"EOF","T_INCLUDE","T_DEFINE","T_LIBRERIA","T_CONST","T_INT","T_DOUBLE",
        "T_MAIN","T_RETURN","T_IF","T_ELSE","T_WHILE","T_ID","T_NUM","T_FLOAT","T_STRING",
        "T_EQ","T_NE","T_LE","T_GE","T_AND","T_OR","'<'","'>'","'+'","'-'","'*'","'/'","'!'",
        "'('","')'","'='","';'","','","'{'","'}'","T_ERROR_LEX"};
    return n[t];
}

// ----------------------------------------------------------- presentación ---
struct Estilo {
    bool color = true, emoji = false;
    string R() const { return color ? "\033[0m"  : ""; }
    string rojo() const { return color ? "\033[91m" : ""; }
    string verde() const { return color ? "\033[92m" : ""; }
    string amar() const { return color ? "\033[93m" : ""; }
    string cian() const { return color ? "\033[96m" : ""; }
    string gris() const { return color ? "\033[90m" : ""; }
    string neg() const { return color ? "\033[1m" : ""; }
    string mal() const { return emoji ? "\xE2\x9D\x8C" : "[X]"; }
};
static Estilo E;

static int errores_sint = 0;     // errores sintácticos (igual que en parser.y)

// Imprime una línea de error con el estilo actual
static void imprimirError(const char* fmt, ...) {
    char buf[1024];
    va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
    printf("%s %s%s%s\n", E.mal().c_str(), E.rojo().c_str(), buf, E.R().c_str());
}

// ---------------------------------------------------------------- léxico ----
// Equivalente a lexer.l. Entrega un token por llamada (como yylex).
class Lexer {
public:
    int errores = 0;                                   // errores léxicos (errores_lex)

    Lexer(const string& fuente, bool silencioso, bool crudo)
        : s(fuente), callado(silencioso), conErrores(crudo) {}

    // Devuelve el siguiente token. Con 'conErrores' (modo tabla de tokens) también
    // devuelve los caracteres inválidos como T_ERROR_LEX; si no, los descarta como flex.
    Token siguiente() {
        for (;;) {
            if (enInclude) {                           // estado %x INCL de lexer.l
                while (i < s.size() && (s[i] == ' ' || s[i] == '\t' || s[i] == '\r')) avanza();
                if (i < s.size() && s[i] == '\n') { avanza(); enInclude = false; continue; }
                if (i < s.size()) {
                    int l0 = line, c0 = col;
                    size_t j = libreria(i);
                    if (j) {
                        string w = s.substr(i, j - i);
                        avanza(j - i); enInclude = false;
                        return {T_LIBRERIA, w, l0, c0};
                    }
                }
                enInclude = false;                     // yyless(0): se vuelve a leer normal
            }
            if (i >= s.size()) return {T_EOF, "", line, col};
            char c = s[i];
            if (c == ' ' || c == '\t' || c == '\r' || c == '\n') { avanza(); continue; }
            if (c == '/' && i + 1 < s.size() && s[i+1] == '/') {          // comentario de línea
                while (i < s.size() && s[i] != '\n') avanza();
                continue;
            }
            if (c == '/' && i + 1 < s.size() && s[i+1] == '*') {          // comentario multilínea
                size_t fin = s.find("*/", i + 2);
                if (fin != string::npos) { avanza(fin + 2 - i); continue; }
                avanza(s.size() - i);                                       // sin cerrar: hasta el final
                error("Error léxico en línea %d: comentario sin cerrar.", line);
                continue;
            }
            int l0 = line, c0 = col;
            if (c == '#') {
                size_t j = i + 1;
                while (j < s.size() && isalpha((unsigned char)s[j])) j++;
                string w = s.substr(i, j - i);
                if (w == "#include") { avanza(j - i); enInclude = true; return {T_INCLUDE, w, l0, c0}; }
                if (w == "#define")  { avanza(j - i); return {T_DEFINE, w, l0, c0}; }
                if (j > i + 1) {
                    avanza(j - i);
                    error("Error léxico en línea %d: directiva '%s' no reconocida.", line, w.c_str());
                    if (conErrores) return {T_ERROR_LEX, w, l0, c0};
                    continue;
                }
            }
            if (isalpha((unsigned char)c) || c == '_') {
                size_t j = i;
                while (j < s.size() && (isalnum((unsigned char)s[j]) || s[j] == '_')) j++;
                string w = s.substr(i, j - i);
                Tok t = T_ID;
                if (w == "const") t = T_CONST;       else if (w == "int") t = T_INT;
                else if (w == "double") t = T_DOUBLE; else if (w == "main") t = T_MAIN;
                else if (w == "return") t = T_RETURN; else if (w == "if") t = T_IF;
                else if (w == "else") t = T_ELSE;     else if (w == "while") t = T_WHILE;
                avanza(j - i);
                return {t, w, l0, c0};
            }
            if (isdigit((unsigned char)c)) {
                size_t j = i;
                while (j < s.size() && isdigit((unsigned char)s[j])) j++;
                Tok t = T_NUM;
                if (j + 1 < s.size() && s[j] == '.' && isdigit((unsigned char)s[j+1])) {
                    j++;
                    while (j < s.size() && isdigit((unsigned char)s[j])) j++;
                    t = T_FLOAT;
                }
                string w = s.substr(i, j - i);
                avanza(j - i);
                return {t, w, l0, c0};
            }
            if (c == '"') {
                size_t j = i + 1; bool cerrada = false;
                while (j < s.size()) {
                    if (s[j] == '"') { cerrada = true; j++; break; }
                    if (s[j] == '\\' && j + 1 < s.size() && s[j+1] != '\n') { j += 2; continue; }
                    if (s[j] == '\\' || s[j] == '\n') break;
                    j++;
                }
                string w = s.substr(i, j - i);
                avanza(j - i);
                if (cerrada) return {T_STRING, w, l0, c0};
                error("Error léxico en línea %d: cadena sin cerrar.", line);
                continue;
            }
            // operadores de dos caracteres
            if (i + 1 < s.size()) {
                string d = s.substr(i, 2); Tok t = T_ERROR_LEX;
                if (d == "==") t = T_EQ; else if (d == "!=") t = T_NE; else if (d == "<=") t = T_LE;
                else if (d == ">=") t = T_GE; else if (d == "&&") t = T_AND; else if (d == "||") t = T_OR;
                if (t != T_ERROR_LEX) { avanza(2); return {t, d, l0, c0}; }
            }
            Tok t = T_ERROR_LEX;
            switch (c) {
                case '(': t = T_LPAREN; break; case ')': t = T_RPAREN; break;
                case '{': t = T_LBRACE; break; case '}': t = T_RBRACE; break;
                case ',': t = T_COMMA;  break; case ';': t = T_SEMI;   break;
                case '=': t = T_ASSIGN; break; case '+': t = T_PLUS;   break;
                case '-': t = T_MINUS;  break; case '*': t = T_STAR;   break;
                case '/': t = T_SLASH;  break; case '<': t = T_LT;     break;
                case '>': t = T_GT;     break; case '!': t = T_NOT;    break;
            }
            string w(1, c);
            avanza();
            if (t != T_ERROR_LEX) return {t, w, l0, c0};
            error("Error léxico en línea %d: carácter inválido '%s'.", line, w.c_str());
            if (conErrores) return {T_ERROR_LEX, w, l0, c0};
        }
    }

private:
    const string& s;
    bool callado, conErrores;
    size_t i = 0; int line = 1, col = 1;
    bool enInclude = false;

    void avanza(size_t n = 1) {
        for (size_t k = 0; k < n && i < s.size(); ++k, ++i) {
            if (s[i] == '\n') { line++; col = 1; } else col++;
        }
    }
    // <archivo.h> o "archivo.h": devuelve la posición final (0 si no coincide)
    size_t libreria(size_t ini) const {
        char c = s[ini];
        if (c != '<' && c != '"') return 0;
        char cierre = (c == '<') ? '>' : '"';
        size_t j = ini + 1;
        while (j < s.size() && (isalnum((unsigned char)s[j]) || s[j] == '_' || s[j] == '.' || s[j] == '/')) j++;
        if (j == ini + 1 || j >= s.size() || s[j] != cierre) return 0;
        return j + 1;
    }
    void error(const char* fmt, ...) {
        errores++;
        if (callado) return;
        char buf[512];
        va_list ap; va_start(ap, fmt); vsnprintf(buf, sizeof buf, fmt, ap); va_end(ap);
        printf("%s %s%s%s\n", E.mal().c_str(), E.rojo().c_str(), buf, E.R().c_str());
    }
};

// ------------------------------------------------------------- sintáctico ---
// Descenso recursivo con la misma gramática y la misma recuperación de errores
// que parser.y:
//   - error dentro de una sentencia      -> descarta hasta ';'            (error ';')
//   - error en el encabezado de función  -> descarta hasta '}'            (error '}')
//   - error dentro de #include/#define/const global -> se detiene el análisis
struct SynErr {};        // error sintáctico ya reportado (se recupera más arriba)
struct Abortar {};       // no hay recuperación posible (equivale a YYABORT)

class Parser {
public:
    explicit Parser(Lexer& l) : lx(l) {}
    bool abortado = false;

    void programa() {
        try {
            // prelude: (#include | #define | const global)*
            while (cur().t == T_INCLUDE || cur().t == T_DEFINE || cur().t == T_CONST) {
                try {
                    if (cur().t == T_CONST) declaracionConst();
                    else directiva();
                } catch (SynErr&) { throw Abortar(); }
            }
            // funciones
            for (;;) {
                if (cur().t == T_INT || cur().t == T_DOUBLE) funcion();
                else if (cur().t == T_EOF) break;
                else {
                    try { fallo({T_EOF, T_INT, T_DOUBLE}); }
                    catch (SynErr&) { recuperarHastaLlave(); }
                }
            }
            sem_fin_programa();
        } catch (Abortar&) { abortado = true; }
    }

private:
    Lexer& lx;
    Token tok{T_EOF, "", 1, 1};
    bool tengo = false;

    // Lookahead perezoso: solo se lee el token cuando el parser lo necesita
    const Token& cur() { if (!tengo) { tok = lx.siguiente(); tengo = true; } return tok; }
    void advance()      { cur(); tengo = false; }
    bool accept(Tok t)  { if (cur().t == t) { advance(); return true; } return false; }
    void expect(Tok t, initializer_list<Tok> esperado) { if (!accept(t)) fallo(esperado); }

    // yyerror(): "syntax error, unexpected X, expecting A or B" (Bison solo lista hasta 4)
    [[noreturn]] void fallo(initializer_list<Tok> esperado) {
        const Token& t = cur();
        vector<Tok> ex(esperado);
        for (size_t a = 0; a < ex.size(); a++)                 // en el orden de símbolos de Bison
            for (size_t b = a + 1; b < ex.size(); b++) if (ex[b] < ex[a]) swap(ex[a], ex[b]);
        string msg = "syntax error, unexpected " + simbolo(t.t);
        if (!ex.empty() && ex.size() <= 4) {
            msg += ", expecting ";
            for (size_t k = 0; k < ex.size(); k++) msg += (k ? " or " : "") + simbolo(ex[k]);
        }
        imprimirError("Error sintáctico en línea %d (lexema '%s'): %s", t.line, t.lex.c_str(), msg.c_str());
        errores_sint++;
        throw SynErr();
    }

    // error '}'  (nivel de función / de archivo)
    void recuperarHastaLlave() {
        while (cur().t != T_RBRACE && cur().t != T_EOF) advance();
        if (cur().t == T_EOF) throw Abortar();
        advance();
        sem_fin_funcion();
    }
    // error ';'  (nivel de sentencia)
    void recuperarHastaPuntoComa() {
        sem_condicion_cancelar();
        while (cur().t != T_SEMI && cur().t != T_EOF) advance();
        if (cur().t == T_EOF) throw Abortar();
        advance();
    }

    // ---------- preprocesador y constantes globales ----------
    void directiva() {
        if (cur().t == T_INCLUDE) {
            int linea = cur().line; advance();
            if (!accept(T_LIBRERIA)) {
                imprimirError("Error línea %d: falta el nombre de la librería '<archivo.h>' después de #include.", linea);
                errores_sint++;
            }
            return;
        }
        int linea = cur().line; advance();                      // #define
        if (cur().t != T_ID) {
            imprimirError("Error línea %d: falta el identificador después de #define.", linea);
            errores_sint++;
            return;
        }
        string nombre = cur().lex; advance();
        Tok t = cur().t;
        if (t == T_NUM || t == T_FLOAT || t == T_STRING) {
            int tipo = (t == T_NUM) ? TIPO_INT : (t == T_FLOAT) ? TIPO_DOUBLE : TIPO_STRING;
            advance();
            sem_definir_macro(nombre.c_str(), tipo, linea);
        } else if (t == T_LPAREN) {
            advance();
            Expr e = expresion();
            expect(T_RPAREN, {});
            sem_definir_macro(nombre.c_str(), e.tipo, linea);
        } else {
            imprimirError("Error línea %d: falta el valor (literal o expresión entre paréntesis) después del identificador en #define.", linea);
            errores_sint++;
        }
    }

    int tipo() {                                                 // 'int' | 'double'
        int t = (cur().t == T_INT) ? TIPO_INT : TIPO_DOUBLE;
        advance();
        return t;
    }
    bool esTipo() { return cur().t == T_INT || cur().t == T_DOUBLE; }

    void declaracionConst() {                                    // const tipo ID = expr ;
        advance();                                               // const
        if (!esTipo()) fallo({T_INT, T_DOUBLE});
        int td = tipo();
        if (cur().t != T_ID) fallo({T_ID});
        string nombre = cur().lex; int linea = cur().line; advance();
        expect(T_ASSIGN, {T_ASSIGN});
        Expr e = expresion();
        expect(T_SEMI, {});
        sem_definir_constante(nombre.c_str(), td, e.tipo, linea);
    }

    // ---------- funciones ----------
    void funcion() {
        try {
            int linea_tipo = cur().line;
            int tf = tipo();
            if (cur().t == T_ID || cur().t == T_MAIN) {
                string nombre = cur().lex; int linea = cur().line; advance();
                expect(T_LPAREN, {T_LPAREN});
                parametros();
                expect(T_RPAREN, {T_RPAREN});
                sem_iniciar_funcion(tf, nombre.c_str(), linea);
            } else if (cur().t == T_LPAREN) {
                advance();
                parametros();
                expect(T_RPAREN, {T_RPAREN});
                imprimirError("Error línea %d: falta el nombre (identificador) de la función después del tipo.", linea_tipo);
                errores_sint++;
                sem_iniciar_funcion(tf, NULL, linea_tipo);
            } else {
                fallo({T_MAIN, T_ID, T_LPAREN});
            }
            cuerpoFuncion();
            sem_fin_funcion();
        } catch (SynErr&) {
            recuperarHastaLlave();
        }
    }

    void parametros() {                                          // parametros_opt
        if (!esTipo()) return;                                   // vacío (si no es ')' falla el expect)
        for (;;) {
            int tp = tipo();
            if (cur().t != T_ID) fallo({T_ID});
            string nombre = cur().lex; int linea = cur().line; advance();
            sem_param_pendiente(tp, nombre.c_str(), linea);
            if (cur().t != T_COMMA) return;
            advance();
            if (!esTipo()) fallo({T_INT, T_DOUBLE});
        }
    }

    void cuerpoFuncion() {                                       // '{' sentencias '}'
        expect(T_LBRACE, {T_LBRACE});
        while (cur().t != T_RBRACE) sentencia();
        advance();
    }

    void bloque() {
        expect(T_LBRACE, {T_LBRACE});
        sem_entrar_bloque();
        while (cur().t != T_RBRACE) sentencia();
        advance();
        sem_salir_bloque();
    }

    // ---------- sentencias ----------
    void sentencia() {
        try { sentenciaInterna(); }
        catch (SynErr&) { recuperarHastaPuntoComa(); }
    }

    void sentenciaInterna() {
        switch (cur().t) {
            case T_CONST:  declaracionConst(); break;
            case T_INT: case T_DOUBLE: declaracion(); break;
            case T_ID: {
                string nombre = cur().lex; int linea = cur().line; advance();
                if (cur().t == T_ASSIGN) {
                    advance();
                    Expr e = expresion();
                    expect(T_SEMI, {});
                    sem_asignar(nombre.c_str(), linea, e.tipo);
                } else if (cur().t == T_LPAREN) {
                    llamada(nombre, linea);
                    expect(T_SEMI, {T_SEMI});
                } else {
                    fallo({T_LPAREN, T_ASSIGN});
                }
                break;
            }
            case T_RETURN: {
                int linea = cur().line; advance();
                Expr e = expresion();
                expect(T_SEMI, {});
                sem_retorno(e.tipo, linea);
                break;
            }
            case T_IF:     sentenciaIf(); break;
            case T_WHILE:  sentenciaWhile(); break;
            case T_LBRACE: bloque(); break;
            case T_SEMI:   advance(); break;
            default:       fallo({});
        }
    }

    void declaracion() {
        int td = tipo();
        if (cur().t != T_ID) fallo({T_ID});
        string nombre = cur().lex; int linea = cur().line; advance();
        if (cur().t == T_ASSIGN) {
            advance();
            Expr e = expresion();
            expect(T_SEMI, {});
            sem_declarar_variable(td, nombre.c_str(), linea, 1, e.tipo);
        } else if (cur().t == T_SEMI) {
            advance();
            sem_declarar_variable(td, nombre.c_str(), linea, 0, TIPO_ERROR);
        } else {
            fallo({T_ASSIGN, T_SEMI});
        }
    }

    void condicion(const char* palabra) {                        // if / while '(' expr ')'
        int linea = cur().line; advance();
        expect(T_LPAREN, {T_LPAREN});
        sem_condicion_inicio(palabra);
        Expr e = expresion();
        expect(T_RPAREN, {});
        sem_condicion_fin(e.tipo, linea);
    }

    void sentenciaIf() {
        condicion("if");
        bloque();
        if (cur().t == T_ELSE) {
            advance();
            if (cur().t == T_IF) sentenciaIf();
            else if (cur().t == T_LBRACE) bloque();
            else fallo({T_IF, T_LBRACE});
        }
    }

    void sentenciaWhile() {
        condicion("while");
        bloque();
    }

    // ---------- expresiones ----------
    // llamada: ID '(' args ')'   (el ID y su línea ya se consumieron; estamos en '(')
    Expr llamada(const string& nombre, int linea) {
        advance();                                               // '('
        ArgList* args = arglist_nueva();
        Tok t = cur().t;
        if (t == T_NUM || t == T_FLOAT || t == T_STRING || t == T_ID || t == T_LPAREN || t == T_NOT || t == T_MINUS) {
            arglist_agregar(args, expresion().tipo);
            while (cur().t == T_COMMA) { advance(); arglist_agregar(args, expresion().tipo); }
        }
        if (cur().t != T_RPAREN) { free(args); fallo({T_RPAREN}); }
        advance();
        Expr r; r.tipo = sem_llamada(nombre.c_str(), linea, args); r.linea = linea;
        free(args);
        return r;
    }

    // Precedencia (de menor a mayor): ||  &&  == !=  < > <= >=  + -  * /
    static int prec(Tok t) {
        switch (t) {
            case T_OR: return 1;
            case T_AND: return 2;
            case T_EQ: case T_NE: return 3;
            case T_LT: case T_GT: case T_LE: case T_GE: return 4;
            case T_PLUS: case T_MINUS: return 5;
            case T_STAR: case T_SLASH: return 6;
            default: return 0;
        }
    }

    Expr expresion(int minPrec = 1) {
        Expr izq = unario();
        for (;;) {
            Tok op = cur().t;
            int p = prec(op);
            if (p == 0 || p < minPrec) break;
            advance();
            Expr der = expresion(p + 1);
            bool aritmetico = (op == T_PLUS || op == T_MINUS || op == T_STAR || op == T_SLASH);
            Expr r;
            r.tipo = aritmetico ? sem_binaria(izq.tipo, der.tipo, izq.linea)
                                : sem_relacional(izq.tipo, der.tipo, izq.linea);
            r.linea = izq.linea;
            izq = r;
        }
        return izq;
    }

    Expr unario() {
        if (cur().t == T_NOT || cur().t == T_MINUS) {
            bool negacion = (cur().t == T_NOT);
            advance();
            Expr o = unario();
            Expr r;
            r.tipo = negacion ? sem_relacional(o.tipo, TIPO_INT, o.linea) : sem_binaria(o.tipo, TIPO_INT, o.linea);
            r.linea = o.linea;
            return r;
        }
        return primario();
    }

    Expr primario() {
        Expr e; e.linea = cur().line;
        switch (cur().t) {
            case T_NUM:    e.tipo = TIPO_INT;    advance(); return e;
            case T_FLOAT:  e.tipo = TIPO_DOUBLE; advance(); return e;
            case T_STRING: e.tipo = TIPO_STRING; advance(); return e;
            case T_ID: {
                string nombre = cur().lex; int linea = cur().line; advance();
                if (cur().t == T_LPAREN) return llamada(nombre, linea);
                e.tipo = sem_usar_variable(nombre.c_str(), linea); e.linea = linea;
                return e;
            }
            case T_LPAREN: {
                advance();
                Expr d = expresion();
                expect(T_RPAREN, {});
                return d;
            }
            default: fallo({});
        }
    }
};

// -------------------------------------------------------------- interfaz ----
static void banner() {
    string bar(70, '=');
    printf("%s%s%s\n", E.cian().c_str(), bar.c_str(), E.R().c_str());
    printf("%s%s  ANALIZADOR LÉXICO, SINTÁCTICO Y SEMÁNTICO  -  SlimC%s\n", E.neg().c_str(), E.cian().c_str(), E.R().c_str());
    printf("%s  Compiladores - Universidad de Guadalajara%s\n", E.gris().c_str(), E.R().c_str());
    printf("%s%s%s\n", E.cian().c_str(), bar.c_str(), E.R().c_str());
}
static void mostrarCodigo(const string& src) {
    printf("\n%s-- Código fuente --%s\n", E.amar().c_str(), E.R().c_str());
    istringstream in(src); string l; int n = 1;
    while (getline(in, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        printf("%s%3d%s  %s\n", E.amar().c_str(), n++, E.R().c_str(), l.c_str());
    }
}
static void mostrarTokens(const string& src) {
    Lexer lx(src, true, true);                        // pasada silenciosa solo para listar tokens
    printf("\n%s-- Tokens (linea:col) --%s\n", E.amar().c_str(), E.R().c_str());
    for (;;) {
        Token t = lx.siguiente();
        if (t.t == T_EOF) break;
        const char* col = (t.t == T_ERROR_LEX) ? "\033[91m" : (t.t == T_ID || t.t == T_NUM || t.t == T_FLOAT || t.t == T_STRING) ? "\033[92m"
                         : (t.t == T_INT || t.t == T_DOUBLE || t.t == T_CONST || t.t == T_MAIN || t.t == T_RETURN
                            || t.t == T_IF || t.t == T_ELSE || t.t == T_WHILE) ? "\033[95m" : "\033[96m";
        printf("%s%4d:%-3d%s  %s%-12s%s  %s\n", E.gris().c_str(), t.line, t.col, E.R().c_str(),
               E.color ? col : "", nombreTok(t.t), E.R().c_str(), t.lex.c_str());
    }
}

int main(int argc, char** argv) {
#ifdef _WIN32
    SetConsoleOutputCP(65001);
    HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE); DWORD m = 0;
    if (GetConsoleMode(h, &m)) SetConsoleMode(h, m | 0x0004);   // colores ANSI
#endif
    bool tokens = false, ui = false; string archivo;
    for (int i = 1; i < argc; ++i) {
        string a = argv[i];
        if (a == "--tokens") tokens = true;
        else if (a == "--ui") { ui = true; tokens = true; }
        else if (a == "--emoji") E.emoji = true;
        else if (a == "--ascii") E.emoji = false;
        else if (a == "--sin-color") E.color = false;
        else if (a == "--ayuda" || a == "-h") {
            printf("Uso: analizador [--tokens] [--ui] [--emoji] [--sin-color] archivo.c\n"); return 0;
        } else archivo = a;
    }
    if (archivo.empty()) {
        printf("Archivo a analizar [prueba.c]: ");
        getline(cin, archivo);
        if (archivo.empty()) archivo = "prueba.c";
    }
    ifstream f(archivo, ios::binary);
    if (!f) { perror("No se pudo abrir el archivo"); return 1; }
    stringstream ss; ss << f.rdbuf();
    string src = ss.str();

    if (ui) { banner(); printf("%sArchivo:%s %s\n", E.gris().c_str(), E.R().c_str(), archivo.c_str()); mostrarCodigo(src); }
    if (tokens) mostrarTokens(src);
    if (ui) printf("\n%s-- Análisis --%s\n", E.amar().c_str(), E.R().c_str());
    else if (tokens) printf("\n");

    sem_iniciar();
    Lexer lx(src, false, false);
    Parser p(lx);
    p.programa();

    sem_resumen(lx.errores, errores_sint);
    bool ok = !p.abortado && lx.errores == 0 && errores_sint == 0 && sem_errores() == 0;
    return ok ? 0 : 1;
}
