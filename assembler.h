#ifndef ASSEMBLER_H_
#define ASSEMBLER_H_

#define R8_MAX ((size_t) 1<<8) - 1
#define R16_MAX ((size_t) 1<<16) - 1
#define R32_MAX ((size_t) 1<<32) - 1
#define R64_MAX (size_t) -1

#include "registers.h"
#include <stdint.h>

typedef struct {
  size_t fni;
  size_t index;
  size_t addr;
} Address;

typedef struct {
  Address *items;
  size_t count;
  size_t capacity;
} Addresses;

typedef enum {
  OPERAND_TYPE_IMM32,
  OPERAND_TYPE_IMM16,
  OPERAND_TYPE_IMM8,
  OPERAND_TYPE_R64,
  OPERAND_TYPE_R32,
  OPERAND_TYPE_R16,
  OPERAND_TYPE_R8,
  OPERAND_TYPE_QWORD_DEREF_R64,
  OPERAND_TYPE_DWORD_DEREF_R64,
  OPERAND_TYPE_WORD_DEREF_R64,
  OPERAND_TYPE_BYTE_DEREF_R64,
  OPERAND_TYPE_M64,
  OPERAND_TYPE_M32,
  OPERAND_TYPE_M16,
  OPERAND_TYPE_M8,
  OPERAND_TYPE_QWORD_DEREF_M64,
  OPERAND_TYPE_DWORD_DEREF_M64,
  OPERAND_TYPE_WORD_DEREF_M64,
  OPERAND_TYPE_BYTE_DEREF_M64,

  OPERAND_TYPES,
} OperandType;

typedef enum {
  OFFSET_TYPE_TAPE,
  OFFSET_TYPE_ARGS,
  OFFSET_TYPE_RETS,
  OFFSET_TYPE_GVARS,
  OFFSET_TYPE_LVARS,

  // this should become oboslete if `sete` and co. are implemented
  OFFSET_TYPE_TRUE,

  OFFSET_TYPE_TAPE_HEAD,
  OFFSET_TYPE_ARGS_HEAD,
  OFFSET_TYPE_RETS_HEAD,
  OFFSET_TYPE_LVARS_HEAD,

  OFFSET_TYPE_LONG_INDEX, // THIS IS A HACK

  OFFSET_TYPES,
} OffsetType;

typedef struct {
  OperandType type;
  union {
    uint32_t imm32;
    uint16_t imm16;
    uint8_t imm8;
    /* Reg64 r64; */
    /* Reg32 r32; */
    /* Reg16 r16; */
    /* Reg8 r8; */
    Register reg;
    uint32_t offset;
    OffsetType offset_type; // this is a bit of a hack
  };
} Operand;

typedef enum {
  INSTRUCTION_TYPE_MOV,
  INSTRUCTION_TYPE_CMOVL,
  INSTRUCTION_TYPE_CMOVLE,
  INSTRUCTION_TYPE_CMOVG,
  INSTRUCTION_TYPE_CMOVGE,
  INSTRUCTION_TYPE_CMOVE,
  INSTRUCTION_TYPE_CMOVNE,
  INSTRUCTION_TYPE_ADD,
  INSTRUCTION_TYPE_SUB,
  INSTRUCTION_TYPE_MUL,
  INSTRUCTION_TYPE_DIV,
  INSTRUCTION_TYPE_SHL,
  INSTRUCTION_TYPE_SHR,
  INSTRUCTION_TYPE_AND,
  INSTRUCTION_TYPE_OR,
  INSTRUCTION_TYPE_XOR,
  INSTRUCTION_TYPE_POP,
  INSTRUCTION_TYPE_PUSH,
  INSTRUCTION_TYPE_CMP,
  INSTRUCTION_TYPE_SYSCALL,
  INSTRUCTION_TYPE_RET,
  INSTRUCTION_TYPE_JMP,
  INSTRUCTION_TYPE_JZ,
  INSTRUCTION_TYPE_CALL,
  INSTRUCTION_TYPES,
} InstructionType;

typedef struct {
  InstructionType type;
  union {
    Operand ops[2];
    struct {
      size_t jmp_index, fni;
    };
    size_t fid;
  };
  const Token *start;
} Instruction;

typedef struct {
  Instruction *items;
  size_t count;
  size_t capacity;
  Register reg;
  struct {
    size_t r; // current read size in bytes
    size_t mask;
    size_t shift;
  };
  size_t tape_size;
  Tokenizer *t;
  size_t fni, opi;
  Addresses addrs;
  Longs longs;
  Vars *globals;
} Instructions;

TARE_DEF void assemble_file(const Parser *p, Instructions *ins);
TARE_DEF void assemble_func(const Parser *p, const Function *func, Instructions *ins);
TARE_DEF void assemble_op(const Parser *p, const Function *func, const Operation *op, Instructions *ins);

TARE_DEF bool ins_change_read_size(Instructions *ins, size_t r);

TARE_DEF Register ins_get_register(Instructions *ins);

