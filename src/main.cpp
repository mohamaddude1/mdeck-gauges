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
#include "nbt/frontend/save_file.hpp"
#include "nbt/controller/input.hpp"
#include "nbt/touch/input.hpp"
#include <GLES2/gl2.h>
#include <pthread.h>
#include <string.h>
#include <unistd.h>
using namespace mdeck;
static const char* kVersion="0.8.16";
static State g_state; static pthread_mutex_t g_mu=PTHREAD_MUTEX_INITIALIZER;
static volatile bool g_run=true;
static volatile int g_page=0;  // main writes, diag poll thread reads
static volatile bool g_menu_open_poll=false;  // mirror for poll thread
static PageFocus g_focus;  // controller page-menu focus, main only
static Settings g_set;
static volatile int g_dme_mode=kDmeAuto;  // poll-thread mirror
static MenuState g_menu; static Peaks g_peaks;
static char g_set_path[512]="";
static nbt::app::Lifecycle* g_lc=NULL;
// Persist off the main thread (SDK frontend::SaveWriter: synced
// .next + rename on its own thread; syncing on the main loop can
// stall render/heartbeat for seconds -- same fix as Shift).
// Saved/failed log fires when the writer drains on the main loop.
static nbt::frontend::SaveWriter g_writer;
static bool g_save_pending=false;
static char g_save_note[192]="";
static void persist_settings(){ g_dme_mode=g_set.dme_mode;
  if(!g_set_path[0]){ nbt::app::log_info("settings: no data dir, not saved"); return; }
  char buf[256]; int n=settings_serialize(g_set,buf,sizeof buf);
  if(n<=0||n>=(int)sizeof buf||!g_writer.submit(g_set_path,buf,(size_t)n)){
    nbt::app::log_info("settings SAVE FAILED: writer refused submit"); return; }
  g_save_pending=true;
  snprintf(g_save_note,sizeof g_save_note,
    "settings saved: pressure=%s temp=%s speed=%s start=%d custom=%d,%d,%d delta=%d margin=%d",
    g_set.pressure_bar?"bar":"psi",g_set.temp_f?"F":"C",
    g_set.speed_mph?"mph":"kmh",g_set.start_page+1,
    g_set.custom[0],g_set.custom[1],g_set.custom[2],
    g_set.delta_pct,g_set.warn_margin); }
