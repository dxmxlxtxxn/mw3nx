// MW3 campaign and Special Ops: the job system's ticket turnstiles, natively, with a record of who takes each ticket.
// The campaign's copy of mw3mp/src/mw3mp_turnstile.cpp.
//
// Issue #1 (Special Ops Survival on mp_paris, and once in sp_ny_manhattan): the game stops drawing for good ("no Swap
// in the last 20 s", packets +0). Main XThread sat in sub_821B2CD0's Sleep(0) loop (its return address 821B2D24 in
// the hang report of mw3sp_001); in the other hangs Main, Server or Backend show no waits at all (a Sleep(0) loop)
// while Worker0-2 poll their command events every 1 ms, as in multiplayer's mw3mp_017.
//
// Two functions share the steps. Both add 0x10000 to the word at r3 with lwarx/stwcx. (the ticket is the old byte 1)
// and call Sleep(0) until the "serving" byte equals the ticket:
//   - sub_821B2CD0 waits on byte 2 and passes at once (byte 2 + 1 stored back): a gate.
//   - sub_821B2D58 waits on byte 3 and returns holding it (lwsync, no store): a lock, released elsewhere.
// A ticket taken and never served holds every later one forever. The hooks do the same steps and, when a wait passes
// 2 s, write the turnstile's state to the log once per stall: who took each pending ticket, and who was served last
// (for the lock, the thread that holds it).

#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>

#include <rex/hook.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xthread.h>

#include "mw2mp_perf_reports.h"

REX_EXTERN(__imp__sub_822A5968);  // the game's Sleep(ms)