TARE_DEF Operation peek_prev_op(const Function *func, const Operation *op);

TARE_DEF void append_address(Addresses *addrs, size_t fni, size_t index);

TARE_DEF void assemble_funcall(Instructions *ins, const Parser *p, const Operation *op);

TARE_DEF size_t find_long_index(Longs *longs, size_t op);

#endif // ASSEMBLER_H_

#ifdef ASSEMBLER_IMPLEMENTATION

TARE_DEF void assemble_file(const Parser *p, Instructions *ins) {
  for (size_t i = 0; i < p->funcs->count; i++) {
    const Function *func = p->funcs->items + i;
    ins->fni = i;
    assemble_func(p, func, ins);
  }
}

TARE_DEF void assemble_func(const Parser *p, const Function *func, Instructions *ins) {
  for (size_t i = 0; i < func->count; i++) {
    const Operation *op = func->items + i;
    ins->opi = i;
    assemble_op(p, func, op, ins);
  }
}

TARE_DEF void assemble_op(const Parser *p, const Function *func, const Operation *op, Instructions *ins) {
  Instruction in = { .start = op->start, };
  Instruction pop = { .type = INSTRUCTION_TYPE_POP, .start = in.start, };

  switch (op->type) {
  case OP_PTR_ADD:
  case OP_PTR_SUB:
    {
      // First argument
      in.type = INSTRUCTION_TYPE_POP;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      da_append(ins, in);

      // TODO: get rid of this hack
      // or maybe it's a bit less of a hack now??
      if (peek_prev_op(func, op).type != OP_INDEX) {
        if (ins->shift != 0) {
          in.type = INSTRUCTION_TYPE_SHL;
          in.ops[1].type = OPERAND_TYPE_IMM8;
          in.ops[1].imm8 = (uint8_t) ins->shift;
          da_append(ins, in);
        }
      }

      if (op->type == OP_PTR_ADD) in.type = INSTRUCTION_TYPE_ADD;
      else if (op->type == OP_PTR_SUB) in.type = INSTRUCTION_TYPE_SUB;
      else assert(false && "unreachable");

      in.ops[1] = in.ops[0];
      in.ops[0].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[0].offset_type = OFFSET_TYPE_TAPE_HEAD;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      in.ops[0] = in.ops[1];
      da_append(ins, in);
    }
    break;

  case OP_ELEM_ADD:
  case OP_ELEM_SUB:
    {
      Operand first = {
        .type = OPERAND_TYPE_R64,
        .reg = ins_get_register(ins),
      };

      // First argument
      in.type = INSTRUCTION_TYPE_POP;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[1].offset_type = OFFSET_TYPE_TAPE_HEAD;
      da_append(ins, in);

      if (op->type == OP_ELEM_ADD) in.type = INSTRUCTION_TYPE_ADD;
      else if (op->type == OP_ELEM_SUB) in.type = INSTRUCTION_TYPE_SUB;
      else assert(false && "unreachable");

      in.ops[1] = in.ops[0];
      in.ops[0] = first;

      switch (ins->r) {
      case 1:
        in.ops[0].type = OPERAND_TYPE_BYTE_DEREF_R64;
        in.ops[1].type = OPERAND_TYPE_R8;
        break;
      case 2:
        in.ops[0].type = OPERAND_TYPE_WORD_DEREF_R64;
        in.ops[1].type = OPERAND_TYPE_R16;
        break;
      case 4:
        in.ops[0].type = OPERAND_TYPE_DWORD_DEREF_R64;
        in.ops[1].type = OPERAND_TYPE_R32;
        break;
      case 8:
        in.ops[0].type = OPERAND_TYPE_QWORD_DEREF_R64;
        in.ops[1].type = OPERAND_TYPE_R64;
        break;
      default: assert(false && "unreachable");
      }
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      in.ops[0] = in.ops[1];
      in.ops[0].type = OPERAND_TYPE_R64;
      da_append(ins, in);
    }
    break;

  case OP_READ_SIZE:
    {
      assert(ins_change_read_size(ins, op->op) && "unreachable");
    }
    break;

  case OP_CONDITIONAL:
    {
      // First argument
      in.type = INSTRUCTION_TYPE_POP;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_CMP;
      switch (ins->r) {
      case 1: in.ops[0].type = OPERAND_TYPE_R8; break;
      case 2: in.ops[0].type = OPERAND_TYPE_R16; break;
      case 4: in.ops[0].type = OPERAND_TYPE_R32; break;
      case 8: in.ops[0].type = OPERAND_TYPE_R64; break;
      default: assert(false && "unreachable");
      }
      in.ops[1].type = OPERAND_TYPE_IMM8;
      in.ops[1].imm8 = 0;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_JZ;
      in.fni = ins->fni;
      in.jmp_index = op->op;
      da_append(ins, in);
    }
    break;

  case OP_GOTO:
    {
      in.type = INSTRUCTION_TYPE_JMP;
      in.fni = ins->fni;
      in.jmp_index = op->op;
      da_append(ins, in);
    }
    break;

  case OP_ADDRESS:
    {
      append_address(&ins->addrs, ins->fni, op->op);
    }
    break;

  case OP_FUNCALL:
    {
      assemble_funcall(ins, p, op);
    }
    break;

  case OP_RET:
    {
      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = REGISTER_RSP;
      in.ops[1].type = OPERAND_TYPE_R64;
      in.ops[1].reg = REGISTER_RBP;
      da_append(ins, in);
      in.type = INSTRUCTION_TYPE_POP;
      in.ops[0] = in.ops[1];
      da_append(ins, in);
      in.type = INSTRUCTION_TYPE_RET;
      da_append(ins, in);
    }
    break;

  case OP_WRITE:
  case OP_READ:
    {
      // Second argument
      in.type = INSTRUCTION_TYPE_POP;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = REGISTER_RDX;
      da_append(ins, in);

      if (ins->shift != 0) {
        in.type = INSTRUCTION_TYPE_SHL;
        in.ops[1].type = OPERAND_TYPE_IMM8;
        in.ops[1].imm8 = (uint8_t) ins->shift;
        da_append(ins, in);
        in.type = INSTRUCTION_TYPE_POP;
        in.ops[0].type = OPERAND_TYPE_R64;
      }

      // First argument
      in.ops[0].reg = REGISTER_RSI;
      da_append(ins, in);

      // write => syscall 1
      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].reg = REGISTER_RAX;
      in.ops[1].type = OPERAND_TYPE_IMM8;
      if (op->type == OP_WRITE) in.ops[1].imm8 = 1;
      else if (op->type == OP_READ) in.ops[1].imm8 = 0;
      else assert(false && "unreachable");
      da_append(ins, in);

      // stdout => fd 1
      in.ops[0].reg = REGISTER_RDI;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_SYSCALL;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      in.ops[0].reg = REGISTER_RAX;
      da_append(ins, in);
    }
    break;

  case OP_SYSCALL:
    {
      Register regs[7] = {REGISTER_RAX, REGISTER_RDI,
                          REGISTER_RSI, REGISTER_RDX,
                          REGISTER_R10, REGISTER_R8, REGISTER_R9};
      size_t pops = op->op;
      in.type = INSTRUCTION_TYPE_POP;
      in.ops[0].type = OPERAND_TYPE_R64;
      while (pops--) {
        in.ops[0].reg = regs[pops];
        da_append(ins, in);
      }
      in.type = INSTRUCTION_TYPE_SYSCALL;
      da_append(ins, in);
      in.type = INSTRUCTION_TYPE_PUSH;
      if (in.ops[0].reg != REGISTER_RAX) assert(false && "unreachable");
      da_append(ins, in);

      // TODO: assembler.h needs to reach parity first, additional
      // featuers come afterwards.
      /* in.ops[0].r64 != RDX; */
      /* da_append(ins, in); */
    }
    break;

  case OP_TAPE:
    {
      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[1].offset_type = OFFSET_TYPE_TAPE_HEAD;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_R64;
      in.ops[1].reg = in.ops[0].reg;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_HEAD:
    {
      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[1].offset_type = OFFSET_TYPE_TAPE_HEAD;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_BASE:
    {
      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[1].offset_type = OFFSET_TYPE_TAPE;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_INDEX:
    {
      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[1].offset_type = OFFSET_TYPE_TAPE_HEAD;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_SUB;
      in.ops[1].offset_type = OFFSET_TYPE_TAPE;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_LENGTH:
    {
      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_IMM32;
      in.ops[1].imm32 = ins->tape_size;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_CONST:
    {
      Tokenizer *t = ins->t;
      t->t = op->start;
      unimpl("OP_CONST");
    }
    break;

  case OP_PUSH:
    {
      // stub - this op has not gone too well in just about any
      // iteration. It is probably best to simply remove it.
      in.type = INSTRUCTION_TYPE_PUSH;
      in.ops[0].type = OPERAND_TYPE_QWORD_DEREF_R64;
      in.ops[0].reg = ins_get_register(ins);
      da_append(ins, in);
      printf("OP_PUSH\n");
    }
    break;

  case OP_POP:
    {
      // stub - this op has not gone too well in just about any
      // iteration. It is probably best to simply remove it.
      in.type = INSTRUCTION_TYPE_POP;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      da_append(ins, in);
      printf("OP_POP\n");
    }
    break;

  case OP_ADD:
  case OP_SUB:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      // First argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[1] = pop.ops[0];

      if (op->type == OP_ADD) in.type = INSTRUCTION_TYPE_ADD;
      else if (op->type == OP_SUB) in.type = INSTRUCTION_TYPE_SUB;
      else assert(false && "unreachable");
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, pop);
    }
    break;

  case OP_MUL:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      // First argument
      pop.ops[0].reg = REGISTER_RAX;
      da_append(ins, pop);

      in.type = INSTRUCTION_TYPE_MUL;
      da_append(ins, in);

      pop.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, pop);
    }
    break;

  case OP_DIV:
  case OP_MOD:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      // First argument
      pop.ops[0].reg = REGISTER_RAX;
      da_append(ins, pop);

      Instruction zero = {
        .type = INSTRUCTION_TYPE_MOV,
        .start = in.start,
      };
      zero.ops[0].type = OPERAND_TYPE_R64;
      zero.ops[0].reg = REGISTER_RDX;
      zero.ops[1].type = OPERAND_TYPE_IMM32;
      da_append(ins, zero);

      in.type = INSTRUCTION_TYPE_DIV;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      if (op->type == OP_DIV) in.ops[0].reg = REGISTER_RAX;
      else if (op->type == OP_MOD) in.ops[0].reg = REGISTER_RDX;
      else assert(false && "unreachable");
      da_append(ins, in);
    }
    break;

  case OP_SHL:
  case OP_SHR:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      Instruction mov = {
        .type = INSTRUCTION_TYPE_MOV,
        .start = in.start,
      };
      mov.ops[0].type = OPERAND_TYPE_R8;
      mov.ops[0].reg = REGISTER_RCX;
      mov.ops[1] = pop.ops[0];
      mov.ops[1].type = OPERAND_TYPE_R8;
      da_append(ins, mov);

      // First argument
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);

      if (op->type == OP_SHL) in.type = INSTRUCTION_TYPE_SHL;
      else if (op->type == OP_SHR) in.type = INSTRUCTION_TYPE_SHR;
      else assert(false && "unreachable");
      in.ops[1] = mov.ops[0];
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_NOT:
    {
      // Get argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);

      Instruction zero = {
        .type = INSTRUCTION_TYPE_MOV,
        .start = in.start,
      };
      zero.ops[0].type = OPERAND_TYPE_R64;
      zero.ops[0].reg = ins_get_register(ins);
      da_append(ins, zero);

      in.type = INSTRUCTION_TYPE_CMP;
      in.ops[0] = pop.ops[0];
      in.ops[1] = zero.ops[0];
      da_append(ins, in);

      // TODO: this setup isn't great - using sete instead of cmove
      // should be simpler, and trim down tare's runtime!
      zero.type = INSTRUCTION_TYPE_CMOVE;
      zero.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      zero.ops[1].offset_type = OFFSET_TYPE_TRUE;
      da_append(ins, zero);

      in.type = INSTRUCTION_TYPE_MOV;
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_BITWISE_AND:
  case OP_BITWISE_OR:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[1] = pop.ops[0];

      // First argument
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      in.type = INSTRUCTION_TYPE_AND;
      if (op->type == OP_BITWISE_AND) in.type = INSTRUCTION_TYPE_AND;
      else if (op->type == OP_BITWISE_OR) in.type = INSTRUCTION_TYPE_OR;
      else assert(false && "unreachable");
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_LOGICAL_AND:
  case OP_LOGICAL_OR:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      Instruction zero = {
        .type = INSTRUCTION_TYPE_MOV,
        .start = in.start,
      };
      zero.ops[0].type = OPERAND_TYPE_R64;
      zero.ops[0].reg = ins_get_register(ins);
      zero.ops[1].type = OPERAND_TYPE_IMM32;
      da_append(ins, zero);
      in.ops[1] = zero.ops[0];

      in.type = INSTRUCTION_TYPE_CMP;
      da_append(ins, in);

      // TODO: this setup isn't great - using sete instead of cmove
      // should be simpler, and trim down tare's runtime!
      zero.type = INSTRUCTION_TYPE_CMOVNE;
      zero.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      zero.ops[1].offset_type = OFFSET_TYPE_TRUE;
      da_append(ins, zero);

      in.type = INSTRUCTION_TYPE_MOV;
      da_append(ins, in);

      // First argument
      pop.ops[1] = pop.ops[0]; // save pop first op
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      zero.type = INSTRUCTION_TYPE_MOV;
      zero.ops[1].type = OPERAND_TYPE_IMM32;
      zero.ops[1].imm32 = 0;
      da_append(ins, zero);
      in.ops[1] = zero.ops[0];

      in.type = INSTRUCTION_TYPE_CMP;
      in.ops[1] = zero.ops[0];

      // TODO: this setup isn't great - using sete instead of cmove
      // should be simpler, and trim down tare's runtime!
      zero.type = INSTRUCTION_TYPE_CMOVNE;
      zero.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      zero.ops[1].offset_type = OFFSET_TYPE_TRUE;
      da_append(ins, zero);

      in.type = INSTRUCTION_TYPE_MOV;
      da_append(ins, in);

      in.ops[0] = pop.ops[1];
      in.ops[1] = pop.ops[0];
      if (op->type == OP_LOGICAL_AND) in.type = INSTRUCTION_TYPE_AND;
      else if (op->type == OP_LOGICAL_OR) in.type = INSTRUCTION_TYPE_OR;
      else assert(false && "unreachable");
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_LESS:
  case OP_LESS_EQUAL:
  case OP_GREATER:
  case OP_GREATER_EQUAL:
  case OP_EQUAL:
  case OP_NOT_EQUAL:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[1] = pop.ops[0];

      // First argument
      Instruction zero = {
        .type = INSTRUCTION_TYPE_MOV,
        .start = in.start,
      };
      zero.ops[0].type = OPERAND_TYPE_R64;
      zero.ops[0].reg = ins_get_register(ins);
      zero.ops[1].type = OPERAND_TYPE_IMM32;
      da_append(ins, zero);

      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[0] = pop.ops[0];

      in.type = INSTRUCTION_TYPE_CMP;
      da_append(ins, in);

      // TODO: this setup isn't great - using setcc instead of cmovcc
      // should be simpler, and trim down tare's runtime!
      in = zero;
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[1].offset_type = OFFSET_TYPE_TRUE;

      if (op->type == OP_LESS) in.type = INSTRUCTION_TYPE_CMOVL;
      else if (op->type == OP_LESS_EQUAL) in.type = INSTRUCTION_TYPE_CMOVLE;
      else if (op->type == OP_GREATER) in.type = INSTRUCTION_TYPE_CMOVG;
      else if (op->type == OP_GREATER_EQUAL) in.type = INSTRUCTION_TYPE_CMOVGE;
      else if (op->type == OP_EQUAL) in.type = INSTRUCTION_TYPE_CMOVE;
      else if (op->type == OP_NOT_EQUAL) in.type = INSTRUCTION_TYPE_CMOVNE;
      else assert(false && "unreachable");
      da_append(ins, in);

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_ADDR:
    {
      // First argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);

      in.type = INSTRUCTION_TYPE_PUSH;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = REGISTER_RSP;
      da_append(ins, in);
    }
    break;

  case OP_DEREF:
    {
      // First argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);

      in.type = INSTRUCTION_TYPE_PUSH;
      in.ops[0].type = OPERAND_TYPE_QWORD_DEREF_R64;
      in.ops[0].reg = pop.ops[0].reg;
      da_append(ins, in);
    }
    break;

  case OP_NUM:
    {
      const Token *t = op->start;
      size_t operation = op->op;

      if (ins->r == 1 && operation > R8_MAX) {
        diag_err(ins->t, t, "warning: operand of 8 bits read tries to use more than 8 bits in its operand. Please fix this if this is an error.\n");
        operation %= R8_MAX;
      } else if (ins->r == 2 && operation > R16_MAX) {
        diag_err(ins->t, t, "warning: operand of 16 bits read tries to use more than 16 bits in its operand. Please fix this if this is an error.\n");
        operation %= R16_MAX;
      } else if (ins->r == 4 && operation > R32_MAX) {
        diag_err(ins->t, t, "warning: operand of 32 bits read tries to use more than 32 bits in its operand. Please fix this if this is an error.\n");
        operation %= R32_MAX;
      } else if (ins->r == 8 && operation > R64_MAX) {
        diag_err(ins->t, t, "warning: operand of 64 bits read tries to use more than 64 bits in its operand. Please fix this if this is an error.\n");
        operation %= R64_MAX;
      }

      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);

      if (operation < ((R32_MAX) >> 1)) {
        in.ops[1].type = OPERAND_TYPE_IMM32;
        in.ops[0].imm32 = operation;
        da_append(ins, in);
      } else {
        size_t index = find_long_index(&ins->longs, operation);

        in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
        in.ops[1].offset_type = OFFSET_TYPE_LONG_INDEX + index; // HACK ALERT - THIS NEEDS TO CHANGE!
        da_append(ins, in);

        /* size_t op2 = op >> 32; */
        /* size_t op1 = op - (op2 << 32); */

        /* if (op2 < ((R32_MAX) >> 1)) { */
        /*   if (!gen_mov_r64_imm32(b, RAX, op2)) return false; */
        /* } else { */
        /*   size_t op4 = op2 >> 16; */
        /*   size_t op3 = op2 - (op4 << 16); */
        /*   if (!gen_mov_r64_imm32(b, RAX, op4)) return false; */
        /*   if (!gen_shl_r64_imm8(b, RAX, 16)) return false; */
        /*   if (!gen_or_r64_imm32(b, RAX, op3)) return false; */
        /* } */
        /* if (!gen_shl_r64_imm8(b, RAX, 32)) return false; */
        /* if (op1 < ((R32_MAX) >> 1)) { */
        /*   if (!gen_or_r64_imm32(b, RAX, op1)) return false; */
        /* } else { */
        /*   size_t op4 = op1 >> 16; */
        /*   size_t op3 = op1 - (op4 << 16); */
        /*   if (!gen_mov_r64_imm32(b, RBX, op4)) return false; */
        /*   if (!gen_shl_r64_imm8(b, RBX, 16)) return false; */
        /*   if (!gen_or_r64_imm32(b, RBX, op3)) return false; */

        /*   if (!gen_or_rax_r64(b, RBX)) return false; */
        /* } */
      }

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_POP_FROM_OPS:
    {
      // should really just be a sub (or add, whichever works) from
      // RSP
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = REGISTER_RDX; // skipped by register generation
    }
    break;

  case OP_GVID:
    {
      size_t operation = op->op;

      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
      in.ops[1].offset_type = OFFSET_TYPE_GVARS;
      da_append(ins, in);

      /* if (operation != 0) { */
      /*   in.type = INSTRUCTION_TYPE_ADD; */
      /*   in.ops[1].type = OPERAND_TYPE_IMM32; */
      /*   in.ops[1].imm32 = operation * 8; */
      /*   da_append(ins, in); */
      /* } */

      size_t offset = get_var_offset(operation, ins->globals);
      if (offset != 0) {
        in.type = INSTRUCTION_TYPE_ADD;
        in.ops[1].type = OPERAND_TYPE_IMM32;
        in.ops[1].imm32 = offset;
        da_append(ins, in);
      }

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_LVID:
  case OP_RVID:
  case OP_AVID:
    {
      size_t operation = op->op;

      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[0].type = OPERAND_TYPE_R64;
      in.ops[0].reg = ins_get_register(ins);
      in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;

      size_t offset = 0;
      if (op->type == OP_LVID) {
        in.ops[1].offset_type = OFFSET_TYPE_LVARS_HEAD;
        offset = get_var_offset(operation, &func->lvars);
      } else if (op->type == OP_RVID) {
        in.ops[1].offset_type = OFFSET_TYPE_RETS_HEAD;
        offset = get_var_offset(operation, &func->rets);
      } else if (op->type == OP_AVID) {
        in.ops[1].offset_type = OFFSET_TYPE_ARGS_HEAD;
        offset = get_var_offset(operation, &func->args);
      } else assert(false && "unreachable");

      da_append(ins, in);

      /* if (operation != 0) { */
      /*   in.type = INSTRUCTION_TYPE_ADD; */
      /*   in.ops[1].type = OPERAND_TYPE_IMM32; */
      /*   in.ops[1].imm32 = operation * 8; */
      /*   da_append(ins, in); */
      /* } */

      if (offset != 0) {
        in.type = INSTRUCTION_TYPE_ADD;
        in.ops[1].type = OPERAND_TYPE_IMM32;
        in.ops[1].imm32 = offset;
        da_append(ins, in);
      }

      in.type = INSTRUCTION_TYPE_PUSH;
      da_append(ins, in);
    }
    break;

  case OP_ASSIGN:
    {
      // Second argument
      pop.ops[0].type = OPERAND_TYPE_R64;
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);
      in.ops[1] = pop.ops[0];

      // First argument
      pop.ops[0].reg = ins_get_register(ins);
      da_append(ins, pop);

      in.type = INSTRUCTION_TYPE_MOV;
      in.ops[1].type = pop.ops[0].type;
      in.ops[1].reg = pop.ops[0].reg;
      da_append(ins, in);
    }
    break;

  case OP_TYPES:
    assert(false && "unreachable");
    break;
  }
}

