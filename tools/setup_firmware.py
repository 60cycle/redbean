#!/usr/bin/env python3
"""Makes every firmware-derived file the sim tools and notes use, from your own update file.

usage: tools/setup_firmware.py (PODxt_3_01.xtf | BODxt_01_04.xtf)

The update file comes from Line 6 (Line 6 Monkey downloads it); it is never part of this repository, and
neither is anything below, which is all derived from it and gitignored:
  firmware/extracted/20_data.raw   the flash image (the sim tools load it)
  re/host8051.bin                  the 8051 host program
  re/host8051.asm                  its disassembly (tools/dis8051.py)
"""
import os, struct, subprocess, sys, zlib

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PODXT_SIZE = 0x100000
BASS_SIZE = 0x80000
PODXT_MCU_CODE = 0x20008	# 8-byte header, then 64 KB of plain 8051 code
BASS_MCU_CODE = 0x20009		# 9-byte header, then XORed 8051 code up to 0x30000


def bass_key():
	"""BASS_KEY from the environment or the repository's ignored .env file."""
	value = os.environ.get('BASS_KEY', '')
	if not value:
		try:
			with open(os.path.join(ROOT, '.env')) as f:
				for line in f:
					key, sep, val = line.strip().partition('=')
					if sep and key == 'BASS_KEY':
						value = val.strip().strip('"\'')
						break
		except OSError:
			pass
	try:
		key = bytes.fromhex(value)
	except ValueError:
		key = b''
	if len(key) != 256:
		sys.exit('Bass PODxt support needs BASS_KEY (64 hex bytes) in .env or the environment')
	return key


def flash_image(xtf):
	"""The update file is an IFF FORM; one of its chunks is the zlib-packed flash image."""
	if xtf[:4] != b'FORM':
		sys.exit('That is not a firmware update file (.xtf)')
	end = 8 + struct.unpack('>I', xtf[4:8])[0]
	p = 12
	while p + 8 <= min(end, len(xtf)):
		ln = struct.unpack('>I', xtf[p + 4:p + 8])[0]
		data = xtf[p + 8:p + 8 + ln]
		if data[:1] == b'\x78':
			try:
				flash = zlib.decompress(data)
			except zlib.error:
				flash = b''
			if len(flash) in (PODXT_SIZE, BASS_SIZE):
				return flash
		p += 8 + ln + (ln & 1)
	sys.exit('This update file holds no known flash image')


def check(flash):
	"""Return 'podxt' or 'bass'; exit if the image is neither PODxt 3.01 nor Bass PODxt 1.04."""
	be32 = lambda a: struct.unpack('>I', flash[a:a + 4])[0]
	if len(flash) == PODXT_SIZE and be32(0x10000) == 0x5F10 and be32(0x10004) == 0x10CD11D0:
		return 'podxt'
	if len(flash) == BASS_SIZE and be32(0x10000) == 0x5BDF and be32(0x10004) == 0x102E5C16:
		return 'bass'
	sys.exit('This flash image is not PODxt 3.01 or Bass PODxt 1.04 firmware (only these versions are known to run)')


def host_code(flash, kind):
	if kind == 'podxt':
		return flash[PODXT_MCU_CODE:PODXT_MCU_CODE + 0x10000]
	key = bass_key()
	code = bytearray(b'\xff' * 0x10000)
	for i in range(0x10000 - 9):
		code[i] = flash[BASS_MCU_CODE + i] ^ key[i & 255]
	return bytes(code)


def write(rel, data):
	path = os.path.join(ROOT, rel)
	os.makedirs(os.path.dirname(path), exist_ok=True)
	with open(path, 'wb') as f:
		f.write(data)
	print(f'{rel}  ({len(data)} bytes)')


def main():
	if len(sys.argv) != 2:
		sys.exit(__doc__)
	with open(sys.argv[1], 'rb') as f:
		flash = flash_image(f.read())
	kind = check(flash)
	write('firmware/extracted/20_data.raw', flash)
	write('re/host8051.bin', host_code(flash, kind))
	asm = subprocess.run([sys.executable, os.path.join(ROOT, 'tools', 'dis8051.py'), os.path.join(ROOT, 're', 'host8051.bin')],
		check=True, capture_output=True).stdout
	write('re/host8051.asm', asm)


if __name__ == '__main__':
	main()