static void save_poll(){
  if(!g_save_pending||g_writer.busy()) return;
  bool ok=g_writer.finish(NULL,NULL); g_save_pending=false;
  nbt::app::log_info("%s",ok?g_save_note:"settings SAVE FAILED"); }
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
  char buf[1024]; int n=0;
  for(int i=0;i<kLiveKeyCount;i++) if(snap.present[i])
    n+=snprintf(buf+n,sizeof buf-(size_t)n,"%s=%s\n",kLiveKeys[i],snap.value[i]);
  if(n>0&&g_writer.submit(g_live_path,buf,(size_t)n)) g_save_pending=true; }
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
  if(ev.pressed||ev.rotation) nbt::app::log_info("controller pressed=0x%x keys=0x%x rot=%d menu=%d edit=%d focus=%d",
    ev.pressed,st.keys,ev.rotation,g_menu.open?1:0,g_menu.editing?1:0,
    g_focus.active?g_focus.sel:-1);
  if(ev.pressed&NBT_CONTROLLER_MENU){ exit_app("Menu"); return; }
  // OPTION toggles the settings menu (editable any time, no park gate).
  if(ev.pressed&NBT_CONTROLLER_OPTION){
    g_focus.active=false;
    if(g_menu.open){ nbt::app::log_info("settings: close (OPTION)");
      after_menu_action(menu_close_commit(g_menu,g_set)); }
    else { nbt::app::log_info("settings: open (OPTION)"); menu_open(g_menu); }
    return; }
  if(g_menu.open){
    if(ev.rotation) menu_scroll(g_menu,g_set,ev.rotation);
    if(ev.pressed&NBT_CONTROLLER_TILT_DOWN) menu_scroll(g_menu,g_set,1);
    if(ev.pressed&NBT_CONTROLLER_TILT_UP) menu_scroll(g_menu,g_set,-1);
    // Tilt left/right adjusts the selected value directly (preview;
    // push saves, Back cancels) -- not a dead/redundant scroll.
    if(ev.pressed&NBT_CONTROLLER_TILT_RIGHT){
      if(!g_menu.editing){ g_menu.backup=g_set; g_menu.editing=true; }
      menu_scroll(g_menu,g_set,1); }
    if(ev.pressed&NBT_CONTROLLER_TILT_LEFT){
      if(!g_menu.editing){ g_menu.backup=g_set; g_menu.editing=true; }
      menu_scroll(g_menu,g_set,-1); }
    if(ev.pressed&NBT_CONTROLLER_PUSH) after_menu_action(menu_push(g_menu,g_set));
    if(ev.pressed&NBT_CONTROLLER_BACK) after_menu_action(menu_back(g_menu,g_set));
    return; }
  // Page-menu focus (tilt up): rotate/tilt L-R select page/OPTIONS/
  // EXIT, push activates, tilt down/Back returns to the page body.
  if(g_focus.active){
    if(ev.rotation) focus_move(g_focus,ev.rotation);
    if(ev.pressed&NBT_CONTROLLER_TILT_RIGHT) focus_move(g_focus,1);
    if(ev.pressed&NBT_CONTROLLER_TILT_LEFT) focus_move(g_focus,-1);
    if(ev.pressed&NBT_CONTROLLER_TILT_DOWN||
       ev.pressed&NBT_CONTROLLER_BACK){ g_focus.active=false; return; }
    if(ev.pressed&NBT_CONTROLLER_TILT_UP) return;  // already at top
    if(ev.pressed&NBT_CONTROLLER_PUSH){
      int sel=g_focus.sel; g_focus.active=false;
      if(sel<3) g_page=sel;
      else if(sel==3){ nbt::app::log_info("settings: open (focus)");
        menu_open(g_menu); }
      else exit_app("focus EXIT");
    }
    return; }
  if(ev.pressed&NBT_CONTROLLER_BACK){ exit_app("Back"); return; }
  if(ev.pressed&NBT_CONTROLLER_TILT_UP){
    focus_open(g_focus,g_page);
    nbt::app::log_info("focus: page menu sel=%d",g_focus.sel); return; }
  if(ev.rotation){ g_page=wheel_page(g_set,g_page,(int)ev.rotation);
    nbt::app::log_info("wheel page=%d rot=%d",g_page+1,ev.rotation); }
  if(ev.pressed&NBT_CONTROLLER_TILT_RIGHT) g_page=next_page(g_set,g_page,1);
  if(ev.pressed&NBT_CONTROLLER_TILT_LEFT) g_page=next_page(g_set,g_page,-1);
  if(ev.pressed&NBT_CONTROLLER_TILT_DOWN) g_page=next_page(g_set,g_page,1);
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
  g_focus.active=false;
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
static volatile int g_cd_rpm_changes=0;
static void poll_car_data(nbt::app::CarData&car,uint64_t t){
  // Names declared --bridge-cds (release/package.args), nf-gauges route.
  // driving.mode is NOT read: it answers {"error":401} on this car and
  // nothing displays it. Gear is logged only when the gear itself
  // changes (the bridge bumps the sequence every read, which flooded
  // the 0.8.8 log with identical gear lines). Temperatures move
  // slowly: read at 1 Hz, rpm/speed/gear every cycle.
  static const char*kNames[4]={"engine.RPMSpeed","engine.temperature",
    "driving.speedActual","driving.gear"};
  static char last[4][201]; static uint64_t last_temp=0;
  static int last_gear_code=-999;
  for(int i=0;i<4;i++){ char v[201]; uint64_t seq=0;
    if(i==1&&t-last_temp<1000) continue;
    if(!car.read(kNames[i],v,sizeof v,&seq)) continue;
    if(i==1) last_temp=t;
    bool changed=strcmp(v,last[i])!=0;
    if(changed){ snprintf(last[i],sizeof last[i],"%s",v);
      if(i==0) g_cd_rpm_changes++; }
    pthread_mutex_lock(&g_mu);
    switch(i){
      case 0: g_state.cd_rpm=dec_cd_rpm(v,t); break;
      case 1: g_state.cd_coolant=dec_cd_temp(v,"engine",t);
              g_state.cd_oil=dec_cd_temp(v,"oil",t); break;
      case 2: g_state.speed=dec_cd_speed(v,t); break;
      case 3: g_state.gear=dec_cd_gear(v,t);
              if(g_state.gear.valid&&
                 g_state.gear.raw_code!=last_gear_code){
                last_gear_code=g_state.gear.raw_code;
                nbt::app::log_info("car-data driving.gear raw='%s'",v); }
              break;
    }
    pthread_mutex_unlock(&g_mu); } }

