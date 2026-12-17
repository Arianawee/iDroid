// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// The guest's fsevents descriptors (kernel/bsd.cpp), kept apart from the arm64 trap layer so
// tests/host can run them.
//
// <sys/fsevents.h> gives FSEVENTS_GET_CURRENT_ID as _IOR('s', 103, uint64_t): the guest asks a
// descriptor for the id of the last event it was given, which XNU answers from the watcher's
// max_event_id -- the time of its newest event, and 0 for a watcher that was given none. The
// descriptors ikernel hands out are pipes it never writes an event to, so they answer that 0
// instead of refusing the call.
#include <cstddef>
#include <cstdint>

#include "darwin.h"

namespace idroid::fsevents {

// FSEVENTS_GET_CURRENT_ID's ioctl number: _IOR('s', 103, uint64_t).
inline constexpr uint32_t kGetCurrentId = 0x40087367u;

// The 8 bytes the call writes: the descriptor's id of its last event.
inline constexpr size_t kIdBytes = 8;

// Answers the call at addr with id: EFAULT where those 8 bytes cannot be written (a null
// address among them, or memory the guest does not hold), 0 where they were.
template <typename CopyOut>
int answer(uint64_t addr, uint64_t id, CopyOut&& copy_out) {
  namespace d = idroid::darwin;
  if (!addr) return d::EFAULT_;
  return copy_out(addr, &id, kIdBytes) ? 0 : d::EFAULT_;
}

}  // namespace idroid::fsevents
