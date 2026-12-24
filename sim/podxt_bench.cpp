// Oracle and benchmark for the emulated unit: fixed inputs, MIDI and panel events through PodMachine, as the plugin
// runs it. Everything the unit puts out is hashed, so a change to the emulator can be checked to leave it
// bit-identical, and the frames are timed. See re/PERF-LOG.md.
//
//   podxt_bench oracle [quick|full] [ftz|default]   hashes of the sessions (default: quick, both float modes)
//   podxt_bench diff [every] [line] [seconds] [ftz] [poison|panel]   the DSP's fast paths against its plain
//                                                    interpreter: a session run both ways must hash the same.
//                                                    every > 0: an interrupt line (default 29) changes at every Nth
//                                                    write to internal memory. poison: denormals, infinities and NaNs
//                                                    appear in the speaker filters' memory, which the fast paths leave
//                                                    to the interpreter. panel: the oracle's panel session (knobs,
//                                                    models, tuner, a save) and not the three presets
//   podxt_bench bench [reps] [seconds] [ftz|default] [alone] [csv]   time per frame on the benchmark presets, while
//                                                    the program changes and while a tone is saved to the flash
//   podxt_bench survey [ftz|default]                 cost of every preset
//   podxt_bench hist <preset> [seconds]              where the DSP executes: instruction counts by address
//   podxt_bench play <preset> [seconds]              one preset, for a profiler
//   podxt_bench boot [reps]                          time to load and boot the unit, and its memory
//
// Float modes: "default" is how the tools in sim/ run. "ftz" is how the plugin runs: the unit boots on a thread with
// the default mode and then runs on the audio thread with flush-to-zero and denormals-are-zero set (JUCE's
// ScopedNoDenormals). The emulated float results differ between the two where denormals occur, so both are checked.
#include "flashfile.h"
#include "podmachine.h"
#include "sharc/sharcinternal.ipp"
#include <algorithm>
#include <array>
#include <chrono>
#include <cinttypes>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <memory>
#include <string>
#include <vector>

#if defined(__x86_64__) || defined(_M_X64)
#include <xmmintrin.h>
static void setFlushToZero(bool _on) { const unsigned c = _mm_getcsr(); _mm_setcsr(_on ? (c | 0x8040u) : (c & ~0x8040u)); }
#elif defined(__aarch64__) && !defined(_MSC_VER)
static void setFlushToZero(bool _on)
{
	uint64_t c;
	__asm__ __volatile__("mrs %0, fpcr" : "=r"(c));
	c = _on ? (c | (1ull << 24)) : (c & ~(1ull << 24));
	__asm__ __volatile__("msr fpcr, %0" : : "r"(c));
}
#else
static void setFlushToZero(bool) {}
#endif

#if defined(__linux__)
#include <linux/perf_event.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/syscall.h>
#include <unistd.h>
// User-mode cycles and instructions of this thread: far less noisy than wall time on a machine that does other
// things. Read without a system call where the kernel allows it (rdpmc), so they can be taken every few frames.
struct Counters
{
	int fd[2] = {-1, -1};
	perf_event_mmap_page* page[2] = {nullptr, nullptr};
	Counters()
	{
		static constexpr uint64_t cfg[2] = {PERF_COUNT_HW_CPU_CYCLES, PERF_COUNT_HW_INSTRUCTIONS};
		for (int i = 0; i < 2; ++i)
		{
			perf_event_attr a{};
			a.type = PERF_TYPE_HARDWARE;
			a.size = sizeof a;
			a.config = cfg[i];
			a.exclude_kernel = 1;
			a.exclude_hv = 1;
			fd[i] = int(syscall(SYS_perf_event_open, &a, 0, -1, -1, 0));
			if (fd[i] < 0) continue;
			void* m = mmap(nullptr, size_t(sysconf(_SC_PAGESIZE)), PROT_READ, MAP_SHARED, fd[i], 0);
			if (m != MAP_FAILED) page[i] = static_cast<perf_event_mmap_page*>(m);
		}
	}
	~Counters() { for (int f : fd) if (f >= 0) close(f); }
	bool ok() const { return fd[0] >= 0 && fd[1] >= 0; }
	uint64_t get(int _i) const
	{
		if (fd[_i] < 0) return 0;
#if defined(__x86_64__)
		if (const perf_event_mmap_page* pc = page[_i])
			for (;;)
			{
				const uint32_t seq = pc->lock;
				__asm__ __volatile__("" ::: "memory");
				const uint32_t idx = pc->index;
				uint64_t count = uint64_t(pc->offset);
				if (!pc->cap_user_rdpmc || idx == 0) break;
				int64_t pmc = int64_t(__builtin_ia32_rdpmc(int(idx - 1)));
				pmc <<= 64 - pc->pmc_width;
				pmc >>= 64 - pc->pmc_width;
				count += uint64_t(pmc);
				__asm__ __volatile__("" ::: "memory");
				if (pc->lock == seq) return count;
			}
#endif
		uint64_t v = 0;
		return read(fd[_i], &v, 8) == 8 ? v : 0;
	}
	uint64_t cycles() const { return get(0); }
	uint64_t instructions() const { return get(1); }
};
static long peakRssKb() { rusage u{}; getrusage(RUSAGE_SELF, &u); return u.ru_maxrss; }
// Core scheduling: nothing else runs on this core's other hardware thread while this process runs on one, which
// takes most of the noise out of the timings on a machine that is busy with other things. Needs no privileges.
static bool keepCoreToItself() { return prctl(62 /* PR_SCHED_CORE */, 1 /* CREATE */, 0, 0 /* this thread */, 0) == 0; }
#else
struct Counters { bool ok() const { return false; } uint64_t cycles() const { return 0; } uint64_t instructions() const { return 0; } };
static long peakRssKb() { return 0; }
static bool keepCoreToItself() { return false; }
#endif

