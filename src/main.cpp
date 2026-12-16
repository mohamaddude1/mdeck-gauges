// Native QNX program (NOT module/guest: Diag init fails there, SDK api.md).
// Read-only: only Diag::read (UDS 22). No clear/codes/control/routine/write.
// Health check (NBT_LAUNCH=check) exits 0 before any window/GL. Mock/sim
// data exists only in the separate desktop build (-DMDECK_SIM, src/sim.cpp).
#include "app_render.hpp"
#include "nbt/app/car_data.hpp"
#include "nbt/app/clock.hpp"
#include "nbt/app/diag.hpp"
#include "nbt/app/lifecycle.hpp"
#include "nbt/app/log.hpp"
#include "nbt/app/video.hpp"
#include "nbt/controller/input.hpp"
#include "nbt/touch/input.hpp"
#include <GLES2/gl2.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
using namespace mdeck;
static const char* kVersion="0.8.8";
static State g_state; static pthread_mutex_t g_mu=PTHREAD_MUTEX_INITIALIZER;
static volatile bool g_run=true; static int g_page=0;
static Settings g_set;
static volatile int g_dme_mode=kDmeAuto;  // poll-thread mirror
static MenuState g_menu; static Peaks g_peaks;
static char g_set_path[512]="";
static nbt::app::Lifecycle* g_lc=NULL;
static void persist_settings(){ g_dme_mode=g_set.dme_mode;
  if(!g_set_path[0]){ nbt::app::log_info("settings: no data dir, not saved"); return; }
  bool ok=settings_save_file(g_set_path,g_set);
  nbt::app::log_info("settings %s: pressure=%s temp=%s speed=%s start=%d custom=%d,%d,%d delta=%d margin=%d",
    ok?"saved":"SAVE FAILED",g_set.pressure_bar?"bar":"psi",
    g_set.temp_f?"F":"C",g_set.speed_mph?"mph":"kmh",g_set.start_page+1,
    g_set.custom[0],g_set.custom[1],g_set.custom[2],
    g_set.delta_pct,g_set.warn_margin); }
static void after_menu_action(MenuAction a){
  // Live edit previews (kMenuChanged) are not persisted, so Back can
  // still cancel them; save/reset/close persist atomically.
  if(a==kMenuSaved||a==kMenuReset||a==kMenuClosed) persist_settings();
  if(a==kMenuResetPeaks){ pthread_mutex_lock(&g_mu); g_peaks.reset();
    pthread_mutex_unlock(&g_mu);
    nbt::app::log_info("peaks reset (OPTIONS)"); } }
// Declared live-settings (package.args --setting, capability
// live-settings in --bridge-optional): manager/phone edits mirror the
// OPTIONS rows. The app cannot write manager settings back, so only
// keys whose manager value CHANGED since the last snapshot we saw are
// applied -- applying the full snapshot at launch would clobber
// on-car OPTIONS edits with manager defaults every start. The last
// snapshot is kept in <data_dir>/gauges-live-settings.txt, so a phone
// edit made while the app was closed still applies (as a diff) at the
// next launch. First launch with the capability records the manager
// values as the baseline without applying them.
struct LiveSnap { bool present[kLiveKeyCount];
  char value[kLiveKeyCount][13]; LiveSnap(){ memset(this,0,sizeof *this); } };
static LiveSnap g_live_prev; static bool g_live_have=false;
static char g_live_path[512]="";
static LiveSnap live_snapshot(const nbt::app::Lifecycle&lc){
  LiveSnap snap;
  for(int i=0;i<kLiveKeyCount;i++){
    const char*v=lc.settings().get(kLiveKeys[i]);
    if(v&&v[0]){ snap.present[i]=true;
      snprintf(snap.value[i],sizeof snap.value[i],"%s",v); } }
  return snap; }
