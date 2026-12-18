#include "../PocketGPT/preconnect_policy.h"
#include <cassert>
#include <cstdio>
int main(){
  Preconnect::BootPolicy p;
  assert(!p.shouldConnect(true,false,false,false));
  p.arm(false);assert(!p.shouldConnect(true,false,false,false));
  p.arm(true);assert(!p.shouldConnect(false,false,false,false));
  assert(p.shouldConnect(true,false,false,false));
  assert(!p.shouldConnect(true,false,false,false)); // no retries
  p.arm(true);assert(!p.shouldConnect(true,true,false,false));
  assert(!p.shouldConnect(true,false,false,false)); // busy wins
  p.arm(true);assert(!p.shouldConnect(true,false,true,false));
  assert(!p.shouldConnect(true,false,false,false)); // physical press wins
  p.arm(true);assert(!p.shouldConnect(true,false,false,true)); // existing session
  p.arm(true);p.cancel();assert(!p.shouldConnect(true,false,false,false));
  puts("Boot preconnect policy: safe reset gate, offline deferral, one attempt, user-action priority and manual cancellation passed.");
}