// TODO: this whole read size thing should be eliminated at compiletime.

// Idea 1: change the read size keywords (`r8`. `r16`, `r32`, and
// `r64`) to expect some read next at the parsing stage. Could be an
// interesting approach.

// Idea 2: remove the read size keywords (`r8`. `r16`, `r32`, and
// `r64`), and ppaned explicit sizing to keywords that demand
// it. Sounds like a lot, but who knows.
TARE_DEF bool ins_change_read_size(Instructions *ins, size_t r) {
  ins->r = r;

  switch (r) {
  case 1: ins->shift = 0; ins->mask = R8_MAX; break;
  case 2: ins->shift = 1; ins->mask = R16_MAX; break;
  case 4: ins->shift = 2; ins->mask = R32_MAX; break;
  case 8: ins->shift = 3; ins->mask = R64_MAX; break;
  default: diag_err(ins->t, ins->t->t, "invalid read size!\n"); return false;
  }

  return true;
}

TARE_DEF Register ins_get_register(Instructions *ins) {
  if (ins->reg == REGISTER_RSP) ins->reg = REGISTER_RSI; // Skip RSP and RBP
  if (ins->reg == REGISTER_RDX) ins->reg++; // Skip RDX - it's used for div and mod
  Register result = ins->reg++;
  if (ins->reg <= REGISTER_COUNT) ins->reg = REGISTER_RAX;
  return result;
}

