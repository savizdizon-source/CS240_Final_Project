#include <iostream>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>
#include <map>
#include <cstdint>
#include <cctype>
#include <iomanip>
#include <bitset>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#endif

using namespace std;

const int MEMORY_SIZE = 256;   
const int MAX_STEPS = 10000;  
const int NUM_REGISTERS = 8;

const string REGISTER_NAMES[NUM_REGISTERS] = {
    "PIKA", "EEVEE", "MEW", "SNOR", "CHAR", "SQUI", "BULB", "GENG"
};

enum Opcode {
    OP_RETREAT = 0,   OP_CATCH = 1,    OP_EVOLVE = 2,   OP_DEVOLVE = 3,
    OP_TACKLE = 4,    OP_GROWL = 5,    OP_BATTLE = 6,   OP_WITHDRAW = 7,
    OP_DEPOSIT = 8,   OP_FLY = 9,      OP_VICTORY = 10, OP_DEFEAT = 11,
    OP_FAINT = 12,    OP_ROAR = 13,    OP_LISTEN = 14,  OP_SPLASH = 15
};

enum Format {
    FMT_NONE,       
    FMT_THREE_REG,  
    FMT_COMPARE,   
    FMT_MEMORY,     
    FMT_IMMEDIATE,   
    FMT_JUMP,       
    FMT_OUT,        
    FMT_IN           
};

struct InstructionInfo {
    string name;
    int opcode;
    Format format;
};

// One row per instruction. The assembler looks mnemonics up in this table.
const InstructionInfo INSTRUCTION_TABLE[16] = {
    {"RETREAT",  OP_RETREAT,  FMT_NONE},
    {"CATCH",    OP_CATCH,    FMT_IMMEDIATE},
    {"EVOLVE",   OP_EVOLVE,   FMT_THREE_REG},
    {"DEVOLVE",  OP_DEVOLVE,  FMT_THREE_REG},
    {"TACKLE",   OP_TACKLE,   FMT_THREE_REG},
    {"GROWL",    OP_GROWL,    FMT_THREE_REG},
    {"BATTLE",   OP_BATTLE,   FMT_COMPARE},
    {"WITHDRAW", OP_WITHDRAW, FMT_MEMORY},
    {"DEPOSIT",  OP_DEPOSIT,  FMT_MEMORY},
    {"FLY",      OP_FLY,      FMT_JUMP},
    {"VICTORY",  OP_VICTORY,  FMT_JUMP},
    {"DEFEAT",   OP_DEFEAT,   FMT_JUMP},
    {"FAINT",    OP_FAINT,    FMT_JUMP},
    {"ROAR",     OP_ROAR,     FMT_OUT},
    {"LISTEN",   OP_LISTEN,   FMT_IN},
    {"SPLASH",   OP_SPLASH,   FMT_NONE}
};

struct PokeError {
    string code;   
    int where;     
    bool isRuntime;  
    string message;
};

PokeError makeAsmError(const string& code, int lineNumber, const string& message) {
    PokeError e;
    e.code = code;
    e.where = lineNumber;
    e.isRuntime = false;
    e.message = message;
    return e;
}

PokeError makeRuntimeError(const string& code, int pc, const string& message) {
    PokeError e;
    e.code = code;
    e.where = pc;
    e.isRuntime = true;
    e.message = message;
    return e;
}

string formatError(const PokeError& e) {
    ostringstream text;
    text << "ERROR " << e.code;
    if (e.isRuntime) text << " (PC=" << e.where << "): ";
    else             text << " (line " << e.where << "): ";
    text << e.message;
    return text.str();
}

string trim(const string& s) {
    size_t start = 0;
    while (start < s.size() && isspace((unsigned char)s[start])) start++;
    size_t end = s.size();
    while (end > start && isspace((unsigned char)s[end - 1])) end--;
    return s.substr(start, end - start);
}

string toUpper(string s) {
    for (size_t i = 0; i < s.size(); i++) s[i] = (char)toupper((unsigned char)s[i]);
    return s;
}

bool startsWith(const string& text, const string& prefix) {
    return text.size() >= prefix.size() && text.compare(0, prefix.size(), prefix) == 0;
}

bool isValidLabel(const string& s) {
    if (s.empty()) return false;
    if (!(isalpha((unsigned char)s[0]) || s[0] == '_')) return false;
    for (size_t i = 0; i < s.size(); i++) {
        if (!(isalnum((unsigned char)s[i]) || s[i] == '_')) return false;
    }
    return true;
}