// ---- Page-aware batched polling (0.8.11) ----
// More updates/sec, only values shown on the current page.
// 0.8.10 car log: ~208 ms cycle, 24 cycles/5 s, diag avg 92 ms x
// ~2.25 req (2 bank batches with EVERY channel + trans/voltage
// extra + RPM-4000 cycle). The bridge request latency (~90 ms) is
// the floor: a twin page needs 2 requests (one per bank), so the
// ceiling is ~5.5 Hz for diag dials. Page-aware batches drop the
// extra-ECU read on pages that do not show it and drop the RPM-4000
// cycle to 1-in-16 (header RPM is car-data, own 10 Hz thread), for
// ~185 ms / ~5.4 Hz twin, ~95 ms / ~10 Hz single-DME. Peaks now
// only accumulate while their page is shown.
// Multi-DID downgrade full -> core -> single rotation and 30 s
// re-probe are unchanged; single rotation is page-aware too.
struct PollStats { int diag_reqs; uint64_t diag_ms;
  PollStats():diag_reqs(0),diag_ms(0){} };
// One batched request. Returns 1 answered+parsed+applied, 0 answered
// but rejected/unparseable (downgrade candidate), -1 timeout/no-route
// (presence miss), -2 inconclusive (busy/refused/no channel).
static int batch_read(nbt::app::Diag&diag,int bank,const PageDid*items,
                      int count,uint8_t baro_buf[2][2],size_t baro_n[2],
                      PollStats&stats){
  uint8_t uds[15]; uds[0]=0x22;
  DidSpec specs[7];
  for(int i=0;i<count;i++){ specs[i].did=items[i].did;
    specs[i].len=did_data_len(items[i].did);
    uds[1+2*i]=(uint8_t)(items[i].did>>8);
    uds[2+2*i]=(uint8_t)items[i].did; }
  uint8_t ans[160]; size_t got=0;
  uint64_t t0=nbt::app::monotonic_ms();
  nbt::app::Diag::Status st=diag.request(bank_ecu(bank),uds,1+2*count,
                                         ans,sizeof ans,&got,400);
  stats.diag_reqs++; stats.diag_ms+=nbt::app::monotonic_ms()-t0;
  if(st==nbt::app::Diag::kTimeout||st==nbt::app::Diag::kNoRoute)
    return -1;
  if(st!=nbt::app::Diag::kOk) return -2;
  if(got>=1&&ans[0]==0x7F) return 0;  // NRC: answered, batch refused
  size_t offs[7],lens[7];
  if(!parse_multi_did(ans,got,specs,count,offs,lens)) return 0;
  uint64_t done=nbt::app::monotonic_ms();
  for(int i=0;i<count;i++){
    const uint8_t*p=ans+offs[i]; size_t m=lens[i]; Reading r;
    switch(items[i].kind){
      case 0: r=dec_boost_psi(p,m,baro_buf[bank],baro_n[bank],done); break;
      case 1: r=dec_oil_temp(p,m,done); break;
      case 2: r=dec_coolant(p,m,done); break;
      case 3: r=dec_intake(p,m,done); break;
      case 4: r=dec_oil_press(p,m,done); break;
      case 5: r=dec_rail(p,m,done); break;
      case 6: r=dec_lambda(p,m,done); break;
      case 7: if(m==2){ memcpy(baro_buf[bank],p,2); baro_n[bank]=2; }
              continue;
      default: r=dec_rpm_4000(p,m,done); break; }
    if(r.valid) put(bank,items[i].ci,r); }
  return 1; }
