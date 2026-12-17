// Editable Gauges settings (gauges only; core/render stay shared copies).
// OPTION button opens the menu: wheel scrolls, push edits/saves, back
// cancels an edit or closes. No park warning: settings are editable
// whenever the app is on screen. Persisted as plain text in the app's
// private data dir (Lifecycle::data_dir) by main; parse is tolerant --
// unknown/invalid lines are ignored, values are clamped, never trusted.
// Canonical channel values never change; conversion is display-only.
#pragma once
#include "core.hpp"
namespace mdeck {
struct Settings {
  bool pressure_bar;   // false = PSI, true = bar (all pressure channels)
  bool temp_f;         // false = degC, true = degF (all temp channels)
  bool speed_mph;      // false = km/h, true = mph (car-data strip)
  int start_page;      // 0..2 fixed pages, 3 = custom page
  int custom[3];       // channel indices for the custom page rows
  int delta_pct;       // bank-delta warning threshold, % of range; 0 = off
  int warn_margin;     // -1 early, 0 normal, +1 late (warn/danger shift)
  bool show_peaks;     // session peaks hidden unless turned on (clean default)
  int dme_mode;        // kDmeAuto/kDmeTwin/kDmeSingle (core.hpp)
  Settings():pressure_bar(false),temp_f(false),speed_mph(false),
             start_page(0),delta_pct(8),warn_margin(0),show_peaks(false),
             dme_mode(kDmeAuto){
    custom[0]=0; custom[1]=1; custom[2]=2; }
  bool operator==(const Settings&o) const {
    return pressure_bar==o.pressure_bar&&temp_f==o.temp_f&&
      speed_mph==o.speed_mph&&start_page==o.start_page&&dme_mode==o.dme_mode&&
      custom[0]==o.custom[0]&&custom[1]==o.custom[1]&&
      custom[2]==o.custom[2]&&delta_pct==o.delta_pct&&
      warn_margin==o.warn_margin&&show_peaks==o.show_peaks; }
  bool operator!=(const Settings&o) const { return !(*this==o); }
};
inline void settings_sanitize(Settings&s){
  if(s.start_page<0)s.start_page=0; if(s.start_page>2)s.start_page=2;
  for(int i=0;i<3;i++){ if(s.custom[i]<0)s.custom[i]=0;
    if(s.custom[i]>=kChannelCount)s.custom[i]=kChannelCount-1; }
  if(s.delta_pct<0)s.delta_pct=0; if(s.delta_pct>20)s.delta_pct=20;
  if(s.warn_margin<-1)s.warn_margin=-1; if(s.warn_margin>1)s.warn_margin=1;
  if(s.dme_mode<kDmeAuto)s.dme_mode=kDmeAuto;
  if(s.dme_mode>kDmeSingle)s.dme_mode=kDmeSingle; }
inline int page_count(const Settings&){ return 3; }  // Engine, Drivetrain, Fuelling
inline int page_position(const Settings&,int page){
  return ((page%3)+3)%3; }
inline int next_page(const Settings&,int page,int dir){
  return ((page+(dir<0?-1:1))%3+3)%3; }
// Wheel on the main screen: one page per detent (a coalesced multi-
// detent event must not collapse to a single step), wrapping both ways.
inline int wheel_page(const Settings&,int page,int detents){
  return ((page+detents)%3+3)%3; }
// ---- persistence: one key=value per line, versioned header ----
inline int settings_serialize(const Settings&s,char*out,size_t n){
  return snprintf(out,n,
    "MDECK-GAUGES-SETTINGS 1\npressure=%s\ntemp=%s\nspeed=%s\n"
    "start_page=%d\ncustom1=%d\ncustom2=%d\ncustom3=%d\n"
    "delta_pct=%d\nwarn_margin=%d\npeaks=%s\ndme_mode=%s\n",
    s.pressure_bar?"bar":"psi",s.temp_f?"f":"c",s.speed_mph?"mph":"kmh",
    s.start_page+1,s.custom[0],s.custom[1],s.custom[2],
    s.delta_pct,s.warn_margin,s.show_peaks?"on":"off",
    s.dme_mode==kDmeTwin?"twin":(s.dme_mode==kDmeSingle?"single":"auto")); }
inline bool settings_parse(const char*text,Settings*out){
  if(!text||!out)return false;
  Settings s=*out; bool any=false;
  const char*p=text;
  while(*p){ const char*e=strchr(p,'\n'); size_t len=e?(size_t)(e-p):strlen(p);
    char line[64]; if(len>=sizeof line)len=sizeof line-1;
    memcpy(line,p,len); line[len]=0;
    char*eq=strchr(line,'=');
    if(eq){ *eq=0; const char*v=eq+1; bool known=true;
      // Strict values: a corrupt line is ignored, never coerced to a
      // default unit/page the user did not choose.
      char*end=NULL; long num=strtol(v,&end,10);
      bool isnum=end!=v&&*end==0;
      if(!strcmp(line,"pressure")&&(!strcmp(v,"bar")||!strcmp(v,"psi")))
        s.pressure_bar=!strcmp(v,"bar");
      else if(!strcmp(line,"temp")&&(!strcmp(v,"f")||!strcmp(v,"c")))
        s.temp_f=!strcmp(v,"f");
      else if(!strcmp(line,"speed")&&(!strcmp(v,"mph")||!strcmp(v,"kmh")))
        s.speed_mph=!strcmp(v,"mph");
      else if(!strcmp(line,"start_page")&&isnum)s.start_page=(int)num-1;
      else if(!strcmp(line,"custom1")&&isnum)s.custom[0]=(int)num;
      else if(!strcmp(line,"custom2")&&isnum)s.custom[1]=(int)num;
      else if(!strcmp(line,"custom3")&&isnum)s.custom[2]=(int)num;
      else if(!strcmp(line,"delta_pct")&&isnum)s.delta_pct=(int)num;
      else if(!strcmp(line,"warn_margin")&&isnum)s.warn_margin=(int)num;
      else if(!strcmp(line,"peaks")&&(!strcmp(v,"on")||!strcmp(v,"off")))
        s.show_peaks=!strcmp(v,"on");
      else if(!strcmp(line,"dme_mode")&&(!strcmp(v,"auto")||
              !strcmp(v,"twin")||!strcmp(v,"single")))
        s.dme_mode=!strcmp(v,"twin")?kDmeTwin:
                   (!strcmp(v,"single")?kDmeSingle:kDmeAuto);
      else known=false;
      if(known)any=true; }
    if(!e)break; p=e+1; }
  if(!any)return false;
  settings_sanitize(s); *out=s; return true; }
inline bool settings_save_file(const char*path,const Settings&s){
  if(!path||!path[0])return false;
  char tmp[512]; snprintf(tmp,sizeof tmp,"%s.tmp",path);
  FILE*f=fopen(tmp,"w"); if(!f)return false;
  char buf[256]; int n=settings_serialize(s,buf,sizeof buf);
  bool ok=n>0&&(int)fwrite(buf,1,(size_t)n,f)==n;
  if(fclose(f)!=0)ok=false;
  if(ok&&rename(tmp,path)!=0)ok=false;
  if(!ok)remove(tmp);
  return ok; }
inline bool settings_load_file(const char*path,Settings*out){
  if(!path||!path[0]||!out)return false;
  FILE*f=fopen(path,"r"); if(!f)return false;
  char buf[1024]; size_t n=fread(buf,1,sizeof buf-1,f); fclose(f);
  buf[n]=0; return settings_parse(buf,out); }
// ---- unit conversion for display (native values never mutated) ----
inline bool channel_is_temp(const Channel&c){ return !strcmp(c.unit,"C"); }
inline bool channel_is_pressure(const Channel&c){
  return !strcmp(c.unit,"psi")||!strcmp(c.unit,"bar"); }
inline float convert_value(const Channel&c,float v,const Settings&s){
  if(channel_is_temp(c)) return s.temp_f?v*1.8f+32.0f:v;
  if(!strcmp(c.unit,"psi")) return s.pressure_bar?v/14.5037738f:v;
  if(!strcmp(c.unit,"bar")) return s.pressure_bar?v:v*14.5037738f;
  return v; }
inline float convert_delta(const Channel&c,float d,const Settings&s){
  if(channel_is_temp(c)) return s.temp_f?d*1.8f:d;
  if(!strcmp(c.unit,"psi")) return s.pressure_bar?d/14.5037738f:d;
  if(!strcmp(c.unit,"bar")) return s.pressure_bar?d:d*14.5037738f;
  return d; }
inline float convert_speed(float kmh,const Settings&s){
  return s.speed_mph?kmh*0.621371f:kmh; }
inline float convert_temp(float c,const Settings&s){
  return s.temp_f?c*1.8f+32.0f:c; }
// Display copy of a channel: warn margin applied in native units first
// (early = thresholds bite sooner), then range/thresholds converted.
inline Channel display_channel(const Channel&c,const Settings&s){
  Channel d=c; float range=c.hi-c.lo, shift=s.warn_margin*0.05f*range;
  d.warn_hi=c.warn_hi+shift; d.danger_hi=c.danger_hi+shift;
  d.warn_lo=c.warn_lo-shift; d.danger_lo=c.danger_lo-shift;
  if(d.warn_hi>d.hi)d.warn_hi=d.hi;
  if(d.danger_hi>d.hi)d.danger_hi=d.hi;
  if(d.warn_lo<d.lo)d.warn_lo=d.lo;
  if(d.danger_lo<d.lo)d.danger_lo=d.lo;
  // Hard red zones: WARNINGS=LATE must not push lambda lean danger
  // past 1.05 or voltage overvoltage danger past 15.2 V.
  if(!strcmp(c.id,"afr")&&d.danger_hi>1.05f)d.danger_hi=1.05f;
  if(!strcmp(c.id,"voltage")&&d.danger_hi>15.2f)d.danger_hi=15.2f;
  if(d.warn_hi>d.danger_hi)d.warn_hi=d.danger_hi;
  d.lo=convert_value(c,c.lo,s); d.hi=convert_value(c,c.hi,s);
  d.warn_lo=convert_value(c,d.warn_lo,s);
  d.warn_hi=convert_value(c,d.warn_hi,s);
  d.danger_lo=convert_value(c,d.danger_lo,s);
  d.danger_hi=convert_value(c,d.danger_hi,s);
  if(channel_is_temp(c)) d.unit=s.temp_f?"\xC2\xB0""F":"C";
  else if(channel_is_pressure(c)) d.unit=s.pressure_bar?"bar":"psi";
  if(!strcmp(c.id,"boost")) d.decimals=s.pressure_bar?2:1;
  else if(!strcmp(c.id,"oilpress")) d.decimals=s.pressure_bar?1:0;
  else if(!strcmp(c.id,"rail")){ d.decimals=0;
    // Auto-scaled nice ceiling (was 350 bar = 5076 psi): the scale
    // label reads clean and the danger zone gets visible arc instead
    // of a sliver at the dial foot. Warn/danger stay exact converted.
    d.hi=s.pressure_bar?380.0f:5500.0f; }
  return d; }
inline Reading display_reading(const Channel&c,const Reading&r,
                               const Settings&s){
  Reading d=r; if(r.valid)d.value=convert_value(c,r.value,s); return d; }
// Delta warning: true when the bank split alone should flag amber.
// Zone warn/danger colouring is separate and always applies.
inline bool delta_hot(const Channel&disp,float delta,const Settings&s){
  return s.delta_pct>0&&delta>(disp.hi-disp.lo)*s.delta_pct/100.0f; }
// ---- menu model ----
enum { kMenuRows=7 };
inline const char* menu_label(int row){
  static const char*kLabels[kMenuRows]={
    "UNITS","DME MODE","DELTA ALERT","WARNINGS","SHOW PEAKS",
    "RESET PEAKS","RESET DEFAULTS"};
  return (row>=0&&row<kMenuRows)?kLabels[row]:""; }
inline bool units_metric(const Settings&s){
  return s.pressure_bar&&!s.temp_f&&!s.speed_mph; }
inline bool units_imperial(const Settings&s){
  return !s.pressure_bar&&s.temp_f&&s.speed_mph; }
inline bool units_canada(const Settings&s){  // psi, degC, km/h (default)
  return !s.pressure_bar&&!s.temp_f&&!s.speed_mph; }
inline void set_units(Settings&s,bool imperial){
  s.pressure_bar=!imperial; s.temp_f=imperial; s.speed_mph=imperial; }
inline void set_units_preset(Settings&s,int preset){  // 0 metric 1 canada 2 imperial
  if(preset==0) set_units(s,false);
  else if(preset==2) set_units(s,true);
  else { s.pressure_bar=false; s.temp_f=false; s.speed_mph=false; } }
inline int units_preset(const Settings&s){
  return units_metric(s)?0:(units_imperial(s)?2:1); }
inline void menu_value_text(int row,const Settings&s,char*out,size_t n){
  switch(row){
    case 0: snprintf(out,n,"%s",units_metric(s)?"METRIC":
                     (units_imperial(s)?"IMPERIAL":"CANADA")); break;
    case 1: snprintf(out,n,"%s",s.dme_mode==kDmeTwin?"TWIN":
                     (s.dme_mode==kDmeSingle?"SINGLE":"AUTO")); break;
    case 2: snprintf(out,n,"%s",s.delta_pct==0?"OFF":
                     (s.delta_pct<=4?"SENSITIVE":
                      (s.delta_pct<=8?"NORMAL":"TRACK"))); break;
    case 3: snprintf(out,n,"%s",s.warn_margin<0?"EARLY":
                     (s.warn_margin>0?"LATE":"NORMAL")); break;
    case 4: snprintf(out,n,"%s",s.show_peaks?"ON":"OFF"); break;
    default: snprintf(out,n,"PUSH"); break; } }
struct MenuState { bool open; int sel; bool editing; Settings backup;
  int press_x,press_y;  // finger-down pos for touch highlight, -1 = none
  int confirm_row;      // PUSH row armed for a confirming 2nd push, -1 none
  int toast;            // 0 none, 1 peaks reset, 2 defaults reset (footer)
  MenuState():open(false),sel(0),editing(false),press_x(-1),press_y(-1),
              confirm_row(-1),toast(0){} };
// kMenuChanged = live edit preview only (do NOT persist: Back must still
// be able to cancel it). Persist on kMenuSaved/kMenuReset/kMenuClosed.
enum MenuAction { kMenuNone=0,kMenuChanged,kMenuClosed,kMenuReset,kMenuSaved,kMenuResetPeaks };
// Adjust the selected setting by dir detents (live preview while editing).
inline void menu_adjust(Settings&s,int row,int dir){
  if(dir==0)return; int step=dir>0?1:-1;
  // UNITS/SHOW PEAKS direction-set: multi-detent cannot toggle back.
  if(row==0){ int pr=units_preset(s)+(dir>0?1:-1); if(pr<0)pr=0; if(pr>2)pr=2; set_units_preset(s,pr); return; }
  if(row==1){ int dm=s.dme_mode+(dir>0?1:-1);  // direction-set, clamped
    s.dme_mode=dm<kDmeAuto?kDmeAuto:(dm>kDmeSingle?kDmeSingle:dm);
    settings_sanitize(s); return; }
  if(row==4){ s.show_peaks=dir>0; return; }
  for(int i=0;i<(dir>0?dir:-dir);i++){
    switch(row){
      case 2: { static const int kSteps[]={0,4,8,16};
                int idx=s.delta_pct==0?0:(s.delta_pct<=4?1:(s.delta_pct<=8?2:3));
                idx=(idx+(step>0?1:3))%4; s.delta_pct=kSteps[idx]; } break;
      case 3: s.warn_margin+=step; break;
      default: break; } }
  settings_sanitize(s); }
inline void menu_open(MenuState&m){
  m.open=true; m.editing=false; m.confirm_row=-1; m.toast=0; }
// Wheel: scroll selection, or change value while editing. Scrolling
// away disarms a PUSH confirmation and clears the toast.
inline MenuAction menu_scroll(MenuState&m,Settings&s,int detents){
  if(!m.open||detents==0)return kMenuNone;
  m.confirm_row=-1; m.toast=0;
  if(m.editing){ menu_adjust(s,m.sel,detents); return kMenuChanged; }
  m.sel=((m.sel+detents)%kMenuRows+kMenuRows)%kMenuRows;
  return kMenuNone; }
// Push: start editing / save edit / PUSH row. A PUSH (reset) row never
// fires on the first push: it arms (value reads PUSH AGAIN, footer
// asks to confirm), a second push on the same row runs it and leaves
// a footer toast. Scroll/back/other-row tap disarms without firing.
inline MenuAction menu_push(MenuState&m,Settings&s){
  if(!m.open)return kMenuNone;
  if(m.sel>=kMenuRows-2&&!m.editing){
    if(m.confirm_row!=m.sel){ m.confirm_row=m.sel; m.toast=0;
      return kMenuNone; }
    m.confirm_row=-1;
    if(m.sel==kMenuRows-2){ m.toast=1; return kMenuResetPeaks; }
    s=Settings(); m.toast=2; return kMenuReset; }
  m.toast=0;
  if(!m.editing){ m.backup=s; m.editing=true; return kMenuNone; }
  m.editing=false; settings_sanitize(s); return kMenuSaved; }
// Back: disarm confirmation, else cancel edit (restore), else close.
inline MenuAction menu_back(MenuState&m,Settings&s){
  if(!m.open)return kMenuNone;
  if(m.confirm_row>=0){ m.confirm_row=-1; return kMenuNone; }
  m.toast=0;
  if(m.editing){ s=m.backup; m.editing=false; return kMenuNone; }
  m.open=false; return kMenuClosed; }
// OPTION again: close, keeping any live edit (never fires a PUSH row).
inline MenuAction menu_close_commit(MenuState&m,Settings&s){
  if(!m.open)return kMenuNone;
  m.editing=false; m.open=false; m.confirm_row=-1; m.toast=0;
  settings_sanitize(s); return kMenuClosed; }
// ---- touch: gesture classifier + hit geometry ----
// SDK contract (docs/api.md "Touch pointer input"): commit a tap on Up,
// discard it on Cancel. The old code acted on Down and, in the menu,
// could only select a row / toggle edit mode: no touch path ever
// changed a value, and there was no swipe at all. Phases mirror
// nbt::touch::Phase values; main passes (int)ev.phase, keeping this
// header SDK-free and unit-testable.
enum TouchPhase { kTouchDown=1, kTouchMove=2, kTouchUp=3, kTouchCancel=4 };
enum GestureKind { kGestureNone=0, kGestureTap, kGestureSwipe };
struct Gesture { int kind,x,y,dx,dy;  // x,y = where the finger landed
  Gesture():kind(kGestureNone),x(0),y(0),dx(0),dy(0){} };
struct TouchTracker {
  bool active; int x0,y0,x,y;
  TouchTracker():active(false),x0(0),y0(0),x(0),y(0){}
  Gesture feed(int phase,int px,int py){
    Gesture g;
    if(phase==kTouchDown){ active=true; x0=x=px; y0=y=py; return g; }
    if(phase==kTouchMove){ if(active){ x=px; y=py; } return g; }
    if(phase==kTouchCancel){ active=false; return g; }  // discard
    if(phase!=kTouchUp||!active) return g;
    active=false; x=px; y=py;
    g.x=x0; g.y=y0; g.dx=px-x0; g.dy=py-y0;
    int ax=g.dx<0?-g.dx:g.dx, ay=g.dy<0?-g.dy:g.dy;
    if(ax<28&&ay<28) g.kind=kGestureTap;               // finger jitter ok
    else if((ax>=56&&ax*2>=ay*3)||(ay>=56&&ay*2>=ax*3))
      g.kind=kGestureSwipe;                            // dominant axis
    return g; }  // a short/diagonal drag is neither: nothing fires
};
// Signed step count for a swipe: 1 per `per` px past the first, capped.
inline int swipe_steps(int dist,int per){
  int a=dist<0?-dist:dist, n=1+(a-56)/per;
  if(n>5)n=5;
  return dist<0?-n:n; }

struct Rect { int x,y,w,h; };
inline bool rect_hit(const Rect&r,int x,int y){
  return x>=r.x&&x<r.x+r.w&&y>=r.y&&y<r.y+r.h; }
// OPTIONS pill drawn in the footer (render + hit share this rect; the
// old hit zone was an invisible x>1080,y>500 corner over plain text).
// OPTIONS flush with the header rule / panel right edge (x+w=1402).
static const Rect kOptionsBtn={1238,499,164,36};
static const Rect kOptionsHit={1208,489,212,51};  // padded for a finger
// EXIT pinned flush right (x+w=1402) at a fixed x: the SIM / NO DIAG /
// LIVE status pill grows leftwards from its own fixed right edge
// (kStatusRight in render.hpp) and can never move EXIT.
static const Rect kExitBtn={1298,8,104,38};
static const Rect kExitHit={1290,2,120,52};  // visible X EXIT in header
static const Rect kBackBtn={38,494,164,38};
static const Rect kBackHit={30,486,180,54};  // visible BACK in settings
// Settings rows: one geometry for render and hit-testing. Row hit area
// fills the full 44px pitch (the old code left the 4px gap dead and
// the 240px margins on both sides did nothing at all).
static const int kMenuX=240,kMenuW=960,kMenuY0=68,kMenuRowH=48,kMenuGap=6;
inline Rect menu_row_rect(int row){
  Rect r={kMenuX,kMenuY0+row*(kMenuRowH+kMenuGap),kMenuW,kMenuRowH};
  return r; }
inline int menu_row_at(int x,int y){
  if(x<kMenuX-20||x>=kMenuX+kMenuW+20) return -1;
  int rel=y-kMenuY0;
  if(rel<0) return -1;
  int row=rel/(kMenuRowH+kMenuGap);
  return row<kMenuRows?row:-1; }
// Page dots in the footer: tap one to jump straight to that page.
// Centres must match footer_gauges() in app_render.hpp.
inline int page_dot_cx(int page,int pages){
  return 720+(int)((page-(pages-1)/2.0f)*56); }
inline int page_dot_at(int x,int y,int pages){
  if(y<492) return -1;
  for(int i=0;i<pages;i++){
    int cx=page_dot_cx(i,pages);
    if(x>=cx-28&&x<cx+28) return i; }
  return -1; }
// Tap in the settings menu. Left half of a row steps its value back,
// right half steps it forward, applied and persisted immediately (no
// edit mode needed by touch; a controller edit in progress is first
// committed). RESET needs a confirming second tap. A tap anywhere off
// the rows (margins, header, footer) closes, committing any edit.
inline MenuAction menu_touch_tap(MenuState&m,Settings&s,int x,int y){
  if(rect_hit(kBackHit,x,y)) return menu_close_commit(m,s);
  int row=menu_row_at(x,y);
  if(row<0) return menu_close_commit(m,s);
  if(row>=kMenuRows-2){  // PUSH rows: first tap arms, second confirms
    if(m.editing) menu_push(m,s);  // commit live edit first
    m.sel=row;
    return menu_push(m,s); }  // arm -> kMenuNone, confirm -> reset action
  m.confirm_row=-1; m.toast=0;
  if(m.editing) menu_push(m,s);  // commit live edit, value kept
  m.sel=row;
  menu_adjust(s,row,x<kMenuX+kMenuW/2?-1:1);
  return kMenuSaved; }  // applied now: persist (kMenuChanged is preview)
// Swipe in the settings menu: horizontal on a row adjusts it (steps by
// distance), vertical scrolls the selection (swipe up = selection
// moves down, clamped, no wrap). Reset row never fires from a swipe.
inline MenuAction menu_touch_swipe(MenuState&m,Settings&s,
                                   int x,int y,int dx,int dy){
  m.confirm_row=-1; m.toast=0;  // a swipe never fires a PUSH row
  int ax=dx<0?-dx:dx, ay=dy<0?-dy:dy;
  if(ax>=ay){ int row=menu_row_at(x,y);
    if(row<0||row>=kMenuRows-2) return kMenuNone;
    if(m.editing) menu_push(m,s);
    m.sel=row;
    menu_adjust(s,row,swipe_steps(dx,110));
    return kMenuSaved; }
  if(m.editing) menu_push(m,s);
  m.sel-=swipe_steps(dy,44);
  if(m.sel<0)m.sel=0;
  if(m.sel>=kMenuRows)m.sel=kMenuRows-1;
  return kMenuNone; }
// ---- declared live-settings mirror (release/package.args --setting) ----
// Manager/phone edits arrive via Lifecycle::settings() + tick()
// settings_changed (SDK lifecycle.hpp/settings.hpp). Keys mirror the
// OPTIONS rows (reset defaults has no manager equivalent). Manager
// limits (manager tools/package.py + docs/app-bridge.md): at most 12
// settings, at most 6 choices each, key [a-z][a-z0-9_]{0,15}, choice
// [a-z0-9_-]{1,12}. So the declared custom-row choices are a 6-channel
// subset (boost/oiltemp/coolant/trans/oilpress/lambda) and delta_pct
// omits the OPTIONS-only 6/10 steps; the on-car OPTIONS menu keeps
// all 9 channels and all 8 delta steps. This mapper accepts every
// channel token / delta step anyway, so widening the declaration
// later needs no code change. Unknown key/value: ignored, never
// coerced (returns false, Settings untouched for that pair).
inline int live_channel_index(const char*v){
  static const char*kTok[kChannelCount]={
    "boost","oiltemp","coolant","trans","intake",
    "oilpress","rail","timing","lambda","voltage"};
  for(int i=0;i<kChannelCount;i++) if(!strcmp(v,kTok[i])) return i;
  return -1; }
inline bool settings_apply_live_pair(Settings&s,const char*key,
                                     const char*value){
  if(!key||!value||!value[0]) return false;
  if(!strcmp(key,"units")){
    if(!strcmp(value,"metric")){ set_units(s,false); return true; }
    if(!strcmp(value,"imperial")){ set_units(s,true); return true; }
    if(!strcmp(value,"canada")){ set_units_preset(s,1); return true; }
    return false; }
  if(!strcmp(key,"delta_alert")){
    if(!strcmp(value,"off")){ s.delta_pct=0; return true; }
    if(!strcmp(value,"sensitive")){ s.delta_pct=4; return true; }
    if(!strcmp(value,"normal")){ s.delta_pct=8; return true; }
    if(!strcmp(value,"track")){ s.delta_pct=16; return true; }
    return false; }
  if(!strcmp(key,"warnings")){
    if(!strcmp(value,"early")){ s.warn_margin=-1; return true; }
    if(!strcmp(value,"normal")){ s.warn_margin=0; return true; }
    if(!strcmp(value,"late")){ s.warn_margin=1; return true; }
    return false; }
  if(!strcmp(key,"pressure")){
    if(!strcmp(value,"psi")){ s.pressure_bar=false; return true; }
    if(!strcmp(value,"bar")){ s.pressure_bar=true; return true; }
    return false; }
  if(!strcmp(key,"temp")){
    if(!strcmp(value,"c")){ s.temp_f=false; return true; }
    if(!strcmp(value,"f")){ s.temp_f=true; return true; }
    return false; }
  if(!strcmp(key,"speed")){
    if(!strcmp(value,"kmh")){ s.speed_mph=false; return true; }
    if(!strcmp(value,"mph")){ s.speed_mph=true; return true; }
    return false; }
  if(!strcmp(key,"start_page")){
    if(!strcmp(value,"page1")){ s.start_page=0; return true; }
    if(!strcmp(value,"page2")){ s.start_page=1; return true; }
    if(!strcmp(value,"page3")){ s.start_page=2; return true; }
    if(!strcmp(value,"custom")){ s.start_page=3; return true; }
    return false; }
  if(!strcmp(key,"custom1")||!strcmp(key,"custom2")||
     !strcmp(key,"custom3")){
    int idx=live_channel_index(value);
    if(idx<0) return false;
    s.custom[key[6]-'1']=idx; return true; }
  if(!strcmp(key,"delta_pct")){
    if(!strcmp(value,"off")){ s.delta_pct=0; return true; }
    static const int kSteps[]={4,6,8,10,12,16,20};
    for(int i=0;i<7;i++){ char buf[8];
      snprintf(buf,sizeof buf,"%d",kSteps[i]);
      if(!strcmp(value,buf)){ s.delta_pct=kSteps[i]; return true; } }
    return false; }
  if(!strcmp(key,"dme_mode")){
    if(!strcmp(value,"auto")){ s.dme_mode=kDmeAuto; return true; }
    if(!strcmp(value,"twin")){ s.dme_mode=kDmeTwin; return true; }
    if(!strcmp(value,"single")){ s.dme_mode=kDmeSingle; return true; }
    return false; }
  if(!strcmp(key,"peaks")){
    if(!strcmp(value,"on")){ s.show_peaks=true; return true; }
    if(!strcmp(value,"off")){ s.show_peaks=false; return true; }
    return false; }
  if(!strcmp(key,"warn_margin")){
    if(!strcmp(value,"early")){ s.warn_margin=-1; return true; }
    if(!strcmp(value,"normal")){ s.warn_margin=0; return true; }
    if(!strcmp(value,"late")){ s.warn_margin=1; return true; }
    return false; }
  return false; }
// Declared keys in package.args order (main diffs snapshots by these).
static const char* const kLiveKeys[]={
  "units","dme_mode","delta_alert","warnings","peaks"};
static const int kLiveKeyCount=5;
// Status line for capability `status` (Lifecycle::tick, cut to 24
// printable ASCII by the SDK): effective RPM (never averaged) or the
// honest no-data state, plus the page on screen.
inline void gauges_status_text(char*out,size_t n,const State&s,int page,
                               uint64_t now_ms){
  float rpm=0; bool from_cd=false;
  int pg=page_position(Settings(),page)+1;
  if(effective_rpm(s,now_ms,&rpm,&from_cd))
    snprintf(out,n,"Gauges %drpm%s page%d",(int)(rpm+0.5f),
             from_cd?" cd":"",pg);
  else if(s.diag_ok||s.car_data_ok)
    snprintf(out,n,"Gauges no rpm page%d",pg);
  else
    snprintf(out,n,"Gauges no data page%d",pg); }

// ---- page-aware polling table (page-poll build) ----
// Only the DIDs shown on the visible page are polled (2026-12-17:
// "more updates per second, only on the pages that are showing
// value"). Pages: 0 Engine boost/oil-temp/coolant (twin), 1
// Drivetrain intake (twin) + oil-press (DME1 single sensor) + trans
// (EGS extra), 2 Fuelling lambda/rail (twin) + voltage (BDC extra).
// Header gear/speed/RPM are car-data on their own 20 Hz thread.
// kind: 0 boost 1 oiltemp 2 coolant 3 intake 4 oilpress 5 rail
//       6 lambda 7 baro-cache 8 rpm-4000 (fallback/presence, 1/16)
struct PageDid { uint16_t did; int ci; int kind; };
inline int gauges_page_batch(int page,int bank,int level,uint64_t cycle,
                             bool baro_known,PageDid*out){
  int n=0;
  #define PADD(did_,ci_,kind_) do{ out[n].did=(did_); out[n].ci=(ci_); \
    out[n].kind=(kind_); n++; }while(0)
  page=((page%3)+3)%3;
  if(cycle%16==15){  // diag RPM fallback + presence, primary rides along
    if(page==0) PADD(0x4205,0,0);
    else if(page==1){ if(bank==0) PADD(0x586F,5,4); else PADD(0x580F,4,3); }
    else PADD(0x5889,8,6);
    PADD(0x4000,-1,8);
    return n; }
  if(page==0){
    PADD(0x4205,0,0); PADD(0x5822,1,1);
    if(level>=2){ PADD(0x4300,2,2);
      if(!baro_known||cycle%16==0) PADD(0x4201,0,7); }
  } else if(page==1){
    if(bank==0){ PADD(0x586F,5,4); if(level>=2) PADD(0x580F,4,3); }
    else PADD(0x580F,4,3);
  } else {
    PADD(0x5889,8,6); if(level>=2) PADD(0x56D7,6,5);
  }
  #undef PADD
  return n; }