bool parseNumber(const string& text, long& value, bool allowHex) {
    string s = trim(text);
    if (s.empty()) return false;

    bool negative = false;
    size_t i = 0;
    if (s[0] == '-')      { negative = true; i = 1; }
    else if (s[0] == '+') { i = 1; }

    int base = 10;
    if (allowHex && i + 1 < s.size() && s[i] == '0' && (s[i + 1] == 'x' || s[i + 1] == 'X')) {
        base = 16;
        i += 2;
    }
    if (i >= s.size()) return false;   

    long result = 0;
    for (; i < s.size(); i++) {
        int digit;
        char c = s[i];
        if (c >= '0' && c <= '9')                digit = c - '0';
        else if (base == 16 && c >= 'a' && c <= 'f') digit = c - 'a' + 10;
        else if (base == 16 && c >= 'A' && c <= 'F') digit = c - 'A' + 10;
        else return false;                       // not a digit -> not a number
        result = result * base + digit;
        if (result > 1000000) result = 1000000;  
    }
    value = negative ? -result : result;
    return true;
}

int16_t wrap16(int x) {
    return (int16_t)(uint16_t)(x & 0xFFFF);
}

struct SourceLine {
    int lineNumber;           
    string mnemonic;           
    string text;              
    vector<string> operands;   
};

const InstructionInfo* findInstruction(const string& upperName) {
    for (int i = 0; i < 16; i++) {
        if (INSTRUCTION_TABLE[i].name == upperName) return &INSTRUCTION_TABLE[i];
    }
    return 0;
}

int expectedOperandCount(Format f) {
    switch (f) {
        case FMT_NONE:      return 0;
        case FMT_THREE_REG: return 3;
        case FMT_COMPARE:   return 2;
        case FMT_MEMORY:    return 2;
        case FMT_IMMEDIATE: return 2;
        case FMT_JUMP:      return 1;
        case FMT_OUT:       return 1;
        case FMT_IN:        return 1;
    }
    return 0;
}

vector<SourceLine> firstPass(const string& source, map<string, int>& labels) {
    vector<SourceLine> instructions;
    istringstream sourceStream(source);
    string line;
    int lineNumber = 0;

    while (getline(sourceStream, line)) {
        lineNumber++;

        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        size_t hashPos = line.find('#');
        if (hashPos != string::npos) line = line.substr(0, hashPos);
        line = trim(line);

        size_t colonPos = line.find(':');
        if (colonPos != string::npos) {
            string labelName = trim(line.substr(0, colonPos));
            if (!isValidLabel(labelName)) {
                throw makeAsmError("E09", lineNumber, "Invalid syntax.");
            }
            if (labels.count(labelName) > 0) {
                throw makeAsmError("E06", lineNumber, "Town '" + labelName + "' is already defined.");
            }
            // The label points at the NEXT instruction that will be stored.
            labels[labelName] = (int)instructions.size();
            line = trim(line.substr(colonPos + 1));   // anything after the colon is an instruction
        }

        if (line.empty()) continue;  

        // Split off the mnemonic (first word).
        size_t spacePos = line.find_first_of(" \t");
        string rawMnemonic = (spacePos == string::npos) ? line : line.substr(0, spacePos);
        string rest = (spacePos == string::npos) ? "" : trim(line.substr(spacePos));

        string mnemonic = toUpper(rawMnemonic);
        const InstructionInfo* info = findInstruction(mnemonic);
        if (info == 0) {
            throw makeAsmError("E01", lineNumber, "A wild '" + rawMnemonic + "' appeared! Unknown move.");
        }

        // Split the rest of the line at commas to get the operands.
        vector<string> operands;
        if (!rest.empty()) {
            size_t start = 0;
            while (true) {
                size_t commaPos = rest.find(',', start);
                string piece = (commaPos == string::npos) ? rest.substr(start)
                                                          : rest.substr(start, commaPos - start);
                piece = trim(piece);
                if (piece.empty()) throw makeAsmError("E09", lineNumber, "Invalid syntax.");
                operands.push_back(piece);
                if (commaPos == string::npos) break;
                start = commaPos + 1;
            }
        }

        // Check the operand count.
        int expected = expectedOperandCount(info->format);
        if ((int)operands.size() != expected) {
            ostringstream msg;
            msg << "Wrong number of operands for '" << mnemonic << "'. Expected " << expected << ".";
            throw makeAsmError("E03", lineNumber, msg.str());
        }

        // The Pokedex only has room for 256 instructions.
        if ((int)instructions.size() >= MEMORY_SIZE) {
            throw makeAsmError("E07", lineNumber, "Pokedex is full. Maximum is 256 instructions.");
        }

        SourceLine item;
        item.lineNumber = lineNumber;
        item.mnemonic = mnemonic;
        item.text = line;
        item.operands = operands;
        instructions.push_back(item);
    }
    return instructions;
}

