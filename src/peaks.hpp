// Session peaks (gauges only): highest valid reading per bank/channel
// since launch or the last RESET PEAKS. Banks stay separate -- a peak
// is never copied across banks or averaged. Invalid/stale readings
// never raise a peak; peaks do not expire with the live reading.
#pragma once
#include "core.hpp"
namespace mdeck {
struct Peaks {
  Reading bank[2][10];
  Reading trans; Reading voltage;
  void reset(){ *this=Peaks(); }
  // ci: 0..9 channel, 99 = trans, 98 = voltage (singles, bank ignored)
  void observe(int bank_idx,int ci,const Reading&r){
    if(!r.valid) return;
    if(ci==kOilPressCh&&bank_idx!=0) return;  // DME2 substitute: never peak
    Reading*slot=NULL;
    if(ci==99) slot=&trans;
    else if(ci==98) slot=&voltage;
    else if(bank_idx>=0&&bank_idx<2&&ci>=0&&ci<kChannelCount)
      slot=&bank[bank_idx][ci];
    if(slot&&(!slot->valid||r.value>slot->value)) *slot=r; }
  void observe_state(const State&s){
    for(int b=0;b<2;b++) for(int i=0;i<kChannelCount;i++)
      observe(b,i,s.bank[b].ch[i]);
    observe(0,99,s.trans); observe(0,98,s.voltage); }
};
} // namespace mdeck
