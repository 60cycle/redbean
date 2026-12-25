#pragma once
// The flash image the sim tools run, made from your own update file by tools/setup_firmware.py (never in the repository).
#include "firmware.h"
#include <cstdio>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <vector>

constexpr const char* kFlashFile = "../firmware/extracted/20_data.raw";

inline std::vector<uint8_t> readFlash(const char* _path = kFlashFile)
{
	std::ifstream f(_path, std::ios::binary);
	std::vector<uint8_t> flash{std::istreambuf_iterator<char>(f), {}};
	if (!fw::isPodxt(flash) && !fw::isBass(flash))
	{
		fprintf(stderr, "%s: no PODxt 3.01 or Bass PODxt 1.04 flash image. Run tools/setup_firmware.py <your .xtf> first\n", _path);
		exit(1);
	}
	return flash;
}

// the 8051 host program: 64 KB after the header at flash 0x20000 (as in podmachine.cpp)
inline std::vector<uint8_t> mcuCode(const std::vector<uint8_t>& _flash)
{
	return fw::mcuCode(_flash);
}