static bool live_baseline_load(LiveSnap*out){
  if(!g_live_path[0]) return false;
  FILE*f=fopen(g_live_path,"r"); if(!f) return false;
  char buf[1024]; size_t n=fread(buf,1,sizeof buf-1,f); fclose(f);
  buf[n]=0; LiveSnap snap; bool any=false;
  for(char*p=buf;*p;){ char*e=strchr(p,'\n'); if(e)*e=0;
    char*eq=strchr(p,'=');
    if(eq){ *eq=0;
      for(int i=0;i<kLiveKeyCount;i++)
        if(!strcmp(p,kLiveKeys[i])&&eq[1]){
          snap.present[i]=true; any=true;
          snprintf(snap.value[i],sizeof snap.value[i],"%s",eq+1); } }
    if(!e)break; p=e+1; }
  if(any)*out=snap;
  return any; }
static void live_baseline_save(const LiveSnap&snap){
  if(!g_live_path[0]) return;
  char tmp[544]; snprintf(tmp,sizeof tmp,"%s.tmp",g_live_path);
  FILE*f=fopen(tmp,"w"); if(!f) return;
  for(int i=0;i<kLiveKeyCount;i++) if(snap.present[i])
    fprintf(f,"%s=%s\n",kLiveKeys[i],snap.value[i]);
  bool ok=fclose(f)==0;
  if(ok&&rename(tmp,g_live_path)!=0) ok=false;
  if(!ok) remove(tmp); }
// Apply only changed keys; returns how many applied. A changed
// Legacy start_page key also moves the screen (mapper compat).
static int live_apply_diff(const LiveSnap&prev,const LiveSnap&cur){
  int applied=0;
  for(int i=0;i<kLiveKeyCount;i++){
    if(!cur.present[i]) continue;
    if(prev.present[i]&&!strcmp(prev.value[i],cur.value[i])) continue;
    if(settings_apply_live_pair(g_set,kLiveKeys[i],cur.value[i])){
      applied++;
      nbt::app::log_info("live-settings %s=%s applied",
                         kLiveKeys[i],cur.value[i]);
      if(!strcmp(kLiveKeys[i],"start_page")) g_page=g_set.start_page;
    } else
      nbt::app::log_info("live-settings %s=%s ignored (unknown value)",
                         kLiveKeys[i],cur.value[i]); }
  if(applied){ settings_sanitize(g_set); persist_settings(); }
  return applied; }
// Exit from anywhere (Menu key, touch top-right, host close): keep the
// settings as shown, persisting any live edit, then stop.
static void exit_app(const char*why){
  nbt::app::log_info("exit: %s",why);
  if(g_menu.open) after_menu_action(menu_close_commit(g_menu,g_set));
  if(g_lc) g_lc->request_stop(); }
static void on_controller(void*,const nbt_controller_wire_state&st,const nbt::controller::Event&ev){
  if(ev.pressed||ev.rotation) nbt::app::log_info("controller pressed=0x%x keys=0x%x rot=%d menu=%d edit=%d",ev.pressed,st.keys,ev.rotation,g_menu.open?1:0,g_menu.editing?1:0);
  if(ev.pressed&NBT_CONTROLLER_MENU){ exit_app("Menu"); return; }
  // OPTION toggles the settings menu (editable any time, no park gate).
  if(ev.pressed&NBT_CONTROLLER_OPTION){
    if(g_menu.open){ nbt::app::log_info("settings: close (OPTION)");
      after_menu_action(menu_close_commit(g_menu,g_set)); }
    else { nbt::app::log_info("settings: open (OPTION)"); menu_open(g_menu); }
    return; }
  if(g_menu.open){
    if(ev.rotation) menu_scroll(g_menu,g_set,ev.rotation);
    if(ev.pressed&NBT_CONTROLLER_TILT_DOWN) menu_scroll(g_menu,g_set,1);
    if(ev.pressed&NBT_CONTROLLER_TILT_UP) menu_scroll(g_menu,g_set,-1);
    if(ev.pressed&NBT_CONTROLLER_TILT_RIGHT) menu_scroll(g_menu,g_set,1);
    if(ev.pressed&NBT_CONTROLLER_TILT_LEFT) menu_scroll(g_menu,g_set,-1);
    if(ev.pressed&NBT_CONTROLLER_PUSH) after_menu_action(menu_push(g_menu,g_set));
    if(ev.pressed&NBT_CONTROLLER_BACK) after_menu_action(menu_back(g_menu,g_set));
    return; }
  if(ev.pressed&NBT_CONTROLLER_BACK){ exit_app("Back"); return; }
  if(ev.rotation){ g_page=wheel_page(g_set,g_page,(int)ev.rotation);
    nbt::app::log_info("wheel page=%d rot=%d",g_page+1,ev.rotation); }
  if(ev.pressed&NBT_CONTROLLER_TILT_RIGHT) g_page=next_page(g_set,g_page,1);
  if(ev.pressed&NBT_CONTROLLER_TILT_LEFT) g_page=next_page(g_set,g_page,-1);
  if(ev.pressed&NBT_CONTROLLER_TILT_DOWN) g_page=next_page(g_set,g_page,1);
  if(ev.pressed&NBT_CONTROLLER_TILT_UP) g_page=next_page(g_set,g_page,-1);
  if(ev.pressed&NBT_CONTROLLER_PUSH) g_page=next_page(g_set,g_page,1); }