TARE_DEF Operation peek_prev_op(const Function *func, const Operation *op) {
  Operation result = {0};
  --op;

  if (op < func->items) return result;
  if (func->items + func->count < op) return result;

  result = *op;

  return result;
}

TARE_DEF void append_address(Addresses *addrs, size_t fni, size_t index) {
  Address addr = { .fni = fni, .index = index, };
  da_append(addrs, addr);
}

TARE_DEF void assemble_funcall(Instructions *ins, const Parser *p, const Operation *op) {
  size_t fid = op->op;

  Function *fn = p->funcs->items + fid;

  size_t args_fn = get_args_size(fn);
  size_t rets_fn = get_rets_size(fn);
  size_t lvars_fn = get_lvars_size(fn);

  Function *fni = p->funcs->items + ins->fni;

  size_t args_size = get_args_size(fni);
  size_t rets_size = get_rets_size(fni);
  size_t lvars_size = get_lvars_size(fni);

  Instruction in = { .start = op->start };
  in.type = INSTRUCTION_TYPE_ADD;
  in.ops[0].type = OPERAND_TYPE_QWORD_DEREF_M64;
  in.ops[1].type = OPERAND_TYPE_IMM32;

  if (args_size > 0) {
    in.ops[0].offset_type = OFFSET_TYPE_ARGS_HEAD;
    in.ops[1].imm32 = args_size;
    da_append(ins, in);
  }
  if (rets_size > 0) {
    in.type = INSTRUCTION_TYPE_ADD;
    in.ops[0].offset_type = OFFSET_TYPE_RETS_HEAD;
    in.ops[1].imm32 = rets_size;
    da_append(ins, in);
  }
  if (lvars_size > 0) {
    in.type = INSTRUCTION_TYPE_ADD;
    in.ops[0].offset_type = OFFSET_TYPE_LVARS_HEAD;
    in.ops[1].imm32 = lvars_size;
    da_append(ins, in);
  }

  in.type = INSTRUCTION_TYPE_MOV;
  in.ops[0].type = OPERAND_TYPE_R64;
  in.ops[0].reg = ins_get_register(ins);
  in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
  in.ops[1].offset_type = OFFSET_TYPE_LVARS_HEAD;

  if (lvars_fn > 0) {
    da_append(ins, in);
    in.type = INSTRUCTION_TYPE_ADD;
    in.ops[1].type = OPERAND_TYPE_IMM32;
    in.ops[1].imm32 = lvars_fn;
    da_append(ins, in);
  }

  in.type = INSTRUCTION_TYPE_SUB;
  in.ops[1].type = OPERAND_TYPE_IMM32;
  Instruction deref = { .start = in.start, .type = INSTRUCTION_TYPE_MOV };
  deref.ops[0].reg = in.ops[0].reg;
  deref.ops[1].imm32 = 0;
  for (size_t i = 0; i < fn->lvars.count; i++) {
    Var var = fn->lvars.items[i];
    switch (var.tid) {
    case TYPE_U8:
      in.ops[1].imm32 = 1;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_BYTE_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_IMM8;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 7; */
      /* da_append(ins, in); */
      break;
    case TYPE_U16:
      in.ops[1].imm32 = 2;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_WORD_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_IMM16;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 6; */
      /* da_append(ins, in); */
      break;
    case TYPE_U32:
      in.ops[1].imm32 = 4;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_DWORD_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_IMM32;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 4; */
      /* da_append(ins, in); */
      break;
    case TYPE_U64:
      in.ops[1].imm32 = 8;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_QWORD_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_IMM32;
      da_append(ins, deref);
      break;
    case TYPES_COUNT:
    default: assert(false && "unimplemented");
    }
  }

  in.type = INSTRUCTION_TYPE_MOV;
  in.ops[0].reg = ins_get_register(ins);
  in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
  in.ops[1].offset_type = OFFSET_TYPE_ARGS_HEAD;
  if (args_fn > 0) {
    da_append(ins, in);
    in.type = INSTRUCTION_TYPE_ADD;
    in.ops[1].type = OPERAND_TYPE_IMM32;
    in.ops[1].imm32 = args_fn;
    da_append(ins, in);
  }

  in.type = INSTRUCTION_TYPE_SUB;
  in.ops[1].type = OPERAND_TYPE_IMM32;
  Instruction pop = { .start = in.start, .type = INSTRUCTION_TYPE_POP };
  pop.ops[0].type = OPERAND_TYPE_R64;
  for (size_t i = 0; i < fn->args.count; i++) {
    pop.ops[0].reg = ins_get_register(ins);
    da_append(ins, pop);
    Var arg = fn->args.items[i];
    switch (arg.tid) {
    case TYPE_U8:
      in.ops[1].imm32 = 1;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_BYTE_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_R8;
      // should probably just collapse the register typing to a
      // singular enum
      deref.ops[1].reg = pop.ops[0].reg;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 7; */
      /* da_append(ins, in); */
      break;
    case TYPE_U16:
      in.ops[1].imm32 = 2;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_WORD_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_R16;
      // should probably just collapse the register typing to a
      // singular enum
      deref.ops[1].reg = pop.ops[0].reg;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 6; */
      /* da_append(ins, in); */
      break;
    case TYPE_U32:
      in.ops[1].imm32 = 4;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_DWORD_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_R32;
      // should probably just collapse the register typing to a
      // singular enum
      deref.ops[1].reg = pop.ops[0].reg;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 4; */
      /* da_append(ins, in); */
      break;
    case TYPE_U64:
      in.ops[1].imm32 = 8;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_QWORD_DEREF_R64;
      deref.ops[1].type = OPERAND_TYPE_R64;
      deref.ops[1].reg = pop.ops[0].reg;
      da_append(ins, deref);
      break;
    case TYPES_COUNT:
    default: assert(false && "unimplemented");
    }
  }

  in.type = INSTRUCTION_TYPE_CALL;
  in.fid = fid;
  da_append(ins, in);

  in.type = INSTRUCTION_TYPE_MOV;
  in.ops[0].type = OPERAND_TYPE_R64;
  in.ops[0].reg = ins_get_register(ins);
  Register rets = in.ops[0].reg;
  in.ops[1].type = OPERAND_TYPE_QWORD_DEREF_M64;
  in.ops[1].offset_type = OFFSET_TYPE_ARGS_HEAD;
  if (rets_fn > 0) {
    da_append(ins, in);
    in.type = INSTRUCTION_TYPE_ADD;
    in.ops[1].type = OPERAND_TYPE_IMM32;
    in.ops[1].imm32 = rets_fn;
    da_append(ins, in);
  }

  in.type = INSTRUCTION_TYPE_SUB;
  in.ops[0].type = OPERAND_TYPE_QWORD_DEREF_M64;
  in.ops[0].offset_type = OFFSET_TYPE_ARGS_HEAD;
  in.ops[1].type = OPERAND_TYPE_IMM32;
  in.ops[1].offset_type = args_size;
  if (args_size > 0) {
    da_append(ins, in);
  }
  if (rets_size > 0) {
    in.ops[0].offset_type = OFFSET_TYPE_RETS_HEAD;
    in.ops[1].offset_type = rets_size;
    da_append(ins, in);
  }
  if (lvars_size > 0) {
    in.ops[0].offset_type = OFFSET_TYPE_LVARS_HEAD;
    in.ops[1].offset_type = lvars_size;
    da_append(ins, in);
  }

  in.type = INSTRUCTION_TYPE_SUB;
  in.ops[0].type = OPERAND_TYPE_R64;
  in.ops[0].reg = rets;
  in.ops[1].type = OPERAND_TYPE_IMM32;

  Instruction push = { .start = in.start, .type = INSTRUCTION_TYPE_PUSH };
  push.ops[0].type = OPERAND_TYPE_R64;

  pop.ops[0].type = OPERAND_TYPE_R64;

  deref.ops[0].reg = in.ops[0].reg;
  deref.ops[1].imm32 = 0;
  for (size_t i = 0; i < fn->rets.count; i++) {
    pop.ops[0].reg = ins_get_register(ins);
    da_append(ins, pop);
    Var ret = fn->rets.items[i];
    switch (ret.tid) {
    case TYPE_U8:
      in.ops[1].imm32 = 1;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_R8;
      deref.ops[1].type = OPERAND_TYPE_BYTE_DEREF_R64;
      // should probably just collapse the register typing to a
      // singular enum
      deref.ops[0].reg = pop.ops[0].reg;
      deref.ops[1].reg = in.ops[0].reg;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 7; */
      /* da_append(ins, in); */
      break;
    case TYPE_U16:
      in.ops[1].imm32 = 2;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_R16;
      deref.ops[1].type = OPERAND_TYPE_WORD_DEREF_R64;
      // should probably just collapse the register typing to a
      // singular enum
      deref.ops[0].reg = pop.ops[0].reg;
      deref.ops[1].reg = in.ops[0].reg;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 6; */
      /* da_append(ins, in); */
      break;
    case TYPE_U32:
      in.ops[1].imm32 = 4;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_R32;
      deref.ops[1].type = OPERAND_TYPE_DWORD_DEREF_R64;
      // should probably just collapse the register typing to a
      // singular enum
      deref.ops[0].reg = pop.ops[0].reg;
      deref.ops[1].reg = in.ops[0].reg;
      da_append(ins, deref);

      /* in.ops[1].imm32 = 4; */
      /* da_append(ins, in); */
      break;
    case TYPE_U64:
      in.ops[1].imm32 = 8;
      da_append(ins, in);

      deref.ops[0].type = OPERAND_TYPE_R64;
      deref.ops[1].type = OPERAND_TYPE_QWORD_DEREF_R64;
      deref.ops[0].reg = pop.ops[0].reg;
      deref.ops[1].reg = in.ops[0].reg;
      da_append(ins, deref);
      break;
    case TYPES_COUNT:
    default: assert(false && "unimplemented");
    }
    push.ops[0].reg = pop.ops[0].reg;
    da_append(ins, push);
  }
}

TARE_DEF size_t find_long_index(Longs *longs, size_t op) {
  for (size_t i = 0; i < longs->count; i++) if (longs->items[i] == op) return i;
  da_append(longs, op);
  return longs->count - 1;
}

#endif // ASSEMBLER_IMPLEMENTATION
