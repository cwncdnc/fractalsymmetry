#ifndef __CUDACC__
#define __host__
#define __device__
#define __global__
#endif

#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <chrono>
using namespace std;

const int length = 256;
const int tape_length = 256;

__host__ __device__
uint64_t splitmix64(uint64_t& state)
{
	uint64_t z = (state += 0x9E3779B97F4A7C15ULL);
	z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
	z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
	return z ^ (z >> 31);
}
struct Machine
{
	unsigned int A, B, C, D;
	unsigned int E, F, G, H;
	unsigned int buffer[8][length];
	unsigned int reg_tape[2][8][tape_length];
	unsigned int ops_tape[2][tape_length];
	unsigned int program_counter;
};

enum Opcodes : uint8_t {
	IncA, XchgAB, XchgAC, XchgAD, XchgAE, XchgAF, XchgAG, XchgAH, //XCHG: Swap register for register.
	XorBA, IncB, XchgBC, XchgBD, XchgBE, XchgBF, XchgBG, XchgBH, //INC: Increment register.
	XorCA, XorCB, IncC, XchgCD, XchgCE, XchgCF, XchgCG, XchgCH,
	XorDA, XorDB, XorDC, IncD, XchgDE, XchgDF, XchgDG, XchgDH,
	XorEA, XorEB, XorEC, XorED, IncE, XchgEF, XchgEG, XchgEH,
	XorFA, XorFB, XorFC, XorFD, XorFE, IncF, XchgFG, XchgFH,
	XorGA, XorGB, XorGC, XorGD, XorGE, XorGF, IncG, XchgGH,
	XorHA, XorHB, XorHC, XorHD, XorHE, XorHF, XorHG, IncH,
	RolA, AddAB, AddAC, AddAD, AddAE, AddAF, AddAG, AddAH, //ADD: Add second register to first register.
	AddBA, RolB, AddBC, AddBD, AddBE, AddBF, AddBG, AddBH, //ROL: Rotate register left.
	AddCA, AddCB, RolC, AddCD, AddCE, AddCF, AddCG, AddCH,
	AddDA, AddDB, AddDC, RolD, AddDE, AddDF, AddDG, AddDH,
	AddEA, AddEB, AddEC, AddED, RolE, AddEF, AddEG, AddEH,
	AddFA, AddFB, AddFC, AddFD, AddFE, RolF, AddFG, AddFH,
	AddGA, AddGB, AddGC, AddGD, AddGE, AddGF, RolG, AddGH,
	AddHA, AddHB, AddHC, AddHD, AddHE, AddHF, AddHG, RolH,
	DecA, LinkAB, LinkAC, LinkAD, LinkAE, LinkAF, LinkAG, LinkAH, //LINK: Swap second register for value deep linked by first register.
	LinkBA, DecB, LinkBC, LinkBD, LinkBE, LinkBF, LinkBG, LinkBH, //DEC: Decrement register.
	LinkCA, LinkCB, DecC, LinkCD, LinkCE, LinkCF, LinkCG, LinkCH,
	LinkDA, LinkDB, LinkDC, DecD, LinkDE, LinkDF, LinkDG, LinkDH,
	LinkEA, LinkEB, LinkEC, LinkED, DecE, LinkEF, LinkEG, LinkEH,
	LinkFA, LinkFB, LinkFC, LinkFD, LinkFE, DecF, LinkFG, LinkFH,
	LinkGA, LinkGB, LinkGC, LinkGD, LinkGE, LinkGF, DecG, LinkGH,
	LinkHA, LinkHB, LinkHC, LinkHD, LinkHE, LinkHF, LinkHG, DecH,
	RorA, SubAB, SubAC, SubAD, SubAE, SubAF, SubAG, SubAH, //SUB: Subtract second register from first register.
	SubBA, RorB, SubBC, SubBD, SubBE, SubBF, SubBG, SubBH, //ROR: Rotate register right.
	SubCA, SubCB, RorC, SubCD, SubCE, SubCF, SubCG, SubCH,
	SubDA, SubDB, SubDC, RorD, SubDE, SubDF, SubDG, SubDH,
	SubEA, SubEB, SubEC, SubED, RorE, SubEF, SubEG, SubEH,
	SubFA, SubFB, SubFC, SubFD, SubFE, RorF, SubFG, SubFH,
	SubGA, SubGB, SubGC, SubGD, SubGE, SubGF, RorG, SubGH,
	SubHA, SubHB, SubHC, SubHD, SubHE, SubHF, SubHG, RorH

};


