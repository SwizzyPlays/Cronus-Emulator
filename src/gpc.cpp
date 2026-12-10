// GPC (Cronus Zen script) compiler + interpreter. Portable C++03, no exceptions.
#include "gpc.h"
#include <map>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <cmath>

namespace gpc {

// ---------------------------------------------------------------------------
// Builtin function table
// ---------------------------------------------------------------------------
struct BuiltinName { const char* name; int id; };
static const BuiltinName kBuiltins[] = {
    {"get_val", BI_GET_VAL}, {"set_val", BI_SET_VAL}, {"get_lval", BI_GET_LVAL},
    {"get_ival", BI_GET_IVAL}, {"get_ptime", BI_GET_PTIME}, {"event_press", BI_EVENT_PRESS},
    {"event_release", BI_EVENT_RELEASE}, {"swap", BI_SWAP}, {"block", BI_BLOCK},
    {"sensitivity", BI_SENSITIVITY}, {"deadzone", BI_DEADZONE}, {"stickize", BI_STICKIZE},
    {"combo_run", BI_COMBO_RUN}, {"combo_running", BI_COMBO_RUNNING}, {"combo_stop", BI_COMBO_STOP},
    {"combo_restart", BI_COMBO_RESTART}, {"combo_suspend", BI_COMBO_SUSPEND},
    {"combo_suspended", BI_COMBO_SUSPENDED}, {"combo_resume", BI_COMBO_RESUME},
    {"combo_stop_all", BI_COMBO_STOP_ALL}, {"combo_suspend_all", BI_COMBO_SUSPEND_ALL},
    {"combo_resume_all", BI_COMBO_RESUME_ALL}, {"combo_current_step", BI_COMBO_CURRENT_STEP},
    {"combo_step_time_left", BI_COMBO_STEP_TIME_LEFT},
    {"abs", BI_ABS}, {"inv", BI_INV}, {"pow", BI_POW}, {"isqrt", BI_ISQRT}, {"random", BI_RANDOM},
    {"min", BI_MIN}, {"max", BI_MAX}, {"clamp", BI_CLAMP},
    {"get_rtime", BI_GET_RTIME}, {"get_slot", BI_GET_SLOT}, {"load_slot", BI_LOAD_SLOT},
    {"vm_tctrl", BI_VM_TCTRL}, {"get_pvar", BI_GET_PVAR}, {"set_pvar", BI_SET_PVAR},
    {"test_bit", BI_TEST_BIT}, {"get_bits", BI_GET_BITS},
    {"duint8", BI_DUINT8}, {"dint8", BI_DINT8}, {"dchar", BI_DINT8}, {"dbyte", BI_DUINT8},
    {"duint16", BI_DUINT16}, {"dint16", BI_DINT16}, {"dword", BI_DINT16}, {"dint32", BI_DINT32},
    {"get_controller", BI_GET_CONTROLLER}, {"get_console", BI_GET_CONTROLLER},
    {"get_battery", BI_GET_BATTERY}, {"set_polar", BI_SET_POLAR}, {"get_polar", BI_GET_POLAR},
    {"get_ipolar", BI_GET_POLAR},
    {0, 0}
};

int FindBuiltin(const char* name) {
    for (int i = 0; kBuiltins[i].name; i++)
        if (strcmp(kBuiltins[i].name, name) == 0) return kBuiltins[i].id;
    return -1;
}

// ---------------------------------------------------------------------------
// Predefined constants
// ---------------------------------------------------------------------------
static void AddFamily(std::map<std::string, int>& m, const char* prefix, const char* names) {
    // names: space separated, index = position (0..20); "-" skips
    int idx = 0;
    const char* p = names;
    while (*p) {
        const char* e = p;
        while (*e && *e != ' ') e++;
        std::string n(p, e - p);
        if (n != "-") m[std::string(prefix) + n] = idx;
        idx++;
        p = *e ? e + 1 : e;
    }
}

static void AddConstants(std::map<std::string, int>& m) {
    AddFamily(m, "XB360_", "XBOX BACK START RB RT RS LB LT LS RX RY LX LY UP DOWN LEFT RIGHT Y B A X");
    AddFamily(m, "XB1_", "XBOX VIEW MENU RB RT RS LB LT LS RX RY LX LY UP DOWN LEFT RIGHT Y B A X PR1 PR2 PL1 PL2");
    AddFamily(m, "PS3_", "PS SELECT START R1 R2 R3 L1 L2 L3 RX RY LX LY UP DOWN LEFT RIGHT TRIANGLE CIRCLE CROSS SQUARE ACCX ACCY ACCZ GYRO");
    AddFamily(m, "PS4_", "PS SHARE OPTIONS R1 R2 R3 L1 L2 L3 RX RY LX LY UP DOWN LEFT RIGHT TRIANGLE CIRCLE CROSS SQUARE ACCX ACCY ACCZ GYROX GYROY GYROZ TOUCH TOUCHX TOUCHY");
    AddFamily(m, "PS5_", "PS CREATE OPTIONS R1 R2 R3 L1 L2 L3 RX RY LX LY UP DOWN LEFT RIGHT TRIANGLE CIRCLE CROSS SQUARE ACCX ACCY ACCZ GYROX GYROY GYROZ TOUCH TOUCHX TOUCHY");
    AddFamily(m, "SWI_", "HOME MINUS PLUS R ZR SR L ZL SL RX RY LX LY UP DOWN LEFT RIGHT X A B Y ACCX ACCY ACCZ GYROX GYROY GYROZ CAPTURE");
    AddFamily(m, "WII_", "HOME MINUS PLUS RT ZR ONE LT ZL TWO RX RY LX LY UP DOWN LEFT RIGHT X B A Y");
    char buf[32];
    int i;
    for (i = 1; i <= 6; i++) { sprintf(buf, "TRACE_%d", i); m[buf] = 29 + i; }
    for (i = 1; i <= 64; i++) { sprintf(buf, "SPVAR_%d", i); m[buf] = i - 1; }
    for (i = 1; i <= 16; i++) { sprintf(buf, "PVAR_%d", i); m[buf] = 63 + i; }
    for (i = 1; i <= 4; i++) { sprintf(buf, "LED_%d", i); m[buf] = i - 1; }
    m["TRUE"] = 1; m["FALSE"] = 0; m["NOT_USE"] = 0; m["ALL_REMAPS"] = -1;
    m["DZ_CIRCLE"] = 101;
    m["RUMBLE_A"] = 0; m["RUMBLE_B"] = 1; m["RUMBLE_RT"] = 2; m["RUMBLE_LT"] = 3;
    m["PIO_NONE"] = 0; m["PIO_PS3"] = 1; m["PIO_XB360"] = 2; m["PIO_WII"] = 3; m["PIO_PS4"] = 4;
    m["PIO_XB1"] = 5; m["PIO_SWITCH"] = 6; m["PIO_PS5"] = 7; m["PIO_AUTO"] = 0;
    m["POLAR_RS"] = 2; m["POLAR_LS"] = 4; m["POLAR_RX"] = 44; m["POLAR_RY"] = 45;
    m["POLAR_LX"] = 46; m["POLAR_LY"] = 47; m["POLAR_RADIUS"] = 0; m["POLAR_ANGLE"] = 1;
    m["OLED_WHITE"] = 1; m["OLED_BLACK"] = 0; m["OLED_WIDTH"] = 128; m["OLED_HEIGHT"] = 64;
    m["OLED_FONT_SMALL"] = 0; m["OLED_FONT_MEDIUM"] = 1; m["OLED_FONT_LARGE"] = 2;
    m["OLED_FONT_SMALL_WIDTH"] = 7; m["OLED_FONT_SMALL_HEIGHT"] = 10;
    m["OLED_FONT_MEDIUM_WIDTH"] = 11; m["OLED_FONT_MEDIUM_HEIGHT"] = 18;
    m["OLED_FONT_LARGE_WIDTH"] = 16; m["OLED_FONT_LARGE_HEIGHT"] = 26;
}

// ---------------------------------------------------------------------------
// Lexer
// ---------------------------------------------------------------------------
enum { T_EOF, T_ID, T_NUM, T_STR, T_P };
struct Token { int type; std::string s; int v; int line; };

static bool IsIdStart(char c) { return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_'; }
static bool IsDigit(char c) { return c >= '0' && c <= '9'; }

static void Lex(const char* src, int len, std::vector<Token>& out) {
    static const char* multi[] = { "<<=", ">>=", "->", "++", "--", "+=", "-=", "*=", "/=", "%=", "&=",
        "|=", "^=", "==", "!=", "<=", ">=", "&&", "||", "^^", "<<", ">>", 0 };
    int i = 0, line = 1;
    while (i < len) {
        char c = src[i];
        if (c == '\n') { line++; i++; continue; }
        if (c == ' ' || c == '\t' || c == '\r' || (unsigned char)c >= 0x80 || c == 0) { i++; continue; }
        if (c == '/' && i + 1 < len && src[i + 1] == '/') { while (i < len && src[i] != '\n') i++; continue; }
        if (c == '/' && i + 1 < len && src[i + 1] == '*') {
            i += 2;
            while (i < len && !(src[i] == '*' && i + 1 < len && src[i + 1] == '/')) { if (src[i] == '\n') line++; i++; }
            i += 2; continue;
        }
        if (c == '#') { while (i < len && src[i] != '\n') i++; continue; } // #pragma / #include
        Token t; t.v = 0; t.line = line;
        if (IsIdStart(c)) {
            int s = i;
            while (i < len && (IsIdStart(src[i]) || IsDigit(src[i]))) i++;
            t.type = T_ID; t.s.assign(src + s, i - s);
        } else if (IsDigit(c)) {
            t.type = T_NUM;
            if (c == '0' && i + 1 < len && (src[i + 1] == 'x' || src[i + 1] == 'X')) {
                i += 2; unsigned int v = 0;
                for (;;) {
                    char h = i < len ? src[i] : 0; int d;
                    if (h >= '0' && h <= '9') d = h - '0';
                    else if (h >= 'a' && h <= 'f') d = h - 'a' + 10;
                    else if (h >= 'A' && h <= 'F') d = h - 'A' + 10;
                    else break;
                    v = v * 16 + d; i++;
                }
                t.v = (int)v;
            } else {
                unsigned int v = 0;
                while (i < len && IsDigit(src[i])) { v = v * 10 + (src[i] - '0'); i++; }
                if (i < len && src[i] == '.') { i++; while (i < len && IsDigit(src[i])) i++; } // fractions dropped
                t.v = (int)v;
            }
        } else if (c == '"') {
            i++; t.type = T_STR;
            while (i < len && src[i] != '"') { if (src[i] == '\\' && i + 1 < len) i++; if (src[i] == '\n') line++; t.s += src[i]; i++; }
            i++;
        } else if (c == '\'') {
            i++; t.type = T_NUM;
            if (i < len && src[i] == '\\' && i + 1 < len) { i++; char e = src[i]; t.v = e == 'n' ? 10 : e == 't' ? 9 : e == '0' ? 0 : e; }
            else if (i < len) t.v = (unsigned char)src[i];
            i++;
            if (i < len && src[i] == '\'') i++;
        } else {
            t.type = T_P;
            int k;
            for (k = 0; multi[k]; k++) {
                int ml = (int)strlen(multi[k]);
                if (i + ml <= len && strncmp(src + i, multi[k], ml) == 0) { t.s = multi[k]; i += ml; break; }
            }
            if (!multi[k]) { t.s.assign(1, c); i++; }
        }
        out.push_back(t);
    }
    Token e; e.type = T_EOF; e.v = 0; e.line = line; out.push_back(e);
}

// ---------------------------------------------------------------------------
// Compiler (single pass, emits bytecode directly)
// ---------------------------------------------------------------------------
enum { S_CONST, S_GVAR, S_GARR, S_CARR, S_FUNC, S_COMBO };
struct Sym { int kind, a, b, c; };
struct Ref { int kind, a, b; }; // kind: 0 none, 1 global, 2 global indexed, 3 local

struct Compiler {
    Script& S;
    std::vector<Token> t;
    size_t pos;
    bool err;
    std::map<std::string, Sym> syms;
    std::map<std::string, int> consts;
    std::map<std::string, int> locals;
    std::map<std::string, int> warned;
    int curFunc;
    std::vector<std::vector<int> > breaks, conts;

    Compiler(Script& s) : S(s), pos(0), err(false), curFunc(-1) {}

    // ---- token helpers ----
    const Token& cur() { return t[pos]; }
    const Token& peek(int n) { size_t p = pos + n; return t[p < t.size() ? p : t.size() - 1]; }
    void next() { if (pos + 1 < t.size()) pos++; }
    bool isP(const char* s) { return cur().type == T_P && cur().s == s; }
    bool isId(const char* s) { return cur().type == T_ID && cur().s == s; }
    void fail(const std::string& msg) {
        if (err) return;
        err = true;
        char buf[32]; sprintf(buf, "line %d: ", cur().line);
        S.error = std::string(buf) + msg;
        pos = t.size() - 1;
    }
    void warn(const std::string& msg) {
        if (warned[msg]++) return;
        char buf[32]; sprintf(buf, "line %d: ", cur().line);
        S.warnings.push_back(std::string(buf) + msg);
    }
    void expect(const char* s) {
        if (isP(s)) next();
        else fail(std::string("expected '") + s + "' but found '" + (cur().type == T_EOF ? "end of file" : cur().type == T_NUM ? "number" : cur().s) + "'");
    }
    bool accept(const char* s) { if (isP(s)) { next(); return true; } return false; }
    std::string ident() {
        if (cur().type != T_ID) { fail("expected a name"); return ""; }
        std::string s = cur().s; next(); return s;
    }
    bool isType() {
        if (cur().type != T_ID) return false;
        const std::string& s = cur().s;
        return s == "int" || s == "int8" || s == "int16" || s == "int32" || s == "uint8" ||
               s == "uint16" || s == "uint32" || s == "string" || s == "image" || s == "char" || s == "byte";
    }

    // ---- emit helpers ----
    int here() { return (int)S.code.size(); }
    int emit(int op, int a = 0, int b = 0) {
        S.code.push_back(op); S.code.push_back(a); S.code.push_back(b);
        return (int)S.code.size() - 3;
    }
    void patch(int at, int target) { S.code[at + 1] = target; }

    int evalConst() {
        int start = here();
        expr();
        emit(OP_END);
        int v = 0;
        if (!err) v = S.Eval(start);
        S.code.resize(start);
        return v;
    }

    void addSym(const std::string& name, int kind, int a, int b = 0, int c = 0) {
        Sym s; s.kind = kind; s.a = a; s.b = b; s.c = c;
        syms[name] = s;
    }

    // ---- expressions ----
    static int binOp(const std::string& s, int& prec) {
        static const struct { const char* s; int op, prec; } tbl[] = {
            {"||", B_LOR, 1}, {"^^", B_LXOR, 2}, {"&&", B_LAND, 3}, {"|", B_OR, 4}, {"^", B_XOR, 5},
            {"&", B_AND, 6}, {"==", B_EQ, 7}, {"!=", B_NE, 7}, {"<", B_LT, 8}, {"<=", B_LE, 8},
            {">", B_GT, 8}, {">=", B_GE, 8}, {"<<", B_SHL, 9}, {">>", B_SHR, 9}, {"+", B_ADD, 10},
            {"-", B_SUB, 10}, {"*", B_MUL, 11}, {"/", B_DIV, 11}, {"%", B_MOD, 11}, {0, 0, 0} };
        for (int i = 0; tbl[i].s; i++) if (s == tbl[i].s) { prec = tbl[i].prec; return tbl[i].op; }
        return -1;
    }
    static int compoundOp(const std::string& s) {
        if (s == "+=") return B_ADD; if (s == "-=") return B_SUB; if (s == "*=") return B_MUL;
        if (s == "/=") return B_DIV; if (s == "%=") return B_MOD; if (s == "&=") return B_AND;
        if (s == "|=") return B_OR; if (s == "^=") return B_XOR; if (s == "<<=") return B_SHL;
        if (s == ">>=") return B_SHR;
        return -1;
    }

    void expr() {
        binary(1);
        if (accept("?")) {
            int jz = emit(OP_JZ);
            expr();
            int jmp = emit(OP_JMP);
            patch(jz, here());
            expect(":");
            expr();
            patch(jmp, here());
        }
    }
    void binary(int minPrec) {
        unary();
        while (!err && cur().type == T_P) {
            int prec = 0, op = binOp(cur().s, prec);
            if (op < 0 || prec < minPrec) break;
            next();
            binary(prec + 1);
            emit(OP_BIN, op);
        }
    }
    void unary() {
        if (accept("!")) { unary(); emit(OP_NOT); return; }
        if (accept("~")) { unary(); emit(OP_BNOT); return; }
        if (accept("-")) { unary(); emit(OP_NEG); return; }
        if (accept("+")) { unary(); return; }
        if (isP("++") || isP("--")) {
            int op = isP("++") ? B_ADD : B_SUB;
            next();
            Ref r;
            if (cur().type == T_ID && parseRef(ident(), r)) incDec(r, op);
            else fail("++/-- needs a variable");
            return;
        }
        primary();
    }
    void emitLoad(const Ref& r) {
        if (r.kind == 1) emit(OP_LG, r.a);
        else if (r.kind == 2) emit(OP_LGI, r.a, r.b);
        else emit(OP_LL, r.a);
    }
    void emitStore(const Ref& r) {
        if (r.kind == 1) emit(OP_SG, r.a);
        else if (r.kind == 2) emit(OP_SGI, r.a, r.b);
        else emit(OP_SL, r.a);
    }
    void incDec(const Ref& r, int op) {
        if (r.kind == 2) emit(OP_DUP);
        emitLoad(r); emit(OP_PUSH, 1); emit(OP_BIN, op); emitStore(r);
    }
    // Resolves a variable name (already consumed) plus any [index]. Returns false if not a variable.
    bool parseRef(const std::string& name, Ref& r) {
        r.kind = 0; r.a = r.b = 0;
        if (curFunc >= 0) {
            std::map<std::string, int>::iterator li = locals.find(name);
            if (li != locals.end()) { r.kind = 3; r.a = li->second; return true; }
        }
        std::map<std::string, Sym>::iterator it = syms.find(name);
        if (it == syms.end()) return false;
        const Sym& s = it->second;
        if (s.kind == S_GVAR) { r.kind = 1; r.a = s.a; return true; }
        if (s.kind == S_GARR && isP("[")) {
            next(); expr(); expect("]");
            if (s.c && isP("[")) { emit(OP_PUSH, s.c); emit(OP_BIN, B_MUL); next(); expr(); expect("]"); emit(OP_BIN, B_ADD); }
            r.kind = 2; r.a = s.a; r.b = s.b;
            return true;
        }
        return false;
    }
    void finishRef(const Ref& r) {
        if (cur().type == T_P) {
            const std::string op = cur().s;
            if (op == "=") { next(); expr(); emitStore(r); return; }
            int c = compoundOp(op);
            if (c >= 0) {
                next();
                if (r.kind == 2) emit(OP_DUP);
                emitLoad(r); expr(); emit(OP_BIN, c); emitStore(r);
                return;
            }
            if (op == "++" || op == "--") { next(); incDec(r, op == "++" ? B_ADD : B_SUB); return; }
        }
        emitLoad(r);
    }
    int args() { // parses "(a, b, ...)" and returns the count
        int n = 0;
        expect("(");
        if (!isP(")")) {
            do { expr(); n++; } while (!err && accept(","));
        }
        expect(")");
        return n;
    }
    void callExpr(const std::string& name) {
        std::map<std::string, Sym>::iterator it = syms.find(name);
        if (it != syms.end() && it->second.kind == S_FUNC) {
            int n = args();
            if (!err && n != S.funcs[it->second.a].nparams) { fail("wrong number of arguments for " + name); return; }
            emit(OP_CALL, it->second.a, n);
            return;
        }
        // by-reference bit helpers
        if (name == "set_bit" || name == "clear_bit" || name == "set_bits") {
            expect("(");
            Ref r; r.kind = 0;
            bool isVar = cur().type == T_ID && peek(1).type == T_P && (peek(1).s == "," || peek(1).s == "[");
            if (isVar) { std::string v = ident(); if (!parseRef(v, r)) { fail(v + " is not a variable"); return; } }
            if (r.kind == 2) emit(OP_DUP);
            if (r.kind) emitLoad(r); else expr();
            expect(",");
            if (name == "set_bits") {
                expr(); expect(","); expr(); expect(","); expr();
                emit(OP_CALLB, BI_SETBITS_CALC, 4);
            } else {
                emit(OP_PUSH, 1); expr(); emit(OP_BIN, B_SHL);
                if (name == "set_bit") emit(OP_BIN, B_OR);
                else { emit(OP_BNOT); emit(OP_BIN, B_AND); }
            }
            expect(")");
            if (r.kind) emitStore(r);
            return;
        }
        int id = FindBuiltin(name.c_str());
        if (id < 0) { warn("'" + name + "' is not available on the Xbox 360 and does nothing"); id = BI_NOP; }
        int n = args();
        if (n > 8) { fail("too many arguments"); return; }
        emit(OP_CALLB, id, n);
    }
    void primary() {
        if (err) return;
        const Token& k = cur();
        if (k.type == T_NUM) { emit(OP_PUSH, k.v); next(); return; }
        if (k.type == T_STR) { emit(OP_PUSH, 0); next(); return; }
        if (isP("(")) { next(); expr(); expect(")"); return; }
        if (k.type != T_ID) { fail("unexpected '" + k.s + "'"); return; }
        std::string name = k.s;
        next();
        if (isP("(")) { callExpr(name); return; }
        Ref r;
        if (parseRef(name, r)) { finishRef(r); return; }
        std::map<std::string, Sym>::iterator it = syms.find(name);
        if (it != syms.end()) {
            const Sym& s = it->second;
            if (s.kind == S_CONST || s.kind == S_COMBO) { emit(OP_PUSH, s.a); return; }
            if (s.kind == S_GARR) { emit(OP_PUSH, s.a); return; }
            if (s.kind == S_CARR) {
                if (!isP("[")) { emit(OP_PUSH, s.a); return; }
                next(); expr(); expect("]");
                if (s.c && isP("[")) { emit(OP_PUSH, s.c); emit(OP_BIN, B_MUL); next(); expr(); expect("]"); emit(OP_BIN, B_ADD); }
                emit(OP_LC, s.a, s.b);
                return;
            }
        }
        std::map<std::string, int>::iterator ci = consts.find(name);
        if (ci != consts.end()) { emit(OP_PUSH, ci->second); return; }
        warn("unknown name '" + name + "' treated as 0");
        emit(OP_PUSH, 0);
    }

    // ---- statements ----
    void block() {
        expect("{");
        while (!err && !isP("}") && cur().type != T_EOF) stmt();
        expect("}");
    }
    void localDecl() {
        next(); // type
        do {
            std::string name = ident();
            if (curFunc < 0) { globalVar(name); continue; }
            int slot = S.funcs[curFunc].nlocals++;
            locals[name] = slot;
            if (accept("=")) { expr(); emit(OP_SL, slot); emit(OP_POP); }
        } while (!err && accept(","));
        accept(";");
    }
    void stmt() {
        if (err) return;
        if (isP("{")) { block(); return; }
        if (accept(";")) return;
        if (cur().type == T_ID) {
            const std::string& s = cur().s;
            if (s == "if") {
                next(); expect("("); expr(); expect(")");
                int jz = emit(OP_JZ);
                stmt();
                if (isId("else")) {
                    next();
                    int jmp = emit(OP_JMP);
                    patch(jz, here());
                    stmt();
                    patch(jmp, here());
                } else patch(jz, here());
                return;
            }
            if (s == "while") {
                next();
                int top = here();
                expect("("); expr(); expect(")");
                int jz = emit(OP_JZ);
                loopBody();
                emit(OP_JMP, top);
                endLoop(top, here());
                patch(jz, here());
                return;
            }
            if (s == "do") {
                next();
                int top = here();
                loopBody();
                int cond = here();
                if (!isId("while")) { fail("expected 'while' after do block"); return; }
                next(); expect("("); expr(); expect(")"); accept(";");
                int jz = emit(OP_JZ);
                emit(OP_JMP, top);
                patch(jz, here());
                endLoop(cond, here());
                return;
            }
            if (s == "for") {
                next(); expect("(");
                if (!isP(";")) { expr(); emit(OP_POP); }
                accept(";");
                int cond = here();
                if (!isP(";")) expr(); else emit(OP_PUSH, 1);
                accept(";");
                int jz = emit(OP_JZ);
                int toBody = emit(OP_JMP);
                int step = here();
                if (!isP(")")) { expr(); emit(OP_POP); }
                expect(")");
                emit(OP_JMP, cond);
                patch(toBody, here());
                loopBody();
                emit(OP_JMP, step);
                endLoop(step, here());
                patch(jz, here());
                return;
            }
            if (s == "break" || s == "continue") {
                bool brk = s == "break";
                next(); accept(";");
                if (breaks.empty()) { fail("break/continue outside a loop"); return; }
                (brk ? breaks : conts).back().push_back(emit(OP_JMP));
                return;
            }
            if (s == "return") {
                next();
                if (!isP(";")) expr(); else emit(OP_PUSH, 0);
                accept(";");
                emit(OP_RET);
                return;
            }
            if (s == "wait" && peek(1).type == T_P && peek(1).s == "(") {
                next(); expect("("); expr(); expect(")"); accept(";");
                emit(OP_WAIT);
                return;
            }
            if (s == "call" && peek(1).type == T_P && peek(1).s == "(") {
                next(); expect("(");
                std::string name = ident();
                expect(")"); accept(";");
                std::map<std::string, Sym>::iterator it = syms.find(name);
                if (it == syms.end() || it->second.kind != S_COMBO) { fail("call() needs a combo name"); return; }
                emit(OP_CALLCOMBO, it->second.a);
                return;
            }
            if (isType() && peek(1).type == T_ID) { localDecl(); return; }
        }
        expr();
        emit(OP_POP);
        accept(";");
    }
    void loopBody() {
        breaks.push_back(std::vector<int>());
        conts.push_back(std::vector<int>());
        stmt();
    }
    void endLoop(int contTarget, int breakTarget) {
        size_t i;
        for (i = 0; i < breaks.back().size(); i++) patch(breaks.back()[i], breakTarget);
        for (i = 0; i < conts.back().size(); i++) patch(conts.back()[i], contTarget);
        breaks.pop_back(); conts.pop_back();
    }

    // ---- top level ----
    void globalVar(const std::string& name) {
        int addr = (int)S.globalsInit.size();
        if (isP("[")) {
            int d1 = 0, d2 = 0;
            next(); d1 = evalConst(); expect("]");
            if (accept("[")) { d2 = evalConst(); expect("]"); }
            int total = d1 * (d2 ? d2 : 1);
            if (total < 1 || total > 65536) { fail("bad array size"); return; }
            S.globalsInit.resize(addr + total, 0);
            addSym(name, S_GARR, addr, total, d2);
            if (accept("=")) { // tolerated: = { ... }
                std::vector<int> vals; int w = 0;
                initList(vals, w);
                for (size_t i = 0; i < vals.size() && (int)i < total; i++) S.globalsInit[addr + i] = vals[i];
            }
        } else {
            S.globalsInit.push_back(0);
            addSym(name, S_GVAR, addr);
            if (accept("=")) S.globalsInit[addr] = evalConst();
        }
    }
    // Parses "{...}" (possibly nested one level). width = widest row when nested, else 0.
    void initList(std::vector<int>& vals, int& width) {
        width = 0;
        expect("{");
        if (isP("{")) {
            std::vector<std::vector<int> > rows;
            while (!err && isP("{")) {
                next();
                std::vector<int> row;
                while (!err && !isP("}") && cur().type != T_EOF) { row.push_back(element()); if (!accept(",")) break; }
                expect("}");
                rows.push_back(row);
                if ((int)row.size() > width) width = (int)row.size();
                if (!accept(",")) break;
            }
            for (size_t r = 0; r < rows.size(); r++)
                for (int c = 0; c < width; c++) vals.push_back(c < (int)rows[r].size() ? rows[r][c] : 0);
        } else {
            while (!err && !isP("}") && cur().type != T_EOF) { vals.push_back(element()); if (!accept(",")) break; }
        }
        expect("}");
    }
    int element() {
        if (cur().type == T_STR) { next(); return 0; }
        return evalConst();
    }
    void constDecl() {
        next(); // const
        if (isType()) next();
        std::string name = ident();
        int dims = 0;
        while (!err && accept("[")) { while (!err && !isP("]") && cur().type != T_EOF) next(); expect("]"); dims++; }
        expect("=");
        if (isP("{")) {
            std::vector<int> vals; int w = 0;
            initList(vals, w);
            int base = (int)S.cdata.size();
            S.cdata.insert(S.cdata.end(), vals.begin(), vals.end());
            addSym(name, S_CARR, base, (int)vals.size(), w);
        } else {
            int v = element();
            addSym(name, S_CONST, v);
        }
        accept(";");
    }
    void prescan() {
        for (size_t i = 0; i + 1 < t.size(); i++) {
            if (t[i].type != T_ID || t[i + 1].type != T_ID) continue;
            if (t[i].s == "combo") {
                Combo c; memset(c.ret, 0, sizeof(c.ret));
                c.name = t[i + 1].s; c.entry = -1; c.running = c.suspended = c.waiting = false;
                c.seg = c.remaining = c.step = c.depth = 0;
                addSym(c.name, S_COMBO, (int)S.combos.size());
                S.combos.push_back(c);
            } else if (t[i].s == "function") {
                Func f; f.name = t[i + 1].s; f.entry = -1; f.nparams = 0; f.nlocals = 0;
                for (size_t j = i + 2; j < t.size() && !(t[j].type == T_P && t[j].s == ")"); j++)
                    if (t[j].type == T_ID && !(t[j].s == "int")) f.nparams++;
                addSym(f.name, S_FUNC, (int)S.funcs.size());
                S.funcs.push_back(f);
            }
        }
    }
    void program() {
        prescan();
        while (!err && cur().type != T_EOF) {
            if (accept(";")) continue;
            if (cur().type != T_ID) { fail("unexpected '" + cur().s + "'"); break; }
            std::string k = cur().s;
            if (k == "define") {
                next();
                std::string name = ident();
                accept("=");
                int v = evalConst();
                addSym(name, S_CONST, v);
                accept(";");
            } else if (k == "const") {
                constDecl();
            } else if (k == "enum") {
                next();
                if (cur().type == T_ID) next();
                expect("{");
                int v = 0;
                while (!err && !isP("}") && cur().type != T_EOF) {
                    std::string name = ident();
                    if (accept("=")) v = evalConst();
                    addSym(name, S_CONST, v++);
                    if (!accept(",")) break;
                }
                expect("}"); accept(";");
            } else if (k == "data") {
                next(); expect("(");
                while (!err && !isP(")") && cur().type != T_EOF) {
                    S.data.push_back((unsigned char)evalConst());
                    if (!accept(",")) break;
                }
                expect(")"); accept(";");
            } else if (k == "remap") {
                next();
                int a = evalConst();
                expect("->");
                int b = evalConst();
                accept(";");
                if (b >= 0 && b < IO_COUNT && a >= 0 && a < IO_COUNT) S.remap[b] = a;
            } else if (k == "unmap") {
                next();
                int a = evalConst();
                accept(";");
                if (a == -1) { for (int i = 0; i < IO_COUNT; i++) S.remap[i] = -1; }
                else if (a >= 0 && a < IO_COUNT) S.remap[a] = -1;
            } else if (k == "init" || k == "main") {
                next();
                int entry = here();
                // several init/main blocks are chained in order
                int& slot = k == "init" ? S.initEntry : S.mainEntry;
                if (slot >= 0) { fail("only one " + k + " section is allowed"); break; }
                slot = entry;
                block();
                emit(OP_END);
            } else if (k == "combo") {
                next();
                std::string name = ident();
                if (err) break;
                Combo& c = S.combos[syms[name].a];
                c.entry = here();
                block();
                emit(OP_END);
            } else if (k == "function") {
                next();
                std::string name = ident();
                if (err) break;
                curFunc = syms[name].a;
                locals.clear();
                S.funcs[curFunc].entry = here();
                S.funcs[curFunc].nlocals = 0;
                expect("(");
                while (!err && !isP(")") && cur().type != T_EOF) {
                    if (isType() && peek(1).type == T_ID) next();
                    locals[ident()] = S.funcs[curFunc].nlocals++;
                    if (!accept(",")) break;
                }
                expect(")");
                S.funcs[curFunc].nparams = S.funcs[curFunc].nlocals;
                block();
                emit(OP_PUSH, 0);
                emit(OP_RET);
                curFunc = -1;
            } else if (isType()) {
                next();
                do { std::string name = ident(); if (!err) globalVar(name); } while (!err && accept(","));
                accept(";");
            } else {
                fail("unexpected '" + k + "' outside main/combo/function");
            }
        }
        if (!err && S.mainEntry < 0) fail("script has no main section");
        size_t i;
        for (i = 0; !err && i < S.combos.size(); i++) if (S.combos[i].entry < 0) fail("combo " + S.combos[i].name + " has no body");
        for (i = 0; !err && i < S.funcs.size(); i++) if (S.funcs[i].entry < 0) fail("function " + S.funcs[i].name + " has no body");
    }
};

// ---------------------------------------------------------------------------
// Script
// ---------------------------------------------------------------------------
Script::Script() : compiled(false), faulted(false), tickMs(10), slot(0), requestedSlot(-1), pvarDirty(false),
                   initEntry(-1), mainEntry(-1), sp(0), inited(false), fp(0), nframes(0), steps(0), rng(0x2545F491u) {
    memset(pvar, 0, sizeof(pvar));
    memset(pvarSet, 0, sizeof(pvarSet));
    for (int i = 0; i < IO_COUNT; i++) remap[i] = i;
    Reset();
}

bool Script::Compile(const char* src, int len) {
    compiled = false; faulted = false; error.clear(); warnings.clear();
    code.clear(); globalsInit.clear(); cdata.clear(); data.clear(); funcs.clear(); combos.clear();
    initEntry = mainEntry = -1;
    for (int i = 0; i < IO_COUNT; i++) remap[i] = i;
    Compiler c(*this);
    AddConstants(c.consts);
    Lex(src, len, c.t);
    c.program();
    if (c.err || faulted) {
        if (error.empty()) error = "compile failed";
        faulted = false;
        return false;
    }
    compiled = true;
    Reset();
    return true;
}

void Script::Reset() {
    globals = globalsInit;
    memset(in, 0, sizeof(in)); memset(out, 0, sizeof(out)); memset(prev, 0, sizeof(prev));
    memset(ptime, 0, sizeof(ptime)); memset(blockT, 0, sizeof(blockT));
    for (size_t i = 0; i < combos.size(); i++) {
        combos[i].running = combos[i].suspended = combos[i].waiting = false;
        combos[i].depth = 0; combos[i].step = 0; combos[i].remaining = 0; combos[i].seg = combos[i].entry;
    }
    inited = false; faulted = false; tickMs = 10; requestedSlot = -1; sp = 0; fp = 0; nframes = 0;
}

void Script::Fault(const char* msg) {
    if (!faulted) { faulted = true; error = msg; }
}

static int ClampI(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int Script::Eval(int pc) {
    Run(pc, 0);
    int v = sp > 0 ? stack[sp - 1] : 0;
    sp = 0;
    return v;
}

void Script::Run(int pc, Combo* cs) {
    sp = 0; fp = 0; nframes = 0; steps = 0;
    Exec(pc, cs);
}

void Script::Exec(int pc, Combo* cs) {
    const int codeSize = (int)code.size();
    for (;;) {
        if (faulted) return;
        if (pc < 0 || pc + 2 >= codeSize) { Fault("jumped outside the script"); return; }
        if (++steps > 400000) { Fault("script ran too long in one cycle (infinite loop?)"); return; }
        if (sp > STACK_SIZE - 16) { Fault("stack overflow"); return; }
        const int op = code[pc], a = code[pc + 1], b = code[pc + 2];
        pc += 3;
        switch (op) {
        case OP_PUSH: stack[sp++] = a; break;
        case OP_POP: if (sp > 0) sp--; break;
        case OP_DUP: if (sp < 1) { Fault("stack underflow"); return; } stack[sp] = stack[sp - 1]; sp++; break;
        case OP_LG: stack[sp++] = (a >= 0 && a < (int)globals.size()) ? globals[a] : 0; break;
        case OP_SG: if (sp < 1) { Fault("stack underflow"); return; } if (a >= 0 && a < (int)globals.size()) globals[a] = stack[sp - 1]; break;
        case OP_LGI: {
            if (sp < 1) { Fault("stack underflow"); return; }
            int i = stack[sp - 1];
            stack[sp - 1] = (i >= 0 && i < b && a + i < (int)globals.size()) ? globals[a + i] : 0;
            break;
        }
        case OP_SGI: {
            if (sp < 2) { Fault("stack underflow"); return; }
            int v = stack[--sp], i = stack[sp - 1];
            if (i >= 0 && i < b && a + i < (int)globals.size()) globals[a + i] = v;
            stack[sp - 1] = v;
            break;
        }
        case OP_LL: stack[sp++] = (fp + a < STACK_SIZE) ? stack[fp + a] : 0; break;
        case OP_SL: if (sp < 1) { Fault("stack underflow"); return; } if (fp + a < STACK_SIZE) stack[fp + a] = stack[sp - 1]; break;
        case OP_LC: {
            if (sp < 1) { Fault("stack underflow"); return; }
            int i = stack[sp - 1];
            stack[sp - 1] = (i >= 0 && i < b && a + i < (int)cdata.size()) ? cdata[a + i] : 0;
            break;
        }
        case OP_NEG: if (sp < 1) { Fault("stack underflow"); return; } stack[sp - 1] = -stack[sp - 1]; break;
        case OP_NOT: if (sp < 1) { Fault("stack underflow"); return; } stack[sp - 1] = !stack[sp - 1]; break;
        case OP_BNOT: if (sp < 1) { Fault("stack underflow"); return; } stack[sp - 1] = ~stack[sp - 1]; break;
        case OP_BIN: {
            if (sp < 2) { Fault("stack underflow"); return; }
            int y = stack[--sp], x = stack[sp - 1], r = 0;
            switch (a) {
            case B_ADD: r = (int)((unsigned)x + (unsigned)y); break;
            case B_SUB: r = (int)((unsigned)x - (unsigned)y); break;
            case B_MUL: r = (int)((unsigned)x * (unsigned)y); break;
            case B_DIV: r = (y == 0 || (y == -1 && x == (int)0x80000000)) ? 0 : x / y; break;
            case B_MOD: r = (y == 0 || y == -1) ? 0 : x % y; break;
            case B_AND: r = x & y; break;
            case B_OR: r = x | y; break;
            case B_XOR: r = x ^ y; break;
            case B_SHL: r = (int)((unsigned)x << (y & 31)); break;
            case B_SHR: r = x >> (y & 31); break;
            case B_EQ: r = x == y; break;
            case B_NE: r = x != y; break;
            case B_LT: r = x < y; break;
            case B_LE: r = x <= y; break;
            case B_GT: r = x > y; break;
            case B_GE: r = x >= y; break;
            case B_LAND: r = x && y; break;
            case B_LOR: r = x || y; break;
            case B_LXOR: r = (x != 0) != (y != 0); break;
            }
            stack[sp - 1] = r;
            break;
        }
        case OP_JMP: pc = a; break;
        case OP_JZ: if (sp < 1) { Fault("stack underflow"); return; } if (!stack[--sp]) pc = a; break;
        case OP_CALL: {
            if (a < 0 || a >= (int)funcs.size() || sp < b) { Fault("bad function call"); return; }
            const Func& f = funcs[a];
            if (nframes >= MAX_FRAMES || sp + f.nlocals + 32 > STACK_SIZE) { Fault("function calls nested too deep"); return; }
            frameRet[nframes] = pc; frameFp[nframes] = fp; nframes++;
            fp = sp - b;
            for (int i = b; i < f.nlocals; i++) stack[fp + i] = 0;
            sp = fp + f.nlocals;
            pc = f.entry;
            break;
        }
        case OP_RET: {
            if (nframes == 0) { if (cs && cs->depth == 0) cs->running = false; return; } // return outside a function ends the section
            int v = sp > 0 ? stack[sp - 1] : 0;
            sp = fp;
            nframes--;
            fp = frameFp[nframes]; pc = frameRet[nframes];
            stack[sp++] = v;
            break;
        }
        case OP_CALLB: {
            if (sp < b || b > 8) { Fault("bad builtin call"); return; }
            int args[8] = { 0, 0, 0, 0, 0, 0, 0, 0 };
            for (int i = 0; i < b; i++) args[i] = stack[sp - b + i];
            sp -= b;
            stack[sp++] = CallBuiltin(a, args, b);
            break;
        }
        case OP_WAIT: {
            int ms = sp > 0 ? stack[--sp] : 0;
            if (!cs || nframes != 0) break; // wait only means something directly inside a combo
            if (!cs->waiting) { cs->waiting = true; cs->remaining = ms; }
            cs->remaining -= tickMs;
            if (cs->remaining <= 0) {
                cs->waiting = false; cs->remaining = 0; cs->step++;
                // a combo whose last step just finished ends now, not one cycle later
                while (pc + 2 < codeSize && code[pc] == OP_END) {
                    if (cs->depth > 0) pc = cs->ret[--cs->depth];
                    else { cs->running = false; break; }
                }
                cs->seg = pc;
            }
            return;
        }
        case OP_CALLCOMBO:
            if (!cs || nframes != 0 || a < 0 || a >= (int)combos.size()) break;
            if (cs->depth >= MAX_COMBO_DEPTH) { Fault("combo call() nested too deep"); return; }
            cs->ret[cs->depth++] = pc;
            pc = combos[a].entry;
            cs->seg = pc;
            break;
        case OP_END:
            if (cs && cs->depth > 0) { pc = cs->ret[--cs->depth]; cs->seg = pc; break; }
            if (cs) { cs->running = false; cs->waiting = false; }
            return;
        default:
            Fault("bad opcode");
            return;
        }
    }
}

static int ISqrt(int v) {
    if (v <= 0) return 0;
    return (int)floor(sqrt((double)v));
}

int Script::CallBuiltin(int id, int* a, int n) {
    (void)n;
    const int x = a[0];
    const bool io = x >= 0 && x < IO_COUNT;
    const bool cb = x >= 0 && x < (int)combos.size();
    switch (id) {
    case BI_GET_VAL: return io ? out[x] : 0;
    case BI_SET_VAL: if (io) out[x] = (x >= 30 && x <= 35) ? a[1] : ClampI(a[1], -100, 100); return 0;
    case BI_GET_LVAL: return io ? prev[x] : 0;
    case BI_GET_IVAL: return io ? in[x] : 0;
    case BI_GET_PTIME: return io ? ptime[x] : 0;
    case BI_EVENT_PRESS: return io ? (in[x] != 0 && prev[x] == 0) : 0;
    case BI_EVENT_RELEASE: return io ? (in[x] == 0 && prev[x] != 0) : 0;
    case BI_SWAP:
        if (io && a[1] >= 0 && a[1] < IO_COUNT) { int t = out[x]; out[x] = out[a[1]]; out[a[1]] = t; }
        return 0;
    case BI_BLOCK: if (io) blockT[x] = a[1] > 0 ? a[1] : tickMs; return 0;
    case BI_SENSITIVITY: {
        if (!io) return 0;
        int v = out[x], mid = a[1], sens = a[2];
        int s = v < 0 ? -1 : 1, m = v < 0 ? -v : v;
        if (mid > 0 && mid < 100) m = m <= mid ? m * 50 / mid : 50 + (m - mid) * 50 / (100 - mid);
        if (sens > 0) m = m * sens / 100;
        out[x] = ClampI(s * m, -100, 100);
        return 0;
    }
    case BI_DEADZONE: {
        if (!io || a[1] < 0 || a[1] >= IO_COUNT) return 0;
        int vx = out[x], vy = out[a[1]];
        if (a[2] == 101) { // DZ_CIRCLE, a[3] = radius
            double r = sqrt((double)(vx * vx + vy * vy));
            if (r > 0.5) {
                double nr = a[3] + r * (100 - a[3]) / 100.0;
                vx = (int)(vx * nr / r); vy = (int)(vy * nr / r);
            }
        } else {
            if (vx) vx = (vx < 0 ? -1 : 1) * (a[2] + (vx < 0 ? -vx : vx) * (100 - a[2]) / 100);
            if (vy) vy = (vy < 0 ? -1 : 1) * (a[3] + (vy < 0 ? -vy : vy) * (100 - a[3]) / 100);
        }
        out[x] = ClampI(vx, -100, 100); out[a[1]] = ClampI(vy, -100, 100);
        return 0;
    }
    case BI_STICKIZE: {
        if (!io || a[1] < 0 || a[1] >= IO_COUNT) return 0;
        int vx = out[x], vy = out[a[1]];
        double r = sqrt((double)(vx * vx + vy * vy));
        if (r > a[2] && r > 0.5) { out[x] = (int)(vx * a[2] / r); out[a[1]] = (int)(vy * a[2] / r); }
        return 0;
    }
    case BI_COMBO_RUN:
        if (cb && !combos[x].running) {
            Combo& c = combos[x];
            c.running = true; c.suspended = false; c.waiting = false; c.seg = c.entry; c.depth = 0; c.step = 0; c.remaining = 0;
        }
        return 0;
    case BI_COMBO_RESTART:
        if (cb) {
            Combo& c = combos[x];
            c.running = true; c.suspended = false; c.waiting = false; c.seg = c.entry; c.depth = 0; c.step = 0; c.remaining = 0;
        }
        return 0;
    case BI_COMBO_RUNNING: return cb ? combos[x].running : 0;
    case BI_COMBO_STOP: if (cb) { combos[x].running = false; combos[x].waiting = false; } return 0;
    case BI_COMBO_SUSPEND: if (cb) combos[x].suspended = true; return 0;
    case BI_COMBO_SUSPENDED: return cb ? combos[x].suspended : 0;
    case BI_COMBO_RESUME: if (cb) combos[x].suspended = false; return 0;
    case BI_COMBO_STOP_ALL: { for (size_t i = 0; i < combos.size(); i++) { combos[i].running = false; combos[i].waiting = false; } return 0; }
    case BI_COMBO_SUSPEND_ALL: { for (size_t i = 0; i < combos.size(); i++) combos[i].suspended = true; return 0; }
    case BI_COMBO_RESUME_ALL: { for (size_t i = 0; i < combos.size(); i++) combos[i].suspended = false; return 0; }
    case BI_COMBO_CURRENT_STEP: return cb ? combos[x].step : 0;
    case BI_COMBO_STEP_TIME_LEFT: return cb ? combos[x].remaining : 0;
    case BI_ABS: return x < 0 ? -x : x;
    case BI_INV: return -x;
    case BI_POW: { int r = 1; for (int i = 0; i < a[1] && i < 64; i++) r = (int)((unsigned)r * (unsigned)x); return r; }
    case BI_ISQRT: return ISqrt(x);
    case BI_RANDOM: {
        rng = rng * 1664525u + 1013904223u;
        int lo = a[0], hi = a[1];
        if (hi < lo) { int t = lo; lo = hi; hi = t; }
        unsigned span = (unsigned)(hi - lo) + 1u;
        return span == 0 ? (int)rng : lo + (int)((rng >> 8) % span);
    }
    case BI_MIN: return a[0] < a[1] ? a[0] : a[1];
    case BI_MAX: return a[0] > a[1] ? a[0] : a[1];
    case BI_CLAMP: return ClampI(a[0], a[1], a[2]);
    case BI_GET_RTIME: return tickMs;
    case BI_GET_SLOT: return slot;
    case BI_LOAD_SLOT: requestedSlot = x; return 0;
    case BI_VM_TCTRL: tickMs = ClampI(10 + x, 1, 100); return 0;
    case BI_GET_PVAR:
        if (x < 0 || x >= PVAR_COUNT) return a[3];
        return (pvarSet[x] && pvar[x] >= a[1] && pvar[x] <= a[2]) ? pvar[x] : a[3];
    case BI_SET_PVAR:
        if (x >= 0 && x < PVAR_COUNT && (!pvarSet[x] || pvar[x] != a[1])) { pvar[x] = a[1]; pvarSet[x] = 1; pvarDirty = true; }
        return 0;
    case BI_TEST_BIT: return (x >> (a[1] & 31)) & 1;
    case BI_GET_BITS: return (x >> (a[1] & 31)) & a[2];
    case BI_SETBITS_CALC: { // (var, value, index, mask)
        unsigned m = (unsigned)a[3] << (a[2] & 31);
        return (int)(((unsigned)a[0] & ~m) | (((unsigned)a[1] << (a[2] & 31)) & m));
    }
    case BI_DUINT8: return (x >= 0 && x < (int)data.size()) ? data[x] : 0;
    case BI_DINT8: return (x >= 0 && x < (int)data.size()) ? (signed char)data[x] : 0;
    case BI_DUINT16: return (x >= 0 && x + 1 < (int)data.size()) ? ((data[x] << 8) | data[x + 1]) : 0;
    case BI_DINT16: return (x >= 0 && x + 1 < (int)data.size()) ? (short)((data[x] << 8) | data[x + 1]) : 0;
    case BI_DINT32:
        return (x >= 0 && x + 3 < (int)data.size())
            ? (int)(((unsigned)data[x] << 24) | ((unsigned)data[x + 1] << 16) | ((unsigned)data[x + 2] << 8) | data[x + 3]) : 0;
    case BI_GET_CONTROLLER: return 2; // PIO_XB360
    case BI_GET_BATTERY: return 10;
    case BI_SET_POLAR: { // (stick, angle, radius 0..32767)
        int ix = x == 4 ? 11 : 9, iy = ix + 1;
        double rad = a[1] * 3.14159265358979 / 180.0, r = a[2] * 100.0 / 32767.0;
        out[ix] = ClampI((int)floor(cos(rad) * r + 0.5), -100, 100);
        out[iy] = ClampI((int)floor(sin(rad) * r + 0.5), -100, 100);
        return 0;
    }
    case BI_GET_POLAR: { // (stick, POLAR_RADIUS|POLAR_ANGLE)
        int ix = x == 4 ? 11 : 9, iy = ix + 1;
        double vx = out[ix], vy = out[iy];
        if (a[1] == 1) {
            int ang = (int)floor(atan2(vy, vx) * 180.0 / 3.14159265358979 + 0.5);
            return ang < 0 ? ang + 360 : ang;
        }
        return ClampI((int)(sqrt(vx * vx + vy * vy) * 327.67), 0, 32767);
    }
    default: return 0;
    }
}

void Script::Tick(const int* input, int* output) {
    int i;
    if (!compiled || faulted) {
        for (i = 0; i < IO_COUNT; i++) output[i] = input[i];
        return;
    }
    for (i = 0; i < IO_COUNT; i++) {
        in[i] = input[i];
        out[i] = input[i];
        if ((in[i] != 0) != (prev[i] != 0)) ptime[i] = 0;
        else if (ptime[i] < 0x3FFFFFFF) ptime[i] += tickMs;
    }
    if (!inited) {
        inited = true;
        if (initEntry >= 0) Run(initEntry, 0);
    }
    Run(mainEntry, 0);
    for (size_t c = 0; c < combos.size(); c++)
        if (combos[c].running && !combos[c].suspended) Run(combos[c].seg, &combos[c]);

    int tmp[IO_COUNT];
    for (i = 0; i < IO_COUNT; i++) {
        tmp[i] = out[i];
        if (blockT[i] > 0) { tmp[i] = 0; blockT[i] -= tickMs; }
    }
    for (i = 0; i < IO_COUNT; i++) {
        output[i] = (remap[i] >= 0 && remap[i] < IO_COUNT) ? tmp[remap[i]] : 0;
        prev[i] = in[i];
    }
    if (faulted) for (i = 0; i < IO_COUNT; i++) output[i] = input[i];
}

} // namespace gpc