// Extra-ECU single read for the visible page: 0 none, 1 trans (EGS,
// page 1), 2 voltage (BDC, page 2). Every 8th cycle (~0.7 Hz at the
// ~185 ms twin cycle; fresh_slow 8 s window covers it, no blink).
inline int gauges_page_extra(int page,uint64_t cycle){
  if(cycle%8!=0) return 0;
  page=((page%3)+3)%3;
  return page==1?1:(page==2?2:0); }
// Level-0 fallback (multi-DID rejected): rotate single reads through
// the visible page's DIDs, one per bank per cycle, so every shown
// value still refreshes every 2-3 cycles at the same 2 req/cycle.
inline PageDid gauges_page_single(int page,int bank,uint64_t cycle,
                                  bool baro_known){
  PageDid items[4];
  int n=gauges_page_batch(page,bank,2,cycle%16==15?0:cycle,baro_known,items);
  if(cycle%16==15){ PageDid r={0x4000,-1,8}; return r; }
  return items[cycle%(uint64_t)n]; }
// ---- controller focus: page menu (tilt up) ----
// Items: 0..2 pages, 3 OPTIONS, 4 EXIT. Tilt up focuses, rotate /
// tilt left-right selects, push activates, tilt down / Back returns
// to the page body without exiting. Every visible footer/header
// button is reachable this way; OPTION and Menu keys still work.
struct PageFocus { bool active; int sel;
  PageFocus():active(false),sel(0){} };
static const int kFocusItems=5;  // 3 pages + OPTIONS + EXIT
inline void focus_open(PageFocus&f,int page){
  f.active=true; f.sel=((page%3)+3)%3; }
inline void focus_move(PageFocus&f,int detents){
  if(!f.active) return;
  int s=f.sel+detents;
  if(s<0)s=0; if(s>=kFocusItems)s=kFocusItems-1;  // clamp, tab-bar style
  f.sel=s; }

} // namespace mdeck
