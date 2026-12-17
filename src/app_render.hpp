#pragma once
#include "render.hpp"
#include "settings.hpp"
#include "peaks.hpp"
namespace mdeck {
// Dashboard columns: 3 channel columns per page, each a tight
// Bank 1 (R 0x12) / Bank 2 (L 0x13) circular-dial pair with the delta
// pill underneath and no centre comparison bar. Banks are never
// averaged or merged. Amber/red only at thresholds.

// Display smoothing state (main thread only): one CritDamp per drawn
// value. apply() returns the State to draw; peaks stay raw (separate
// Peaks snapshot) so peak ticks/readouts react the sample they land.
struct GaugesSmooth {
  CritDamp bank[2][10], bank_rpm[2], trans, voltage, cd_rpm, speed;
  State apply(const State&raw,uint64_t now){
    State d=raw;
    static const float tau[10]={80,300,300,300,180,100,140,140,100,200};
    for(int b=0;b<2;b++){
      for(int i=0;i<10;i++)
        d.bank[b].ch[i]=smooth_reading(bank[b][i],raw.bank[b].ch[i],
                                       fresh_slow(raw.bank[b].ch[i],now),
                                       now,tau[i]);
      d.bank[b].rpm=smooth_reading(bank_rpm[b],raw.bank[b].rpm,
                                   fresh(raw.bank[b].rpm,now),now,70); }
    d.trans=smooth_reading(trans,raw.trans,fresh_slow(raw.trans,now),now,300);
    d.voltage=smooth_reading(voltage,raw.voltage,
                             fresh_slow(raw.voltage,now),now,200);
    d.cd_rpm=smooth_reading(cd_rpm,raw.cd_rpm,
                            fresh_window(raw.cd_rpm,now,500),now,70);
    d.speed=smooth_reading(speed,raw.speed,fresh(raw.speed,now),now,90);
    return d; } };

inline float frac_of(const Channel&c,const Reading&r){
  return r.valid?dial_frac(c,r.value):0; }  // same ratio fn as needle/arc
// Delta pill alert level: 0 slate, 1 amber, 2 crimson. Split alone
// (vs DELTA ALERT % of range, double = crimson) or either bank in
// warn/danger. DELTA ALERT=OFF disables only the split term.
inline int delta_alert_level(const Channel&c,float d,const Settings&set,
                             Zone z1,Zone z2){
  if(z1==kDanger||z2==kDanger) return 2;
  if(set.delta_pct>0&&d>(c.hi-c.lo)*set.delta_pct*2/100.0f) return 2;
  if(z1==kWarn||z2==kWarn||delta_hot(c,d,set)) return 1;
  return 0; }
// Short scale-end label: integral ends print bare (-10, 30, 5500, 8),
// fractional ends one decimal (0.6, 1.4, -0.7, 2.1). Short enough to
// sit inside the bezel chord at the dial foot without touching it.
inline void fmt_scale(char*buf,size_t n,float v){
  float iv=(float)(int)(v+(v>=0?0.5f:-0.5f));
  if(fabsf(v-iv)<0.01f||fabsf(v)>=100.0f) snprintf(buf,n,"%.0f",v);
  else snprintf(buf,n,"%.1f",v); }
// Dashboard geometry (0.8.6 single/twin auto; enlarged dials,
// bigger dials, no centre lines,
// tighter twin pairs). Three channel columns; each column is one tight
// Bank 1 / Bank 2 dial pair (never averaged), delta pill underneath.
// No centre comparison bar: the dials already show both banks, a bar
// between them only duplicated the same information at smaller size.
static const float kDialRad=102;     // enlarged (96 in 0.7.0, 60 rows)
static const float kPairHalf=116;    // twin centres at cx +/- 116
static const float kColW=464, kColGap=8, kColX0=16;  // widened to fit
static const float kPanelY=60, kPanelH=436, kDialCy=288;
static const float kSingleRad=126;   // trans/voltage single dial
// One dashboard dial: bezel, glass highlight, needle, value arc, red
// zone (dial()), bank label + optional peak tick. Peak readout is
// drawn by the column under the dial, not floating beside it.
inline void dash_dial(FB&f,float cx,float cy,float rad,const Channel&c,
                      const Reading&r,const char*bank,
                      const Settings&set,const Reading&pk){
  // bezel: layered rings = machined metal edge, inner shadow
  disc(f,cx,cy+3,rad+14,kBlack,0.45f);
  ring(f,cx,cy,rad+13,5,Col{58,68,82},0.95f);   // thicker machined bezel
  ring(f,cx,cy,rad+10,4,Col{30,37,47},1.0f);
  disc(f,cx,cy,rad+10,Col{13,17,23},1.0f);
  // subtle radial face shading (2 layers; 5 alpha discs over the
  // full dial face were a measurable slice of frame time)
  disc(f,cx,cy,rad-6,Col{16,21,28},0.14f);
  disc(f,cx,cy,rad-38,Col{16,21,28},0.14f);
  Channel dc=c; dc.unit=""; dial(f,cx,cy,rad,dc,r,54," ");
  // Value at 54, auto-shrunk to 36 when it would crowd the ticks
  // (4-digit rail psi 3046/5500 is 124px wide at 54, half-width 62
  // against a tick inner radius of rad-36=66; at 36 it is 84 wide).
  { char vb[24]; fmt_val(vb,sizeof vb,c,r);
    Zone vz=zone_of(c,r); Col vc=vz==kDanger?kRed:kWhite;
    if(!r.valid) dashes(f,cx,cy+34,28,8,kFaint);
    else if(text_w(vb,54)>118) text_c(f,cx,cy+20,vb,36,vc);
    else text_c(f,cx,cy+12,vb,54,vc); }
  // glass highlight arc top-left
  arc(f,cx,cy,rad+6,7,3.65f,4.55f,kWhite,0.10f);
  arc(f,cx,cy,rad+6,3,3.75f,4.45f,kWhite,0.12f);
  // Bank label + min/max scale labels stacked in the dial gap, all
  // inside the bezel chord: twin (rad 102) value ends ~cy+53, bank
  // cy+66..76, scale cy+84..94, label outer edge 58 < chord 76 at
  // that depth (bezel face rad+11). Single (rad 126) roomier.
  // Nothing touches the outer bezel ring or the value.
  bool single_dial=rad>110;
  text_c(f,cx,cy+(single_dial?78:66),bank,15,kMuted,3);
  { char lo[20],hi[20]; fmt_scale(lo,sizeof lo,c.lo);
    fmt_scale(hi,sizeof hi,c.hi);
    float dx=single_dial?50:38, sy=cy+(single_dial?98:84);
    text_c(f,cx-dx,sy,lo,15,kFaint,1);
    text_c(f,cx+dx,sy,hi,15,kFaint,1); }
  if(set.show_peaks&&pk.valid){
    // Peak tick crossing the arc at exactly dial_angle(peak) -- the
    // same ratio fn as needle/arc -- dark-outlined so it reads over
    // the blue arc and the red zone alike.
    float a=dial_angle(c,pk.value), ca=cosf(a), sa=sinf(a);
    line(f,cx+(rad-9)*ca,cy+(rad-9)*sa,cx+(rad+9)*ca,cy+(rad+9)*sa,
         7.0f,kBlack,0.85f);
    line(f,cx+(rad-9)*ca,cy+(rad-9)*sa,cx+(rad+9)*ca,cy+(rad+9)*sa,
         4.0f,kWhite,0.98f); } }
inline void telemetry_col(FB&f,float x,const Channel&native,
                          const Reading&nb1,const Reading&nb2,bool single,
                          const Settings&set,uint64_t now_ms,
                          const Reading&npk1=Reading(),
                          const Reading&npk2=Reading(),
                          const char*single_label=NULL,
                          const char*single_pill=NULL){
  Channel c=display_channel(native,set);
  Reading f1=nb1,f2=nb2;
  // Slow-channel window: a 3 s window blinked oil/coolant dark
  // between rotation refreshes (car video 2026-12-17).
  if(!fresh_slow(nb1,now_ms))f1.valid=false;
  if(!fresh_slow(nb2,now_ms))f2.valid=false;
  Reading b1=display_reading(native,f1,set);
  Reading b2=display_reading(native,f2,set);
  Reading pk1=display_reading(native,npk1,set);
  Reading pk2=display_reading(native,npk2,set);
  const float cx=x+kColW/2;
  card(f,x,kPanelY,kColW,kPanelH,kBorderSoft,0.8f);
  rect(f,(int)x+24,(int)kPanelY+1,(int)kColW-48,1,kIceLite,0.06f);
  const char*lab=!strcmp(c.label,"TRANS")?"TRANS TEMP":(!strcmp(c.label,"INTAKE")?"INTAKE TEMP":c.label);
  text_c(f,cx,kPanelY+22,lab,28,kWhite,5);
  const char*u=unit_label(c);
  if(u[0]) text_c(f,cx,kPanelY+60,u,15,kMuted,4);
  Zone z1=zone_of(c,b1),z2=zone_of(c,b2);
  if(single){
    dash_dial(f,cx,kDialCy-6,kSingleRad,c,b1,
              single_label?single_label:(!strcmp(native.id,"voltage")?"BDC":"EGS"),set,pk1);
    pill(f,cx,kPanelY+384,single_pill?single_pill:
         (!strcmp(native.id,"voltage")?"BDC \xC2\xB7 SINGLE":"GEARBOX \xC2\xB7 SINGLE"),16,kMuted,
         kBorderSoft,2);
    if(set.show_peaks&&pk1.valid){
      char pv[24],b[32]; fmt_val(pv,sizeof pv,c,pk1);
      snprintf(b,sizeof b,"PK %s",pv);
      text_c(f,cx,kPanelY+408,b,15,kIceLite,2); }
    return; }
  dash_dial(f,cx-kPairHalf,kDialCy,kDialRad,c,b1,"BANK 1",set,pk1);
  dash_dial(f,cx+kPairHalf,kDialCy,kDialRad,c,b2,"BANK 2",set,pk2);
  // delta pill centred under the pair; peaks flank it when shown
  if(b1.valid&&b2.valid){
    float d=fabsf(b1.value-b2.value);
    int lvl=delta_alert_level(c,d,set,z1,z2);
    bool hot=lvl>=1, crit=lvl>=2;
    char b[40]; int dd=c.decimals;
    if(dd==0) snprintf(b,sizeof b,"\xCE\x94 %.0f",d);
    else if(dd==1) snprintf(b,sizeof b,"\xCE\x94 %.1f",d);
    else snprintf(b,sizeof b,"\xCE\x94 %.2f",d);
    pill(f,cx,kPanelY+384,b,17,crit?kRed:(hot?kAmber:kMuted),
         crit?kRed:(hot?kAmber:kBorderSoft),1.5f);
  } else {
    pill(f,cx,kPanelY+384,"\xCE\x94 --",17,kFaint,kBorderSoft,1.5f); }
  if(set.show_peaks){
    char pv[24],b[32];
    if(pk1.valid){ fmt_val(pv,sizeof pv,c,pk1);
      snprintf(b,sizeof b,"PK %s",pv);
      text_c(f,cx-kPairHalf,kPanelY+408,b,15,kIceLite,2); }
    if(pk2.valid){ fmt_val(pv,sizeof pv,c,pk2);
      snprintf(b,sizeof b,"PK %s",pv);
      text_c(f,cx+kPairHalf,kPanelY+408,b,15,kIceLite,2); } } }
// Car-data strip in the free header space: gear/speed/RPM/temperatures
// from iDrive car data (speed km/h confirmed by Moe 2026-12-17). RPM here is effective_rpm: twin-DME diag primary,
// car-data fallback. Temperatures are the single car-data pair, never
// copied into either bank row.
inline void car_data_strip(FB&f,const State&s,uint64_t now_ms,
                           const Settings&set=Settings()){
  char g[8],sp[16],rp[16],b[80];
  if(fresh_gear(s.gear,now_ms)) gear_text(g,sizeof g,s.gear);
  else snprintf(g,sizeof g,"--");
  if(fresh(s.speed,now_ms)) snprintf(sp,sizeof sp,"%.0f",convert_speed(s.speed.value,set));
  else snprintf(sp,sizeof sp,"--");
  float rpm=0; bool rpm_cd=false;
  if(effective_rpm_fast(s,now_ms,&rpm,&rpm_cd)) snprintf(rp,sizeof rp,"%.0f",rpm);
  else snprintf(rp,sizeof rp,"--");
  (void)rpm_cd;
  snprintf(b,sizeof b,"%s  \xC2\xB7  %s %s  \xC2\xB7  %s RPM",
           g,sp,set.speed_mph?"mph":"km/h",rp);
  pill(f,940,25,b,15,kMuted,kBorderSoft,1.5f); }
// Footer: page dots at fixed centres (page_dot_cx, shared with touch
// hit-testing so a tap on a dot jumps to that page) and a real drawn
// OPTIONS pill button (kOptionsBtn, shared with hit-testing) instead
// of the old plain footer text with an invisible touch corner.
inline void footer_gauges(FB&f,const Settings&set,int page,
                          int press_x=-1,int press_y=-1,int focus_sel=-1){
  int pages=page_count(set), pos=page_position(set,page);
  for(int i=0;i<pages;i++){
    float cx=page_dot_cx(i,pages);
    if(focus_sel==i) ring(f,cx,523.5f,13,3,kIceLite,0.98f);
    if(i==pos) rrect(f,cx-14,520,28,7,3.5f,kIceLite);
    else disc(f,cx,523.5f,3.6f,kFaint,0.55f); }
  text(f,38,512,focus_sel>=0?"ROTATE SELECT  PUSH GO  TILT DOWN BACK"
                            :"TILT UP: PAGE MENU",15,kFaint,2);
  bool pressed=press_x>=0&&rect_hit(kOptionsHit,press_x,press_y);
  if(focus_sel==3) rrect(f,kOptionsBtn.x-4,kOptionsBtn.y-4,
                         kOptionsBtn.w+8,kOptionsBtn.h+8,20,kIceLite,0.98f);
  rrect(f,kOptionsBtn.x,kOptionsBtn.y,kOptionsBtn.w,kOptionsBtn.h,17,
        pressed?kIce:kBorder,0.95f);
  rrect(f,kOptionsBtn.x+1,kOptionsBtn.y+1,kOptionsBtn.w-2,kOptionsBtn.h-2,
        16,pressed?kNavy:kFace,0.94f);
  text_c(f,kOptionsBtn.x+kOptionsBtn.w/2,kOptionsBtn.y+12,"OPTIONS",15,
         pressed?kWhite:kMuted,2); }
inline void exit_button(FB&f,int press_x=-1,int press_y=-1,
                        bool focused=false){
  bool pressed=press_x>=0&&rect_hit(kExitHit,press_x,press_y);
  if(focused) rrect(f,kExitBtn.x-4,kExitBtn.y-4,kExitBtn.w+8,
                    kExitBtn.h+8,22,kIceLite,0.98f);
  rrect(f,kExitBtn.x,kExitBtn.y,kExitBtn.w,kExitBtn.h,19,pressed?kRed:kBorder,0.95f);
  rrect(f,kExitBtn.x+1,kExitBtn.y+1,kExitBtn.w-2,kExitBtn.h-2,18,pressed?Col{90,18,32}:kFace,0.94f);
  float cx=kExitBtn.x+24,cy=kExitBtn.y+kExitBtn.h/2;
  line(f,cx-7,cy-7,cx+7,cy+7,3,kWhite); line(f,cx+7,cy-7,cx-7,cy+7,3,kWhite);
  text(f,kExitBtn.x+42,kExitBtn.y+13,"EXIT",15,kMuted,2); }
inline void render_gauges(FB&f,const State&s,int page,uint64_t now_ms,
                          const Settings&set,const Peaks&peaks,
                          int press_x=-1,int press_y=-1,int focus_sel=-1){
  header(f,"MDECK GAUGES",s);
  car_data_strip(f,s,now_ms,set);
  exit_button(f,press_x,press_y,focus_sel==4);
  // p1 Engine boost/oil/coolant, p2 intake/oil-press/trans(single),
  // p3 Fuelling lambda/rail/voltage(single BDC). No custom page.
  static const int pages[3][3]={{0,1,2},{4,5,-1},{8,6,9}};
  int pgnum=((page%3)+3)%3;
  for(int i=0;i<3;i++){
    float x=kColX0+i*(kColW+kColGap);
    int ci=pages[pgnum][i];
    if(ci<0||ci==3) telemetry_col(f,x,kChannels[3],s.trans,s.trans,true,set,
                                  now_ms,peaks.trans,peaks.trans);
    else if(ci==9) telemetry_col(f,x,kChannels[9],s.voltage,s.voltage,true,set,
                                  now_ms,peaks.voltage,peaks.voltage);
    else if(!kChannels[ci].twin){
      // Single-sensor channel (oil pressure): one big dial from
      // DME1 0x12 only, in twin AND single-DME layouts alike. The
      // DME2 substitute value is never shown and there is no delta.
      telemetry_col(f,x,kChannels[ci],s.bank[0].ch[ci],
                    s.bank[0].ch[ci],true,set,now_ms,
                    peaks.bank[0][ci],peaks.bank[0][ci],"DME 12",
                    "SINGLE SENSOR");
    } else { int sb=0;
      if(single_dme_layout(set.dme_mode,s,&sb)){
        // One DME fitted (or forced): one big dial per channel from
        // the present DME, never a dead Bank 2 dial / delta pill.
        char lab[16]; snprintf(lab,sizeof lab,"DME %02X",bank_ecu(sb));
        telemetry_col(f,x,kChannels[ci],s.bank[sb].ch[ci],
                      s.bank[sb].ch[ci],true,set,now_ms,
                      peaks.bank[sb][ci],peaks.bank[sb][ci],lab,
                      set.dme_mode==kDmeAuto?"SINGLE DME \xC2\xB7 AUTO"
                                            :"SINGLE DME");
      } else
        telemetry_col(f,x,kChannels[ci],s.bank[0].ch[ci],
                      s.bank[1].ch[ci],false,set,now_ms,
                      peaks.bank[0][ci],peaks.bank[1][ci]); } }
  footer_gauges(f,set,pgnum,press_x,press_y,focus_sel); }
inline void render_gauges(FB&f,const State&s,int page,uint64_t now_ms,
                          const Settings&set,int press_x=-1,int press_y=-1){
  Peaks none; render_gauges(f,s,page,now_ms,set,none,press_x,press_y); }
inline void render_gauges(FB&f,const State&s,int page,uint64_t now_ms){
  render_gauges(f,s,page,now_ms,Settings()); }
// Settings menu: charcoal rows, original twin-dial mark on the
// selected row, blue value pill while editing. Wheel scroll / push edit-save /
// back cancel-close (see settings.hpp). Editable any time, no park gate.
inline void render_settings(FB&f,const State&s,const Settings&set,
                            const MenuState&m,uint64_t now_ms){
  header(f,"MDECK SETTINGS",s);
  car_data_strip(f,s,now_ms,set); exit_button(f,m.press_x,m.press_y);
  const float x=kMenuX,w=kMenuW,row_h=kMenuRowH,gap=kMenuGap,y0=kMenuY0;
  for(int i=0;i<kMenuRows;i++){
    float y=y0+i*(row_h+gap); bool sel=(i==m.sel);
    bool pressed=m.press_x>=0&&menu_row_at(m.press_x,m.press_y)==i;
    rrect(f,x+2,y+4,w,row_h,14,kBlack,0.28f);
    rrect(f,x,y,w,row_h,14,pressed?kIceLite:(sel?kIce:kBorder));
    rrect(f,x+1,y+1,w-2,row_h-2,13,sel?Col{20,28,38}:kRow);
    // Twin-dial mark only on the selected row, in a reserved slot:
    // every label starts at x+92 whether selected or not, so the mark
    // never crowds or shifts the label.
    if(sel) mdeck_mark(f,x+24,y+15,17);
    text(f,x+92,y+14,menu_label(i),20,sel?kWhite:kMuted,3);
    bool armed=(i==m.confirm_row);
    char v[40];
    if(armed) snprintf(v,sizeof v,"PUSH AGAIN");
    else menu_value_text(i,set,v,sizeof v);
    bool editing=sel&&m.editing;
    bool chev=sel&&i<kMenuRows-2;  // PUSH rows are not adjustable
    float vw=text_w(v,20,2.5f)+(chev?92:44), vx=x+w-28-vw;
    Col pill_edge=editing?kIce:(armed?(i==kMenuRows-1?kRed:kAmber)
                                      :kBorderSoft);
    rrect(f,vx,y+11,vw,row_h-22,(row_h-22)/2,pill_edge,
          (editing||armed)?1.0f:0.85f);
    if(!editing) rrect(f,vx+1,y+12,vw-2,row_h-24,(row_h-24)/2,
                       armed?Col{52,26,18}:kFace,0.94f);
    text_c(f,vx+vw/2,y+14,v,20,
           editing?kWhite:(armed?kWhite:(sel?kIceLite:kMuted)),2.5f);
    if(chev){  // drawn chevrons: no < > glyphs in the font atlas
      float cy=y+row_h/2;
      line(f,vx+24,cy-7,vx+15,cy,2.4f,kWhite);
      line(f,vx+15,cy,vx+24,cy+7,2.4f,kWhite);
      line(f,vx+vw-24,cy-7,vx+vw-15,cy,2.4f,kWhite);
      line(f,vx+vw-15,cy,vx+vw-24,cy+7,2.4f,kWhite); } }
  { bool pressed=m.press_x>=0&&rect_hit(kBackHit,m.press_x,m.press_y);
    rrect(f,kBackBtn.x,kBackBtn.y,kBackBtn.w,kBackBtn.h,19,pressed?kIce:kBorder,0.95f);
    rrect(f,kBackBtn.x+1,kBackBtn.y+1,kBackBtn.w-2,kBackBtn.h-2,18,pressed?kNavy:kFace,0.94f);
    float cy=kBackBtn.y+kBackBtn.h/2;
    line(f,kBackBtn.x+34,cy-8,kBackBtn.x+22,cy,3,kWhite);
    line(f,kBackBtn.x+22,cy,kBackBtn.x+34,cy+8,3,kWhite);
    text(f,kBackBtn.x+52,kBackBtn.y+13,"BACK",15,kMuted,2); }
  // Footer centre, clear of BACK (ends x=202): toast after a PUSH
  // action, confirm prompt while armed, else the wheel hint. The
  // toast pill replaces the hint, so it overlaps no control.
  if(m.toast){
    const char*t=m.toast==1?"PEAKS RESET":"DEFAULTS RESET";
    float tw=text_w(t,15,2.2f)+64;
    rrect(f,720-tw/2,499,tw,36,18,kIce,0.95f);
    rrect(f,721-tw/2,500,tw-2,34,17,kFace,0.94f);
    float cx=720-tw/2+24,cy=517;  // drawn check, no glyph needed
    line(f,cx-7,cy,cx-2,cy+6,3,kIceLite);
    line(f,cx-2,cy+6,cx+8,cy-7,3,kIceLite);
    text(f,cx+18,511,t,15,kWhite,2.2f); }
  else if(m.confirm_row>=0)
    text_c(f,720,511,m.confirm_row==kMenuRows-1
      ?"PUSH AGAIN TO RESET DEFAULTS  ·  BACK CANCELS"
      :"PUSH AGAIN TO RESET PEAKS  ·  BACK CANCELS",15,kAmber,2.2f);
  else
    text_c(f,720,511,m.editing?"WHEEL CHANGE  PUSH SAVE  BACK CANCEL"
                           :"WHEEL  PUSH  BACK",15,kMuted,2.2f); }
#ifdef MDECK_SIM
inline State sim_gauges(){ State s; s.sim=true;
  s.dme_presence[0]=s.dme_presence[1]=kDmePresent;
  float v[2][10]={{18.4f,104,96,0,38,2.83f,210,12.5f,0.86f,14.2f},{17.9f,107,97,0,41,0.48f,205,11.8f,0.88f,14.2f}};  // oil press: photo fixture 41 psi DME1; 0.48 bar = 7 psi DME2 substitute, must never render
  for(int b=0;b<2;b++)for(int i=0;i<10;i++){ s.bank[b].ch[i].valid=true; s.bank[b].ch[i].value=v[b][i]; }
  s.trans.valid=true; s.trans.value=88;
  s.voltage.valid=true; s.voltage.value=14.2f;
  s.speed.valid=true; s.speed.value=104;  // km/h layout
  s.gear.valid=true; s.gear.gear=3; s.gear.raw_code=7;
  s.cd_rpm.valid=true; s.cd_rpm.value=6600;
  s.cd_coolant.valid=true; s.cd_coolant.value=96;
  s.cd_oil.valid=true; s.cd_oil.value=104; return s; }
inline Peaks sim_peaks(const State&s){ Peaks pk; pk.observe_state(s);
  // Peaks above the live sim values so markers/PK readouts show.
  pk.bank[0][0].value=21.6f; pk.bank[1][0].value=20.9f;   // boost
  pk.bank[0][1].value=112;   pk.bank[1][1].value=115;     // oil temp
  pk.bank[0][2].value=101;   pk.bank[1][2].value=102;     // coolant
  pk.bank[0][5].valid=true; pk.bank[0][5].value=3.4f;  // oil press peak, DME1 only
  pk.trans.value=94; return pk; }
#endif  // MDECK_SIM: mock data is desktop-only, never in the car binary
} // namespace mdeck
