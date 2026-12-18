#pragma once
namespace Preconnect {
// One-shot boot warmup. A held button wins; no repeated connect loop after
// errors/expiry. Busy enrollment/test cancels the automatic warmup.
class BootPolicy{
  bool pending_=false;
public:
  void arm(bool allowed){pending_=allowed;}
  void cancel(){pending_=false;}
  bool shouldConnect(bool connected,bool busy,bool pressed,bool ready){
    if(!pending_||!connected)return false;
    // If the user reaches local enrollment or a test before warmup, skip it.
    // Never surprise them with a delayed warmup once wake listening resumes.
    pending_=false;
    return !busy&&!pressed&&!ready;
  }
};
}