__host__ __device__
void initialize(Machine& m, uint64_t seed)
{
	m.program_counter = 0;
	m.A = (uint32_t)splitmix64(seed);
	m.B = (uint32_t)splitmix64(seed);
	m.C = (uint32_t)splitmix64(seed);
	m.D = (uint32_t)splitmix64(seed);
	m.E = (uint32_t)splitmix64(seed);
	m.F = (uint32_t)splitmix64(seed);
	m.G = (uint32_t)splitmix64(seed);
	m.H = (uint32_t)splitmix64(seed);
	for (int i = 0; i < 8; i++)
		for (int j = 0; j < length; j++)
			m.buffer[i][j] = (uint32_t)splitmix64(seed);
	//Simple streamer
	m.A = 0;
	m.B = 0;
	m.C = 8;
	m.D = 0xABCDDDDD;
	m.E = 0xABCDEEEE;
	m.F = 0xFFFEDCBA;
	m.G = 0xABCDDCBA;
	m.H = 0xDCBAABCD;
	m.buffer[0][0] = LinkDE;
	m.buffer[0][1] = LinkHF;
	m.buffer[0][2] = AddFE;
	m.buffer[0][3] = LinkHF;
	m.buffer[0][4] = LinkDE;
	m.buffer[0][5] = IncD;
	m.buffer[0][6] = IncH;
	m.buffer[0][7] = SubAC;
	m.buffer[1][0] = 0;
}


