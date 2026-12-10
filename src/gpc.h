// GPC (Cronus Zen script) compiler + interpreter. Portable C++03, no exceptions.
#pragma once
#include <string>
#include <vector>

namespace gpc {

enum { IO_COUNT = 48, PVAR_COUNT = 80, STACK_SIZE = 2048, MAX_FRAMES = 64, MAX_COMBO_DEPTH = 8 };

struct Func {
    std::string name;
    int entry, nparams, nlocals;
};

struct Combo {
    std::string name;
    int entry;
    bool running, suspended, waiting;
    int seg;        // where the current step starts (re-run every tick until its wait ends)
    int remaining;  // ms left in the current wait
    int step;
    int ret[MAX_COMBO_DEPTH];
    int depth;
};

class Script {
public:
    Script();

    // Compile GPC source text. Returns false and fills error on failure.
    bool Compile(const char* src, int len);
    // One VM iteration: in/out are IO_COUNT values in GPC units (-100..100).
    void Tick(const int* in, int* out);
    void Reset();

    std::string error;
    std::vector<std::string> warnings;
    bool compiled, faulted;
    int tickMs;          // ms per iteration (10 unless the script calls vm_tctrl)
    int slot;            // reported by get_slot()
    int requestedSlot;   // set by load_slot(), -1 if none
    int pvar[PVAR_COUNT];
    unsigned char pvarSet[PVAR_COUNT];
    bool pvarDirty;

    // ---- compiled program (filled by the compiler) ----
    std::vector<int> code;
    std::vector<int> globalsInit, cdata;
    std::vector<unsigned char> data;
    std::vector<Func> funcs;
    std::vector<Combo> combos;
    int remap[IO_COUNT];
    int initEntry, mainEntry;

    // Runs code at pc until OP_END and returns the top of the stack (compile-time constants).
    int Eval(int pc);

private:
    void Exec(int pc, Combo* cs);
    int sp;
    int stack[STACK_SIZE];
    int CallBuiltin(int id, int* a, int n);
    void Fault(const char* msg);
    void Run(int pc, Combo* cs);

    std::vector<int> globals;
    int in[IO_COUNT], out[IO_COUNT], prev[IO_COUNT], ptime[IO_COUNT], blockT[IO_COUNT];
    bool inited;
    int fp, nframes, steps;
    int frameRet[MAX_FRAMES], frameFp[MAX_FRAMES];
    unsigned int rng;
};

// Shared with the compiler.
enum {
    OP_PUSH, OP_POP, OP_DUP, OP_LG, OP_SG, OP_LGI, OP_SGI, OP_LL, OP_SL, OP_LC,
    OP_NEG, OP_NOT, OP_BNOT, OP_BIN, OP_JMP, OP_JZ, OP_CALL, OP_RET, OP_CALLB,
    OP_WAIT, OP_CALLCOMBO, OP_END
};
enum {
    B_ADD, B_SUB, B_MUL, B_DIV, B_MOD, B_AND, B_OR, B_XOR, B_SHL, B_SHR,
    B_EQ, B_NE, B_LT, B_LE, B_GT, B_GE, B_LAND, B_LOR, B_LXOR
};
enum {
    BI_NOP, BI_GET_VAL, BI_SET_VAL, BI_GET_LVAL, BI_GET_IVAL, BI_GET_PTIME, BI_EVENT_PRESS,
    BI_EVENT_RELEASE, BI_SWAP, BI_BLOCK, BI_SENSITIVITY, BI_DEADZONE, BI_STICKIZE,
    BI_COMBO_RUN, BI_COMBO_RUNNING, BI_COMBO_STOP, BI_COMBO_RESTART, BI_COMBO_SUSPEND,
    BI_COMBO_SUSPENDED, BI_COMBO_RESUME, BI_COMBO_STOP_ALL, BI_COMBO_SUSPEND_ALL,
    BI_COMBO_RESUME_ALL, BI_COMBO_CURRENT_STEP, BI_COMBO_STEP_TIME_LEFT,
    BI_ABS, BI_INV, BI_POW, BI_ISQRT, BI_RANDOM, BI_MIN, BI_MAX, BI_CLAMP,
    BI_GET_RTIME, BI_GET_SLOT, BI_LOAD_SLOT, BI_VM_TCTRL, BI_GET_PVAR, BI_SET_PVAR,
    BI_TEST_BIT, BI_GET_BITS, BI_SETBITS_CALC, BI_DUINT8, BI_DINT8, BI_DUINT16, BI_DINT16,
    BI_DINT32, BI_GET_CONTROLLER, BI_GET_BATTERY, BI_SET_POLAR, BI_GET_POLAR
};

int FindBuiltin(const char* name); // -1 if unknown

} // namespace gpc
