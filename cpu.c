#include "cpu_common.h"

/* 每个阶段通过 CPU 结构体中的暂存值传递数据。请补全以下六个阶段。 */
void fetch(CPU *cpu)
{
    uint64_t byte0 = read_mem(cpu, cpu->pc, 1);
    if (cpu->stat != AOK)
        return;
    cpu->icode = (int)(byte0 >> 4);
    cpu->ifun = (int)(byte0 & 15);

    if (cpu->icode < I_HALT || cpu->icode > I_POPQ) {
        cpu->stat = INS;
        return;
    }

    if (cpu->icode == I_HALT) {
        cpu->stat = HLT;
        return;
    }

    cpu->valP = cpu->pc + 1;
    cpu->rA = RNONE;
    cpu->rB = RNONE;

    switch (cpu->icode) {
    case I_IRMOVQ:
    case I_RRMOVQ:
    case I_ALU:
    case I_RMMOVQ:
    case I_MRMOVQ:
    case I_PUSHQ:
    case I_POPQ: {
        uint64_t regs = read_mem(cpu, cpu->valP, 1);
        if (cpu->stat != AOK)
            return;
        cpu->rA = (int)(regs >> 4);
        cpu->rB = (int)(regs & 15);
        cpu->valP += 1;
        break;
    }
    default:
        break;
    }

    switch (cpu->icode) {
    case I_IRMOVQ:
    case I_RMMOVQ:
    case I_MRMOVQ:
    case I_JMP:
    case I_CALL:
        cpu->valC = read_mem(cpu, cpu->valP, 8);
        if (cpu->stat != AOK)
            return;
        cpu->valP += 8;
        break;
    default:
        break;
    }
}

void decode(CPU *cpu)
{
    int srcA = RNONE, srcB = RNONE;

    switch (cpu->icode) {
    case I_RRMOVQ:
    case I_ALU:
    case I_RMMOVQ:
        srcA = cpu->rA;
        break;
    case I_PUSHQ:
        srcA = cpu->rA;
        break;
    case I_POPQ:
    case I_CALL:
    case I_RET:
        srcA = RSP;
        break;
    default:
        break;
    }

    switch (cpu->icode) {
    case I_ALU:
    case I_RMMOVQ:
    case I_MRMOVQ:
        srcB = cpu->rB;
        break;
    case I_PUSHQ:
    case I_POPQ:
    case I_CALL:
    case I_RET:
        srcB = RSP;
        break;
    default:
        break;
    }

    cpu->valA = (srcA == RNONE) ? 0 : cpu->reg[srcA];
    cpu->valB = (srcB == RNONE) ? 0 : cpu->reg[srcB];
}

void execute(CPU *cpu)
{
    int64_t a, b, r;

    cpu->valE = 0;
    cpu->cnd = 0;

    switch (cpu->icode) {
    case I_IRMOVQ:
        cpu->valE = cpu->valC;
        break;
    case I_RRMOVQ:
        cpu->valE = cpu->valA;
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;
    case I_RMMOVQ:
    case I_MRMOVQ:
        cpu->valE = cpu->valB + cpu->valC;
        break;
    case I_ALU:
        b = (int64_t)cpu->valB;
        a = (int64_t)cpu->valA;
        switch (cpu->ifun) {
        case 0:                       /* addq */
            cpu->valE = cpu->valB + cpu->valA;
            r = (int64_t)cpu->valE;
            cpu->zf = (cpu->valE == 0);
            cpu->sf = (int)((cpu->valE >> 63) & 1);
            cpu->of = (a >= 0 && b >= 0 && r < 0) ||
                      (a < 0 && b < 0 && r >= 0);
            break;
        case 1:                       /* subq：注意是 valB - valA */
            cpu->valE = cpu->valB - cpu->valA;
            r = (int64_t)cpu->valE;
            cpu->zf = (cpu->valE == 0);
            cpu->sf = (int)((cpu->valE >> 63) & 1);
            cpu->of = (b >= 0 && a < 0 && r < 0) ||
                      (b < 0 && a >= 0 && r >= 0);
            break;
        case 2:                       /* andq */
            cpu->valE = cpu->valB & cpu->valA;
            cpu->zf = (cpu->valE == 0);
            cpu->sf = (int)((cpu->valE >> 63) & 1);
            cpu->of = 0;
            break;
        case 3:                       /* xorq */
            cpu->valE = cpu->valB ^ cpu->valA;
            cpu->zf = (cpu->valE == 0);
            cpu->sf = (int)((cpu->valE >> 63) & 1);
            cpu->of = 0;
            break;
        default:
            cpu->stat = INS;
            return;
        }
        break;
    case I_JMP:
        cpu->cnd = check_cond(cpu, cpu->ifun);
        break;
    case I_PUSHQ:
    case I_CALL:
        cpu->valE = cpu->valB - 8;
        break;
    case I_POPQ:
    case I_RET:
        cpu->valE = cpu->valB + 8;
        break;
    default:
        break;
    }
}

void memory_stage(CPU *cpu)
{
    cpu->valM = 0;

    switch (cpu->icode) {
    case I_RMMOVQ:                          /* 写：M[valE] ← valA */
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;
    case I_PUSHQ:                           /* 写：新栈顶 ← 被压的值 */
        write_mem(cpu, cpu->valE, 8, cpu->valA);
        break;
    case I_CALL:                            /* 写：新栈顶 ← 返回地址 valP */
        write_mem(cpu, cpu->valE, 8, cpu->valP);
        break;
    case I_MRMOVQ:                          /* 读：M[valE] → valM */
        cpu->valM = read_mem(cpu, cpu->valE, 8);
        break;
    case I_POPQ:                            /* 读：旧栈顶！ */
        cpu->valM = read_mem(cpu, cpu->valB, 8);
        break;
    case I_RET:                             /* 读：旧栈顶！ */
        cpu->valM = read_mem(cpu, cpu->valB, 8);
        break;
    default:
        break;
    }
}

void write_back(CPU *cpu)
{
    int dstE = RNONE, dstM = RNONE;

    switch (cpu->icode) {
    case I_IRMOVQ:
        dstE = cpu->rB;
        break;
    case I_RRMOVQ:
        if (cpu->cnd)
            dstE = cpu->rB;
        break;
    case I_ALU:
        dstE = cpu->rB;
        break;
    case I_MRMOVQ:
        dstM = cpu->rA;
        break;
    case I_POPQ:
        dstE = RSP;
        dstM = cpu->rA;
        break;
    case I_PUSHQ:
    case I_CALL:
    case I_RET:
        dstE = RSP;
        break;
    default:
        break;
    }

    if (dstM != RNONE)
        cpu->reg[dstM] = cpu->valM;
    if (dstE != RNONE) {
        if (dstE == RSP && dstM == RSP)
            cpu->reg[RSP] = cpu->valM;
        else
            cpu->reg[dstE] = cpu->valE;
    }
}

void update_pc(CPU *cpu)
{
    switch (cpu->icode) {
    case I_CALL:
        cpu->pc = cpu->valC;
        break;
    case I_JMP:
        cpu->pc = cpu->cnd ? cpu->valC : cpu->valP;
        break;
    case I_RET:
        cpu->pc = cpu->valM;
        break;
    default:
        cpu->pc = cpu->valP;
        break;
    }
}