__device__ void execute(Machine& m, unsigned int opcode)
{
	unsigned int temp;
	opcode = opcode % 256;
	switch (opcode)
	{
	case 0b00000000: //0x00
		m.A++;
		break;
	case 0b00000001: //0x01
		temp = m.A;
		m.A = m.B;
		m.B = temp;
		break;
	case 0b00000010: //0x02
		temp = m.A;
		m.A = m.C;
		m.C = temp;
		break;
	case 0b00000011: //0x03
		temp = m.A;
		m.A = m.D;
		m.D = temp;
		break;
	case 0b00000100: //0x04
		temp = m.A;
		m.A = m.E;
		m.E = temp;
		break;
	case 0b00000101: //0x05
		temp = m.A;
		m.A = m.F;
		m.F = temp;
		break;
	case 0b00000110: //0x06
		temp = m.A;
		m.A = m.G;
		m.G = temp;
		break;
	case 0b00000111: //0x07
		temp = m.A;
		m.A = m.H;
		m.H = temp;
		break;
	case 0b00001000: //0x08
		m.B = m.B xor m.A;
		break;
	case 0b00001001: //0x09
		m.B++;
		break;
	case 0b00001010: //0x0A
		temp = m.B;
		m.B = m.C;
		m.C = temp;
		break;
	case 0b00001011: //0x0B
		temp = m.B;
		m.B = m.D;
		m.D = temp;
		break;
	case 0b00001100: //0x0C
		temp = m.B;
		m.B = m.E;
		m.E = temp;
		break;
	case 0b00001101: //0x0D
		temp = m.B;
		m.B = m.F;
		m.F = temp;
		break;
	case 0b00001110: //0x0E
		temp = m.B;
		m.B = m.G;
		m.G = temp;
		break;
	case 0b00001111: //0x0F
		temp = m.B;
		m.B = m.H;
		m.H = temp;
		break;
	case 0b00010000: //0x10
		m.C = m.C xor m.A;
		break;
	case 0b00010001: //0x11
		m.C = m.C xor m.B;
		break;
	case 0b00010010: //0x12
		m.C++;
		break;
	case 0b00010011: //0x13
		temp = m.C;
		m.C = m.D;
		m.D = temp;
		break;
	case 0b00010100: //0x14
		temp = m.C;
		m.C = m.E;
		m.E = temp;
		break;
	case 0b00010101: //0x15
		temp = m.C;
		m.C = m.F;
		m.F = temp;
		break;
	case 0b00010110: //0x16
		temp = m.C;
		m.C = m.G;
		m.G = temp;
		break;
	case 0b00010111: //0x17
		temp = m.C;
		m.C = m.H;
		m.H = temp;
		break;
	case 0b00011000: //0x18
		m.D = m.D xor m.A;
		break;
	case 0b00011001: //0x19
		m.D = m.D xor m.B;
		break;
	case 0b00011010: //0x1A
		m.D = m.D xor m.C;
		break;
	case 0b00011011: //0x1B
		m.D++;
		break;
	case 0b00011100: //0x1C
		temp = m.D;
		m.D = m.E;
		m.E = temp;
		break;
	case 0b00011101: //0x1D
		temp = m.D;
		m.D = m.F;
		m.F = temp;
		break;
	case 0b00011110: //0x1E
		temp = m.D;
		m.D = m.G;
		m.G = temp;
		break;
	case 0b00011111: //0x1F
		temp = m.D;
		m.D = m.H;
		m.H = temp;
		break;
	case 0b00100000: //0x20
		m.E = m.E xor m.A;
		break;
	case 0b00100001: //0x21
		m.E = m.E xor m.B;
		break;
	case 0b00100010: //0x22
		m.E = m.E xor m.C;
		break;
	case 0b00100011: //0x23
		m.E = m.E xor m.D;
		break;
	case 0b00100100: //0x24
		m.E++;
		break;
	case 0b00100101: //0x25
		temp = m.E;
		m.E = m.F;
		m.F = temp;
		break;
	case 0b00100110: //0x26
		temp = m.E;
		m.E = m.G;
		m.G = temp;
		break;
	case 0b00100111: //0x27
		temp = m.E;
		m.E = m.H;
		m.H = temp;
		break;
	case 0b00101000: //0x28
		m.F = m.F xor m.A;
		break;
	case 0b00101001: //0x29
		m.F = m.F xor m.B;
		break;
	case 0b00101010: //0x2A
		m.F = m.F xor m.C;
		break;
	case 0b00101011: //0x2B
		m.F = m.F xor m.D;
		break;
	case 0b00101100: //0x2C
		m.F = m.F xor m.E;
		break;
	case 0b00101101: //0x2D
		m.F++;
		break;
	case 0b00101110: //0x2E
		temp = m.F;
		m.F = m.G;
		m.G = temp;
		break;
	case 0b00101111: //0x2F
		temp = m.F;
		m.F = m.H;
		m.H = temp;
		break;
	case 0b00110000: //0x30
		m.G = m.G xor m.A;
		break;
	case 0b00110001: //0x31
		m.G = m.G xor m.B;
		break;
	case 0b00110010: //0x32
		m.G = m.G xor m.C;
		break;
	case 0b00110011: //0x33
		m.G = m.G xor m.D;
		break;
	case 0b00110100: //0x34
		m.G = m.G xor m.E;
		break;
	case 0b00110101: //0x35
		m.G = m.G xor m.F;
		break;
	case 0b00110110: //0x36
		m.G++;
		break;
	case 0b00110111: //0x37
		temp = m.G;
		m.G = m.H;
		m.H = temp;
		break;
	case 0b00111000: //0x38
		m.H = m.H xor m.A;
		break;
	case 0b00111001: //0x39
		m.H = m.H xor m.B;
		break;
	case 0b00111010: //0x3A
		m.H = m.H xor m.C;
		break;
	case 0b00111011: //0x3B
		m.H = m.H xor m.D;
		break;
	case 0b00111100: //0x3C
		m.H = m.H xor m.E;
		break;
	case 0b00111101: //0x3D
		m.H = m.H xor m.F;
		break;
	case 0b00111110: //0x3E
		m.H = m.H xor m.G;
		break;
	case 0b00111111: //0x3F
		m.H++;
		break;
	case 0b01000000: //0x40
		m.A = (m.A << 1) | (m.A >> 31);
		break;
	case 0b01000001: //0x41
		m.A = m.A + m.B;
		break;
	case 0b01000010: //0x42
		m.A = m.A + m.C;
		break;
	case 0b01000011: //0x43
		m.A = m.A + m.D;
		break;
	case 0b01000100: //0x44
		m.A = m.A + m.E;
		break;
	case 0b01000101: //0x45
		m.A = m.A + m.F;
		break;
	case 0b01000110: //0x46
		m.A = m.A + m.G;
		break;
	case 0b01000111: //0x47
		m.A = m.A + m.H;
		break;
	case 0b01001000: //0x48
		m.B = m.B + m.A;
		break;
	case 0b01001001: //0x49
		m.B = (m.B << 1) | (m.B >> 31);
		break;
	case 0b01001010: //0x4A
		m.B = m.B + m.C;
		break;
	case 0b01001011: //0x4B
		m.B = m.B + m.D;
		break;
	case 0b01001100: //0x4C
		m.B = m.B + m.E;
		break;
	case 0b01001101: //0x4D
		m.B = m.B + m.F;
		break;
	case 0b01001110: //0x4E
		m.B = m.B + m.G;
		break;
	case 0b01001111: //0x4F
		m.B = m.B + m.H;
		break;
	case 0b01010000: //0x50
		m.C = m.C + m.A;
		break;
	case 0b01010001: //0x51
		m.C = m.C + m.B;
		break;
	case 0b01010010: //0x52
		m.C = (m.C << 1) | (m.C >> 31);
		break;
	case 0b01010011: //0x53
		m.C = m.C + m.D;
		break;
	case 0b01010100: //0x54
		m.C = m.C + m.E;
		break;
	case 0b01010101: //0x55
		m.C = m.C + m.F;
		break;
	case 0b01010110: //0x56
		m.C = m.C + m.G;
		break;
	case 0b01010111: //0x57
		m.C = m.C + m.H;
		break;
	case 0b01011000: //0x58
		m.D = m.D + m.A;
		break;
	case 0b01011001: //0x59
		m.D = m.D + m.B;
		break;
	case 0b01011010: //0x5A
		m.D = m.D + m.C;
		break;
	case 0b01011011: //0x5B
		m.D = (m.D << 1) | (m.D >> 31);
		break;
	case 0b01011100: //0x5C
		m.D = m.D + m.E;
		break;
	case 0b01011101: //0x5D
		m.D = m.D + m.F;
		break;
	case 0b01011110: //0x5E
		m.D = m.D + m.G;
		break;
	case 0b01011111: //0x5F
		m.D = m.D + m.H;
		break;
	case 0b01100000: //0x60
		m.E = m.E + m.A;
		break;
	case 0b01100001: //0x61
		m.E = m.E + m.B;
		break;
	case 0b01100010: //0x62
		m.E = m.E + m.C;
		break;
	case 0b01100011: //0x63
		m.E = m.E + m.D;
		break;
	case 0b01100100: //0x64
		m.E = (m.E << 1) | (m.E >> 31);
		break;
	case 0b01100101: //0x65
		m.E = m.E + m.F;
		break;
	case 0b01100110: //0x66
		m.E = m.E + m.G;
		break;
	case 0b01100111: //0x67
		m.E = m.E + m.H;
		break;
	case 0b01101000: //0x68
		m.F = m.F + m.A;
		break;
	case 0b01101001: //0x69
		m.F = m.F + m.B;
		break;
	case 0b01101010: //0x6A
		m.F = m.F + m.C;
		break;
	case 0b01101011: //0x6B
		m.F = m.F + m.D;
		break;
	case 0b01101100: //0x6C
		m.F = m.F + m.E;
		break;
	case 0b01101101: //0x6D
		m.F = (m.F << 1) | (m.F >> 31);
		break;
	case 0b01101110: //0x6E
		m.F = m.F + m.G;
		break;
	case 0b01101111: //0x6F
		m.F = m.F + m.H;
		break;
	case 0b01110000: //0x70
		m.G = m.G + m.A;
		break;
	case 0b01110001: //0x71
		m.G = m.G + m.B;
		break;
	case 0b01110010: //0x72
		m.G = m.G + m.C;
		break;
	case 0b01110011: //0x73
		m.G = m.G + m.D;
		break;
	case 0b01110100: //0x74
		m.G = m.G + m.E;
		break;
	case 0b01110101: //0x75
		m.G = m.G + m.F;
		break;
	case 0b01110110: //0x76
		m.G = (m.G << 1) | (m.G >> 31);
		break;
	case 0b01110111: //0x77
		m.G = m.G + m.H;
		break;
	case 0b01111000: //0x78
		m.H = m.H + m.A;
		break;
	case 0b01111001: //0x79
		m.H = m.H + m.B;
		break;
	case 0b01111010: //0x7A
		m.H = m.H + m.C;
		break;
	case 0b01111011: //0x7B
		m.H = m.H + m.D;
		break;
	case 0b01111100: //0x7C
		m.H = m.H + m.E;
		break;
	case 0b01111101: //0x7D
		m.H = m.H + m.F;
		break;
	case 0b01111110: //0x7E
		m.H = m.H + m.G;
		break;
	case 0b01111111: //0x7F
		m.H = (m.H << 1) | (m.H >> 31);
		break;

		// Remaining 128 opcodes

	case 0b10000000: //0x80
		m.A--;
		break;
	case 0b10000001: //0x81
		temp = m.buffer[0][m.A % length];
		m.buffer[0][m.A % length] = m.B;
		m.B = temp;
		break;
	case 0b10000010: //0x82
		temp = m.buffer[0][m.A % length];
		m.buffer[0][m.A % length] = m.C;
		m.C = temp;
		break;
	case 0b10000011: //0x83
		temp = m.buffer[0][m.A % length];
		m.buffer[0][m.A % length] = m.D;
		m.D = temp;
		break;
	case 0b10000100: //0x84
		temp = m.buffer[0][m.A % length];
		m.buffer[0][m.A % length] = m.E;
		m.E = temp;
		break;
	case 0b10000101: //0x85
		temp = m.buffer[0][m.A % length];
		m.buffer[0][m.A % length] = m.F;
		m.F = temp;
		break;
	case 0b10000110: //0x86
		temp = m.buffer[0][m.A % length];
		m.buffer[0][m.A % length] = m.G;
		m.G = temp;
		break;
	case 0b10000111: //0x87
		temp = m.buffer[0][m.A % length];
		m.buffer[0][m.A % length] = m.B;
		m.B = temp;
		break;
	case 0b10001000: //0x88
		temp = m.buffer[1][m.B % length];
		m.buffer[1][m.B % length] = m.A;
		m.A = temp;
		break;
	case 0b10001001: //0x89
		m.B--;
		break;
	case 0b10001010: //0x8A
		temp = m.buffer[1][m.B % length];
		m.buffer[1][m.B % length] = m.C;
		m.C = temp;
		break;
	case 0b10001011: //0x8B
		temp = m.buffer[1][m.B % length];
		m.buffer[1][m.B % length] = m.D;
		m.D = temp;
		break;
	case 0b10001100: //0x8C
		temp = m.buffer[1][m.B % length];
		m.buffer[1][m.B % length] = m.E;
		m.E = temp;
		break;
	case 0b10001101: //0x8D
		temp = m.buffer[1][m.B % length];
		m.buffer[1][m.B % length] = m.F;
		m.F = temp;
		break;
	case 0b10001110: //0x8E
		temp = m.buffer[1][m.B % length];
		m.buffer[1][m.B % length] = m.G;
		m.G = temp;
		break;
	case 0b10001111: //0x8F
		temp = m.buffer[1][m.B % length];
		m.buffer[1][m.B % length] = m.H;
		m.H = temp;
		break;
	case 0b10010000: //0x90
		temp = m.buffer[2][m.C % length];
		m.buffer[2][m.C % length] = m.A;
		m.A = temp;
		break;
	case 0b10010001: //0x91
		temp = m.buffer[2][m.C % length];
		m.buffer[2][m.C % length] = m.B;
		m.B = temp;
		break;
	case 0b10010010: //0x92
		m.C--;
		break;
	case 0b10010011: //0x93
		temp = m.buffer[2][m.C % length];
		m.buffer[2][m.C % length] = m.D;
		m.D = temp;
		break;
	case 0b10010100: //0x94
		temp = m.buffer[2][m.C % length];
		m.buffer[2][m.C % length] = m.E;
		m.E = temp;
		break;
	case 0b10010101: //0x95
		temp = m.buffer[2][m.C % length];
		m.buffer[2][m.C % length] = m.F;
		m.F = temp;
		break;
	case 0b10010110: //0x96
		temp = m.buffer[2][m.C % length];
		m.buffer[2][m.C % length] = m.G;
		m.G = temp;
		break;
	case 0b10010111: //0x97
		temp = m.buffer[2][m.C % length];
		m.buffer[2][m.C % length] = m.H;
		m.H = temp;
		break;
	case 0b10011000: //0x98
		temp = m.buffer[3][m.D % length];
		m.buffer[3][m.D % length] = m.A;
		m.A = temp;
		break;
	case 0b10011001: //0x99
		temp = m.buffer[3][m.D % length];
		m.buffer[3][m.D % length] = m.B;
		m.B = temp;
		break;
	case 0b10011010: //0x9A
		temp = m.buffer[3][m.D % length];
		m.buffer[3][m.D % length] = m.C;
		m.C = temp;
		break;
	case 0b10011011: //0x9B
		m.D--;
		break;
	case 0b10011100: //0x9C
		temp = m.buffer[3][m.D % length];
		m.buffer[3][m.D % length] = m.E;
		m.E = temp;
		break;
	case 0b10011101: //0x9D
		temp = m.buffer[3][m.D % length];
		m.buffer[3][m.D % length] = m.F;
		m.F = temp;
		break;
	case 0b10011110: //0x9E
		temp = m.buffer[3][m.D % length];
		m.buffer[3][m.D % length] = m.G;
		m.G = temp;
		break;
	case 0b10011111: //0x9F
		temp = m.buffer[3][m.D % length];
		m.buffer[3][m.D % length] = m.H;
		m.H = temp;
		break;
	case 0b10100000: //0xA0
		temp = m.buffer[4][m.E % length];
		m.buffer[4][m.E % length] = m.A;
		m.A = temp;
		break;
	case 0b10100001: //0xA1
		temp = m.buffer[4][m.E % length];
		m.buffer[4][m.E % length] = m.B;
		m.B = temp;
		break;
	case 0b10100010: //0xA2
		temp = m.buffer[4][m.E % length];
		m.buffer[4][m.E % length] = m.C;
		m.C = temp;
		break;
	case 0b10100011: //0xA3
		temp = m.buffer[4][m.E % length];
		m.buffer[4][m.E % length] = m.D;
		m.D = temp;
		break;
	case 0b10100100: //0xA4
		m.E--;
		break;
	case 0b10100101: //0xA5
		temp = m.buffer[4][m.E % length];
		m.buffer[4][m.E % length] = m.F;
		m.F = temp;
		break;
	case 0b10100110: //0xA6
		temp = m.buffer[4][m.E % length];
		m.buffer[4][m.E % length] = m.G;
		m.G = temp;
		break;
	case 0b10100111: //0xA7
		temp = m.buffer[4][m.E % length];
		m.buffer[4][m.E % length] = m.H;
		m.H = temp;
		break;
	case 0b10101000: //0xA8
		temp = m.buffer[5][m.F % length];
		m.buffer[5][m.F % length] = m.A;
		m.A = temp;
		break;
	case 0b10101001: //0xA9
		temp = m.buffer[5][m.F % length];
		m.buffer[5][m.F % length] = m.B;
		m.B = temp;
		break;
	case 0b10101010: //0xAA
		temp = m.buffer[5][m.F % length];
		m.buffer[5][m.F % length] = m.C;
		m.C = temp;
		break;
	case 0b10101011: //0xAB
		temp = m.buffer[5][m.F % length];
		m.buffer[5][m.F % length] = m.D;
		m.D = temp;
		break;
	case 0b10101100: //0xAC
		temp = m.buffer[5][m.F % length];
		m.buffer[5][m.F % length] = m.E;
		m.E = temp;
		break;
	case 0b10101101: //0xAD
		m.F--;
		break;
	case 0b10101110: //0xAE
		temp = m.buffer[5][m.F % length];
		m.buffer[5][m.F % length] = m.G;
		m.G = temp;
		break;
	case 0b10101111: //0xAF
		temp = m.buffer[5][m.F % length];
		m.buffer[5][m.F % length] = m.H;
		m.H = temp;
		break;
	case 0b10110000: //0xB0
		temp = m.buffer[6][m.G % length];
		m.buffer[6][m.G % length] = m.A;
		m.A = temp;
		break;
	case 0b10110001: //0xB1
		temp = m.buffer[6][m.G % length];
		m.buffer[6][m.G % length] = m.B;
		m.B = temp;
		break;
	case 0b10110010: //0xB2
		temp = m.buffer[6][m.G % length];
		m.buffer[6][m.G % length] = m.C;
		m.C = temp;
		break;
	case 0b10110011: //0xB3
		temp = m.buffer[6][m.G % length];
		m.buffer[6][m.G % length] = m.D;
		m.D = temp;
		break;
	case 0b10110100: //0xB4
		temp = m.buffer[6][m.G % length];
		m.buffer[6][m.G % length] = m.E;
		m.E = temp;
		break;
	case 0b10110101: //0xB5
		temp = m.buffer[6][m.G % length];
		m.buffer[6][m.G % length] = m.F;
		m.F = temp;
		break;
	case 0b10110110: //0xB6
		m.G--;
		break;
	case 0b10110111: //0xB7
		temp = m.buffer[6][m.G % length];
		m.buffer[6][m.G % length] = m.H;
		m.H = temp;
		break;
	case 0b10111000: //0xB8
		temp = m.buffer[7][m.H % length];
		m.buffer[7][m.H % length] = m.A;
		m.A = temp;
		break;
	case 0b10111001: //0xB9
		temp = m.buffer[7][m.H % length];
		m.buffer[7][m.H % length] = m.B;
		m.B = temp;
		break;
	case 0b10111010: //0xBA
		temp = m.buffer[7][m.H % length];
		m.buffer[7][m.H % length] = m.C;
		m.C = temp;
		break;
	case 0b10111011: //0xBB
		temp = m.buffer[7][m.H % length];
		m.buffer[7][m.H % length] = m.D;
		m.D = temp;
		break;
	case 0b10111100: //0xBC
		temp = m.buffer[7][m.H % length];
		m.buffer[7][m.H % length] = m.E;
		m.E = temp;
		break;
	case 0b10111101: //0xBD
		temp = m.buffer[7][m.H % length];
		m.buffer[7][m.H % length] = m.F;
		m.F = temp;
		break;
	case 0b10111110: //0xBE
		temp = m.buffer[7][m.H % length];
		m.buffer[7][m.H % length] = m.G;
		m.G = temp;
		break;
	case 0b10111111: //0xBF
		m.H--;
		break;
	case 0b11000000: //0xC0
		m.A = (m.A >> 1) | (m.A << 31);
		break;
	case 0b11000001: //0xC1
		m.A = m.A - m.B;
		break;
	case 0b11000010: //0xC2
		m.A = m.A - m.C;
		break;
	case 0b11000011: //0xC3
		m.A = m.A - m.D;
		break;
	case 0b11000100: //0xC4
		m.A = m.A - m.E;
		break;
	case 0b11000101: //0xC5
		m.A = m.A - m.F;
		break;
	case 0b11000110: //0xC6
		m.A = m.A - m.G;
		break;
	case 0b11000111: //0xC7
		m.A = m.A - m.H;
		break;
	case 0b11001000: //0xC8
		m.B = m.B - m.A;
		break;
	case 0b11001001: //0xC9
		m.B = (m.B >> 1) | (m.B << 31);
		break;
	case 0b11001010: //0xCA
		m.B = m.B - m.C;
		break;
	case 0b11001011: //0xCB
		m.B = m.B - m.D;
		break;
	case 0b11001100: //0xCC
		m.B = m.B - m.E;
		break;
	case 0b11001101: //0xCD
		m.B = m.B - m.F;
		break;
	case 0b11001110: //0xCE
		m.B = m.B - m.G;
		break;
	case 0b11001111: //0xCF
		m.B = m.B - m.H;
		break;
	case 0b11010000: //0xD0
		m.C = m.C - m.A;
		break;
	case 0b11010001: //0xD1
		m.C = m.C - m.B;
		break;
	case 0b11010010: //0xD2
		m.C = (m.C >> 1) | (m.C << 31);
		break;
	case 0b11010011: //0xD3
		m.C = m.C - m.D;
		break;
	case 0b11010100: //0xD4
		m.C = m.C - m.E;
		break;
	case 0b11010101: //0xD5
		m.C = m.C - m.F;
		break;
	case 0b11010110: //0xD6
		m.C = m.C - m.G;
		break;
	case 0b11010111: //0xD7
		m.C = m.C - m.H;
		break;
	case 0b11011000: //0xD8
		m.D = m.D - m.A;
		break;
	case 0b11011001: //0xD9
		m.D = m.D - m.B;
		break;
	case 0b11011010: //0xDA
		m.D = m.D - m.C;
		break;
	case 0b11011011: //0xDB
		m.D = (m.D >> 1) | (m.D << 31);
		break;
	case 0b11011100: //0xDC
		m.D = m.D - m.E;
		break;
	case 0b11011101: //0xDD
		m.D = m.D - m.F;
		break;
	case 0b11011110: //0xDE
		m.D = m.D - m.G;
		break;
	case 0b11011111: //0xDF
		m.D = m.D - m.H;
		break;
	case 0b11100000: //0xE0
		m.E = m.E - m.A;
		break;
	case 0b11100001: //0xE1
		m.E = m.E - m.B;
		break;
	case 0b11100010: //0xE2
		m.E = m.E - m.C;
		break;
	case 0b11100011: //0xE3
		m.E = m.E - m.D;
		break;
	case 0b11100100: //0xE4
		m.E = (m.E >> 1) | (m.E << 31);
		break;
	case 0b11100101: //0xE5
		m.E = m.E - m.F;
		break;
	case 0b11100110: //0xE6
		m.E = m.E - m.G;
		break;
	case 0b11100111: //0xE7
		m.E = m.E - m.H;
		break;
	case 0b11101000: //0xE8
		m.F = m.F - m.A;
		break;
	case 0b11101001: //0xE9
		m.F = m.F - m.B;
		break;
	case 0b11101010: //0xEA
		m.F = m.F - m.C;
		break;
	case 0b11101011: //0xEB
		m.F = m.F - m.D;
		break;
	case 0b11101100: //0xEC
		m.F = m.F - m.E;
		break;
	case 0b11101101: //0xED
		m.F = (m.F >> 1) | (m.F << 31);
		break;
	case 0b11101110: //0xEE
		m.F = m.F - m.G;
		break;
	case 0b11101111: //0xEF
		m.F = m.F - m.H;
		break;
	case 0b11110000: //0xF0
		m.G = m.G - m.A;
		break;
	case 0b11110001: //0xF1
		m.G = m.G - m.B;
		break;
	case 0b11110010: //0xF2
		m.G = m.G - m.C;
		break;
	case 0b11110011: //0xF3
		m.G = m.G - m.D;
		break;
	case 0b11110100: //0xF4
		m.G = m.G - m.E;
		break;
	case 0b11110101: //0xF5
		m.G = m.G - m.F;
		break;
	case 0b11110110: //0xF6
		m.G = (m.G >> 1) | (m.G << 31);
		break;
	case 0b11110111: //0xF7
		m.G = m.G - m.H;
		break;
	case 0b11111000: //0xF8
		m.H = m.H - m.A;
		break;
	case 0b11111001: //0xF9
		m.H = m.H - m.B;
		break;
	case 0b11111010: //0xFA
		m.H = m.H - m.C;
		break;
	case 0b11111011: //0xFB
		m.H = m.H - m.D;
		break;
	case 0b11111100: //0xFC
		m.H = m.H - m.E;
		break;
	case 0b11111101: //0xFD
		m.H = m.H - m.F;
		break;
	case 0b11111110: //0xFE
		m.H = m.H - m.G;
		break;
	case 0b11111111: //0xFF
		m.H = (m.H >> 1) | (m.H << 31);
		break;
	}
}

