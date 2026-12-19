// MDeck Gauges core (tests pin it).
// Twin DME 0x12 RIGHT / 0x13 LEFT. Banks are NEVER averaged,
// merged or copied: every value carries its bank, delta is info only.
// DID scalings are UNPROVEN (see README): candidate
// decodes, sentinel/length/range rejected -> invalid -> UI shows "--".
#pragma once
#include <stdint.h>
#include <stddef.h>
#include <math.h>
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
namespace mdeck {
enum Bank { kRight=0, kLeft=1 };
inline uint8_t bank_ecu(int b){ return b==kRight?0x12:0x13; }
struct Reading { bool valid; float value; uint32_t raw; uint64_t at_ms;
  Reading():valid(false),value(0),raw(0),at_ms(0){} };
inline uint16_t u16be(const uint8_t*p){ return (uint16_t)((p[0]<<8)|p[1]); }
inline int16_t s16be(const uint8_t*p){ return (int16_t)u16be(p); }
inline bool sentinel16(uint16_t r){ return r==0xFFFF||r==0x8000||r==0x0000; }
inline Reading dec_boost_psi(const uint8_t*abs_,size_t na,const uint8_t*baro,size_t nb,uint64_t t){
  Reading r; r.at_ms=t; if(na!=2||nb!=2) return r;
  uint16_t a=u16be(abs_), b=u16be(baro); r.raw=a;
  if(a<2560||a>57600||sentinel16(b)) return r;
  float kpa_abs=a/128.0f, kpa_baro=b/256.0f;  // 4205 / 4201 candidates
  if(kpa_baro<50||kpa_baro>120) return r;
  r.value=(kpa_abs-kpa_baro)*0.1450377f; r.valid=r.value>-15&&r.value<45; return r; }
inline Reading dec_oil_temp(const uint8_t*p,size_t n,uint64_t t){ // 5822 u8-60
  Reading r;r.at_ms=t; if(n!=1)return r; r.raw=p[0]; if(p[0]==0xFF)return r;
  r.value=p[0]-60.0f; r.valid=r.value>=-40&&r.value<=180; return r; }
inline Reading dec_coolant(const uint8_t*p,size_t n,uint64_t t){ // 4300 s16*.1-273.14, 2B only
  Reading r;r.at_ms=t; if(n!=2)return r; r.raw=u16be(p); if(sentinel16((uint16_t)r.raw))return r;
  r.value=s16be(p)*0.1f-273.14f; r.valid=r.value>=-40&&r.value<=160; return r; }
inline Reading dec_trans_temp(const uint8_t*p,size_t n,uint64_t t){ // EGS 0x18 DID6000 u8-40
  Reading r;r.at_ms=t; if(n!=1)return r; r.raw=p[0]; if(p[0]==0xFF)return r;
  r.value=p[0]-40.0f; r.valid=r.value>=-40&&r.value<=170; return r; }
inline Reading dec_intake(const uint8_t*p,size_t n,uint64_t t){ // 580F raw*.75-48, 1B only
  Reading r;r.at_ms=t; if(n!=1)return r; r.raw=p[0]; if(p[0]==0xFF)return r;
  r.value=p[0]*0.75f-48.0f; r.valid=r.value>=-40&&r.value<=150; return r; }
inline Reading dec_oil_press(const uint8_t*p,size_t n,uint64_t t){ // 586F u16*.001 bar
  Reading r;r.at_ms=t; if(n!=2)return r; uint16_t v=u16be(p); r.raw=v;
  if(v>20000||sentinel16(v))return r; r.value=v*0.001f; r.valid=true; return r; }
inline Reading dec_rail(const uint8_t*p,size_t n,uint64_t t){ // 56D7 raw*.02 bar
  Reading r;r.at_ms=t; if(n!=2)return r; uint16_t v=u16be(p); r.raw=v;
  if(sentinel16(v))return r; r.value=v*0.02f; r.valid=r.value<=400; return r; }
inline Reading dec_timing(const uint8_t*p,size_t n,uint64_t t){ // 4A49 s16/10 deg
  Reading r;r.at_ms=t; if(n!=2)return r; r.raw=u16be(p); if(sentinel16((uint16_t)r.raw))return r;
  r.value=s16be(p)/10.0f; r.valid=r.value>=-30&&r.value<=60; return r; }
inline Reading dec_voltage(const uint8_t*p,size_t n,uint64_t t){ // BDC 0x40 DAD6 u16/10 V
  Reading r;r.at_ms=t; if(n!=2)return r; uint16_t v=u16be(p); r.raw=v;
  if(sentinel16(v))return r; r.value=v/10.0f; r.valid=r.value>=8&&r.value<=17; return r; }
inline Reading dec_lambda(const uint8_t*p,size_t n,uint64_t t){ // 5889 raw*16/65536
  Reading r;r.at_ms=t; if(n!=2)return r; uint16_t v=u16be(p); r.raw=v;
  if(sentinel16(v))return r; r.value=v*16.0f/65536.0f; r.valid=r.value>0.4f&&r.value<2.0f; return r; }
inline Reading dec_rpm_4000(const uint8_t*p,size_t n,uint64_t t){ // 4000 rpm@6 u16/2 (0.5 rpm units)
  // OwlDrive B58 layout is rpm@6/2 (docs/s63-did-capture.md). The /2
  // was missing until 2026-12-17: Moe's car showed exactly 2x cluster
  // RPM (idle 1377 vs cluster ~690, 63 km/h gear 4: 5248 vs ~2624).
  // Raw cap is therefore 18000 (=9000 rpm), not 9000.
  Reading r;r.at_ms=t; if(n<32)return r; uint16_t v=u16be(p+6); r.raw=v;
  if(sentinel16(v)||v>18000)return r; r.value=v/2.0f; r.valid=true; return r; }
// Speed/gear/RPM/temperatures: no DID route (DA2E selector conflicts
// upstream); the proven route is iDrive car data (capability car-data,
// --bridge-cds in release/package.args), as nf-gauges reads it:
//   engine.RPMSpeed      {"RPMSpeed":%hu}
//   engine.temperature   {"temperature":{"engine":%d,"oil":%d}}
//   driving.speedActual  {"speedActual":%hu}  (km/h, confirmed by Moe 2026-12-17)
//   driving.gear         {"gear":%d}  1=N 2=R 3=P 5..12 = gear 1..8
//   driving.mode         {"mode":%d}  (raw logged, not interpreted)
// iDrive passes the field's highest number when a value is unavailable
// (65535 rpm/speed, 255 temperature): sentinel/range rejected -> invalid
// -> "--", never clamped. Twin DME diag stays primary; car-data RPM is
// fallback only (effective_rpm below), banks never averaged or copied.
struct Gear { bool valid; int gear; int raw_code; uint64_t at_ms;
  Gear():valid(false),gear(0),raw_code(0),at_ms(0){} };  // gear: -2 P, -1 R, 0 N, 1..8
inline bool cd_json_number(const char*text,const char*key,double*out){
  if(!text||!key||!out) return false;
  size_t k=strlen(key);
  for(const char*p=strchr(text,'"');p;p=strchr(p+1,'"')){
    if(strncmp(p+1,key,k)!=0||p[1+k]!='"') continue;
    const char*v=p+2+k; while(*v==' ') v++;
    if(*v!=':') continue; v++;
    char*end=NULL; double d=strtod(v,&end);
    if(end==v||d!=d||d>1e18||d<-1e18) return false;
    *out=d; return true; }
  return false; }
inline Reading cd_range(double raw,double lo,double hi,uint64_t t){
  Reading r; r.at_ms=t;
  if(raw<lo||raw>hi) return r; r.raw=raw>=0?(uint32_t)raw:0; r.value=(float)raw; r.valid=true; return r; }
inline Reading dec_cd_rpm(const char*json,uint64_t t){
  double v; if(!cd_json_number(json,"RPMSpeed",&v)){ Reading r;r.at_ms=t;return r; }
  return cd_range(v,0,12000,t); }  // 65535 = unavailable
inline Reading dec_cd_speed(const char*json,uint64_t t){
  double v; if(!cd_json_number(json,"speedActual",&v)){ Reading r;r.at_ms=t;return r; }
  return cd_range(v,0,400,t); }  // 65535 = unavailable
inline Reading dec_cd_temp(const char*json,const char*key,uint64_t t){
  double v; if(!cd_json_number(json,key,&v)){ Reading r;r.at_ms=t;return r; }
  return cd_range(v,-60,254,t); }  // 255 = unavailable; key "engine"/"oil"
inline Gear dec_cd_gear(const char*json,uint64_t t){
  Gear g; g.at_ms=t; double v;
  if(!cd_json_number(json,"gear",&v)) return g;
  if(v<-1000||v>1000) return g;
  int code=(int)(v>=0?v+0.5:v-0.5); g.raw_code=code;
  if(code>=1&&code<=3){ g.gear=1-code; g.valid=true; }        // N, R, P
  else if(code>=5&&code<=12){ g.gear=code-4; g.valid=true; }  // 1..8
  return g; }
inline bool dec_cd_mode(const char*json,int*mode){
  double v; if(!cd_json_number(json,"mode",&v)) return false;
  if(v<-1000||v>1000) return false;
  int m=(int)(v>=0?v+0.5:v-0.5);
  if(m<0||m>99) return false; *mode=m; return true; }
inline void gear_text(char*out,size_t n,const Gear&g){
  if(!g.valid) snprintf(out,n,"--");
  else if(g.gear==-2) snprintf(out,n,"P");
  else if(g.gear==-1) snprintf(out,n,"R");
  else if(g.gear==0) snprintf(out,n,"N");
  else snprintf(out,n,"%d",g.gear); }
inline bool fresh(const Reading&r,uint64_t now_ms){
  return r.valid&&(r.at_ms==0||now_ms<r.at_ms||now_ms-r.at_ms<=3000); }
inline bool fresh_gear(const Gear&g,uint64_t now_ms){
  return g.valid&&(g.at_ms==0||now_ms<g.at_ms||now_ms-g.at_ms<=3000); }
inline bool fresh_window(const Reading&r,uint64_t now_ms,uint64_t win_ms){
  return r.valid&&(r.at_ms==0||now_ms<r.at_ms||now_ms-r.at_ms<=win_ms); }
// Slow channels (temps/rail/lambda/...) refresh on a rotation, so a
// 3 s window made them blink dark between refreshes (car video
// 2026-12-17: oil/coolant dials alternating value / "--"). They get
// an 8 s window: still grays out when the route really dies, no blink.
inline bool fresh_slow(const Reading&r,uint64_t now_ms){
  return fresh_window(r,now_ms,8000); }
// Critically-damped display smoothing (Moe 2026-12-17: blue dials
// should move smoother). Data lands at ~5 Hz (diag) / 20 Hz
// (car-data); the render loop interpolates between samples at frame
// rate with a critically-damped spring (omega = 2/tau): fast attack,
// no overshoot (crossing the target snaps and zeroes velocity), no
// laggy float. tau 70-90 ms for RPM/boost/speed (~95% of a step in
// ~150 ms), 300 ms for temperatures. Raw values still drive peaks,
// shift lamps/flash and launch timing -- only the drawn dial/number
// is smoothed. First valid sample, a >1 s gap (page/menu switch) or
// an invalid reading snaps/resets, never animates from stale data.
struct CritDamp { float x,v; bool init; uint64_t last;
  CritDamp():x(0),v(0),init(false),last(0){}
  void reset(){ init=false; v=0; }
  float update(float target,bool valid,uint64_t now,float tau_ms){
    if(!valid||!(target==target)){ reset(); return target; }
    if(!init||now<last||now-last>1000){
      x=target; v=0; init=true; last=now; return x; }
    float dt=(now-last)/1000.0f; last=now;
    if(dt<=0) return x; if(dt>0.1f) dt=0.1f;
    float om=2.0f/(tau_ms/1000.0f);
    int steps=(int)(dt/0.004f)+1; float h=dt/steps;
    for(int i=0;i<steps;i++){
      float prev=x;
      float acc=om*om*(target-x)-2.0f*om*v;
      v+=acc*h; x+=v*h;
      if((prev-target)*(x-target)<0){ x=target; v=0; break; } }
    float eps=fabsf(target)*0.0005f; if(eps<0.001f)eps=0.001f;
    if(fabsf(target-x)<eps&&fabsf(v)<eps*om){ x=target; v=0; }
    return x; } };
inline Reading smooth_reading(CritDamp&cd,const Reading&raw,
                              bool use,uint64_t now,float tau_ms){
  Reading r=raw;
  if(use&&raw.valid) r.value=cd.update(raw.value,true,now,tau_ms);
  else cd.reset();
  return r; }

// Multi-DID read (UDS 22 with several identifiers in ONE request;
// Manager policy classifies 22 with 1+ DIDs as read, request must
// stay <=16 bytes for the MOST tunnel = at most 7 DIDs). One batched
// request per ECU replaces 3-6 sequential single reads, each of which
// cost ~80 ms of bridge/tunnel latency on the car (0.8.8 log:
// 6 reads/cycle -> ~500 ms cycle). Response: 62 <did> <data> ...
// Data lengths are fixed per DID (table below); len 0 = rest of the
// answer (only for the last DID, e.g. the >=32-byte 4000 RPM block).
struct DidSpec { uint16_t did; uint8_t len; };
inline uint8_t did_data_len(uint16_t did){
  switch(did){
    case 0x4205: case 0x4201: case 0x4300: case 0x586F:
    case 0x56D7: case 0x5889: case 0xDAD6: case 0x4A49: return 2;
    case 0x5822: case 0x580F: case 0x6000: return 1;
    default: return 0; } }
// Parse a 62 multi-DID answer. On success offs[i]/lens[i] locate each
// DID's data inside ans. Any mismatch (NRC, wrong DID, truncated,
// trailing bytes after a fixed-length last DID) returns false so the
// caller can fall back to single reads.
inline bool parse_multi_did(const uint8_t*ans,size_t got,
                            const DidSpec*specs,int count,
                            size_t*offs,size_t*lens){
  if(!ans||got<1||ans[0]!=0x62||count<1) return false;
  size_t pos=1;
  for(int i=0;i<count;i++){
    if(pos+2>got) return false;
    if(ans[pos]!=(uint8_t)(specs[i].did>>8)||
       ans[pos+1]!=(uint8_t)specs[i].did) return false;
    pos+=2; offs[i]=pos;
    if(specs[i].len==0){  // rest of answer; must be last
      if(i!=count-1||pos>=got) return false;
      lens[i]=got-pos; pos=got;
    } else {
      if(pos+specs[i].len>got) return false;
      lens[i]=specs[i].len; pos+=specs[i].len; } }
  return pos==got; }
enum Zone { kCold,kOk,kWarn,kDanger,kInvalid };
struct Channel { const char*id; const char*label; const char*unit; uint16_t did;
  float lo,hi,warn_lo,warn_hi,danger_lo,danger_hi; int decimals; bool twin; };
inline Zone zone_of(const Channel&c,const Reading&r){
  if(!r.valid) return kInvalid;
  if(r.value<c.danger_lo||r.value>c.danger_hi) return kDanger;
  if(r.value<c.warn_lo||r.value>c.warn_hi) return kWarn;
  return kOk; }
static const Channel kChannels[] = {
 {"boost","BOOST","psi",0x4205,-10,30,-10,24,-10,28,1,true},
 {"oiltemp","OIL TEMP","C",0x5822,0,160,70,130,0,145,0,true},
 {"coolant","COOLANT","C",0x4300,0,140,70,112,0,120,0,true},
 {"trans","TRANS","C",0x6000,0,160,40,115,0,130,0,false},
 {"intake","INTAKE","C",0x580F,-20,100,-20,60,-20,80,0,true},
 // Oil pressure has ONE sensor, on DME1 0x12 only (DID 586F
 // u16 x 0.001 bar). DME2 0x13 answers the same DID with a slave
 // substitute value (car photo: Bank 2 7 psi vs Bank 1 41 psi),
 // so it is never polled, shown, delta-ed or peaked: twin=false.
 {"oilpress","OIL PRESS","bar",0x586F,0,10,1.0f,7,0.5f,9,1,false},
 {"rail","RAIL","bar",0x56D7,0,350,30,320,10,340,0,true},
 {"timing","TIMING","deg",0x4A49,-10,40,-5,35,-10,40,1,true},
 // Lambda lean danger >1.05 and voltage overvoltage danger >15.2 V are
 // hard red zones (display_channel never shifts them later; see there).
 {"afr","LAMBDA","",0x5889,0.6f,1.4f,0.72f,1.00f,0.65f,1.05f,2,true},
 {"voltage","VOLTAGE","V",0xDAD6,8,16,11.8f,15.0f,11.0f,15.2f,1,false},
};
static const int kChannelCount=10;
static const int kOilPressCh=5;  // single sensor, DME1 0x12 only
struct BankState { Reading ch[10]; Reading rpm; };
// Single/twin-DME compatibility: some powertrains have only DME 0x12.
// Presence is tri-state per bank; absence is only declared after
// repeated no-answers while the other DME answered (proving the diag
// route), so a dead gateway/ignition-off never collapses the layout.
enum DmePresence { kDmeUnknown=0, kDmePresent=1, kDmeAbsent=2 };
enum DmeMode { kDmeAuto=0, kDmeTwin=1, kDmeSingle=2 };
static const int kDmeAbsentMisses=4;
struct DmeDetector {
  int presence[2]; int miss[2];
  DmeDetector(){ presence[0]=presence[1]=kDmeUnknown; miss[0]=miss[1]=0; }
  // result: 1 answered (kOk incl. NRC), -1 miss (timeout/no route),
  // 0 inconclusive (busy/refused/no channel: no evidence either way).
  // Returns true when presence changed.
  bool feed(int bank,int result,bool other_answered){
    int before=presence[bank];
    if(result>0){ presence[bank]=kDmePresent; miss[bank]=0; }
    else if(result<0&&other_answered){
      if(++miss[bank]>=kDmeAbsentMisses) presence[bank]=kDmeAbsent;
    }
    return presence[bank]!=before; }
};
struct State { BankState bank[2]; Reading trans; Reading voltage; Reading speed; Gear gear;
  int dme_presence[2];
  Reading cd_rpm; Reading cd_coolant; Reading cd_oil;  // car-data fallback
  int cd_mode; bool cd_mode_valid; bool sim; bool diag_ok; bool car_data_ok;
  State():cd_mode(0),cd_mode_valid(false),sim(false),diag_ok(false),
          car_data_ok(false){ dme_presence[0]=dme_presence[1]=kDmeUnknown; } };
// Layout decision: forced Single/Twin wins; Auto goes single only
// when exactly one DME is proven absent and the other present.
// *bank = the DME to show in single layout (0x12 normally).
inline bool single_dme_layout(int mode,const State&s,int*bank){
  int b=(s.dme_presence[0]==kDmeAbsent&&s.dme_presence[1]==kDmePresent)?1:0;
  if(bank)*bank=b;
  if(mode==kDmeSingle) return true;
  if(mode==kDmeTwin) return false;
  return s.dme_presence[b]==kDmePresent&&
         s.dme_presence[1-b]==kDmeAbsent; }
// Effective RPM: fresh twin-DME diag first (higher bank, never averaged),
// car-data only when neither bank is fresh/valid. False = show "--".
inline bool effective_rpm(const State&s,uint64_t now_ms,float*out,bool*from_cd){
  bool diag=false; float hi=0;
  for(int b=0;b<2;b++) if(fresh(s.bank[b].rpm,now_ms)){
    if(!diag||s.bank[b].rpm.value>hi) hi=s.bank[b].rpm.value; diag=true; }
  if(diag){ *out=hi; if(from_cd)*from_cd=false; return true; }
  if(fresh(s.cd_rpm,now_ms)){ *out=s.cd_rpm.value;
    if(from_cd)*from_cd=true; return true; }
  if(from_cd)*from_cd=false; return false; }
// Fast RPM for the header: car-data (10 Hz thread) younger than
// 500 ms beats diag RPM (refreshed 1-in-16 cycles as fallback).
inline bool effective_rpm_fast(const State&s,uint64_t now_ms,float*out,
                               bool*from_cd){
  if(fresh_window(s.cd_rpm,now_ms,500)){ *out=s.cd_rpm.value;
    if(from_cd)*from_cd=true; return true; }
  return effective_rpm(s,now_ms,out,from_cd); }
// Lamps from HIGHER bank rpm (never averaged); flash if either at shift point.
inline int shift_lamps(float rpm,float shift_rpm,int total){
  if(rpm<shift_rpm-2500) return 0;
  float f=(rpm-(shift_rpm-2500))/2500.0f; if(f>1)f=1;
  int n=(int)(f*total+0.5f); return n<0?0:(n>total?total:n); }
inline bool shift_flash(float r,float l,float shift_rpm,uint64_t now_ms){
  return (r>=shift_rpm||l>=shift_rpm) && ((now_ms/140)%2==0); }
} // namespace mdeck