static TouchTracker g_touch; static int g_press_x=-1,g_press_y=-1;
static void on_touch(void*,const nbt::touch::Event&ev){
  Gesture g=g_touch.feed((int)ev.phase,ev.x,ev.y);
  if(ev.phase==nbt::touch::Down){ g_press_x=ev.x; g_press_y=ev.y;
    g_menu.press_x=ev.x; g_menu.press_y=ev.y; return; }
  if(ev.phase==nbt::touch::Move){ g_press_x=ev.x; g_press_y=ev.y;
    g_menu.press_x=ev.x; g_menu.press_y=ev.y; return; }
  g_press_x=g_press_y=-1; g_menu.press_x=g_menu.press_y=-1;
  if(g.kind==kGestureNone) return;  // Cancel / short drag: nothing fires
  nbt::app::log_info("touch %s x=%d y=%d dx=%d dy=%d menu=%d",
    g.kind==kGestureSwipe?"swipe":"tap",g.x,g.y,g.dx,g.dy,g_menu.open?1:0);
  if(g.kind==kGestureTap&&rect_hit(kExitHit,g.x,g.y)){
    exit_app("touch top-right"); return; }
  if(g_menu.open){
    after_menu_action(g.kind==kGestureSwipe
      ?menu_touch_swipe(g_menu,g_set,g.x,g.y,g.dx,g.dy)
      :menu_touch_tap(g_menu,g_set,g.x,g.y));
    return; }
  if(g.kind==kGestureSwipe){  // swipe left/up next page, right/down prev
    int ax=g.dx<0?-g.dx:g.dx, ay=g.dy<0?-g.dy:g.dy;
    int dir=ax>=ay?(g.dx<0?1:-1):(g.dy<0?1:-1);
    g_page=next_page(g_set,g_page,dir); return; }
  if(rect_hit(kOptionsHit,g.x,g.y)){
    nbt::app::log_info("settings: open (touch)"); menu_open(g_menu); return; }
  int dot=page_dot_at(g.x,g.y,page_count(g_set));
  g_page=dot>=0?dot:next_page(g_set,g_page,1); }
static void put(int bank,int ci,Reading r){ pthread_mutex_lock(&g_mu);
  if(ci<0) g_state.bank[bank].rpm=r; else if(ci==99) g_state.trans=r;
  else if(ci==98) g_state.voltage=r;
  else g_state.bank[bank].ch[ci]=r;
  if(ci>=0||ci==98||ci==99) g_peaks.observe(bank,ci,r);  // session peak, per bank
  pthread_mutex_unlock(&g_mu); }
