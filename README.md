# CS240_Final_Project
Customized assembly language

PokeASM - Custom Assembly Language, Assembler, and Simulator

Project summary
PokeASM is a small 16-bit assembly language with Pokemon-themed instruction and register names. The C++ program reads .poke source code, assembles each instruction into a 16-bit machine-code word, and simulates execution on a small virtual machine.

Files
pokeasm.cpp - completed C++ source code
example1_sum.poke - nontrivial loop/branch example
example2_memory_branch.poke - nontrivial memory/branch example
tests.txt - 13 automated normal and edge-case tests

Run a program
pokeasm.exe example1_sum.poke

Show source and generated machine code without running:
pokeasm.exe --listing example1_sum.poke
<img width="938" height="400" alt="Screenshot 2026-12-10 231140" src="https://github.com/user-attachments/assets/e89537ed-4a22-4e18-bdd0-cd83a12c6d62" />



Run all automated tests
pokeasm.exe --test tests.txt

Language overview
Registers: PIKA, EEVEE, MEW, SNOR, CHAR, SQUI, BULB, GENG
RETREAT - stop execution
CATCH rd, imm - load an immediate number
EVOLVE rd, rs, rt - addition
DEVOLVE rd, rs, rt - subtraction
TACKLE rd, rs, rt - bitwise AND
GROWL rd, rs, rt - bitwise OR
BATTLE rs, rt - compare by subtraction and set flags
WITHDRAW rd, [rs+offset] - load from data memory
DEPOSIT rd, [rs+offset] - store to data memory
FLY label - unconditional jump
VICTORY label - jump when zero flag is set
DEFEAT label - jump when zero flag is not set
FAINT label - jump when negative flag is set
ROAR rs - print register as a signed integer
LISTEN rd - read a signed integer
SPLASH - no operation

Machine model
16-bit instructions
4-bit opcode
8 signed 16-bit registers
256 instruction words
256 signed 16-bit data-memory cells
zero and negative condition flags
maximum 10,000 executed instructions as an infinite-loop safeguard

Example 1
Run example1_sum.poke and type 5. The expected and actual output is 15. The program repeatedly adds the current value to an accumulator and subtracts 1 until the value reaches zero.
<img width="863" height="107" alt="Screenshot 2026-12-10 232235" src="https://github.com/user-attachments/assets/ef1a7171-e3d5-48b0-a4a5-787c46668097" />

Example 2
Run example2_memory_branch.poke and enter 17 followed by 9. The expected and actual output is 8. The program stores the inputs in data memory, loads them back, compares them, branches based on the negative flag, and subtracts the smaller number from the larger number.
<img width="935" height="142" alt="Screenshot 2026-12-10 232245" src="https://github.com/user-attachments/assets/63175e93-65c1-44bb-8295-93a27006e5a3" />


Testing
Run the tests.txt file with --test. The test set covers immediate values, arithmetic, bitwise operations, memory, zero and negative branches, input/output, unknown instructions, invalid registers, undefined labels, and an out-of-range memory access.
Output:
<img width="932" height="417" alt="Screenshot 2026-12-10 232135" src="https://github.com/user-attachments/assets/b94e8c78-8496-41e0-8850-404d2c051d16" />

<img width="885" height="85" alt="Screenshot 2026-12-10 232216" src="https://github.com/user-attachments/assets/221530cb-92fe-4f6a-9125-b7ace48fc44c" />