// Apply one single-read result (level-0 rotation / extra ECU).
static void apply_single(int bank,const PageDid&it,const uint8_t*buf,
                         size_t n,uint8_t baro_buf[2][2],size_t baro_n[2]){
  uint64_t done=nbt::app::monotonic_ms(); Reading r;
  switch(it.kind){
    case 0: r=dec_boost_psi(buf,n,baro_buf[bank],baro_n[bank],done); break;
    case 1: r=dec_oil_temp(buf,n,done); break;
    case 2: r=dec_coolant(buf,n,done); break;
    case 3: r=dec_intake(buf,n,done); break;
    case 4: r=dec_oil_press(buf,n,done); break;
    case 5: r=dec_rail(buf,n,done); break;
    case 6: r=dec_lambda(buf,n,done); break;
    case 7: if(n==2){ memcpy(baro_buf[bank],buf,2); baro_n[bank]=2; }
            return;
    default: r=dec_rpm_4000(buf,n,done); break; }
  if(r.valid) put(bank,it.ci,r); }

// Car-data on its own thread at 10 Hz: file-backed cheap reads
// (SDK: "poll it from the main loop"), ~1 ms in the car log. This
// decouples header RPM/speed/gear from the ~185 ms diag cycle;
// render runs ~25 fps and now sees fresh car-data most frames.
static void* car_data_thread(void*){
  nbt::app::CarData car; const bool car_ok=car.init();
  pthread_mutex_lock(&g_mu); g_state.car_data_ok=car_ok;
  pthread_mutex_unlock(&g_mu);
  nbt::app::log_info("mdeck-gauges car-data %s (10 Hz thread)",
    car_ok?"ready":"unavailable");
  while(g_run){
    uint64_t t=nbt::app::monotonic_ms();
    if(car_ok) poll_car_data(car,t);
    uint64_t el=nbt::app::monotonic_ms()-t;
    if(el<100) usleep((useconds_t)(100-el)*1000); }
  return NULL; }