// Timed DID read via request(): Diag::read() has NO timeout argument
// (SDK default 2000 ms), so one silent ECU used to stall the whole
// poll cycle for seconds. Fast path 300 ms, slow path 500 ms; a miss
// keeps the last good value (freshness window grays it after 3 s).
static nbt::app::Diag::Status rd_t(nbt::app::Diag&d,uint8_t ecu,
    uint16_t did,uint8_t*buf,size_t*n,unsigned timeout_ms){
  uint8_t uds[3]={0x22,(uint8_t)(did>>8),(uint8_t)did};
  uint8_t ans[80]; size_t got=0; *n=0;
  nbt::app::Diag::Status st=d.request(ecu,uds,3,ans,sizeof ans,&got,
                                      timeout_ms);
  if(st!=nbt::app::Diag::kOk) return st;
  if(got>=3&&ans[0]==0x7F) return nbt::app::Diag::kOk;  // NRC: answered, no data
  if(got<3||ans[0]!=0x62||ans[1]!=(uint8_t)(did>>8)||ans[2]!=(uint8_t)did)
    return nbt::app::Diag::kMalformed;
  size_t m=got-3; if(m>64)m=64; memcpy(buf,ans+3,m); *n=m;
  return nbt::app::Diag::kOk; }
static bool rd(nbt::app::Diag&d,uint8_t ecu,uint16_t did,uint8_t*buf,
               size_t*n,unsigned timeout_ms=500){
  return rd_t(d,ecu,did,buf,n,timeout_ms)==nbt::app::Diag::kOk&&*n>0; }
// Presence probe: kOk (even an NRC, size 0) proves the ECU answered;
// timeout/no-route is a miss; anything else is inconclusive.
static int probe(nbt::app::Diag&d,uint8_t ecu,uint8_t*buf,size_t*n){
  nbt::app::Diag::Status st=rd_t(d,ecu,0x4000,buf,n,300);
  if(st==nbt::app::Diag::kOk) return 1;
  if(st==nbt::app::Diag::kTimeout||st==nbt::app::Diag::kNoRoute) return -1;
  return 0; }
static void poll_car_data(nbt::app::CarData&car,uint64_t t){
  // Names declared --bridge-cds (release/package.args), nf-gauges route.
  // Raw JSON logged on change: speed unit is unconfirmed (shown km/h)
  // and gear/mode codes are verified against these lines in the car.
  // iDrive writes a value when it changes; an unchanged one is still
  // current, so it is re-stamped fresh each poll.
  static const char*kNames[5]={"engine.RPMSpeed","engine.temperature",
    "driving.speedActual","driving.gear","driving.mode"};
  static char last[5][201]; static uint64_t seqs[5]={0,0,0,0,0};
  for(int i=0;i<5;i++){ char v[201]; uint64_t seq=0;
    if(!car.read(kNames[i],v,sizeof v,&seq)) continue;
    if(seq!=seqs[i]||strcmp(v,last[i])){
      if(i>=3) nbt::app::log_info("car-data %s raw='%s'",kNames[i],v);
      snprintf(last[i],sizeof last[i],"%s",v); seqs[i]=seq; }
    pthread_mutex_lock(&g_mu);
    switch(i){
      case 0: g_state.cd_rpm=dec_cd_rpm(v,t); break;
      case 1: g_state.cd_coolant=dec_cd_temp(v,"engine",t);
              g_state.cd_oil=dec_cd_temp(v,"oil",t); break;
      case 2: g_state.speed=dec_cd_speed(v,t); break;
      case 3: g_state.gear=dec_cd_gear(v,t); break;
      case 4: { int m=0; g_state.cd_mode_valid=dec_cd_mode(v,&m);
                if(g_state.cd_mode_valid) g_state.cd_mode=m; } break;
    }
    pthread_mutex_unlock(&g_mu); } }