__device__ void executebackward(Machine& m, unsigned int b_opcode) {
	b_opcode %= 256;
	if (b_opcode & 0b10000000)
		if (b_opcode & 0b01000000)execute(m, b_opcode - 128);
		else if (((b_opcode & 0b00111000) >> 3) == (b_opcode & 0b00000111))execute(m, b_opcode - 128);
		else execute(m, b_opcode);
	else if (b_opcode & 0b01000000)execute(m, b_opcode + 128);
	else if (((b_opcode & 0b00111000) >> 3) == (b_opcode & 0b00000111))execute(m, b_opcode + 128);
	else execute(m, b_opcode);
}
__device__ void stepforward(Machine& m) {
	m.ops_tape[0][m.program_counter] = m.buffer[0][m.A % length];
	m.reg_tape[0][0][m.program_counter] = m.A;
	m.reg_tape[0][1][m.program_counter] = m.B;
	m.reg_tape[0][2][m.program_counter] = m.C;
	m.reg_tape[0][3][m.program_counter] = m.D;
	m.reg_tape[0][4][m.program_counter] = m.E;
	m.reg_tape[0][5][m.program_counter] = m.F;
	m.reg_tape[0][6][m.program_counter] = m.G;
	m.reg_tape[0][7][m.program_counter] = m.H;
	execute(m, m.ops_tape[0][m.program_counter]);
	m.ops_tape[1][m.program_counter] = m.buffer[1][m.B % length];
	m.reg_tape[1][0][m.program_counter] = m.A;
	m.reg_tape[1][1][m.program_counter] = m.B;
	m.reg_tape[1][2][m.program_counter] = m.C;
	m.reg_tape[1][3][m.program_counter] = m.D;
	m.reg_tape[1][4][m.program_counter] = m.E;
	m.reg_tape[1][5][m.program_counter] = m.F;
	m.reg_tape[1][6][m.program_counter] = m.G;
	m.reg_tape[1][7][m.program_counter] = m.H;
	execute(m, m.ops_tape[1][m.program_counter]);
	m.program_counter++; m.program_counter %= tape_length;
}
__device__ void stepbackward(Machine& m) {
	if (m.program_counter == 0)
		m.program_counter = tape_length;
	m.program_counter--;
	executebackward(m, m.ops_tape[1][m.program_counter]);
	m.A = m.reg_tape[1][0][m.program_counter];
	m.B = m.reg_tape[1][1][m.program_counter];
	m.C = m.reg_tape[1][2][m.program_counter];
	m.D = m.reg_tape[1][3][m.program_counter];
	m.E = m.reg_tape[1][4][m.program_counter];
	m.F = m.reg_tape[1][5][m.program_counter];
	m.G = m.reg_tape[1][6][m.program_counter];
	m.H = m.reg_tape[1][7][m.program_counter];
	executebackward(m, m.ops_tape[0][m.program_counter]);
	m.A = m.reg_tape[0][0][m.program_counter];
	m.B = m.reg_tape[0][1][m.program_counter];
	m.C = m.reg_tape[0][2][m.program_counter];
	m.D = m.reg_tape[0][3][m.program_counter];
	m.E = m.reg_tape[0][4][m.program_counter];
	m.F = m.reg_tape[0][5][m.program_counter];
	m.G = m.reg_tape[0][6][m.program_counter];
	m.H = m.reg_tape[0][7][m.program_counter];
}