static void* poll_thread(void*){
  nbt::app::Diag diag; const bool diag_ok=diag.init();
  pthread_mutex_lock(&g_mu); g_state.diag_ok=diag_ok;
  pthread_mutex_unlock(&g_mu);
  nbt::app::log_info("mdeck-gauges diag %s (page-aware)",
    diag_ok?"ready":"unavailable");
  uint8_t buf[64]; size_t n=0;
  DmeDetector det; uint64_t last_probe[2]={0,0};
  uint8_t baro_buf[2][2]={{0,0},{0,0}}; size_t baro_n[2]={0,0};
  int level[2]={2,2}; int reject_streak[2]={0,0};
  int timeout_streak[2]={0,0}; uint64_t level_changed[2]={0,0};
  uint64_t cycle=0;
  uint64_t stat_at=0; int stat_cycles=0;
  uint64_t stat_cycle_ms=0,stat_max_ms=0; PollStats stats;
  while(g_run){ uint64_t t=nbt::app::monotonic_ms(); cycle++;
    int page=g_page;
    bool skip_bank[2]={false,false}; int res[2]={0,0};
    bool probed[2]={false,false};
    if(diag_ok){
      for(int b=0;b<2;b++){
        if(g_dme_mode==kDmeSingle&&b==1){ skip_bank[b]=true; continue; }
        if(det.presence[b]==kDmeAbsent&&g_dme_mode!=kDmeTwin&&
           t-last_probe[b]<5000){ skip_bank[b]=true; continue; }
        last_probe[b]=t; probed[b]=true;
        if(level[b]>0){
          PageDid items[4];
          int cnt=gauges_page_batch(page,b,level[b],cycle,
                                    baro_n[b]==2,items);
          int r=batch_read(diag,b,items,cnt,baro_buf,baro_n,stats);
          res[b]=r==1||r==0?1:(r==-1?-1:0);
          if(r==1){ reject_streak[b]=0; timeout_streak[b]=0;
            if(level[b]<2&&t-level_changed[b]>=30000){
              level[b]++; level_changed[b]=t;
              nbt::app::log_info("dme %02x multi-did level up -> %d",
                                 bank_ecu(b),level[b]); } }
          else if(r==0){ timeout_streak[b]=0;
            if(++reject_streak[b]>=2&&level[b]>0){
              level[b]--; reject_streak[b]=0; level_changed[b]=t;
              nbt::app::log_info("dme %02x multi-did rejected, "
                "level down -> %d",bank_ecu(b),level[b]); } }
          else if(r==-1){
            if(++timeout_streak[b]>=4&&level[b]>0){
              level[b]--; timeout_streak[b]=0; level_changed[b]=t;
              nbt::app::log_info("dme %02x multi-did timeouts, "
                "level down -> %d",bank_ecu(b),level[b]); } }
        } else {
          // Level 0: rotate single reads through the visible page.
          PageDid it=gauges_page_single(page,b,cycle,baro_n[b]==2);
          uint64_t t0=nbt::app::monotonic_ms();
          nbt::app::Diag::Status st=rd_t(diag,bank_ecu(b),it.did,
                                         buf,&n,300);
          res[b]=st==nbt::app::Diag::kOk?1:
            (st==nbt::app::Diag::kTimeout||
             st==nbt::app::Diag::kNoRoute)?-1:0;
          if(st==nbt::app::Diag::kOk&&n>0)
            apply_single(b,it,buf,n,baro_buf,baro_n);
          stats.diag_reqs++; stats.diag_ms+=
            nbt::app::monotonic_ms()-t0;
          if(res[b]>0&&t-level_changed[b]>=30000){
            level[b]=1; level_changed[b]=t;
            nbt::app::log_info("dme %02x multi-did re-probe level 1",
                               bank_ecu(b)); } }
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
      for(int b=0;b<2;b++)
        if(skip_bank[b]&&(det.presence[b]==kDmeAbsent||
                          g_dme_mode==kDmeSingle)){
          Reading inv; inv.at_ms=t;
          for(int ci=0;ci<kChannelCount;ci++) put(b,ci,inv); }
      // Extra ECU only when its page is shown (trans p2, voltage p3).
      int extra=g_menu_open_poll?0:gauges_page_extra(page,cycle);
      if(extra){
        bool trans=extra==1;
        uint64_t t0=nbt::app::monotonic_ms();
        if(rd(diag,trans?0x18:0x40,trans?0x6000:0xDAD6,buf,&n,500)){
          Reading r=trans?dec_trans_temp(buf,n,
                            nbt::app::monotonic_ms())
                          :dec_voltage(buf,n,
                            nbt::app::monotonic_ms());
          if(r.valid) put(0,trans?99:98,r); }
        stats.diag_reqs++; stats.diag_ms+=
          nbt::app::monotonic_ms()-t0; }
    }
    uint64_t elapsed=nbt::app::monotonic_ms()-t;
    stat_cycles++; stat_cycle_ms+=elapsed;
    if(elapsed>stat_max_ms) stat_max_ms=elapsed;
    if(t-stat_at>=30000&&stat_cycles>0){ stat_at=t;
      nbt::app::log_info("poll: %d cycles/30s avg %llums max %llums "
        "diag %d req avg %llums multi %d/%d page %d "
        "cd-rpm-changes %d",
        stat_cycles,(unsigned long long)(stat_cycle_ms/stat_cycles),
        (unsigned long long)stat_max_ms,stats.diag_reqs,
        (unsigned long long)(stats.diag_reqs?
          stats.diag_ms/stats.diag_reqs:0),
        level[0],level[1],page+1,g_cd_rpm_changes);
      stat_cycles=0; stat_cycle_ms=0; stat_max_ms=0;
      stats=PollStats(); g_cd_rpm_changes=0; }
    if(diag_ok&&res[0]<=0&&res[1]<=0&&g_dme_mode!=kDmeSingle&&
       !skip_bank[0]&&!skip_bank[1])
      usleep(500000);  // both DMEs silent: back off, don't hammer
    else if(g_menu_open_poll)
      usleep(800000);  // settings page: presence pace only
    else if(elapsed<150) usleep((useconds_t)(150-elapsed)*1000); }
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
  pthread_t cdth; bool have_cd=false;
  if(!sim && lc.is_user_mode()){
    have_th=pthread_create(&th,NULL,poll_thread,NULL)==0;
    have_cd=pthread_create(&cdth,NULL,car_data_thread,NULL)==0;
    if(!have_th) nbt::app::log_info("WARNING diag poll thread failed to start");
    if(!have_cd) nbt::app::log_info("WARNING car-data thread failed to start"); }
  nbt::app::Lifecycle::Beat* beat=new nbt::app::Lifecycle::Beat(lc); // GL setup heartbeat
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
  glTexImage2D(GL_TEXTURE_2D,0,GL_RGB,1440,540,0,GL_RGB,GL_UNSIGNED_BYTE,NULL); // alloc once
  delete beat; beat=NULL;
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
  GaugesSmooth smooth; uint64_t frame_stat_at=0; int frame_count=0;
  uint64_t frame_ms_sum=0;
  while(!lc.stopping()){
    uint64_t frame_start=nbt::app::monotonic_ms();
    uint64_t now=frame_start; lc.tick(now,NULL,NULL); save_poll(); // heartbeat before swap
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
    g_menu_open_poll=g_menu.open;
    if(g_menu.open) render_settings(fb,snap,g_set,g_menu,now);
    else { State disp=smooth.apply(snap,now);
      render_gauges(fb,disp,g_page,now,g_set,peaks_snap,
                       g_press_x,g_press_y,
                       g_focus.active?g_focus.sel:-1); }
    glViewport(0,0,video.window_width(),video.window_height());
    glTexSubImage2D(GL_TEXTURE_2D,0,0,0,FB::W,FB::H,GL_RGB,GL_UNSIGNED_BYTE,fb.px);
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
    // 30 fps cap pacing: sleep only the frame remainder.
    // (Was a fixed 40 ms sleep AFTER rendering: period was
    // render+40 ms, ~10-15 fps on the head unit -- choppy dials.)
    { uint64_t el=nbt::app::monotonic_ms()-frame_start;
      frame_count++; frame_ms_sum+=el;
      if(frame_start-frame_stat_at>=30000&&frame_count>0){
        nbt::app::log_info("frame: %d frames/30s avg %llums (30fps cap)",
          frame_count,(unsigned long long)(frame_ms_sum/frame_count));
        frame_stat_at=frame_start; frame_count=0; frame_ms_sum=0; }
      if(el<33) usleep((useconds_t)(33-el)*1000); } } // 30fps cap
  g_run=false;
  if(have_th){  // poll thread may sit in a diag read for seconds:
    // keep the heartbeat up so the manager does not kill shutdown
    // (silent 3 s = stopped). Beat exists in SDK lifecycle.hpp and
    // only beats after send_ready(), which has happened by here.
    nbt::app::Lifecycle::Beat beat(lc);
    pthread_join(th,NULL); }
  if(have_cd){ nbt::app::Lifecycle::Beat beat(lc); pthread_join(cdth,NULL); }
  { nbt::app::Lifecycle::Beat beat(lc);
    if(g_save_pending) nbt::app::log_info("settings: final write %s",
      g_writer.finish(NULL,NULL)?"saved":"FAILED"); }
  video.shutdown(); lc.close_fds(); return 0; }
