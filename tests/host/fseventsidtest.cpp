// SPDX-License-Identifier: GPL-3.0-or-later

// Host test of FSEVENTS_GET_CURRENT_ID (kernel/fsevents.h), which the guest asks of every
// fsevents descriptor it clones: the ioctl number <sys/fsevents.h> gives it, the 8 bytes it
// writes as the descriptor's id of its last event, and EFAULT where those bytes cannot be
// written (a null address among them, or memory the guest does not hold).
//   scripts/test-host.sh
#include <cstdint>
#include <cstdio>
#include <cstring>

#include "../../kernel/darwin.h"
#include "../../kernel/fsevents.h"

namespace {

namespace d = idroid::darwin;
using idroid::fsevents::kGetCurrentId;
using idroid::fsevents::kIdBytes;
using idroid::fsevents::answer;

constexpr uint64_t kHostPage = 4096;
constexpr uint64_t kBase = 0x10000000;  // page aligned
constexpr size_t kPages = 4;

uint8_t g_mem[kHostPage * kPages];
bool g_fault = false;  // as of unmapped memory: nothing is written

int failures = 0;

void check(bool ok, const char* what) {
  if (!ok) {
    fprintf(stderr, "FAIL %s\n", what);
    ++failures;
  } else {
    printf("ok %s\n", what);
  }
}

bool copy_out(uint64_t dst, const void* src, size_t n) {
  if (g_fault || !n || dst < kBase || dst + n > kBase + sizeof g_mem) return false;
  memcpy(g_mem + (dst - kBase), src, n);
  return true;
}

void clear() { memset(g_mem, 0, sizeof g_mem); }

uint64_t read_id(uint64_t addr) {
  uint64_t id = 0;
  memcpy(&id, g_mem + (addr - kBase), kIdBytes);
  return id;
}

}  // namespace

int main() {
  clear();

  // _IOR('s', 103, uint64_t): the _IOR direction, the size of what it carries, the type's
  // letters, and the number -- the same encoding FSEVENTS_CLONE's 0x80187301 uses.
  check(kGetCurrentId == ((1u << 30) | ((sizeof(uint64_t) & 0x1fff) << 16) |
                         (static_cast<uint32_t>('s') << 8) | 103),
        "FSEVENTS_GET_CURRENT_ID is _IOR('s', 103, uint64_t)");
  check(kIdBytes == sizeof(uint64_t), "the call writes 8 bytes, the size of its uint64_t");

  // The id a descriptor that was given no event holds is 0, and it is written whole.
  clear();
  check(answer(kBase + 16, 0, copy_out) == 0 && read_id(kBase + 16) == 0,
        "a descriptor given no event answers 0");

  // Any id is written whole, the last 8 bytes of the guest's memory included.
  clear();
  check(answer(kBase + kPages * kHostPage - kIdBytes, 0x1234, copy_out) == 0 &&
            read_id(kBase + kPages * kHostPage - kIdBytes) == 0x1234,
        "the id is written whole at the end of the mapped memory");

  // A null address cannot hold the bytes.
  check(answer(0, 0, copy_out) == d::EFAULT_, "a null address returns EFAULT");

  // Memory the guest does not hold cannot take them either.
  g_fault = true;
  check(answer(kBase + 16, 0, copy_out) == d::EFAULT_, "unmapped memory returns EFAULT");
  g_fault = false;

  check(answer(kBase + kPages * kHostPage, 0, copy_out) == d::EFAULT_,
        "an address past the mapped memory returns EFAULT");
  check(answer(kBase - 1, 0, copy_out) == d::EFAULT_, "an address below the mapped memory returns EFAULT");

  if (failures) return 1;
  printf("all fseventsidtest checks passed\n");
  return 0;
}