namespace {

uint64_t NowNs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

struct Ticket {
  std::atomic<uint32_t> thread{0};  // guest thread handle of the taker
  std::atomic<uint64_t> taken_ns{0};
  std::atomic<uint64_t> served_ns{0};
};

struct Turnstile {
  std::atomic<uint32_t> key{0};  // guest address | serving byte (2 or 3) in the low bits; 0 = free slot
  Ticket tickets[256];
  std::atomic<uint64_t> reported_ns{0};
};

constexpr int kTurnstiles = 32;
Turnstile g_turnstiles[kTurnstiles];

// The address is 4-byte aligned (lwarx), so the serving byte's offset fits in its low two bits.
Turnstile* Find(uint32_t address, uint32_t serving_offset) {
  const uint32_t key = address | serving_offset;
  for (Turnstile& t : g_turnstiles) {
    uint32_t k = t.key.load(std::memory_order_acquire);
    if (k == key) {
      return &t;
    }
    if (k == 0 && t.key.compare_exchange_strong(k, key, std::memory_order_acq_rel)) {
      return &t;
    }
    if (k == key) {
      return &t;
    }
  }
  return nullptr;  // more turnstiles than slots: not recorded
}

uint32_t CurrentHandle() {
  rex::system::XThread* thread = rex::system::XThread::GetCurrentThread();
  return thread ? thread->handle() : 0;
}

std::string NameOf(uint32_t handle) {
  return handle ? fmt::format("{:08X}", handle) : std::string("?");
}

// The guest thread's name for a report ("" when the handle is unknown).
std::string ThreadName(uint32_t handle) {
  if (!handle) {
    return "?";
  }
  auto thread = REX_KERNEL_OBJECTS()->LookupObject<rex::system::XThread>(handle);
  return thread ? mw2mp::perf_reports::CleanName(thread->name()) : NameOf(handle);
}

void Report(Turnstile& t, const char* kind, uint32_t address, uint32_t serving_offset, uint32_t word, uint8_t mine,
            uint64_t waited_ns) {
  const uint64_t now = NowNs();
  uint64_t last = t.reported_ns.load(std::memory_order_relaxed);
  if (last && now - last < 20'000'000'000ull) {
    return;  // once per stall
  }
  if (!t.reported_ns.compare_exchange_strong(last, now, std::memory_order_relaxed)) {
    return;
  }
  const uint8_t next = uint8_t(word >> 16);
  const uint8_t serving = uint8_t(word >> (24 - 8 * serving_offset));
  std::string list;
  // The tickets from the one being served up to the newest taken.
  for (uint8_t k = serving; k != next; ++k) {
    const Ticket& e = t.tickets[k];
    const uint64_t taken = e.taken_ns.load(std::memory_order_relaxed);
    const uint64_t served = e.served_ns.load(std::memory_order_relaxed);
    list += fmt::format(" | ticket {:02X}: thread {}, taken {:.1f} s ago, {}", k,
                        NameOf(e.thread.load(std::memory_order_relaxed)),
                        taken ? double(now - taken) / 1e9 : -1.0,
                        served >= taken && served ? "served" : "NOT served");
    if (list.size() > 1500) {
      list += " | ...";
      break;
    }
  }
  const uint8_t before = uint8_t(serving - 1);
  const Ticket& p = t.tickets[before];
  const uint64_t p_served = p.served_ns.load(std::memory_order_relaxed);
  REXLOG_WARN("[turnstile] {} {:08X} (byte {}): word {:08X} (next ticket {:02X}, serving {:02X}); thread {} waits "
              "{:.1f} s with ticket {:02X}; the last served: ticket {:02X} by thread {}, {:.1f} s ago{}",
              kind, address, serving_offset, word, next, serving, NameOf(CurrentHandle()), double(waited_ns) / 1e9,
              mine, before, NameOf(p.thread.load(std::memory_order_relaxed)),
              p_served ? double(now - p_served) / 1e9 : -1.0, list);
  // The same, short, for the anonymous performance reports (the players who said yes): the thread that waits, the
  // ticket being served and its taker, and the last thread served.
  const Ticket& s = t.tickets[serving];
  char fields[256];
  std::snprintf(fields, sizeof(fields), "ev=turnstile;kind=%s;at=%08X;wait=%.0f;waiter=%s;pend=%u;serving=%s;served=%d;"
                "last=%s;last_s=%.0f", kind, address, double(waited_ns) / 1e9, ThreadName(CurrentHandle()).c_str(),
                unsigned(uint8_t(next - serving)), ThreadName(s.thread.load(std::memory_order_relaxed)).c_str(),
                s.served_ns.load(std::memory_order_relaxed) >= s.taken_ns.load(std::memory_order_relaxed) ? 1 : 0,
                ThreadName(p.thread.load(std::memory_order_relaxed)).c_str(),
                p_served ? double(now - p_served) / 1e9 : -1.0);
  mw2mp::perf_reports::Event(fields);
}

// The guest code's steps. Returns the serving byte's value once it equals the caller's ticket.
uint8_t TakeAndWait(PPCContext& ctx, uint8_t* base, const char* kind, uint32_t serving_offset, uint8_t* ticket_out) {
  const uint32_t address = ctx.r3.u32;
  auto* word = reinterpret_cast<uint32_t*>(rex::memory::GuestPtr<uint8_t*>(base, address));
  // lwarx/stwcx.: add 0x10000 to the big-endian word.
  uint32_t raw = __atomic_load_n(word, __ATOMIC_ACQUIRE);
  uint32_t value;
  for (;;) {
    value = __builtin_bswap32(raw);
    if (__atomic_compare_exchange_n(word, &raw, __builtin_bswap32(value + 0x10000u), false, __ATOMIC_ACQ_REL,
                                    __ATOMIC_ACQUIRE)) {
      break;
    }
  }
  const uint8_t ticket = uint8_t(value >> 16);
  Turnstile* t = Find(address, serving_offset);
  if (t) {
    Ticket& e = t->tickets[ticket];
    e.thread.store(CurrentHandle(), std::memory_order_relaxed);
    e.taken_ns.store(NowNs(), std::memory_order_relaxed);
  }
  volatile uint8_t* serving = reinterpret_cast<volatile uint8_t*>(word) + serving_offset;
  uint64_t start = 0;
  uint8_t now_serving;
  while ((now_serving = __atomic_load_n(const_cast<uint8_t*>(serving), __ATOMIC_ACQUIRE)) != ticket) {
    if (t) {
      const uint64_t n = NowNs();
      start = start ? start : n;
      if (n - start > 2'000'000'000ull) {
        Report(*t, kind, address, serving_offset, __builtin_bswap32(__atomic_load_n(word, __ATOMIC_ACQUIRE)),
               ticket, n - start);
      }
    }
    ctx.r3.u64 = 0;
    __imp__sub_822A5968(ctx, base);  // Sleep(0), as the guest code
  }
  if (t) {
    t->tickets[ticket].served_ns.store(NowNs(), std::memory_order_relaxed);
  }
  ctx.r3.u32 = address;
  *ticket_out = ticket;
  return now_serving;
}

}  // namespace

// The gate: wait for byte 2, then pass it on.
REX_HOOK_RAW(sub_821B2CD0) {
  const uint32_t address = ctx.r3.u32;
  uint8_t ticket = 0;
  const uint8_t now_serving = TakeAndWait(ctx, base, "gate", 2, &ticket);
  auto* serving = rex::memory::GuestPtr<uint8_t*>(base, address) + 2;
  __atomic_store_n(serving, uint8_t(now_serving + 1), __ATOMIC_RELEASE);
  ctx.r11.u64 = uint8_t(now_serving + 1);  // r30 and r31 are restored by the guest function: left as they were
  (void)ticket;
}

// The lock: wait for byte 3 and return holding it (its release is the game's own code).
REX_HOOK_RAW(sub_821B2D58) {
  uint8_t ticket = 0;
  const uint8_t now_serving = TakeAndWait(ctx, base, "lock", 3, &ticket);
  ctx.r11.u64 = now_serving;
  (void)ticket;
  __atomic_thread_fence(__ATOMIC_ACQUIRE);  // the guest's lwsync
}