int parseRegister(const string& text, int lineNumber) {
    string name = toUpper(trim(text));
    for (int i = 0; i < NUM_REGISTERS; i++) {
        if (REGISTER_NAMES[i] == name) return i;
    }
    throw makeAsmError("E02", lineNumber,
        "Unknown Pok\xC3\xA9mon '" + trim(text) + "'. Use PIKA, EEVEE, MEW, SNOR, CHAR, SQUI, BULB, or GENG.");
}

// Turn a number operand into an int, checking it fits in [minValue, maxValue].
int parseImmediate(const string& text, int minValue, int maxValue,
                   const string& mnemonic, int lineNumber) {
    long value;
    if (!parseNumber(text, value, true)) {
        throw makeAsmError("E09", lineNumber, "Invalid syntax.");
    }
    if (value < minValue || value > maxValue) {
        ostringstream msg;
        msg << "Number out of range for '" << mnemonic << "'. Allowed: "
            << minValue << " to " << maxValue << ".";
        throw makeAsmError("E04", lineNumber, msg.str());
    }
    return (int)value;
}

void parseMemoryOperand(const string& text, const string& mnemonic, int lineNumber,
                        int& regCode, int& offset) {
    string s = trim(text);
    if (s.size() < 3 || s[0] != '[' || s[s.size() - 1] != ']') {
        throw makeAsmError("E08", lineNumber, "Bad PC Box address. Use [REG] or [REG+imm].");
    }
    string inside = trim(s.substr(1, s.size() - 2));
    size_t signPos = inside.find_first_of("+-");

    string regText = (signPos == string::npos) ? inside : trim(inside.substr(0, signPos));
    if (regText.empty()) {
        throw makeAsmError("E08", lineNumber, "Bad PC Box address. Use [REG] or [REG+imm].");
    }
    regCode = parseRegister(regText, lineNumber);

    offset = 0;
    if (signPos != string::npos) {
        string numberText = trim(inside.substr(signPos + 1));
        long value;
        if (numberText.empty() || numberText[0] == '+' || numberText[0] == '-' ||
            !parseNumber(numberText, value, true)) {
            throw makeAsmError("E08", lineNumber, "Bad PC Box address. Use [REG] or [REG+imm].");
        }
        if (inside[signPos] == '-') value = -value;
        if (value < -32 || value > 31) {
            throw makeAsmError("E04", lineNumber,
                "Number out of range for '" + mnemonic + "'. Allowed: -32 to 31.");
        }
        offset = (int)value;
    }
}

uint16_t encodeInstruction(const SourceLine& item, const map<string, int>& labels) {
    const InstructionInfo* info = findInstruction(item.mnemonic);
    int op = info->opcode;
    int line = item.lineNumber;
    uint16_t word = (uint16_t)(op << 12);   // opcode goes in the top 4 bits

    switch (info->format) {
        case FMT_NONE:
            break;

        case FMT_THREE_REG: {
            int rd = parseRegister(item.operands[0], line);
            int rs = parseRegister(item.operands[1], line);
            int rt = parseRegister(item.operands[2], line);
            word |= (uint16_t)((rd << 9) | (rs << 6) | (rt << 3));
            break;
        }
        case FMT_COMPARE: {
            int rs = parseRegister(item.operands[0], line);
            int rt = parseRegister(item.operands[1], line);
            word |= (uint16_t)((rs << 6) | (rt << 3));
            break;
        }
        case FMT_MEMORY: {
            int rd = parseRegister(item.operands[0], line);
            int rs, offset;
            parseMemoryOperand(item.operands[1], item.mnemonic, line, rs, offset);
            word |= (uint16_t)((rd << 9) | (rs << 6) | (offset & 0x3F));   // & 0x3F keeps 6 bits
            break;
        }
        case FMT_IMMEDIATE: {
            int rd = parseRegister(item.operands[0], line);
            int imm = parseImmediate(item.operands[1], -256, 255, item.mnemonic, line);
            word |= (uint16_t)((rd << 9) | (imm & 0x1FF));                 // & 0x1FF keeps 9 bits
            break;
        }
        case FMT_JUMP: {
            const string& labelName = item.operands[0];
            if (!isValidLabel(labelName)) throw makeAsmError("E09", line, "Invalid syntax.");
            map<string, int>::const_iterator found = labels.find(labelName);
            if (found == labels.end()) {
                throw makeAsmError("E05", line, "Undefined town '" + labelName + "'.");
            }
            if (found->second > 255) {   // would not fit in 8 bits and would wrap to address 0
                throw makeAsmError("E05", line,
                    "Town '" + labelName + "' points past the end of the Pok\xC3\xA9" "dex.");
            }
            word |= (uint16_t)found->second;
            break;
        }
        case FMT_OUT: {
            int rs = parseRegister(item.operands[0], line);
            word |= (uint16_t)(rs << 6);
            break;
        }
        case FMT_IN: {
            int rd = parseRegister(item.operands[0], line);
            word |= (uint16_t)(rd << 9);
            break;
        }
    }
    return word;
}

