// SPDX-License-Identifier: GPL-3.0-or-later

// A memory entry carries a protection: mapping it with more than that (current or maximum)
// is refused. Chromium's shared memory (platform_shared_memory_region_mac.cc) makes a
// read-only entry from a mapping of a writable one and CHECKs that mapping it writable
// fails with KERN_INVALID_RIGHT; every Electron app ends at launch if it does not.
#include "abi.h"
#include <mach/mach.h>
#include <mach/mach_vm.h>
#include <string.h>

static kern_return_t map(mach_port_t entry, vm_prot_t cur, vm_prot_t max, mach_vm_address_t* at) {
  *at = 0;
  return mach_vm_map(mach_task_self(), at, 0x4000, 0, VM_FLAGS_ANYWHERE, entry, 0, FALSE, cur, max,
                     VM_INHERIT_NONE);
}

static void try_map(const char* key, mach_port_t entry, vm_prot_t cur, vm_prot_t max) {
  mach_vm_address_t at;
  kern_return_t kr = map(entry, cur, max, &at);
  REC(key, "%d", kr);
  if (!kr) mach_vm_deallocate(mach_task_self(), at, 0x4000);
}

int main(void) {
  const mach_port_t task = mach_task_self();
  memory_object_size_t size = 0x4000;
  mach_port_t rw = MACH_PORT_NULL;
  REC("create rw", "%d", mach_make_memory_entry_64(task, &size, 0, MAP_MEM_NAMED_CREATE | VM_PROT_READ | VM_PROT_WRITE,
                                                   &rw, MACH_PORT_NULL));
  try_map("rw entry mapped rw", rw, VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE);
  mach_vm_address_t at;
  REC("rw entry mapped for writing", "%d", map(rw, VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE, &at));
  *(volatile char*)at = 42;

  // Chromium's ConvertToReadOnly: an entry made of the mapped range, read only.
  size = 0x4000;
  mach_port_t ro = MACH_PORT_NULL;
  REC("ro from mapping", "%d", mach_make_memory_entry_64(task, &size, at, VM_PROT_READ, &ro, MACH_PORT_NULL));
  try_map("ro entry mapped rw", ro, VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE);
  try_map("ro entry mapped r max rw", ro, VM_PROT_READ, VM_PROT_READ | VM_PROT_WRITE);
  mach_vm_address_t r;
  kern_return_t kr = map(ro, VM_PROT_READ, VM_PROT_READ, &r);
  REC("ro entry mapped r", "%d", kr);
  if (!kr) {
    REC("ro mapping sees the write", "%d", *(volatile char*)r == 42);
    mach_vm_deallocate(task, r, 0x4000);
  }

  // A read-only view of the writable entry, by its parent.
  size = 0x4000;
  mach_port_t view = MACH_PORT_NULL;
  REC("ro view of rw parent", "%d", mach_make_memory_entry_64(task, &size, 0, VM_PROT_READ, &view, rw));
  if (view) try_map("ro view mapped rw", view, VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE);

  // More than the parent gives is refused.
  size = 0x4000;
  mach_port_t wider = MACH_PORT_NULL;
  REC("rw view of ro parent", "%d",
      mach_make_memory_entry_64(task, &size, 0, VM_PROT_READ | VM_PROT_WRITE, &wider, ro));

  // A named entry created read only.
  size = 0x4000;
  mach_port_t rdonly = MACH_PORT_NULL;
  REC("create r", "%d", mach_make_memory_entry_64(task, &size, 0, MAP_MEM_NAMED_CREATE | VM_PROT_READ, &rdonly,
                                                  MACH_PORT_NULL));
  if (rdonly) {
    try_map("r entry mapped rw", rdonly, VM_PROT_READ | VM_PROT_WRITE, VM_PROT_READ | VM_PROT_WRITE);
    try_map("r entry mapped r", rdonly, VM_PROT_READ, VM_PROT_READ);
  }
  mach_vm_deallocate(task, at, 0x4000);
  ABI_END();
  return 0;
}
