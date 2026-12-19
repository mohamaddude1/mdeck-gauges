#include "../src/app_render.hpp"
#include <stdio.h>
#include <string.h>
using namespace mdeck; static int fails=0,total=0;
#define CK(x) do{total++; if(!(x)){fails++; printf("FAIL %d %s\n",__LINE__,#x);}}while(0)
static bool near(float a,float b){ return fabsf(a-b)<0.02f; }
int main(){
  uint8_t boost[]={0x64,0x00}, baro[]={0x58,0x00};
  Reading r=dec_boost_psi(boost,2,baro,2,1); CK(r.valid&&near(r.value,112*0.1450377f));
  uint8_t sent[]={0xFF,0xFF}; CK(!dec_boost_psi(sent,2,baro,2,1).valid);
  CK(!dec_boost_psi(boost,1,baro,2,1).valid); CK(!dec_boost_psi(boost,2,baro,0,1).valid);
  uint8_t ot[]={164}; CK(near(dec_oil_temp(ot,1,1).value,104));
  uint8_t otf[]={0xFF}; CK(!dec_oil_temp(otf,1,1).valid);
  uint8_t cool[]={0x0E,0x6A}; CK(near(dec_coolant(cool,2,1).value,95.86f));
  CK(!dec_coolant(cool,1,1).valid);
  uint8_t tr[]={128}; CK(near(dec_trans_temp(tr,1,1).value,88));
  uint8_t ia[]={115}; CK(near(dec_intake(ia,1,1).value,38.25f));
  uint8_t op[]={0x11,0xF8}; CK(near(dec_oil_press(op,2,1).value,4.6f));
  uint8_t opf[]={0xFF,0xFF}; CK(!dec_oil_press(opf,2,1).valid);
  uint8_t rail[]={0x29,0x04}; CK(near(dec_rail(rail,2,1).value,210));
  uint8_t tim[]={0x00,0x7D}; CK(near(dec_timing(tim,2,1).value,12.5f));
  uint8_t timn[]={0xFF,0x9C}; CK(near(dec_timing(timn,2,1).value,-10.0f));
  uint8_t volt[]={0x00,0x8E}; CK(near(dec_voltage(volt,2,1).value,14.2f));
  uint8_t voltbad[]={0x00,0x46}; CK(!dec_voltage(voltbad,2,1).valid);
  uint8_t lam[]={0x0D,0xC0}; CK(near(dec_lambda(lam,2,1).value,0.859f));
  uint8_t blk[32]={0}; blk[6]=0x19; blk[7]=0x10;
  CK(near(dec_rpm_4000(blk,32,1).value,3208));  // raw 6416 = 3208 rpm (u16/2)
  CK(!dec_rpm_4000(blk,16,1).valid);
  blk[6]=0x05; blk[7]=0x61;  // raw 1377: Moe idle 2026-12-17
  CK(near(dec_rpm_4000(blk,32,1).value,688.5f));
  blk[6]=0x38; blk[7]=0x40;  // raw 14400 = 7200 rpm, must stay valid
  CK(near(dec_rpm_4000(blk,32,1).value,7200));
  CK(bank_ecu(0)==0x12&&bank_ecu(1)==0x13);
  State s=sim_gauges(); CK(s.bank[0].ch[0].value!=s.bank[1].ch[0].value || s.bank[0].rpm.value!=s.bank[1].rpm.value);
  Reading hot; hot.valid=true; hot.value=150; CK(zone_of(kChannels[1],hot)==kDanger);
  Reading inv; CK(zone_of(kChannels[1],inv)==kInvalid);
  CK(shift_lamps(4000,6800,12)==0); CK(shift_lamps(6800,6800,12)==12);
  CK(shift_lamps(5550,6800,12)>=5&&shift_lamps(5550,6800,12)<=7);
  CK(shift_flash(6900,1000,6800,0)); CK(!shift_flash(6000,6100,6800,0));

  // Car data (nf-gauges route): parse, sentinel filtering, gear codes.
  CK(near(dec_cd_rpm("{\"RPMSpeed\":812}",1).value,812));
  CK(!dec_cd_rpm("{\"RPMSpeed\":65535}",1).valid);  // unavailable
  CK(!dec_cd_rpm("{\"RPMSpeed\":12001}",1).valid);
  CK(dec_cd_rpm("{\"RPMSpeed\":0}",1).valid);
  CK(!dec_cd_rpm("{\"RPM\":812}",1).valid);  // exact key only
  CK(!dec_cd_rpm("not json",1).valid); CK(!dec_cd_rpm(NULL,1).valid);
  CK(near(dec_cd_speed("{\"speedActual\":104}",1).value,104));
  CK(dec_cd_speed("{\"speedActual\":0}",1).valid);
  CK(!dec_cd_speed("{\"speedActual\":65535}",1).valid);
  CK(!dec_cd_speed("{\"speedActual\":401}",1).valid);
  CK(near(dec_cd_temp("{\"temperature\":{\"engine\":92,\"oil\":104}}","engine",1).value,92));
  CK(near(dec_cd_temp("{\"temperature\":{\"engine\":92,\"oil\":104}}","oil",1).value,104));
  CK(!dec_cd_temp("{\"temperature\":{\"engine\":255,\"oil\":255}}","engine",1).valid);
  CK(!dec_cd_temp("{\"temperature\":{\"engine\":255,\"oil\":255}}","oil",1).valid);
  { char g[8]; Gear gr;
    gr=dec_cd_gear("{\"gear\":1}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"N"));
    gr=dec_cd_gear("{\"gear\":2}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"R"));
    gr=dec_cd_gear("{\"gear\":3}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"P"));
    gr=dec_cd_gear("{\"gear\":5}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"1"));
    gr=dec_cd_gear("{\"gear\":12}",1); gear_text(g,sizeof g,gr); CK(gr.valid&&!strcmp(g,"8"));
    CK(!dec_cd_gear("{\"gear\":0}",1).valid);
    CK(!dec_cd_gear("{\"gear\":4}",1).valid);
    CK(!dec_cd_gear("{\"gear\":13}",1).valid);
    CK(!dec_cd_gear("{}",1).valid); }
  { int m=-1; CK(dec_cd_mode("{\"mode\":5}",&m)&&m==5);
    CK(!dec_cd_mode("{\"mode\":65535}",&m)); CK(!dec_cd_mode("{}", &m)); }
  // Effective RPM: twin-DME diag primary, car-data fallback only.
  { State st; float out=0; bool cd=true;
    CK(!effective_rpm(st,1000,&out,&cd));
    st.cd_rpm.valid=true; st.cd_rpm.value=812; st.cd_rpm.at_ms=1000;
    CK(effective_rpm(st,1000,&out,&cd)&&cd&&near(out,812));
    st.bank[0].rpm.valid=true; st.bank[0].rpm.value=900; st.bank[0].rpm.at_ms=1000;
    st.bank[1].rpm.valid=true; st.bank[1].rpm.value=950; st.bank[1].rpm.at_ms=1000;
    CK(effective_rpm(st,1000,&out,&cd)&&!cd&&near(out,950));  // higher bank
    st.bank[0].rpm.at_ms=1000; st.bank[1].rpm.at_ms=1000; st.cd_rpm.at_ms=9000;
    CK(effective_rpm(st,9000,&out,&cd)&&cd&&near(out,812));  // diag stale
    CK(!effective_rpm(st,20000,&out,&cd)); }  // both stale -> --
  // Options: units conversion, page/custom selection, wheel move.
  // ---- Editable settings: units, pages, delta, thresholds, menu ----
  { Settings d; CK(!d.pressure_bar&&!d.temp_f&&d.start_page==0&&d.delta_pct==8);
    CK(page_count(d)==3&&next_page(d,2,1)==0&&next_page(d,0,-1)==2);
    CK(wheel_page(d,0,1)==1&&wheel_page(d,0,-1)==2&&wheel_page(d,1,6)==1&&wheel_page(d,2,-6)==2&&wheel_page(d,2,0)==2);
    CK(near(convert_speed(100,Settings()),100));
    { Settings mph; mph.speed_mph=true; CK(near(convert_speed(100,mph),62.1371f)); }
    // Conversions: boost psi->bar, oil press bar->psi, temp C->F (+delta).
    Settings bar; bar.pressure_bar=true;
    CK(near(convert_value(kChannels[0],14.5037738f,bar),1.0f));
    CK(near(convert_value(kChannels[0],18.4f,d),18.4f));
    CK(near(convert_value(kChannels[5],4.6f,d),66.72f));
    CK(near(convert_value(kChannels[5],4.6f,bar),4.6f));
    Settings f; f.temp_f=true;
    CK(near(convert_value(kChannels[1],100,f),212));
    CK(near(convert_delta(kChannels[1],10,f),18));  // no +32 on a delta
    Channel dc=display_channel(kChannels[0],bar);
    CK(!strcmp(dc.unit,"bar")&&dc.decimals==2&&near(dc.hi,30/14.5037738f));
    Channel dt=display_channel(kChannels[1],f);
    CK(near(dt.warn_hi,130*1.8f+32));
    // Warn margin shifts thresholds early/late, clamped to range.
    Settings early; early.warn_margin=-1;
    CK(display_channel(kChannels[1],early).warn_hi<kChannels[1].warn_hi);
    Settings late; late.warn_margin=1;
    CK(display_channel(kChannels[1],late).warn_hi>kChannels[1].warn_hi);
    // Delta warning threshold + off.
    CK(delta_hot(kChannels[0],4.0f,d));       // 4 > 8% of 40
    CK(!delta_hot(kChannels[0],3.0f,d));
    Settings off; off.delta_pct=0; CK(!delta_hot(kChannels[0],39,off));
    // Custom page rows + start page sanitize/clamp.
    Settings bad; bad.start_page=9; bad.custom[0]=99; bad.custom[1]=-1;
    bad.delta_pct=99; settings_sanitize(bad);
    CK(bad.start_page==2&&bad.custom[0]==kChannelCount-1&&
       bad.custom[1]==0&&bad.delta_pct==20);
    // Serialize/parse round-trip + tolerant parse.
    Settings want; want.pressure_bar=true; want.temp_f=true;
    want.start_page=2; want.speed_mph=true; want.custom[0]=6;
    want.custom[1]=3; want.custom[2]=8; want.delta_pct=12;
    want.warn_margin=-1; want.show_peaks=true; want.dme_mode=kDmeSingle;
    char buf[256]; settings_serialize(want,buf,sizeof buf);
    Settings got; CK(settings_parse(buf,&got)&&got==want);
    Settings keep; CK(!settings_parse("garbage\n", &keep)&&keep==Settings());
    CK(settings_parse("pressure=bar\nunknown=x\ndelta_pct=4\n",&keep));
    CK(keep.pressure_bar&&keep.delta_pct==4&&!keep.temp_f);
    // File load round-trip (persistence is SDK SaveWriter in main).
    const char*path="/tmp/mdeck-gauges-settings-test.txt";
    { FILE*f=fopen(path,"w"); CK(f!=NULL);
      if(f){ fputs(buf,f); CK(fclose(f)==0); } }
    Settings loaded; CK(settings_load_file(path,&loaded)&&loaded==want);
    CK(!settings_load_file("/tmp/mdeck-gauges-no-such-file.txt",&loaded));
    remove(path); }
  { // Menu: scroll wraps, push edits, wheel changes, back cancels.
    Settings s; MenuState m; menu_open(m); CK(m.open&&m.sel==0);
    menu_scroll(m,s,-1); CK(m.sel==kMenuRows-1);  // wrap to reset row
    menu_scroll(m,s,1); CK(m.sel==0);
    menu_push(m,s); CK(m.editing);
    menu_scroll(m,s,1); CK(units_imperial(s));       // live preview -> imperial
    CK(menu_back(m,s)==kMenuNone&&!m.editing&&!units_imperial(s));  // cancel
    CK(m.open);                                    // back cancelled, still open
    menu_push(m,s); menu_scroll(m,s,1);
    CK(menu_push(m,s)==kMenuSaved&&units_imperial(s));  // push saves
    CK(menu_back(m,s)==kMenuClosed&&!m.open);
    // Delta alert cycles off/sensitive/normal/track; warnings edit.
    menu_open(m); m.sel=2; menu_push(m,s);
    menu_scroll(m,s,1); CK(s.delta_pct==16); menu_scroll(m,s,1);
    CK(s.delta_pct==0); menu_push(m,s);
    m.sel=3; menu_push(m,s); menu_scroll(m,s,-1); menu_push(m,s);
    CK(s.warn_margin==-1);
    // Reset row: first push arms only, second restores defaults.
    m.sel=kMenuRows-1;
    CK(menu_push(m,s)==kMenuNone&&m.confirm_row==kMenuRows-1&&s!=Settings());
    CK(menu_push(m,s)==kMenuReset&&s==Settings()&&m.toast==2);
    // OPTION close commits a live edit.
    m.sel=0; menu_push(m,s); menu_scroll(m,s,1);
    CK(menu_close_commit(m,s)==kMenuClosed&&!m.open&&units_imperial(s));
    // Labels/values renderable for every row.
    for(int i=0;i<kMenuRows;i++){ char v[40];
      CK(menu_label(i)[0]); menu_value_text(i,s,v,sizeof v); CK(v[0]); } }
  { // QA: binary units direction-set (multi-detent cannot toggle back),
    // delta off-step snap, strict parse, touch tap/swipe, stale expiry.
    Settings s; MenuState m; menu_open(m); menu_push(m,s);
    CK(menu_scroll(m,s,2)==kMenuChanged&&units_imperial(s));
    menu_scroll(m,s,3); CK(units_imperial(s));
    menu_scroll(m,s,-2); CK(units_canada(s));     // left: imperial -> canada
    menu_push(m,s);
    s.delta_pct=5; m.sel=2; menu_push(m,s); menu_scroll(m,s,1); menu_push(m,s);
    CK(s.delta_pct==16);                           // normal -> track
    Settings keep; keep.pressure_bar=true;
    CK(!settings_parse("pressure=garbage\ntemp=x\nstart_page=abc\n",&keep));
    CK(keep.pressure_bar&&!keep.temp_f&&keep.start_page==0);
    // Touch menu: tap row halves apply+persist immediately, reset
    // needs a confirming second tap, off-row tap closes keeping edit.
    Settings ts; MenuState tm; menu_open(tm);
    { Rect wr=menu_row_rect(3);
      CK(menu_touch_tap(tm,ts,1100,wr.y+20)==kMenuSaved&&tm.sel==3&&ts.warn_margin==1);
      CK(menu_touch_tap(tm,ts,300,wr.y+20)==kMenuSaved&&ts.warn_margin==0); }
    CK(menu_touch_tap(tm,ts,1100,90)==kMenuSaved&&units_imperial(ts));
    { Rect dr=menu_row_rect(kMenuRows-1);
      tm.sel=0; CK(menu_touch_tap(tm,ts,720,dr.y+20)==kMenuNone&&tm.sel==kMenuRows-1);
      CK(units_imperial(ts));  // first reset tap only selects
      CK(menu_touch_tap(tm,ts,720,dr.y+20)==kMenuReset&&ts==Settings()); }
    tm.sel=0; menu_push(tm,ts); menu_scroll(tm,ts,1);  // live edit preview
    CK(menu_touch_tap(tm,ts,100,300)==kMenuClosed&&!tm.open&&units_imperial(ts));
    menu_open(tm); CK(menu_touch_tap(tm,ts,100,510)==kMenuClosed&&!tm.open);  // BACK button
    // Swipe: vertical scrolls selection (clamped), horizontal adjusts row.
    menu_open(tm); tm.sel=0;
    CK(menu_touch_swipe(tm,ts,720,300,0,-100)==kMenuNone&&tm.sel==2);
    CK(menu_touch_swipe(tm,ts,720,300,0,100)==kMenuNone&&tm.sel==0);
    ts=Settings(); CK(menu_touch_swipe(tm,ts,720,90,100,0)==kMenuSaved&&units_imperial(ts));
    CK(menu_touch_swipe(tm,ts,720,90,-100,0)==kMenuSaved&&units_canada(ts));
    { Rect dr=menu_row_rect(kMenuRows-1);
      CK(menu_touch_swipe(tm,ts,720,dr.y+20,200,0)==kMenuNone); }  // no reset swipe
    // Gesture classifier: tap on Up, Cancel discards, drag neither.
    TouchTracker tt; Gesture g;
    g=tt.feed(kTouchDown,100,100); CK(g.kind==kGestureNone);
    g=tt.feed(kTouchUp,105,103); CK(g.kind==kGestureTap&&g.x==100);
    tt.feed(kTouchDown,100,100); g=tt.feed(kTouchCancel,100,100);
    CK(g.kind==kGestureNone);
    g=tt.feed(kTouchUp,100,100); CK(g.kind==kGestureNone);  // no press
    tt.feed(kTouchDown,500,270); g=tt.feed(kTouchUp,380,275);
    CK(g.kind==kGestureSwipe&&g.dx==-120);
    tt.feed(kTouchDown,500,270); g=tt.feed(kTouchUp,540,310);
    CK(g.kind==kGestureNone);  // short diagonal drag
    // Hit geometry: exit corner, OPTIONS pill, page dots, row pitch.
    CK(rect_hit(kExitHit,1350,25)&&!rect_hit(kExitHit,1180,25)); CK(rect_hit(kBackHit,100,510));
    CK(rect_hit(kOptionsHit,1300,515)&&!rect_hit(kOptionsHit,1100,515));
    CK(page_dot_at(page_dot_cx(2,3),520,3)==2);
    CK(page_dot_at(720,270,3)==-1);
    CK(menu_row_at(720,kMenuY0)==0&&
       menu_row_at(720,menu_row_rect(kMenuRows-1).y)==kMenuRows-1);
    CK(menu_row_at(720,kMenuY0+kMenuRowH+2)==0);  // gap belongs to row above
    CK(menu_row_rect(kMenuRows-1).y+kMenuRowH<494);  // rows clear BACK/footer
    CK(menu_row_at(100,60)==-1);
    // Stale readings render as --, identical to a dead state.
    static FB fa,fb2; State stale=sim_gauges();
    for(int b=0;b<2;b++){ stale.bank[b].rpm.at_ms=1000;
      for(int i=0;i<10;i++)stale.bank[b].ch[i].at_ms=1000; }
    stale.trans.at_ms=1000; stale.voltage.at_ms=1000; stale.speed.at_ms=1000;
    stale.gear.at_ms=1000; stale.cd_rpm.at_ms=1000;
    stale.cd_coolant.at_ms=1000; stale.cd_oil.at_ms=1000;
    render_gauges(fa,stale,0,10000,Settings());
    State dead; dead.sim=true; render_gauges(fb2,dead,0,10000,Settings());
    CK(memcmp(fa.px,fb2.px,sizeof fa.px)==0); }
  { // Declared live-settings mirror: every OPTIONS row maps, unknown
    // key/value ignored without touching the settings.
    Settings s;
    CK(settings_apply_live_pair(s,"pressure","bar")&&s.pressure_bar);
    CK(settings_apply_live_pair(s,"pressure","psi")&&!s.pressure_bar);
    CK(settings_apply_live_pair(s,"temp","f")&&s.temp_f);
    CK(settings_apply_live_pair(s,"speed","mph")&&s.speed_mph);
    CK(settings_apply_live_pair(s,"start_page","custom")&&s.start_page==3);  // legacy mapper compat
    CK(settings_apply_live_pair(s,"start_page","page2")&&s.start_page==1);
    CK(settings_apply_live_pair(s,"custom1","lambda")&&s.custom[0]==8);
    CK(settings_apply_live_pair(s,"custom2","trans")&&s.custom[1]==3);
    CK(settings_apply_live_pair(s,"custom3","oilpress")&&s.custom[2]==5);
    // Code accepts channels/steps the 6-choice declaration cannot list.
    CK(settings_apply_live_pair(s,"custom1","rail")&&s.custom[0]==6);
    CK(settings_apply_live_pair(s,"delta_pct","off")&&s.delta_pct==0);
    CK(settings_apply_live_pair(s,"delta_pct","12")&&s.delta_pct==12);
    CK(settings_apply_live_pair(s,"delta_pct","6")&&s.delta_pct==6);
    CK(settings_apply_live_pair(s,"warn_margin","early")&&s.warn_margin==-1);
    CK(settings_apply_live_pair(s,"warn_margin","late")&&s.warn_margin==1);
    Settings before=s;
    CK(!settings_apply_live_pair(s,"pressure","kpa")&&s==before);
    CK(!settings_apply_live_pair(s,"nope","bar")&&s==before);
    CK(!settings_apply_live_pair(s,"delta_pct","7")&&s==before);
    CK(!settings_apply_live_pair(s,"custom1","gear")&&s==before);
    CK(!settings_apply_live_pair(s,NULL,"bar")&&s==before);
    CK(!settings_apply_live_pair(s,"pressure",NULL)&&s==before);
    CK(kLiveKeyCount==5);
    CK(settings_apply_live_pair(s,"units","metric")&&units_metric(s));
    CK(settings_apply_live_pair(s,"units","canada")&&units_canada(s));
    CK(settings_apply_live_pair(s,"delta_alert","track")&&s.delta_pct==16);
    CK(settings_apply_live_pair(s,"warnings","early")&&s.warn_margin==-1);
    CK(settings_apply_live_pair(s,"peaks","on")&&s.show_peaks);
    CK(settings_apply_live_pair(s,"peaks","off")&&!s.show_peaks);
    // Status line: <=24 chars, rpm or honest no-data, page shown.
    char st[32]; State dead;
    gauges_status_text(st,sizeof st,dead,0,1000);
    CK(!strcmp(st,"Gauges no data page1")&&strlen(st)<=24);
    State live; live.diag_ok=true;
    gauges_status_text(st,sizeof st,live,2,1000);
    CK(!strcmp(st,"Gauges no rpm page3")&&strlen(st)<=24);
    live.bank[1].rpm.valid=true; live.bank[1].rpm.value=6416;
    live.bank[1].rpm.at_ms=1000;
    gauges_status_text(st,sizeof st,live,1,1000);
    CK(!strcmp(st,"Gauges 6416rpm page2")&&strlen(st)<=24);
    State cd; cd.car_data_ok=true; cd.cd_rpm.valid=true;
    cd.cd_rpm.value=812; cd.cd_rpm.at_ms=1000;
    gauges_status_text(st,sizeof st,cd,0,1000);
    CK(!strcmp(st,"Gauges 812rpm cd page1")&&strlen(st)<=24); }
  { // Session peaks: per bank, invalid never raises, reset clears.
    Peaks pk; Reading a; a.valid=true; a.value=18.4f;
    Reading b; b.valid=true; b.value=21.6f;
    Reading low; low.valid=true; low.value=9.0f;
    Reading inv; inv.value=99.0f;  // invalid: must not raise peak
    pk.observe(0,0,a); pk.observe(0,0,low); pk.observe(0,0,inv);
    CK(pk.bank[0][0].valid&&near(pk.bank[0][0].value,18.4f));
    CK(!pk.bank[1][0].valid);  // never copied across banks
    pk.observe(1,0,b); CK(near(pk.bank[1][0].value,21.6f));
    pk.observe(0,99,b); CK(pk.trans.valid&&near(pk.trans.value,21.6f));
    pk.observe(5,0,b); pk.observe(0,42,b);  // out of range: ignored
    pk.reset(); CK(!pk.bank[0][0].valid&&!pk.trans.valid);
    // RESET PEAKS menu row: first push arms, second fires + toast,
    // settings untouched; touch likewise arms then confirms.
    Settings s; MenuState m; menu_open(m); m.sel=kMenuRows-2;
    CK(menu_push(m,s)==kMenuNone&&m.confirm_row==kMenuRows-2);
    CK(menu_push(m,s)==kMenuResetPeaks&&s==Settings()&&!m.editing&&m.toast==1);
    MenuState tm; menu_open(tm);
    Rect rr=menu_row_rect(kMenuRows-2);
    CK(menu_touch_tap(tm,s,rr.x+100,rr.y+10)==kMenuNone);
    CK(menu_touch_tap(tm,s,rr.x+100,rr.y+10)==kMenuResetPeaks);
    // Peaks optional: hidden by default (clean), shown only when on.
    CK(!Settings().show_peaks);
    static FB fp,fn,fo; State sim=sim_gauges(); Peaks spk=sim_peaks(sim);
    render_gauges(fp,sim,0,0,Settings(),spk);
    render_gauges(fn,sim,0,0,Settings());
    CK(memcmp(fp.px,fn.px,sizeof fp.px)==0);  // default: no PK clutter
    Settings on; on.show_peaks=true;
    render_gauges(fo,sim,0,0,on,spk);
    CK(memcmp(fo.px,fn.px,sizeof fo.px)!=0);  // on: PK + tick drawn
    // SHOW PEAKS menu row is direction-set like the unit rows.
    Settings ps; MenuState pm; menu_open(pm); pm.sel=4; menu_push(pm,ps);
    menu_scroll(pm,ps,2); CK(ps.show_peaks);
    menu_scroll(pm,ps,-1); CK(!ps.show_peaks); }
  { // Dashboard geometry: big tight twin dials, inside their column.
    CK(kDialRad>=102);  // enlarged again (96 in 0.7.0, 60 in rows)
    CK(kDialArcW>=10);   // thickened value/track arc (was 7)
    CK(kSingleRad>=126); // single trans/voltage dial enlarged
    CK(kPairHalf*2>=(kDialRad+14)*2-2);  // bezels touch, never overlap
    CK(kPairHalf+kDialRad+14<=kColW/2);  // pair fits the column panel
    CK(kColX0+3*kColW+2*kColGap<=1440);
    CK(kDialCy-kDialRad-14>kPanelY+70);  // clear of title/unit
    CK(kDialCy+kDialRad+14<kPanelY+384); }  // clear of delta pill
  { // 0.8.3 Google-flaw fixes.
    // Hard red zones: lambda lean >1.05, voltage overvoltage >15.2 V,
    // and WARNINGS=LATE cannot shift either danger edge later.
    Reading lam; lam.valid=true; lam.value=1.06f;
    CK(zone_of(kChannels[8],lam)==kDanger);
    lam.value=1.02f; CK(zone_of(kChannels[8],lam)==kWarn);
    lam.value=0.86f; CK(zone_of(kChannels[8],lam)==kOk);
    Reading volt; volt.valid=true; volt.value=15.3f;
    CK(zone_of(kChannels[9],volt)==kDanger);
    volt.value=15.1f; CK(zone_of(kChannels[9],volt)==kWarn);
    volt.value=14.2f; CK(zone_of(kChannels[9],volt)==kOk);
    Settings late; late.warn_margin=1;
    CK(near(display_channel(kChannels[8],late).danger_hi,1.05f));
    CK(near(display_channel(kChannels[9],late).danger_hi,15.2f));
    CK(display_channel(kChannels[8],Settings()).danger_hi<
       display_channel(kChannels[8],Settings()).hi);  // red arc exists
    CK(display_channel(kChannels[9],Settings()).danger_hi<
       display_channel(kChannels[9],Settings()).hi);
    // One ratio fn: needle angle == arc endpoint == peak tick angle.
    Channel rail=display_channel(kChannels[6],Settings());  // Canada psi
    CK(near(rail.hi,5500));  // auto-scaled nice ceiling, not 5076
    Settings metric; set_units(metric,false);
    CK(near(display_channel(kChannels[6],metric).hi,380));
    CK(near(dial_frac(rail,0),0)&&near(dial_frac(rail,5500),1));
    CK(near(dial_angle(rail,2750),kDialA0+kDialSweep/2));
    CK(near(dial_angle(rail,3046),kDialA0+kDialSweep*3046.0f/5500.0f));
    Reading pk; pk.valid=true; pk.value=3400;
    CK(near(frac_of(rail,pk),dial_frac(rail,3400)));
    CK(dial_frac(rail,99999)==1&&dial_frac(rail,-5)==0);  // clamped
    // 4-digit values shrink clear of the ticks; normal values stay 54.
    CK(text_w("3046",54)>112&&text_w("3046",36)<=112);
    CK(text_w("18.4",54)<=112&&text_w("0.86",54)<=112);
    // Scale labels short in every unit preset, fit the bezel chord
    // (half-width <=20 at cx+/-36, outer edge 56 < chord 57).
    { char b[20]; fmt_scale(b,sizeof b,-10.0f); CK(!strcmp(b,"-10"));
      fmt_scale(b,sizeof b,5500); CK(!strcmp(b,"5500"));
      fmt_scale(b,sizeof b,0.6f); CK(!strcmp(b,"0.6"));
      fmt_scale(b,sizeof b,16.0f); CK(!strcmp(b,"16")); }
    for(int preset=0;preset<3;preset++){ Settings ps;
      set_units_preset(ps,preset);
      for(int i=0;i<kChannelCount;i++){
        Channel dc=display_channel(kChannels[i],ps);
        char lo[20],hi[20]; fmt_scale(lo,sizeof lo,dc.lo);
        fmt_scale(hi,sizeof hi,dc.hi);
        CK(text_w(lo,15,1)<=40&&text_w(hi,15,1)<=40); } }
    // Canada is the default preset.
    CK(units_canada(Settings())&&units_preset(Settings())==1);
    // EXIT pinned flush right; status pill ends clear of it; OPTIONS
    // flush right; BACK flush left. None depends on pill width.
    CK(kExitBtn.x==1298&&kExitBtn.x+kExitBtn.w==kHeaderRight);
    CK(kStatusRight<kExitBtn.x&&kExitBtn.x-kStatusRight==16);
    CK(kOptionsBtn.x+kOptionsBtn.w==kHeaderRight);
    CK(kOptionsBtn.y+kOptionsBtn.h<=540&&kBackBtn.x==38);
    // Delta alert colours: split thresholds + zone terms + OFF.
    Settings ds;  // delta 8% of boost range 40 = 3.2, double = 6.4
    CK(delta_alert_level(kChannels[0],0.5f,ds,kOk,kOk)==0);
    CK(delta_alert_level(kChannels[0],4.0f,ds,kOk,kOk)==1);
    CK(delta_alert_level(kChannels[0],7.0f,ds,kOk,kOk)==2);
    CK(delta_alert_level(kChannels[0],0.5f,ds,kWarn,kOk)==1);
    CK(delta_alert_level(kChannels[0],0.5f,ds,kOk,kDanger)==2);
    ds.delta_pct=0;
    CK(delta_alert_level(kChannels[0],39.0f,ds,kOk,kOk)==0);
    // PUSH confirmation: arm does not fire, scroll/back disarm,
    // confirm fires + toast, next interaction clears the toast.
    Settings cs; set_units(cs,true); MenuState cm; menu_open(cm);
    cm.sel=kMenuRows-1;
    CK(menu_push(cm,cs)==kMenuNone&&units_imperial(cs)&&cm.toast==0);
    menu_scroll(cm,cs,1); CK(cm.confirm_row==-1&&units_imperial(cs));
    cm.sel=kMenuRows-1; menu_push(cm,cs);
    CK(menu_back(cm,cs)==kMenuNone&&cm.open&&cm.confirm_row==-1);
    CK(units_imperial(cs));  // back disarmed, nothing reset
    menu_push(cm,cs); CK(menu_push(cm,cs)==kMenuReset);
    CK(cs==Settings()&&cm.toast==2&&cm.confirm_row==-1);
    menu_scroll(cm,cs,1); CK(cm.toast==0);
    // Touch: first tap on a PUSH row arms (even if already selected),
    // second tap fires; tapping another row disarms.
    Settings ts2; MenuState tm2; menu_open(tm2); tm2.sel=kMenuRows-2;
    Rect pr=menu_row_rect(kMenuRows-2);
    CK(menu_touch_tap(tm2,ts2,pr.x+100,pr.y+10)==kMenuNone);
    CK(tm2.confirm_row==kMenuRows-2&&tm2.toast==0);
    CK(menu_touch_tap(tm2,ts2,pr.x+100,pr.y+10)==kMenuResetPeaks);
    CK(tm2.toast==1);
    Rect dr=menu_row_rect(kMenuRows-1);
    CK(menu_touch_tap(tm2,ts2,dr.x+100,dr.y+10)==kMenuNone);
    CK(tm2.confirm_row==kMenuRows-1&&tm2.toast==0);
    CK(menu_touch_tap(tm2,ts2,720,90)==kMenuSaved);  // other row
    CK(tm2.confirm_row==-1); }
  { // Single/twin-DME auto compatibility.
    DmeDetector det;
    // Both silent (gateway dead): never declares absent.
    for(int i=0;i<10;i++){ det.feed(0,-1,false); det.feed(1,-1,false); }
    CK(det.presence[0]==kDmeUnknown&&det.presence[1]==kDmeUnknown);
    // DME1 answers, DME2 misses: absent only at the threshold.
    for(int i=0;i<kDmeAbsentMisses-1;i++){
      det.feed(0,1,false); det.feed(1,-1,true); }
    CK(det.presence[0]==kDmePresent&&det.presence[1]==kDmeUnknown);
    det.feed(0,1,false); CK(det.feed(1,-1,true));
    CK(det.presence[1]==kDmeAbsent);
    // Inconclusive (busy) neither counts nor resets.
    DmeDetector d2; d2.feed(0,1,false);
    for(int i=0;i<10;i++) d2.feed(1,0,true);
    CK(d2.presence[1]==kDmeUnknown);
    // DME2 answering again restores present immediately.
    CK(det.feed(1,1,true)&&det.presence[1]==kDmePresent&&det.miss[1]==0);
    // Layout: auto single only on proven one-absent/one-present.
    State st; int bank=-1;
    CK(!single_dme_layout(kDmeAuto,st,&bank));  // unknown -> twin
    st.dme_presence[0]=kDmePresent; st.dme_presence[1]=kDmeAbsent;
    CK(single_dme_layout(kDmeAuto,st,&bank)&&bank==0);
    CK(!single_dme_layout(kDmeTwin,st,&bank));   // forced twin wins
    st.dme_presence[0]=kDmeAbsent; st.dme_presence[1]=kDmePresent;
    CK(single_dme_layout(kDmeAuto,st,&bank)&&bank==1);
    st.dme_presence[0]=st.dme_presence[1]=kDmePresent;
    CK(!single_dme_layout(kDmeAuto,st,&bank));
    CK(single_dme_layout(kDmeSingle,st,&bank)&&bank==0);  // forced
    // Settings: default auto, menu row direction-set clamped, live pair.
    Settings s; CK(s.dme_mode==kDmeAuto);
    MenuState m; menu_open(m); m.sel=1; menu_push(m,s);
    menu_scroll(m,s,1); CK(s.dme_mode==kDmeTwin);
    menu_scroll(m,s,5); CK(s.dme_mode==kDmeSingle);  // clamped, no wrap
    menu_scroll(m,s,-9); CK(s.dme_mode==kDmeTwin);  // one step per event
    menu_scroll(m,s,-1); CK(s.dme_mode==kDmeAuto);
    CK(menu_back(m,s)==kMenuNone&&s.dme_mode==kDmeAuto);
    char v[40]; menu_value_text(1,s,v,sizeof v); CK(!strcmp(v,"AUTO"));
    CK(settings_apply_live_pair(s,"dme_mode","single")&&s.dme_mode==kDmeSingle);
    CK(!settings_apply_live_pair(s,"dme_mode","triple")&&s.dme_mode==kDmeSingle);
    // Single render differs from twin and from dead-bank twin.
    static FB ft,fs; State sim=sim_gauges(); Peaks spk=sim_peaks(sim);
    render_gauges(ft,sim,0,0,Settings(),spk);
    sim.dme_presence[1]=kDmeAbsent;
    render_gauges(fs,sim,0,0,Settings(),spk);
    CK(memcmp(ft.px,fs.px,sizeof ft.px)!=0); }
  { // Oil pressure single sensor (car photo: Bank 1 41 psi,
    // Bank 2 7 psi slave substitute on DME2 0x13 DID 586F).
    CK(!kChannels[kOilPressCh].twin);
    CK(kChannels[kOilPressCh].did==0x586F);
    uint8_t op41[]={0x0B,0x0B};  // 2827 x 0.001 bar = 2.827 bar
    Reading r41=dec_oil_press(op41,2,1);
    CK(r41.valid&&near(r41.value,2.827f));
    CK(near(convert_value(kChannels[5],r41.value,Settings()),41.0f));
    uint8_t op7[]={0x01,0xE3};   // 483 x 0.001 bar = 0.483 bar = 7 psi
    Reading r7=dec_oil_press(op7,2,1);
    CK(r7.valid&&near(convert_value(kChannels[5],r7.value,Settings()),7.0f));
    // Peak: DME1 only; DME2 substitute never peaks, even if higher.
    Peaks pk; pk.observe(1,kOilPressCh,r7);
    CK(!pk.bank[1][kOilPressCh].valid&&!pk.bank[0][kOilPressCh].valid);
    pk.observe(0,kOilPressCh,r41);
    Reading hi; hi.valid=true; hi.value=9.9f; pk.observe(1,kOilPressCh,hi);
    CK(pk.bank[0][kOilPressCh].valid&&near(pk.bank[0][kOilPressCh].value,2.827f));
    CK(!pk.bank[1][kOilPressCh].valid);
    // Render: page 2 identical whether DME2 substitute is present,
    // different, or absent -- never shown, no delta pill from it.
    // (Twin layout and single-DME layout alike.)
    static FB fo1,fo2,fo3,fo4;
    State photo=sim_gauges();
    photo.bank[0].ch[5]=r41; photo.bank[1].ch[5]=r7;
    Peaks ppk; ppk.observe_state(photo);
    CK(ppk.bank[0][5].valid&&!ppk.bank[1][5].valid);
    Settings pk_on; pk_on.show_peaks=true;
    render_gauges(fo1,photo,1,0,pk_on,ppk);
    State photo2=photo; photo2.bank[1].ch[5]=hi;  // substitute changes
    render_gauges(fo2,photo2,1,0,pk_on,ppk);
    CK(memcmp(fo1.px,fo2.px,sizeof fo1.px)==0);
    State photo3=photo; photo3.bank[1].ch[5]=Reading();  // absent
    render_gauges(fo3,photo3,1,0,pk_on,ppk);
    CK(memcmp(fo1.px,fo3.px,sizeof fo1.px)==0);
    State photo4=photo; photo4.dme_presence[1]=kDmeAbsent;
    State photo5=photo3; photo5.dme_presence[1]=kDmeAbsent;
    render_gauges(fo4,photo4,1,0,pk_on,ppk);
    static FB fo5; render_gauges(fo5,photo5,1,0,pk_on,ppk);
    CK(memcmp(fo4.px,fo5.px,sizeof fo4.px)==0);
    CK(kSingleRad==126); }  // single big dial radius
    // Multi-DID batch parse (0.8.9/0.3.4): fixed lengths + rest block.
  { DidSpec sp[3]={{0x4205,2},{0x5822,1},{0x4000,0}};
    uint8_t ans[64]={0x62,0x42,0x05,0x64,0x00,0x58,0x22,164,
                     0x40,0x00}; memset(ans+10,0,32);
    ans[16]=0x19; ans[17]=0x10;  // rpm raw 6416 (=3208 rpm) at block+6
    size_t offs[3],lens[3];
    CK(parse_multi_did(ans,42,sp,3,offs,lens));
    CK(lens[0]==2&&lens[1]==1&&lens[2]==32);
    CK(near(dec_boost_psi(ans+offs[0],lens[0],baro,2,1).value,
            112*0.1450377f));
    CK(near(dec_oil_temp(ans+offs[1],lens[1],1).value,104));
    CK(near(dec_rpm_4000(ans+offs[2],lens[2],1).value,3208));
    CK(!parse_multi_did(ans,41,sp,2,offs,lens));  // trailing bytes
    uint8_t nrc[]={0x7F,0x22,0x31};
    CK(!parse_multi_did(nrc,3,sp,3,offs,lens));
    uint8_t wrong[]={0x62,0x42,0x06,0x64,0x00};
    CK(!parse_multi_did(wrong,5,sp,1,offs,lens));
    CK(!parse_multi_did(ans,4,sp,3,offs,lens));  // truncated
    CK(did_data_len(0x4205)==2&&did_data_len(0x5822)==1&&
       did_data_len(0x4000)==0); }
  // Slow freshness: 8 s window, no blink between rotation refreshes.
  { Reading sr; sr.valid=true; sr.value=85; sr.at_ms=1000;
    CK(fresh_slow(sr,1000+3750));       // old 3 s window blinked here
    CK(!fresh(sr,1000+3750));
    CK(!fresh_slow(sr,1000+8001)); }    // really dead -> gray
  // Page-aware polling (0.8.11): only shown-page DIDs per batch.
  { PageDid it[4];
    int n=gauges_page_batch(0,0,2,1,true,it);
    CK(n==3&&it[0].did==0x4205&&it[1].did==0x5822&&it[2].did==0x4300);
    n=gauges_page_batch(0,1,2,0,false,it);  // baro slot until known
    CK(n==4&&it[3].kind==7);
    n=gauges_page_batch(1,0,2,1,true,it);  // oil-press DME1 + intake
    CK(n==2&&it[0].did==0x586F&&it[1].did==0x580F);
    n=gauges_page_batch(1,1,2,1,true,it);  // bank2: intake only, no 586F
    CK(n==1&&it[0].did==0x580F);
    n=gauges_page_batch(2,0,2,1,true,it);  // lambda + rail
    CK(n==2&&it[0].did==0x5889&&it[1].did==0x56D7);
    n=gauges_page_batch(2,0,1,1,true,it);  // core level drops rail
    CK(n==1&&it[0].did==0x5889);
    n=gauges_page_batch(0,0,2,15,true,it); // 1/16 diag RPM fallback
    CK(n==2&&it[0].did==0x4205&&it[1].did==0x4000);
    CK(gauges_page_extra(0,8)==0);         // engine page: no extra ECU
    CK(gauges_page_extra(1,8)==1);         // trans on drivetrain page
    CK(gauges_page_extra(2,8)==2);         // voltage on fuelling page
    CK(gauges_page_extra(1,9)==0);
    // Level-0 rotation stays on the visible page.
    CK(gauges_page_single(2,0,1,true).did==0x56D7);
    CK(gauges_page_single(1,1,2,true).did==0x580F);
    CK(gauges_page_single(0,0,15,true).did==0x4000); }
  // Controller page-menu focus: open on current page, clamp, items.
  { PageFocus f; CK(!f.active);
    focus_open(f,1); CK(f.active&&f.sel==1);
    focus_move(f,1); CK(f.sel==2);
    focus_move(f,5); CK(f.sel==4);         // EXIT, clamped
    focus_move(f,-9); CK(f.sel==0);
    f.active=false; focus_move(f,1); CK(f.sel==0); }  // inert unfocused
  // Fast RPM: fresh car-data beats diag; stale car-data -> diag.
  { State st; float out=0; bool cd=false;
    st.bank[0].rpm.valid=true; st.bank[0].rpm.value=3000;
    st.bank[0].rpm.at_ms=1000;
    st.cd_rpm.valid=true; st.cd_rpm.value=3100; st.cd_rpm.at_ms=1400;
    CK(effective_rpm_fast(st,1500,&out,&cd)&&cd&&near(out,3100));
    CK(effective_rpm_fast(st,2500,&out,&cd)&&!cd&&near(out,3000)); }

  // CritDamp step response: monotonic, no overshoot, fast settle.
  { CritDamp cd; CK(near(cd.update(0,true,0,80),0));  // first snaps
    float prev=0; bool mono=true,over=false;
    for(uint64_t t=16;t<=400;t+=16){ float x=cd.update(20,true,t,80);
      if(x<prev-0.001f)mono=false; if(x>20.001f)over=true; prev=x; }
    CK(mono&&!over); CK(prev>19.9f);          // settled by 400 ms
    CritDamp cd2; cd2.update(0,true,0,80);
    CK(cd2.update(20,true,100,80)>14);        // ~71% in 100 ms, no lag
    CK(cd2.update(20,true,116,80)<20);        // still easing, not a jump
    // Reversal mid-flight: no overshoot past the new target.
    CritDamp cd3; cd3.update(0,true,0,80); cd3.update(20,true,50,80);
    float mn=99; for(uint64_t t=66;t<=600;t+=16){
      float x=cd3.update(5,true,t,80); if(x<mn)mn=x; }
    CK(mn>=4.999f);
    // Invalid resets; >1 s gap snaps (page/menu switch).
    CritDamp cd4; cd4.update(10,true,0,80);
    cd4.update(10,false,16,80); CK(near(cd4.update(3,true,32,80),3));
    CK(near(cd4.update(9,true,5000,80),9)); }
  printf("%d/%d passed\n",total-fails,total); return fails?1:0; }