vector<uint16_t> assembleDetailed(const string& source, vector<SourceLine>& lines) {
    // Some editors (older Windows Notepad) put 3 invisible "BOM" bytes at the start of a
    // UTF-8 file. Skip them so the first line is read correctly.
    string text = source;
    if (text.size() >= 3 && (unsigned char)text[0] == 0xEF &&
        (unsigned char)text[1] == 0xBB && (unsigned char)text[2] == 0xBF) {
        text = text.substr(3);
    }

    map<string, int> labels;
    lines = firstPass(text, labels);
    vector<uint16_t> machineCode;
    for (size_t i = 0; i < lines.size(); i++) {
        machineCode.push_back(encodeInstruction(lines[i], labels));
    }
    return machineCode;
}

vector<uint16_t> assemble(const string& source) {
    vector<SourceLine> ignored;
    return assembleDetailed(source, ignored);
}

int unusedBitsMask(int opcode) {
    Format f = INSTRUCTION_TABLE[opcode].format;
    switch (f) {
        case FMT_NONE:      return 0x0FFF;
        case FMT_THREE_REG: return 0x0007;
        case FMT_COMPARE:   return 0x0E07;
        case FMT_MEMORY:    return 0x0000;
        case FMT_IMMEDIATE: return 0x0000;
        case FMT_JUMP:      return 0x0F00;
        case FMT_OUT:       return 0x0E3F;
        case FMT_IN:        return 0x01FF;
    }
    return 0;
}

