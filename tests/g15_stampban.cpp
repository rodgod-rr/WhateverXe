// G15 orphan-stamp completion (kern_g15_stampban.hpp).
// Contract: complete only when the same index times out MinTimeouts times in a row (each within 15 s), the engine ring
// stays idle by MMIO, the (submitted, slot) pair does not change, the slot is the one signalStampUpdate reads, the gap is
// 1..MaxGap, outside the display range, within the per-boot budget. Basis: native display path of eventTimeout and the
// 27/11 00:22 log (idx 9: three idle timeouts, ~4-8 s apart). Limits: decision only; the kernel wrapper, IOAccel
// locking, the slot write and waking waiters are not executed here.
#include "kern_g15_stampban.hpp"
#include <cassert>
#include <cstdio>
using namespace G15StampBan;

static Inputs ready(const void *slot) {
	Inputs i; i.idx = 9; i.ringReadable = true; i.ringIdle = true; i.timeouts = 3;
	i.slot = slot; i.expectedSlot = slot; i.sent = 3934; i.done = 3933; return i;
}

int main() {
	// Ring idle formula (HEAD keeps wrap count in high bits).
	assert(ringIdle(0x9f004930, 0x4930) && ringIdle(0, 0) && ringIdle(0x720, 0x720) && !ringIdle(0x4a0, 0x4c0));

	// Episode counting: 00:22 sequence (idle, same pair, ~5 s apart) reaches 3.
	Loop l;
	assert(observe(l, true, 100, 99, 1000000) == 1);
	assert(observe(l, true, 100, 99, 6000000) == 2);
	assert(observe(l, true, 100, 99, 14000000) == 3);
	// Busy ring resets; a changed pair (progress) resets; a long gap resets; clock going back resets.
	assert(observe(l, false, 100, 99, 15000000) == 0 && observe(l, true, 100, 99, 16000000) == 1);
	assert(observe(l, true, 100, 99, 17000000) == 2 && observe(l, true, 101, 99, 18000000) == 1);
	assert(observe(l, true, 101, 100, 19000000) == 1);
	assert(observe(l, true, 101, 100, 19000000 + MaxIntervalUs) == 1);
	assert(observe(l, true, 101, 100, 5) == 1);

	int slot[2];
	assert(blockers(ready(&slot[0])) == 0);
	// Each condition must block on its own.
	{ auto i = ready(&slot[0]); i.display = true; assert(blockers(i) == Display); }
	{ auto i = ready(&slot[0]); i.ringIdle = false; assert(blockers(i) == RingBusy); }
	{ auto i = ready(&slot[0]); i.ringReadable = false; assert(blockers(i) == RingBusy); }
	{ auto i = ready(&slot[0]); i.timeouts = 2; assert(blockers(i) == Young); }
	{ auto i = ready(&slot[0]); i.slot = nullptr; assert(blockers(i) == NoSlot); }
	{ auto i = ready(&slot[0]); i.expectedSlot = &slot[1]; assert(blockers(i) == SlotMismatch); }
	{ auto i = ready(&slot[0]); i.done = i.sent; assert(blockers(i) == Gap); }           // nothing pending
	{ auto i = ready(&slot[0]); i.done = i.sent + 1; assert(blockers(i) == Gap); }       // slot ahead: never regress
	{ auto i = ready(&slot[0]); i.done = i.sent - MaxGap - 1; assert(blockers(i) == Gap); }
	{ auto i = ready(&slot[0]); i.done = i.sent - MaxGap; assert(blockers(i) == 0); }
	{ auto i = ready(&slot[0]); i.completed = MaxPerBoot; assert(blockers(i) == Budget); }
	{ auto i = ready(&slot[0]); i.idx = 64; assert(blockers(i) == Index); }
	{ auto i = ready(&slot[0]); i.idx = -1; assert(blockers(i) == Index); }
	// Stamp counter wrap: 0x00000001 submitted after 0xFFFFFFFF retired is a gap of 2.
	{ auto i = ready(&slot[0]); i.sent = 1; i.done = 0xFFFFFFFF; assert(blockers(i) == 0); }
	std::puts("g15_stampban ok");
	return 0;
}