static void* poll_thread(void*){
  nbt::app::Diag diag; const bool diag_ok=diag.init();
  nbt::app::CarData car; const bool car_ok=car.init();
  pthread_mutex_lock(&g_mu); g_state.diag_ok=diag_ok;
  g_state.car_data_ok=car_ok; pthread_mutex_unlock(&g_mu);
  nbt::app::log_info("mdeck-gauges diag %s car-data %s",
    diag_ok?"ready":"unavailable",car_ok?"ready":"unavailable");
  uint8_t buf[64],buf2[64]; size_t n=0,n2=0; uint64_t last_cd=0;
  DmeDetector det; uint64_t last_probe[2]={0,0};
  // Fast/slow split (0.8.8): before, EVERY cycle read RPM+boost+6 slow
  // channels per bank + trans + voltage = 17 sequential bridge reads
  // + 120 ms sleep, so boost refreshed ~1 Hz while driving. Now the
  // fast path is RPM + boost-abs per bank (barometric cached, refreshed
  // in the slow rotation: it moves with weather/altitude, not throttle),
  // plus ONE slow channel per cycle round-robin. Fast cycle = 4-5 reads.
  // Failed reads keep the last good value; fresh() grays it after 3 s
  // instead of flickering to "--" on a single dropped answer.
  uint8_t baro_buf[2][2]={{0,0},{0,0}}; size_t baro_n[2]={0,0};
  uint64_t baro_try[2]={0,0};
  int slow_idx=0; uint64_t stat_at=0; int stat_cycles=0;
  uint64_t stat_cycle_ms=0,stat_max_ms=0;
  // Slow rotation: {bank, channel, did, decoder-kind}
  // kind: 0 oiltemp 1 coolant 2 intake 3 oilpress 4 rail 5 lambda
  //       6 trans 7 voltage 8 baro-refresh
  static const int kSlow[][4]={
    {0,1,0x5822,0},{1,1,0x5822,0},{0,8,0x5889,5},{1,8,0x5889,5},
    {0,6,0x56D7,4},{1,6,0x56D7,4},{0,2,0x4300,1},{1,2,0x4300,1},
    {0,5,0x586F,3},{0,4,0x580F,2},{1,4,0x580F,2},
    {0,99,0x6000,6},{0,98,0xDAD6,7},{0,0,0x4201,8},{1,0,0x4201,8}};
  const int kSlowCount=(int)(sizeof kSlow/sizeof kSlow[0]);
  while(g_run){ uint64_t t=nbt::app::monotonic_ms();
    bool skip_bank[2]={false,false}; int res[2]={0,0};
    if(diag_ok){ bool probed[2]={false,false};
      for(int b=0;b<2;b++){
        if(g_dme_mode==kDmeSingle&&b==1){ skip_bank[b]=true; continue; }
        if(det.presence[b]==kDmeAbsent&&g_dme_mode!=kDmeTwin&&
           t-last_probe[b]<5000){ skip_bank[b]=true; continue; }
        last_probe[b]=t; probed[b]=true;
        res[b]=probe(diag,bank_ecu(b),buf,&n);
        uint64_t done=nbt::app::monotonic_ms();
        if(res[b]>0&&n>0) put(b,-1,dec_rpm_4000(buf,n,done));
        // miss: keep last RPM; freshness grays it, detector counts it
      }
      for(int b=0;b<2;b++) if(probed[b]){
        bool other=probed[1-b]&&res[1-b]>0;
        if(det.feed(b,res[b],other))
          nbt::app::log_info("dme %02x presence=%s (mode=%s)",
            bank_ecu(b),det.presence[b]==kDmeAbsent?"absent":
            (det.presence[b]==kDmePresent?"present":"unknown"),
            g_dme_mode==kDmeTwin?"twin":
            (g_dme_mode==kDmeSingle?"single":"auto")); }
      pthread_mutex_lock(&g_mu);
      g_state.dme_presence[0]=det.presence[0];
      g_state.dme_presence[1]=det.presence[1];
      pthread_mutex_unlock(&g_mu);
      for(int b=0;b<2;b++){
        if(skip_bank[b]||(det.presence[b]==kDmeAbsent&&
                          g_dme_mode!=kDmeTwin)){
          skip_bank[b]=true;
          if(det.presence[b]==kDmeAbsent||g_dme_mode==kDmeSingle){
            Reading inv; inv.at_ms=t;
            for(int ci=0;ci<10;ci++) put(b,ci,inv); }
          continue; }
        if(res[b]<=0) continue;  // probe missed: no channel reads this cycle
        // FAST: boost absolute pressure; baro from cache (slow slot).
        // First cycle has no baro yet: read it inline once.
        if(baro_n[b]==0&&t-baro_try[b]>=5000&&(baro_try[b]=t,rd(diag,bank_ecu(b),0x4201,buf2,&n2,300))&&n2==2){
          memcpy(baro_buf[b],buf2,2); baro_n[b]=2; }
        if(rd(diag,bank_ecu(b),0x4205,buf,&n,300)){
          Reading r=dec_boost_psi(buf,n,baro_buf[b],baro_n[b],
                                  nbt::app::monotonic_ms());
          if(r.valid) put(b,0,r); } }
      // SLOW: two channels per cycle, round-robin (15 slots /
      // 2 per cycle keeps every slow channel inside 3s freshness).
      for(int sslot=0;sslot<2;sslot++){ const int*sl=kSlow[slow_idx%kSlowCount]; slow_idx++;
        int b=sl[0],ci=sl[1]; uint16_t did=(uint16_t)sl[2]; int kind=sl[3];
        bool skip=skip_bank[b]&&kind!=6&&kind!=7;
        if(!skip){
          uint8_t ecu=kind==6?0x18:kind==7?0x40:bank_ecu(b);
          if(rd(diag,ecu,did,buf,&n,500)){
            uint64_t done=nbt::app::monotonic_ms(); Reading r;
            switch(kind){
              case 0: r=dec_oil_temp(buf,n,done); break;
              case 1: r=dec_coolant(buf,n,done); break;
              case 2: r=dec_intake(buf,n,done); break;
              case 3: r=dec_oil_press(buf,n,done); break;
              case 4: r=dec_rail(buf,n,done); break;
              case 5: r=dec_lambda(buf,n,done); break;
              case 6: r=dec_trans_temp(buf,n,done); break;
              case 7: r=dec_voltage(buf,n,done); break;
              default:  // baro cache refresh
                if(n==2){ memcpy(baro_buf[b],buf,2); baro_n[b]=2; }
                r.valid=false; break; }
            if(r.valid) put(b,ci,r); } } } }
    if(car_ok&&t-last_cd>=100){ last_cd=t; poll_car_data(car,t); }
    uint64_t elapsed=nbt::app::monotonic_ms()-t;
    stat_cycles++; stat_cycle_ms+=elapsed;
    if(elapsed>stat_max_ms) stat_max_ms=elapsed;
    if(t-stat_at>=5000&&stat_cycles>0){ stat_at=t;
      nbt::app::log_info("poll: %d cycles/5s avg %llums max %llums "
        "(boost+rpm every cycle)",
        stat_cycles,(unsigned long long)(stat_cycle_ms/stat_cycles),
        (unsigned long long)stat_max_ms);
      stat_cycles=0; stat_cycle_ms=0; stat_max_ms=0; }
    // Target ~10 Hz fast cycle; if the bridge is slower than that,
    // run back-to-back (no extra sleep) instead of adding 120 ms.
    if(diag_ok&&res[0]<=0&&res[1]<=0&&g_dme_mode!=kDmeSingle)
      usleep(500000);  // both DMEs silent: back off, don't hammer
    else if(elapsed<100) usleep((useconds_t)(100-elapsed)*1000); }
  diag.cancel(); return NULL; }