void simulate(const vector<uint16_t>& program, istream& input, ostream& output) {
    // --- the machine's state ---
    uint16_t pokedex[MEMORY_SIZE] = {0};   // instruction memory (0x0000 = RETREAT)
    int16_t pcBox[MEMORY_SIZE] = {0};      // data memory
    int16_t reg[NUM_REGISTERS] = {0};      // registers
    bool zeroFlag = false;                 // Z
    bool negativeFlag = false;             // N
    int pc = 0;                            // program counter
    int steps = 0;                         // how many instructions we've run

    for (size_t i = 0; i < program.size(); i++) pokedex[i] = program[i];

    while (true) {
        // Safety checks before each instruction.
        if (pc < 0 || pc >= MEMORY_SIZE) {
            throw makeRuntimeError("R02", pc, "The trainer ran out of Pok\xC3\xA9" "dex entries (missing RETREAT).");
        }
        if (steps >= MAX_STEPS) {
            throw makeRuntimeError("R03", pc, "Step limit reached. The battle never ended.");
        }

        // FETCH
        uint16_t word = pokedex[pc];
        steps++;

        // DECODE: slice the 16-bit word into fields.
        int opcode = word >> 12;
        int rd = (word >> 9) & 7;
        int rs = (word >> 6) & 7;
        int rt = (word >> 3) & 7;
        int imm6 = word & 0x3F;   if (imm6 & 0x20) imm6 -= 64;   
        int imm9 = word & 0x1FF;  if (imm9 & 0x100) imm9 -= 512;
        int addr8 = word & 0xFF;

        if ((word & unusedBitsMask(opcode)) != 0) {
            throw makeRuntimeError("R02", pc, "Invalid instruction encoding (unused bits must be 0).");
        }

        int nextPc = pc + 1;   // normally we just go to the next instruction

        // EXECUTE
        switch (opcode) {
            case OP_RETREAT:
                return;   // halt

            case OP_CATCH:
                reg[rd] = (int16_t)imm9;
                break;

            case OP_EVOLVE: {
                int16_t result = wrap16(reg[rs] + reg[rt]);
                reg[rd] = result;
                zeroFlag = (result == 0);
                negativeFlag = (result < 0);
                break;
            }
            case OP_DEVOLVE: {
                int16_t result = wrap16(reg[rs] - reg[rt]);
                reg[rd] = result;
                zeroFlag = (result == 0);
                negativeFlag = (result < 0);
                break;
            }
            case OP_TACKLE: {
                int16_t result = wrap16(reg[rs] & reg[rt]);
                reg[rd] = result;
                zeroFlag = (result == 0);
                negativeFlag = (result < 0);
                break;
            }
            case OP_GROWL: {
                int16_t result = wrap16(reg[rs] | reg[rt]);
                reg[rd] = result;
                zeroFlag = (result == 0);
                negativeFlag = (result < 0);
                break;
            }
            case OP_BATTLE: {   // subtract but throw the answer away; keep only the flags
                int16_t result = wrap16(reg[rs] - reg[rt]);
                zeroFlag = (result == 0);
                negativeFlag = (result < 0);
                break;
            }
            case OP_WITHDRAW: {
                int address = reg[rs] + imm6;
                if (address < 0 || address >= MEMORY_SIZE) {
                    throw makeRuntimeError("R01", pc, "PC Box address out of range.");
                }
                reg[rd] = pcBox[address];
                break;
            }
            case OP_DEPOSIT: {
                int address = reg[rs] + imm6;
                if (address < 0 || address >= MEMORY_SIZE) {
                    throw makeRuntimeError("R01", pc, "PC Box address out of range.");
                }
                pcBox[address] = reg[rd];
                break;
            }
            case OP_FLY:
                nextPc = addr8;
                break;
            case OP_VICTORY:   // jump if Z = 1
                if (zeroFlag) nextPc = addr8;
                break;
            case OP_DEFEAT:    // jump if Z = 0
                if (!zeroFlag) nextPc = addr8;
                break;
            case OP_FAINT:     // jump if N = 1
                if (negativeFlag) nextPc = addr8;
                break;

            case OP_ROAR:
                output << (int)reg[rs] << "\n";
                break;

            case OP_LISTEN: {
                string token;   // reads the next number; spaces and new lines both separate numbers
                long value;
                if (!(input >> token) || !parseNumber(token, value, false) ||
                    value < -32768 || value > 32767) {
                    throw makeRuntimeError("R04", pc,
                        "Invalid input. Expected a whole number from -32768 to 32767.");
                }
                reg[rd] = (int16_t)value;
                break;
            }
            case OP_SPLASH:
                break;   // does nothing
        }
        pc = nextPc;
    }
}


struct RunResult {
    bool ok;          
    string errorCode;    
    string errorText;    
};

RunResult runProgram(const string& source, istream& input, ostream& output) {
    RunResult result;
    result.ok = true;
    try {
        vector<uint16_t> machineCode = assemble(source);
        simulate(machineCode, input, output);
    } catch (const PokeError& e) {
        result.ok = false;
        result.errorCode = e.code;
        result.errorText = formatError(e);
    }
    return result;
}

bool readWholeFile(const string& path, string& contents) {
    ifstream file(path.c_str());
    if (!file) return false;
    ostringstream buffer;
    buffer << file.rdbuf();
    contents = buffer.str();
    return true;
}

struct TestCase {
    string name;
    string input;
    string expect;
    string program;
};

// "3\n2\n1\n"  ->  "3|2|1"
string flattenOutput(const string& output) {
    string flat;
    for (size_t i = 0; i < output.size(); i++) flat += (output[i] == '\n') ? '|' : output[i];
    if (!flat.empty() && flat[flat.size() - 1] == '|') flat.erase(flat.size() - 1);
    return flat;
}