namespace
{
	using Clock = std::chrono::steady_clock;
	uint64_t nowNs() { return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(Clock::now().time_since_epoch()).count()); }

	constexpr double kRate = PodMachine::kRate;
	constexpr uint64_t kBootFrames = uint64_t(3.2 * kRate);	// as the plugin boots the unit before it plays
	uint64_t frames(double _seconds) { return uint64_t(_seconds * kRate); }

	// FNV-1a, 64 bits
	struct Hash
	{
		uint64_t h = 0xcbf29ce484222325ull;
		void bytes(const void* _p, size_t _n)
		{
			const auto* p = static_cast<const uint8_t*>(_p);
			for (size_t i = 0; i < _n; ++i) { h ^= p[i]; h *= 0x100000001b3ull; }
		}
		template <class T> void pod(const T& _v) { bytes(&_v, sizeof _v); }
	};

	// A plucked string (Karplus-Strong) in integer arithmetic: the same samples from every compiler on every CPU
	struct Guitar
	{
		std::array<int32_t, 512> ks{};
		int len = 0, pos = 0;
		uint32_t rng = 0x2545F491u;
		void pluck(int _period, int _level)	// _level: peak, 32768 = full scale
		{
			len = std::min(_period, int(ks.size()));
			pos = 0;
			for (int i = 0; i < len; ++i)
			{
				rng = rng * 1664525u + 1013904223u;
				ks[size_t(i)] = (int32_t(rng >> 16) - 32768) * _level / 32768;
			}
		}
		float next()
		{
			if (len == 0) return 0.0f;
			const int n = pos + 1 == len ? 0 : pos + 1;
			const int32_t x = ks[size_t(pos)];
			ks[size_t(pos)] = ((x + ks[size_t(n)]) * 16318) >> 15;	// the average of two, times 0.996
			pos = n;
			return float(x) * (1.0f / 32768.0f);
		}
	};

	// One unit and what goes into it. Events are applied at their frame; the input is a new pluck every _pluckEvery.
	struct Session
	{
		std::unique_ptr<PodMachine> m = std::make_unique<PodMachine>();
		Guitar guitar;
		uint64_t frame = 0;
		int note = 0;
		uint64_t pluckEvery = frames(0.5), nextPluck = ~0ull;
		int level = 9830;	// 0.3 of full scale
		bool ftz = false;
		Hash audio, events, state;
		bool hashEvents = false, showSteps = false;
		uint32_t lcdSeen = 0;
		std::multimap<uint64_t, std::function<void()>> script;

		explicit Session(const std::vector<uint8_t>& _flash, bool _ftz, bool _hashEvents) : ftz(_ftz), hashEvents(_hashEvents)
		{
			setFlushToZero(false);
			if (!m->load(_flash)) { fprintf(stderr, "load: %s\n", m->error().c_str()); exit(1); }
			if (hashEvents)
			{
				// the bytes on the link between the two processors and on MIDI out, with the frame they came in
				m->onHostByte = [this](uint8_t _b) { events.pod(frame); events.pod(uint8_t(1)); events.pod(_b); };
				m->onDspByte = [this](uint8_t _b) { events.pod(frame); events.pod(uint8_t(2)); events.pod(_b); };
				m->onMidiOut = [this](uint8_t _b) { events.pod(frame); events.pod(uint8_t(3)); events.pod(_b); };
				m->onTone = [this](const uint8_t* _t) { events.pod(frame); events.pod(uint8_t(4)); events.bytes(_t, PodMachine::kToneBytes); };
			}
		}
		~Session() { setFlushToZero(false); }

		void boot()
		{
			float l, r;
			for (uint64_t i = 0; i < kBootFrames; ++i) { m->frame(0.0f, 0.0f, l, r); audio.pod(l); audio.pod(r); ++frame; afterFrame(); }
			setFlushToZero(ftz);
		}
		void at(double _seconds, std::function<void()> _f) { script.emplace(frame + frames(_seconds), std::move(_f)); }
		void midi(std::initializer_list<uint8_t> _b) { m->midiMessage(_b.begin(), _b.size()); }
		void cc(int _cc, int _v) { midi({0xB0, uint8_t(_cc), uint8_t(_v)}); }
		void program(int _p) { midi({0xC0, uint8_t(_p)}); }
		void press(double _seconds, int _button, double _hold = 0.15)
		{
			at(_seconds, [this, _button] { m->setButton(_button, true); });
			at(_seconds + _hold, [this, _button] { m->setButton(_button, false); });
		}
		void plucks(bool _on) { nextPluck = _on ? frame : ~0ull; if (!_on) guitar.len = 0; }

		float input()
		{
			static constexpr int period[8] = {474, 355, 266, 199, 158, 118, 355, 474};	// E2 A2 D3 G3 B3 E4 A2 E2
			if (frame == nextPluck)
			{
				// every fourth pluck at full scale, to reach what clips
				guitar.pluck(period[note & 7], (note & 3) == 3 ? 32767 : level);
				++note;
				nextPluck += pluckEvery;
			}
			return guitar.next();
		}
		void afterFrame()
		{
			if (!hashEvents) return;
			if (m->lcdSerial() != lcdSeen)
			{
				lcdSeen = m->lcdSerial();
				events.pod(frame); events.pod(uint8_t(5)); events.bytes(m->lcd().data(), m->lcd().size());
			}
			if ((frame & 0x1fff) == 0) { events.pod(frame); events.pod(uint8_t(6)); events.pod(m->ledLatch()); events.pod(m->flashSerial()); core(events); }
		}
		void events_due()
		{
			while (!script.empty() && script.begin()->first <= frame)
			{
				auto f = std::move(script.begin()->second);
				script.erase(script.begin());
				f();
			}
		}
		// _n frames, hashed
		void run(uint64_t _n)
		{
			float l, r;
			for (uint64_t i = 0; i < _n; ++i)
			{
				events_due();
				m->frame(input(), 0.0f, l, r);
				audio.pod(l); audio.pod(r);
				++frame;
				afterFrame();
			}
		}
		void runSeconds(double _s) { run(frames(_s)); }

		// the processors' registers and the DSP's internal memory
		void core(Hash& _h)
		{
			auto& cpu = m->dsp().cpu;
			const auto& c = *cpu.state();
			for (int i = 0; i < 16; ++i) { _h.pod(c.r[i].r); _h.pod(c.reg_alt[i].r); }
			_h.pod(c.mrf); _h.pod(c.mrb);
			_h.pod(c.pcstack); _h.pod(c.lcstack); _h.pod(c.lastack); _h.pod(c.lstkp);
			_h.pod(c.faddr); _h.pod(c.daddr); _h.pod(c.nfaddr); _h.pod(c.pcstk); _h.pod(c.pcstkp);
			_h.pod(c.laddr.addr); _h.pod(c.laddr.code); _h.pod(c.laddr.loop_type); _h.pod(c.curlcntr); _h.pod(c.lcntr);
			_h.pod(c.dag1); _h.pod(c.dag2); _h.pod(c.dag1_alt); _h.pod(c.dag2_alt);
			_h.pod(c.mode1); _h.pod(c.mode2); _h.pod(c.astat); _h.pod(c.stky); _h.pod(c.irptl); _h.pod(c.imask); _h.pod(c.imaskp);
			_h.pod(c.ustat1); _h.pod(c.ustat2); _h.pod(c.flag);
			for (const auto& s : c.status_stack) { _h.pod(s.mode1); _h.pod(s.astat); }
			_h.pod(c.status_stkp); _h.pod(c.px); _h.pod(c.idle); _h.pod(c.irq_pending); _h.pod(c.interrupt_active);
			_h.pod(c.delay_slot1); _h.pod(c.delay_slot2); _h.pod(c.systemreg_latency_cycles);
			_h.pod(c.astat_old); _h.pod(c.astat_old_old); _h.pod(c.astat_old_old_old);
			_h.pod(cpu.blk); _h.pod(cpu.iop);
			for (uint32_t a = 0x8000; a < 0xA000; ++a) _h.pod(cpu.pm_peek(a));
			auto& mcu = *m->mcu();
			_h.pod(mcu.pc()); _h.pod(mcu.cycles());
			for (int a = 0; a < 256; ++a) _h.pod(mcu.iram(uint8_t(a)));
			for (int a = 0x80; a < 0x100; ++a) { _h.pod(mcu.sfrValue(uint8_t(a))); _h.pod(mcu.altSfr(uint8_t(a))); }
		}
		// ... and all the rest: external memory, the flash, the 8051's RAM, the LCD
		uint64_t finalState()
		{
			core(state);
			state.bytes(m->dsp().sdram.data(), m->dsp().sdram.size() * sizeof(uint32_t));
			state.bytes(m->flash().data(), m->flash().size());
			state.bytes(m->mcu()->xram().data(), m->mcu()->xram().size());
			state.bytes(m->lcd().data(), m->lcd().size());
			state.pod(m->lcdSerial()); state.pod(m->ledLatch()); state.pod(m->flashSerial()); state.pod(m->frames());
			return state.h;
		}
		void report(const char* _name)
		{
			const uint64_t st = finalState();
			printf("%-10s %-7s frames %8" PRIu64 "  audio %016" PRIx64 "  events %016" PRIx64 "  state %016" PRIx64 "  fault '%s'\n",
				_name, ftz ? "ftz" : "default", frame, audio.h, events.h, st, m->fault().c_str());
			fflush(stdout);
		}
		// for writing a session: what the unit shows at this point
		void step(const char* _what)
		{
			if (!showSteps) return;
			printf("--- %s: %.2f s, flash serial %u, leds %02x\n", _what, double(frame) / kRate, m->flashSerial(), m->ledLatch());
			printLcd();
		}
		void printLcd() const
		{
			for (int y = 0; y < 32; ++y)
			{
				for (int x = 0; x < 122; ++x)
					putchar(m->lcd()[size_t((x / 61) * 244 + (y / 8) * 61 + x % 61)] >> (y % 8) & 1 ? '#' : ' ');
				putchar('\n');
			}
		}
	};

	// ---------------------------------------------------------------------------------------------------------------
	// The oracle's sessions

	// presets, a few seconds of playing on each
	void sessionTour(Session& _s, const std::vector<int>& _presets, double _each)
	{
		_s.boot();
		_s.plucks(true);
		for (const int p : _presets)
		{
			_s.program(p);
			_s.runSeconds(_each * 0.8);
			_s.plucks(false);			// ... and its tail into silence
			_s.runSeconds(_each * 0.2);
			_s.plucks(true);
		}
	}

	// the amp knobs, the effect switches, the panel's buttons and encoders, the tuner, tap tempo, a save
	void sessionPanel(Session& _s)
	{
		_s.boot();
		_s.plucks(true);
		_s.program(5);
		_s.runSeconds(1.5);
		_s.step("preset 5");
		// the amp knobs, swept while playing
		static constexpr int knobs[] = {13, 14, 15, 16, 21, 17, 18};
		for (int step = 0; step < 16; ++step)
		{
			for (const int k : knobs) _s.cc(k, (step * 37 + k * 11) & 127);
			_s.runSeconds(0.25);
		}
		// effects on and off, the wah and the volume pedal
		static constexpr int switches[] = {22, 25, 26, 28, 36, 43, 50, 63};
		for (const int v : {127, 0, 127})
			for (const int sw : switches) { _s.cc(sw, v); _s.runSeconds(0.3); }
		for (int v = 0; v < 128; v += 9) { _s.cc(4, v); _s.cc(7, 127 - v / 2); _s.runSeconds(0.1); }
		_s.cc(7, 127);
		_s.step("knobs and switches");
		for (int t = 0; t < 5; ++t) { _s.cc(64, 127); _s.runSeconds(0.31); }	// tap tempo
		// amp, cab and effect models by their controllers
		for (int v = 0; v < 40; v += 7) { _s.cc(12, v); _s.runSeconds(0.6); }
		for (int v = 0; v < 24; v += 5) { _s.cc(71, v); _s.runSeconds(0.4); }
		for (const int c : {75, 58, 88, 37})
			for (int v = 0; v < 15; v += 4) { _s.cc(c, v); _s.runSeconds(0.4); }
		_s.step("models");
		// the panel: the tuner, the edit pages, the encoders, the effect buttons
		_s.press(0.0, PodMachine::Tuner);
		_s.runSeconds(2.0);
		_s.step("tuner");
		_s.press(0.0, PodMachine::Tuner);
		_s.runSeconds(0.5);
		_s.step("tuner off");
		for (const int b : {PodMachine::Edit, PodMachine::Soft1, PodMachine::Soft2, PodMachine::Soft3, PodMachine::Soft4,
				PodMachine::Comp, PodMachine::Stomp, PodMachine::Mod, PodMachine::Delay, PodMachine::Cab, PodMachine::Tap})
		{
			_s.press(0.0, b);
			_s.runSeconds(0.4);
			_s.step("button");
		}
		for (int e = 0; e < 4; ++e)
		{
			_s.m->turnEncoder(e, 3);
			_s.runSeconds(0.6);
			_s.m->turnEncoder(e, -2);
			_s.runSeconds(0.5);
			_s.step("encoder");
		}
		// save the tone where it is: SAVE, then SAVE again to confirm (the flash is programmed and erased)
		_s.press(0.0, PodMachine::Save);
		_s.runSeconds(1.0);
		_s.step("save");
		_s.press(0.0, PodMachine::Save);
		_s.runSeconds(4.0);
		_s.step("save again");
		_s.runSeconds(6.0);
		_s.step("saved");
		// a tone by SysEx and back, then the edit buffer to the flash as the plugin does when it stops
		_s.m->requestTone();
		_s.runSeconds(0.5);
		_s.plucks(false);
		_s.runSeconds(0.5);
		const bool saved = _s.m->saveEdits();
		_s.events.pod(saved);
		_s.frame = _s.m->frames();
		_s.step(saved ? "edits saved" : "edits NOT saved");
	}

	std::vector<int> allPresets() { std::vector<int> v; for (int p = 0; p < 128; ++p) v.push_back(p); return v; }

	// ---------------------------------------------------------------------------------------------------------------
	// The benchmark: each preset is loaded, left to settle, then timed while it plays. Times are taken every kChunk
	// frames, the DSP's own block: the audio interrupt's work comes once per block, so single frames say little.
	constexpr int kChunk = 16;
	struct Preset { int program; const char* name; };
	// chosen from the survey of the 64 presets (re/PERF-LOG.md): the cheapest, the middle, two dear ones, the dearest
	const Preset kBenchPresets[] = {{6, "p06"}, {0, "p00"}, {17, "p17"}, {43, "p43"}, {5, "p05"}};

	struct Timing
	{
		uint64_t ns = 0, cycles = 0, instr = 0, frames = 0;
		std::vector<uint32_t> chunkNs, chunkCycles;
		uint64_t audioHash = 0;
		void append(const Timing& _t)
		{
			ns += _t.ns; cycles += _t.cycles; instr += _t.instr; frames += _t.frames;
			chunkNs.insert(chunkNs.end(), _t.chunkNs.begin(), _t.chunkNs.end());
			chunkCycles.insert(chunkCycles.end(), _t.chunkCycles.begin(), _t.chunkCycles.end());
			audioHash = _t.audioHash;
		}
	};

	Timing timeFrames(Session& _s, uint64_t _n, const Counters& _counters)
	{
		Timing t;
		_n -= _n % kChunk;
		t.frames = _n;
		t.chunkNs.resize(size_t(_n / kChunk));
		t.chunkCycles.resize(size_t(_n / kChunk));
		const size_t n = size_t(_n);
		std::vector<float> in(n), out(n * 2);
		for (uint64_t i = 0; i < _n; ++i) { in[size_t(i)] = _s.input(); ++_s.frame; }
		PodMachine& m = *_s.m;
		const uint64_t i0 = _counters.instructions(), c0 = _counters.cycles(), t0 = nowNs();
		uint64_t lastNs = t0, lastCycles = c0;
		for (size_t c = 0; c < t.chunkNs.size(); ++c)
		{
			for (size_t i = c * kChunk; i < (c + 1) * kChunk; ++i)
				m.frame(in[i], 0.0f, out[2 * i], out[2 * i + 1]);
			const uint64_t cyc = _counters.cycles(), now = nowNs();
			t.chunkNs[c] = uint32_t(now - lastNs);
			t.chunkCycles[c] = uint32_t(cyc - lastCycles);
			lastNs = now;
			lastCycles = cyc;
		}
		t.ns = lastNs - t0;
		t.cycles = lastCycles - c0;
		t.instr = _counters.instructions() - i0;
		_s.audio.bytes(out.data(), out.size() * sizeof(float));
		t.audioHash = _s.audio.h;
		return t;
	}

	double median(std::vector<double> _v)
	{
		std::sort(_v.begin(), _v.end());
		const size_t n = _v.size();
		return n == 0 ? 0 : n % 2 ? _v[n / 2] : 0.5 * (_v[n / 2 - 1] + _v[n / 2]);
	}

	// Each chunk at its fastest over the repetitions: the work is the same every time, what differs is what else the
	// machine was doing. Their sum is the time the run takes when nothing disturbs it.
	std::vector<uint32_t> fastest(const std::vector<Timing>& _reps, std::vector<uint32_t> Timing::* _what)
	{
		std::vector<uint32_t> best((_reps[0].*_what).size(), ~0u);
		for (const auto& r : _reps)
			for (size_t i = 0; i < best.size(); ++i) best[i] = std::min(best[i], (r.*_what)[i]);
		return best;
	}
	double sum(const std::vector<uint32_t>& _v) { double s = 0; for (const uint32_t v : _v) s += v; return s; }
	// ... and the dearest window of _w chunks
	double worstWindow(const std::vector<uint32_t>& _v, size_t _w)
	{
		uint64_t s = 0, worst = 0;
		for (size_t i = 0; i < _v.size(); ++i)
		{
			s += _v[i];
			if (i >= _w) s -= _v[i - _w];
			if (i + 1 >= _w) worst = std::max(worst, s);
		}
		return double(worst);
	}
}

