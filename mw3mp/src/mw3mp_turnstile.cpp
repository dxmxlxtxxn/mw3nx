// MW3 multiplayer: the job system's ticket turnstile (sub_82223148), natively, with a record of who takes each ticket.
//
// mw3mp_017, a match frozen for good: no packets for the GPU, Main, Server, Backend and Worker2 in the worker-command
// wait (sub_82437C30 from 0x824374E4, 1 ms waits), Worker0 and Worker1 in this function's Sleep(0) loop, the cores
// 60 % idle. The guest code: one lwarx/stwcx. adds 0x10000 to the word at r3 (the ticket is the old byte 1), then
// Sleep(0) until byte 2 equals the ticket, byte 2 + 1 stored back, lwsync. A ticket taken and never passed holds every
// later one forever. The same steps here, plus, per turnstile, which thread took each of the last 256 tickets and
// whether it passed; a wait over 2 s writes the turnstile's state to the log once per stall.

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

REX_EXTERN(__imp__sub_822AE590);  // the game's Sleep(ms)

namespace {

uint64_t NowNs() {
  return uint64_t(std::chrono::duration_cast<std::chrono::nanoseconds>(
                      std::chrono::steady_clock::now().time_since_epoch())
                      .count());
}

struct Ticket {
  std::atomic<uint32_t> thread{0};  // guest thread handle of the taker
  std::atomic<uint64_t> taken_ns{0};
  std::atomic<uint64_t> passed_ns{0};
};

struct Turnstile {
  std::atomic<uint32_t> address{0};  // guest address, 0 = free slot
  Ticket tickets[256];
  std::atomic<uint64_t> reported_ns{0};
};

constexpr int kTurnstiles = 16;
Turnstile g_turnstiles[kTurnstiles];

Turnstile* Find(uint32_t address) {
  for (Turnstile& t : g_turnstiles) {
    uint32_t a = t.address.load(std::memory_order_acquire);
    if (a == address) {
      return &t;
    }
    if (a == 0 && t.address.compare_exchange_strong(a, address, std::memory_order_acq_rel)) {
      return &t;
    }
    if (a == address) {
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

void Report(Turnstile& t, uint32_t address, uint32_t word, uint8_t mine, uint64_t waited_ns) {
  const uint64_t now = NowNs();
  uint64_t last = t.reported_ns.load(std::memory_order_relaxed);
  if (last && now - last < 20'000'000'000ull) {
    return;  // once per stall
  }
  if (!t.reported_ns.compare_exchange_strong(last, now, std::memory_order_relaxed)) {
    return;
  }
  const uint8_t next = uint8_t(word >> 16);
  const uint8_t serving = uint8_t(word >> 8);
  std::string list;
  // The tickets from the one being served up to the newest taken.
  for (uint8_t k = serving; k != next; ++k) {
    const Ticket& e = t.tickets[k];
    const uint64_t taken = e.taken_ns.load(std::memory_order_relaxed);
    const uint64_t passed = e.passed_ns.load(std::memory_order_relaxed);
    list += fmt::format(" | ticket {:02X}: thread {}, taken {:.1f} s ago, {}", k,
                        NameOf(e.thread.load(std::memory_order_relaxed)),
                        taken ? double(now - taken) / 1e9 : -1.0,
                        passed >= taken && passed ? "passed" : "NOT passed");
    if (list.size() > 1500) {
      list += " | ...";
      break;
    }
  }
  const uint8_t before = uint8_t(serving - 1);
  const Ticket& p = t.tickets[before];
  REXLOG_WARN("[turnstile] {:08X}: word {:08X} (next ticket {:02X}, serving {:02X}); thread {} waits {:.1f} s with "
              "ticket {:02X}; the last to pass: ticket {:02X} by thread {}{}",
              address, word, next, serving, NameOf(CurrentHandle()), double(waited_ns) / 1e9, mine, before,
              NameOf(p.thread.load(std::memory_order_relaxed)), list);
  // The same, short, for the anonymous performance reports (the players who said yes).
  const Ticket& s = t.tickets[serving];
  char fields[256];
  std::snprintf(fields, sizeof(fields), "ev=turnstile;kind=gate;at=%08X;wait=%.0f;waiter=%s;pend=%u;serving=%s;"
                "passed=%d;last=%s", address, double(waited_ns) / 1e9, ThreadName(CurrentHandle()).c_str(),
                unsigned(uint8_t(next - serving)), ThreadName(s.thread.load(std::memory_order_relaxed)).c_str(),
                s.passed_ns.load(std::memory_order_relaxed) >= s.taken_ns.load(std::memory_order_relaxed) ? 1 : 0,
                ThreadName(p.thread.load(std::memory_order_relaxed)).c_str());
  mw2mp::perf_reports::Event(fields);
}

}  // namespace

REX_HOOK_RAW(sub_82223148) {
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
  Turnstile* t = Find(address);
  if (t) {
    Ticket& e = t->tickets[ticket];
    e.thread.store(CurrentHandle(), std::memory_order_relaxed);
    e.taken_ns.store(NowNs(), std::memory_order_relaxed);
  }
  volatile uint8_t* serving = reinterpret_cast<volatile uint8_t*>(word) + 2;
  uint64_t start = 0;
  uint8_t now_serving;
  while ((now_serving = __atomic_load_n(const_cast<uint8_t*>(serving), __ATOMIC_ACQUIRE)) != ticket) {
    if (t) {
      const uint64_t n = NowNs();
      start = start ? start : n;
      if (n - start > 2'000'000'000ull) {
        Report(*t, address, __builtin_bswap32(__atomic_load_n(word, __ATOMIC_ACQUIRE)), ticket, n - start);
      }
    }
    ctx.r3.u64 = 0;
    __imp__sub_822AE590(ctx, base);  // Sleep(0), as the guest code
  }
  __atomic_store_n(const_cast<uint8_t*>(serving), uint8_t(now_serving + 1), __ATOMIC_RELEASE);
  if (t) {
    t->tickets[ticket].passed_ns.store(NowNs(), std::memory_order_relaxed);
  }
  ctx.r11.u64 = uint8_t(now_serving + 1);
  ctx.r3.u32 = address;
}