int runTests(const string& path) {
    string contents;
    if (!readWholeFile(path, contents)) {
        cout << "Could not open test file: " << path << "\n";
        return 1;
    }

    // Step 1: split the file into test cases.
    vector<TestCase> tests;
    istringstream fileStream(contents);
    string line;
    bool haveTest = false;
    TestCase current;
    while (getline(fileStream, line)) {
        if (!line.empty() && line[line.size() - 1] == '\r') line.erase(line.size() - 1);
        string t = trim(line);
        if (startsWith(t, "# TEST:")) {
            if (haveTest) tests.push_back(current);
            current = TestCase();
            current.name = trim(t.substr(7));
            haveTest = true;
        } else if (startsWith(t, "# INPUT:") && haveTest) {
            current.input = trim(t.substr(8));
        } else if (startsWith(t, "# EXPECT:") && haveTest) {
            current.expect = trim(t.substr(9));
        } else if (haveTest) {
            current.program += line + "\n";
        }
    }
    if (haveTest) tests.push_back(current);

    // Step 2: run each test and compare.
    int passed = 0;
    for (size_t i = 0; i < tests.size(); i++) {
        const TestCase& test = tests[i];

        // The INPUT text is given to LISTEN exactly as written.
        istringstream fakeInput(test.input + "\n");
        ostringstream capturedOutput;

        RunResult result = runProgram(test.program, fakeInput, capturedOutput);

        // Is the expected value an error code (like E05 or R02)?
        bool expectsError = test.expect.size() == 3 &&
                            (test.expect[0] == 'E' || test.expect[0] == 'R') &&
                            isdigit((unsigned char)test.expect[1]) &&
                            isdigit((unsigned char)test.expect[2]);

        bool pass;
        string got;
        if (expectsError) {
            pass = (!result.ok && result.errorCode == test.expect);
            got = result.ok ? flattenOutput(capturedOutput.str()) : result.errorCode;
        } else {
            got = flattenOutput(capturedOutput.str());
            pass = (result.ok && got == test.expect);
            if (!result.ok) got = result.errorCode;
        }

        if (pass) {
            passed++;
            cout << "PASS  " << test.name << "\n";
        } else {
            cout << "FAIL  " << test.name << "   expected [" << test.expect << "] got [" << got << "]\n";
        }
    }

    cout << "\n" << passed << " of " << tests.size() << " tests passed.\n";
    return (passed == (int)tests.size()) ? 0 : 1;
}

void printUsage() {
    cout << "PokeASM assembler and simulator\n"
         << "Usage:\n"
         << "  pokeasm <program.poke>          assemble and run a program\n"
         << "  pokeasm --listing <program.poke> show source, machine code, and binary (no run)\n"
         << "  pokeasm --hex <program.poke>    show the machine code (no run)\n"
         << "  pokeasm --test <tests.txt>      run automated tests\n";
}

int main(int argc, char* argv[]) {
#ifdef _WIN32
    SetConsoleOutputCP(CP_UTF8); 
#endif
    if (argc < 2) {
        printUsage();
        return 1;
    }
    string first = argv[1];

    if (first == "--test") {
        if (argc < 3) { printUsage(); return 1; }
        return runTests(argv[2]);
    }

    if (first == "--listing") {
        if (argc < 3) { printUsage(); return 1; }
        string source;
        if (!readWholeFile(argv[2], source)) {
            cout << "Could not open file: " << argv[2] << "\n";
            return 1;
        }
        try {
            vector<SourceLine> lines;
            vector<uint16_t> code = assembleDetailed(source, lines);
            cout << "Addr  Hex   Binary                Source\n";
            for (size_t i = 0; i < code.size(); i++) {
                string bits = bitset<16>(code[i]).to_string();
                string grouped = bits.substr(0, 4) + " " + bits.substr(4, 4) + " " +
                                 bits.substr(8, 4) + " " + bits.substr(12, 4);
                cout << setw(4) << i << "  "
                     << hex << uppercase << setw(4) << setfill('0') << code[i]
                     << dec << setfill(' ') << "  " << grouped << "  " << lines[i].text << "\n";
            }
        } catch (const PokeError& e) {
            cout << formatError(e) << "\n";
            return 1;
        }
        return 0;
    }

    if (first == "--hex") {
        if (argc < 3) { printUsage(); return 1; }
        string source;
        if (!readWholeFile(argv[2], source)) {
            cout << "Could not open file: " << argv[2] << "\n";
            return 1;
        }
        try {
            vector<uint16_t> code = assemble(source);
            for (size_t i = 0; i < code.size(); i++) {
                cout << setw(3) << i << ": "
                     << hex << uppercase << setw(4) << setfill('0') << code[i]
                     << dec << setfill(' ') << "  " << bitset<16>(code[i]) << "\n";
            }
        } catch (const PokeError& e) {
            cout << formatError(e) << "\n";
            return 1;
        }
        return 0;
    }

    string source;
    if (!readWholeFile(first, source)) {
        cout << "Could not open file: " << first << "\n";
        return 1;
    }
    RunResult result = runProgram(source, cin, cout);
    if (!result.ok) {
        cout << result.errorText << "\n";
        return 1;
    }
    return 0;
}
