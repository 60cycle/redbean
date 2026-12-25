// The two flash images Redbean knows: PODxt 3.01 (1 MB) and Bass PODxt 1.04 (512 KB).
// Both hold the SHARC kernel at 0x10000 and the 8051 host at 0x20000. PODxt 3.01's host is plain; Bass
// PODxt 1.04's is XORed with a 256-byte key, starting right after its 9-byte header at 0x20009.
// The key is local Line 6 material: keep it in the ignored .env file (BASS_KEY=...) or the environment.
#pragma once
#include <cctype>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace fw
{
	inline constexpr size_t kPodxtFlash = 0x100000;
	inline constexpr size_t kBassFlash = 0x80000;
	inline constexpr size_t kMcuCode = 0x10000;

	inline uint32_t be32(const std::vector<uint8_t>& _b, size_t _o)
	{
		return uint32_t(_b[_o]) << 24 | uint32_t(_b[_o + 1]) << 16 | uint32_t(_b[_o + 2]) << 8 | _b[_o + 3];
	}

	inline bool isPodxt(const std::vector<uint8_t>& _f)
	{
		return _f.size() == kPodxtFlash && be32(_f, 0x10000) == 0x5F10 && be32(_f, 0x10004) == 0x10CD11D0;
	}

	inline bool isBass(const std::vector<uint8_t>& _f)
	{
		return _f.size() == kBassFlash && be32(_f, 0x10000) == 0x5BDF && be32(_f, 0x10004) == 0x102E5C16;
	}

	// BASS_KEY from the environment, the build (plugin), or the nearest .env file up from the working directory
	inline std::string bassKeyHex()
	{
		if (const char* e = std::getenv("BASS_KEY"); e && *e) return e;
#ifdef REDBEAN_BASS_KEY
		return REDBEAN_BASS_KEY;
#endif
		std::error_code ec;
		std::filesystem::path dir = std::filesystem::current_path(ec);
		while (!ec && !dir.empty())
		{
			std::ifstream f(dir / ".env");
			if (f)
			{
				std::string line;
				while (std::getline(f, line))
				{
					if (!line.empty() && line.back() == '\r') line.pop_back();
					const size_t eq = line.find('=');
					if (eq == std::string::npos || line.substr(0, eq) != "BASS_KEY") continue;
					std::string v = line.substr(eq + 1);
					auto edge = [](char c) { return c == ' ' || c == '\t' || c == '"' || c == '\''; };
					while (!v.empty() && edge(v.front())) v.erase(v.begin());
					while (!v.empty() && edge(v.back())) v.pop_back();
					return v;
				}
			}
			const std::filesystem::path parent = dir.parent_path();
			if (parent == dir) break;
			dir = parent;
		}
		return {};
	}

	inline std::vector<uint8_t> bassKey()
	{
		const std::string h = bassKeyHex();
		std::vector<uint8_t> k;
		for (size_t i = 0; i + 1 < h.size(); i += 2)
		{
			if (!std::isxdigit(static_cast<unsigned char>(h[i])) || !std::isxdigit(static_cast<unsigned char>(h[i + 1]))) return {};
			k.push_back(static_cast<uint8_t>(std::stoul(h.substr(i, 2), nullptr, 16)));
		}
		return k.size() == 256 ? k : std::vector<uint8_t>{};
	}

	// the 8051 program, padded to the CPU's 64 KB code space
	inline std::vector<uint8_t> mcuCode(const std::vector<uint8_t>& _f)
	{
		if (isPodxt(_f)) return {_f.begin() + 0x20008, _f.begin() + 0x30008};
		if (isBass(_f))
		{
			const auto key = bassKey();
			if (key.size() != 256) return {};
			std::vector<uint8_t> code(kMcuCode, 0xff);
			for (size_t i = 0; i < kMcuCode - 9; ++i) code[i] = _f[0x20009 + i] ^ key[i & 255];
			return code;
		}
		return {};
	}
}