int main(int argc, char** argv)
{
	const std::string mode = argc > 1 ? argv[1] : "oracle";
	std::vector<std::string> args(argv + std::min(argc, 2), argv + argc);
	auto has = [&](const char* _w) { return std::find(args.begin(), args.end(), _w) != args.end(); };
	auto number = [&](size_t _i, double _default) { size_t k = 0; for (const auto& a : args) if (isdigit(static_cast<unsigned char>(a[0])) && k++ == _i) return atof(a.c_str()); return _default; };
	const char* flashPath = getenv("PODXT_FLASH");
	const auto flash = readFlash(flashPath ? flashPath : kFlashFile);
	std::vector<bool> fpModes;
	if (has("ftz")) fpModes = {true};
	else if (has("default")) fpModes = {false};

	if (mode == "oracle")
	{
		if (fpModes.empty()) fpModes = {false, true};
		const bool full = has("full");
		const bool tour = has("tour") || !has("panel"), panel = has("panel") || !has("tour");
		for (const bool ftz : fpModes)
		{
			if (tour)
			{
				Session s(flash, ftz, true);
				sessionTour(s, full ? allPresets() : std::vector<int>{0, 5, 17, 38, 64, 90, 113, 127}, full ? 1.5 : 2.5);
				s.report(full ? "tour-full" : "tour");
			}
			if (panel)
			{
				Session s(flash, ftz, true);
				s.showSteps = has("steps");
				sessionPanel(s);
				s.report("panel");
			}
		}
		return 0;
	}

	if (mode == "diff")
	{
		// The trace hook turns the predecoded runs off, so the second run is the interpreter instruction by instruction.
		// The firmware never changes an interrupt line in the middle of a run by itself; the writes do it here, to
		// show that a run ends where the plain interpreter would take the interrupt.
		const int every = int(number(0, 0));
		const int line = int(number(1, 29));
		const double each = number(2, 1.0);
		const bool ftz = has("ftz"), poison = has("poison"), panel = has("panel");
		struct Inject { adsp21062_device* cpu = nullptr; unsigned long every = 0, writes = 0, changes = 0; int line = 0; };
		struct Result { uint64_t audio, events, state; unsigned long writes, changes; std::string fault; };
		auto run1 = [&](bool _plain) -> Result
		{
			Inject inj;
			inj.every = static_cast<unsigned long>(every);
			inj.line = line;
			Session s(flash, ftz, true);
			auto& cpu = s.m->dsp().cpu;
			inj.cpu = &cpu;
			if (_plain) cpu.trace = [](uint32_t) {};
			if (every > 0)
			{
				cpu.watch_lo = 0x8000;
				cpu.watch_hi = 0xE000;
				cpu.watch = [&inj](uint32_t, uint32_t, uint32_t)
				{
					if (++inj.writes % inj.every == 0) { ++inj.changes; inj.cpu->set_irq_line(inj.line, (inj.changes & 1) != 0); }
				};
			}
			if (panel)
				sessionPanel(s);
			else if (!poison)
				sessionTour(s, std::vector<int>{5, 0, 17}, each);
			else
			{
				// The firmware's own numbers are all normal ones, so nothing in a session makes a fast path give up on a
				// float. Here some appear where the two speaker filters keep their samples (0xC742 and 0xC59F in this
				// firmware), now and then one that stays (an infinity, a NaN), and in their coefficients (0x9F9C, 0x9F70).
				static constexpr uint32_t mild[6] = {0x00000001, 0x80012345, 0x7f7fffff, 0x00800000, 0x80000000, 0xff7ffff0};
				static constexpr uint32_t harsh[3] = {0x7f800000, 0x7fc00000, 0xffa00001};
				uint32_t k = 0;
				s.boot();
				s.plucks(true);
				for (const int p : {5, 0, 17})
				{
					s.program(p);
					for (uint64_t left = frames(each); left != 0; ++k)
					{
						const uint64_t n = std::min<uint64_t>(left, 97);
						s.run(n);
						left -= n;
						if (k % 64 == 63)
							cpu.dm_poke((k & 64) ? 0x9F9C + (k / 64 * 5) % 0x39 : 0x9F70 + (k / 64 * 7) % 0x24, mild[k / 64 % 2]);
						else
							cpu.dm_poke((k & 1) ? 0xC742 + (k * 7) % 0x38 : 0xC59F + (k * 11) % 0x121, k % 16 == 15 ? harsh[k / 16 % 3] : mild[k % 6]);
					}
				}
			}
			const uint64_t state = s.finalState();
			return {s.audio.h, s.events.h, state, inj.writes, inj.changes, s.m->fault()};
		};
		const Result a = run1(false), b = run1(true);
		printf("fast  : audio %016" PRIx64 " events %016" PRIx64 " state %016" PRIx64 " writes %lu changes %lu fault '%s'\n", a.audio, a.events, a.state, a.writes, a.changes, a.fault.c_str());
		printf("plain : audio %016" PRIx64 " events %016" PRIx64 " state %016" PRIx64 " writes %lu changes %lu fault '%s'\n", b.audio, b.events, b.state, b.writes, b.changes, b.fault.c_str());
		const bool same = a.audio == b.audio && a.events == b.events && a.state == b.state && a.writes == b.writes && a.fault == b.fault;
		printf("%s\n", same ? "DIFF-SAME" : "DIFF-DIFFERENT");
		return same ? 0 : 1;
	}

	if (mode == "bench")
	{
		if (fpModes.empty()) fpModes = {true};
		const int reps = int(number(0, 5));
		const double seconds = number(1, 4.0);
		const size_t np = std::size(kBenchPresets);
		const bool csv = has("csv");	// for tools/bench_ab.py
		// "alone": cleaner cycle counts, but the wall times then include waiting for the core
		if (has("alone") && !keepCoreToItself()) printf("(core scheduling is not available: the other hardware thread of this core is not kept idle)\n");
		std::vector<std::vector<Timing>> t(np + 2);	// per preset, then switching between them, then a save
		const Counters counters;
		if (!csv && !counters.ok()) printf("(no performance counters: cycles and instructions read 0)\n");
		for (int rep = 0; rep < reps; ++rep)
		{
			Session s(flash, fpModes[0], false);
			s.boot();
			s.plucks(true);
			for (size_t p = 0; p < np; ++p)
			{
				s.program(kBenchPresets[p].program);
				s.runSeconds(1.5);
				t[p].push_back(timeFrames(s, frames(seconds), counters));
			}
			// switching: a program change every quarter of a second
			Timing sw;
			for (int k = 0; k < 16; ++k)
			{
				s.program(kBenchPresets[size_t(k) % np].program);
				sw.append(timeFrames(s, frames(0.25), counters));
			}
			t[np].push_back(sw);
			// a save: SAVE, and SAVE again to confirm. The flash is then programmed word by word, which takes seconds.
			s.press(0.0, PodMachine::Save);
			s.runSeconds(1.0);
			s.press(0.0, PodMachine::Save);
			s.runSeconds(0.2);
			t[np + 1].push_back(timeFrames(s, frames(seconds), counters));
		}
		// One line per preset. cyc and ns per frame are of the undisturbed run (each chunk at its fastest over the
		// repetitions); "median" and "spread" are of the repetitions' plain wall times, to show the noise.
		if (!csv)
			printf("%-7s %9s %9s %9s %9s %7s %10s %10s %11s %12s  %s\n", "preset", "ins/frame", "cyc/frame", "ns/frame", "median", "spread", "worst16 us", "worst64 us", "worst64 cyc", "worst512 cyc", "audio");
		double all[3] = {0, 0, 0};
		for (size_t p = 0; p < t.size(); ++p)
		{
			const auto& reps_ = t[p];
			const double fr = double(reps_[0].frames);
			std::vector<double> ns;
			bool same = true;
			for (const auto& r : reps_) { ns.push_back(double(r.ns) / fr); same = same && r.audioHash == reps_[0].audioHash; }
			const double mn = *std::min_element(ns.begin(), ns.end()), mx = *std::max_element(ns.begin(), ns.end());
			const auto bestNs = fastest(reps_, &Timing::chunkNs), bestCyc = fastest(reps_, &Timing::chunkCycles);
			const char* name = p < np ? kBenchPresets[p].name : p == np ? "switch" : "save";
			const double ins = double(reps_[0].instr) / fr, cyc = sum(bestCyc) / fr, nsf = sum(bestNs) / fr;
			if (csv)
				printf("csv,%s,%.1f,%.1f,%.1f,%.1f,%.0f,%.0f,%.0f,%016" PRIx64 ",%d,%.0f\n", name, ins, cyc, nsf, median(ns), worstWindow(bestNs, 1), worstWindow(bestNs, 4), worstWindow(bestCyc, 4), reps_[0].audioHash, int(same),
					worstWindow(bestCyc, 32));
			else
				printf("%-7s %9.0f %9.0f %9.1f %9.1f %6.1f%% %10.1f %10.1f %11.0f %12.0f  %016" PRIx64 "%s\n", name, ins, cyc, nsf, median(ns), 100.0 * (mx - mn) / mn,
					worstWindow(bestNs, 1) / 1000.0, worstWindow(bestNs, 4) / 1000.0, worstWindow(bestCyc, 4), worstWindow(bestCyc, 32), reps_[0].audioHash, same ? "" : "  NOT THE SAME EVERY TIME");
			if (p < np) { all[0] += ins / double(np); all[1] += cyc / double(np); all[2] += nsf / double(np); }
		}
		if (csv) printf("csv,all,%.1f,%.1f,%.1f\n", all[0], all[1], all[2]);
		else printf("%-7s %9.0f %9.0f %9.1f   (mean of the presets)\n", "all", all[0], all[1], all[2]);
		return 0;
	}

	if (mode == "survey")
	{
		if (fpModes.empty()) fpModes = {true};
		const Counters counters;
		Session s(flash, fpModes[0], false);
		s.boot();
		s.plucks(true);
		printf("preset  ns/frame  cyc/frame  ins/frame  worst16 us\n");
		for (int p = 0; p < 128; ++p)
		{
			s.program(p);
			s.runSeconds(1.0);
			const Timing t = timeFrames(s, frames(1.0), counters);
			printf("%4d  %9.1f  %9.0f  %9.0f  %9.1f\n", p, double(t.ns) / double(t.frames), double(t.cycles) / double(t.frames), double(t.instr) / double(t.frames),
				double(*std::max_element(t.chunkNs.begin(), t.chunkNs.end())) / 1000.0);
			fflush(stdout);
		}
		return 0;
	}

	if (mode == "hist")
	{
		const int preset = int(number(0, 0));
		const double seconds = number(1, 2.0);
		Session s(flash, true, false);
		s.boot();
		s.plucks(true);
		s.program(preset);
		s.runSeconds(1.5);
		auto& cpu = s.m->dsp().cpu;
		std::map<uint32_t, uint64_t> counts;
		uint64_t total = 0;
		cpu.trace = [&](uint32_t _pc) { ++counts[_pc]; ++total; };
		const uint64_t n = frames(seconds);
		s.run(n);
		cpu.trace = nullptr;
		std::vector<std::pair<uint64_t, uint32_t>> byCount;
		for (const auto& [pc, c] : counts) byCount.push_back({c, pc});
		std::sort(byCount.rbegin(), byCount.rend());
		printf("preset %d: %.1f DSP instructions per frame, at %zu addresses\n", preset, double(total) / double(n), counts.size());
		// by instruction form: the top 9 bits of the opcode pick the handler
		std::map<uint32_t, uint64_t> byForm;
		uint64_t external = 0;
		for (const auto& [pc, c] : counts)
		{
			if (pc - 0x8000 >= 0x2000) external += c;
			byForm[uint32_t(cpu.pm_peek(pc) >> 39) & 0x1ff] += c;
		}
		printf("outside internal program memory: %.2f%%\n", 100.0 * double(external) / double(total));
		if (has("forms"))
		{
			std::vector<std::pair<uint64_t, uint32_t>> f;
			for (const auto& [form, c] : byForm) f.push_back({c, form});
			std::sort(f.rbegin(), f.rend());
			for (const auto& [c, form] : f) printf("form %03x  %6.2f%%\n", form, 100.0 * double(c) / double(total));
		}
		const size_t show = has("all") ? byCount.size() : std::min<size_t>(byCount.size(), size_t(number(2, 60)));
		double cum = 0;
		for (size_t i = 0; i < show; ++i)
		{
			const auto [c, pc] = byCount[i];
			cum += 100.0 * double(c) / double(total);
			printf("%05x %012" PRIx64 " %9.1f/frame %5.2f%% %6.2f%%  %s\n", pc, uint64_t(cpu.pm_peek(pc)), double(c) / double(n), 100.0 * double(c) / double(total), cum, cpu.disasm(pc).c_str());
		}
		return 0;
	}

	if (mode == "play")	// one preset and nothing else, to look at with a profiler
	{
		if (fpModes.empty()) fpModes = {true};
		Session s(flash, fpModes[0], false);
		s.boot();
		s.plucks(true);
		s.program(int(number(0, 0)));
		s.runSeconds(1.5);
		const Counters counters;
		const Timing t = timeFrames(s, frames(number(1, 10.0)), counters);
		printf("preset %d: %.1f ns/frame, %.0f cycles/frame, %.0f instructions/frame, audio %016" PRIx64 "\n", int(number(0, 0)), double(t.ns) / double(t.frames),
			double(t.cycles) / double(t.frames), double(t.instr) / double(t.frames), t.audioHash);
		return 0;
	}

	if (mode == "boot")
	{
		const int reps = int(number(0, 5));
		std::vector<double> loadMs, bootMs;
		for (int rep = 0; rep < reps; ++rep)
		{
			const uint64_t t0 = nowNs();
			Session s(flash, false, false);
			const uint64_t t1 = nowNs();
			s.boot();
			const uint64_t t2 = nowNs();
			loadMs.push_back(double(t1 - t0) / 1e6);
			bootMs.push_back(double(t2 - t1) / 1e6);
			if (rep == 0) printf("boot audio hash %016" PRIx64 "\n", s.audio.h);
		}
		printf("load %.2f ms (min %.2f)   boot of %.1f s %.1f ms (min %.1f)   sizeof(PodMachine) %zu   peak RSS %ld KB\n", median(loadMs), *std::min_element(loadMs.begin(), loadMs.end()),
			double(kBootFrames) / kRate, median(bootMs), *std::min_element(bootMs.begin(), bootMs.end()), sizeof(PodMachine), peakRssKb());
		return 0;
	}

	fprintf(stderr, "usage: podxt_bench oracle|diff|bench|survey|hist|play|boot ... (see the top of podxt_bench.cpp)\n");
	return 1;
}