static const char* kVS="attribute vec2 p;varying vec2 v;void main(){v=p*0.5+0.5;gl_Position=vec4(p,0.,1.);}";
static const char* kFS="precision mediump float;varying vec2 v;uniform sampler2D t;"
 "void main(){gl_FragColor=texture2D(t,vec2(v.x,1.0-v.y));}";
static GLuint shader(GLenum ty,const char*src){ GLuint s=glCreateShader(ty);
  glShaderSource(s,1,&src,NULL); glCompileShader(s);
  GLint ok=0; glGetShaderiv(s,GL_COMPILE_STATUS,&ok);
  nbt::app::log_info("shader type=0x%x compile=%d glerr=0x%x",ty,ok,glGetError());
  return s; }
int main(int argc,char**argv){
  nbt::app::log_init("mdeck-gauges");
  nbt::app::log_info("mdeck-gauges %s bridge 1.20",kVersion);
  nbt::app::Lifecycle lc; if(int rc=lc.init(argc,argv)) return rc;
  nbt::app::log_install_crash_handlers();
  if(lc.is_check_mode()){  // health check: exit 0, no window/GL/diag
    lc.send_ready(); lc.close_fds(); return 0; }
  { const char*dd=lc.data_dir();
    if(dd&&dd[0]){ snprintf(g_set_path,sizeof g_set_path,"%s/gauges-settings.txt",dd);
      snprintf(g_live_path,sizeof g_live_path,"%s/gauges-live-settings.txt",dd); }
    bool loaded=settings_load_file(g_set_path,&g_set);
    settings_sanitize(g_set); g_dme_mode=g_set.dme_mode; g_page=g_set.start_page;
    nbt::app::log_info("settings %s from '%s': pressure=%s temp=%s start=%d delta=%d",
      loaded?"loaded":"defaults (no saved file)",g_set_path,
      g_set.pressure_bar?"bar":"psi",g_set.temp_f?"F":"C",
      g_set.start_page+1,g_set.delta_pct);
    // Live-settings diff vs last snapshot (see live_apply_diff):
    // phone edits made while closed apply here; manager defaults on
    // first sight are only recorded, never clobber OPTIONS settings.
    if(lc.has_cap("live-settings")){
      LiveSnap cur=live_snapshot(lc); g_live_have=true;
      if(live_baseline_load(&g_live_prev)){
        int n=live_apply_diff(g_live_prev,cur);
        nbt::app::log_info("live-settings granted: %d changed key(s) applied at launch",n);
      } else
        nbt::app::log_info("live-settings granted: baseline recorded, OPTIONS settings kept");
      g_live_prev=cur; live_baseline_save(cur);
    } else
      nbt::app::log_info("live-settings not granted (optional): OPTIONS menu only caps=%s",
                         lc.bridge_caps()); }
  bool sim=false;
#ifdef MDECK_SIM
  for(int i=1;i<argc;i++) if(!strcmp(argv[i],"--sim")) sim=true;
  if(sim){ g_state=sim_gauges(); g_peaks=sim_peaks(g_state); }
#endif  // car build: no --sim, no mock data (sim is a separate desktop build)
  nbt::app::VideoEgl video; nbt::app::VideoConfig cfg={"MDeck Gauges",1440,540};
  if(lc.is_user_mode() && !video.init(lc.surface_id(),&cfg)) return 1;
  if(!lc.send_ready()) return 1;
  pthread_t th; bool have_th=false;
  if(!sim && lc.is_user_mode()) have_th=pthread_create(&th,NULL,poll_thread,NULL)==0;
  GLuint prog=glCreateProgram();
  glAttachShader(prog,shader(GL_VERTEX_SHADER,kVS));
  glAttachShader(prog,shader(GL_FRAGMENT_SHADER,kFS));
  glLinkProgram(prog); { GLint ok=0; glGetProgramiv(prog,GL_LINK_STATUS,&ok); nbt::app::log_info("program link=%d glerr=0x%x",ok,glGetError()); } glUseProgram(prog);
  GLuint tex; glGenTextures(1,&tex); glBindTexture(GL_TEXTURE_2D,tex);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MIN_FILTER,GL_LINEAR);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_MAG_FILTER,GL_LINEAR);
  /* 1440x540 is NPOT: GLES2 requires clamp-to-edge or texture is incomplete (black) */
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_S,GL_CLAMP_TO_EDGE);
  glTexParameteri(GL_TEXTURE_2D,GL_TEXTURE_WRAP_T,GL_CLAMP_TO_EDGE);
  static FB fb; g_lc=&lc;
  nbt::controller::Input ctrl; nbt::touch::Pointer touch;
  nbt::app::log_info("input fds controller=%d touch=%d caps=%s",lc.controller_fd(),lc.touch_fd(),lc.bridge_caps());
  if(lc.touch_fd()<0)  // touch is OPTIONAL in package.args (bridge
    // 1.20): a unit/manager without touch must still launch, driven
    // by the controller (wheel/tilt/push/BACK/OPTION/MENU all wired).
    nbt::app::log_info("touch unavailable: touch_fd=-1 caps=%s "
      "(optional capability not granted; controller fallback active)",
      lc.bridge_caps());
  if(lc.controller_fd()<0)
    nbt::app::log_info("WARNING controller unavailable: controller_fd=-1 "
      "caps=%s (controller is required in package.args)",lc.bridge_caps());
  while(!lc.stopping()){
    uint64_t now=nbt::app::monotonic_ms();
    nbt::app::HostEvent ev; while(video.poll_event(&ev)){
      if(ev.type==nbt::app::HostEvent::kClose) exit_app("host close");
      if(ev.type==nbt::app::HostEvent::kKeyDown && (ev.key=='o'||ev.key=='O')){
        if(g_menu.open) after_menu_action(menu_close_commit(g_menu,g_set));
        else menu_open(g_menu); }
      if(ev.type==nbt::app::HostEvent::kKeyDown && (ev.key=='q'||ev.key==nbt::app::kHostKeyEscape)){
        if(g_menu.open) after_menu_action(menu_back(g_menu,g_set));
        else exit_app("host key"); }
      if(ev.type==nbt::app::HostEvent::kKeyDown && ev.key==' '){
        if(g_menu.open) after_menu_action(menu_push(g_menu,g_set));
        else g_page=next_page(g_set,g_page,1); } }
    if(lc.controller_fd()>=0) ctrl.poll(lc.controller_fd(),on_controller,NULL);
    if(lc.touch_fd()>=0) touch.poll(lc.touch_fd(),1440,540,on_touch,NULL);
    State snap; Peaks peaks_snap;
    pthread_mutex_lock(&g_mu); snap=g_state; peaks_snap=g_peaks;
    pthread_mutex_unlock(&g_mu);
    if(g_menu.open) render_settings(fb,snap,g_set,g_menu,now);
    else render_gauges(fb,snap,g_page,now,g_set,peaks_snap,
                       g_press_x,g_press_y);
    glViewport(0,0,video.window_width(),video.window_height());
    glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,FB::W,FB::H,0,GL_RGB,GL_UNSIGNED_BYTE,fb.px);
    float quad[]={-1,-1,1,-1,-1,1,1,1};
    GLint loc=glGetAttribLocation(prog,"p");
    glEnableVertexAttribArray(loc); glVertexAttribPointer(loc,2,GL_FLOAT,GL_FALSE,0,quad);
    glDrawArrays(GL_TRIANGLE_STRIP,0,4); video.swap();
    // tick: heartbeat + live-settings reload + status line (capability
    // status, 24 chars) at most 1 Hz. A phone/manager edit applies
    // live here as a diff; an open OPTIONS menu is committed first so
    // its edit-backup cannot resurrect pre-edit values on Back.
    char status[32]; gauges_status_text(status,sizeof status,snap,g_page,now);
    bool changed=false; lc.tick(now,status,&changed);
    if(changed&&g_live_have){
      if(g_menu.open) after_menu_action(menu_close_commit(g_menu,g_set));
      LiveSnap cur=live_snapshot(lc);
      int n=live_apply_diff(g_live_prev,cur);
      nbt::app::log_info("live-settings changed: %d key(s) applied live",n);
      g_live_prev=cur; live_baseline_save(cur); }
    usleep(40000); }  // ~25fps: data is 10Hz, less CPU/GL heat
  g_run=false;
  if(have_th){  // poll thread may sit in a diag read for seconds:
    // keep the heartbeat up so the manager does not kill shutdown
    // (silent 3 s = stopped). Beat exists in SDK lifecycle.hpp and
    // only beats after send_ready(), which has happened by here.
    nbt::app::Lifecycle::Beat beat(lc);
    pthread_join(th,NULL); }
  video.shutdown(); lc.close_fds(); return 0; }