__global__ void kernel(unsigned int seed)
{
	struct Machine *box = (Machine*)malloc(sizeof(struct Machine));
	if (box == NULL) { printf("Couldn't allocate machine!\n");return; }
	unsigned int count=0;
	initialize(*box, seed);
	auto start = std::chrono::steady_clock::now();
	for(int i = 0; i < 10000000; i++)
	{
		stepforward(*box);
		/*printf("%08X %08X %08X %08X %08X %08X %08X %08X || %08X\n",
			box.A, box.B, box.C, box.D,
			box.E, box.F, box.G, box.H, count);count++;*/
		/*printf("%08X %08X %08X %08X %08X %08X %08X %08X\n",
			box.buffer[0][box.A%length], box.buffer[1][box.B% length], box.buffer[2][box.C % length], box.buffer[3][box.D % length],
			box.buffer[4][box.E % length], box.buffer[5][box.F % length], box.buffer[6][box.G % length], box.buffer[7][box.H % length]);*/
	}
	auto end = std::chrono::steady_clock::now();
	double seconds = std::chrono::duration<double>(end - start).count();
	printf("%.2f steps/sec\n", 10000000.0 / seconds);
	free(box);


}

int main()
{
#ifdef __CUDACC__
	kernel << <1, 256 >> > (0);
#else
	kernel(1);
#endif
	return 0;
}
