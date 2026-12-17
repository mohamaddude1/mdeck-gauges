// Desktop simulator: sim + invalid states to PPM (Makefile converts to PNG).
#include "app_render.hpp"
#include <stdio.h>
using namespace mdeck;
static FB fb;
static void write_ppm(const char*path){ FILE*f=fopen(path,"wb");
  fprintf(f,"P6\n%d %d\n255\n",FB::W,FB::H); fwrite(fb.px,1,sizeof fb.px,f); fclose(f);
  printf("%s\n",path); }
int main(int argc,char**argv){ const char*out=argc>1?argv[1]:"."; char p[512];
  State s=sim_gauges(); Peaks pk=sim_peaks(s);
  for(int pg=0;pg<3;pg++){ render_gauges(fb,s,pg,0,Settings(),pk);
    snprintf(p,sizeof p,"%s/gauges-sim-page%d.ppm",out,pg+1); write_ppm(p); }
  State dead; render_gauges(fb,dead,0,0);
  snprintf(p,sizeof p,"%s/gauges-nodiag.ppm",out); write_ppm(p);
  // Settings menu: browsing, editing delta, and bar/degF page 1 preview.
  Settings set; MenuState m; menu_open(m);
  render_settings(fb,s,set,m,0);
  snprintf(p,sizeof p,"%s/gauges-settings.ppm",out); write_ppm(p);
  m.sel=2; menu_push(m,set);
  render_settings(fb,s,set,m,0);
  snprintf(p,sizeof p,"%s/gauges-settings-edit.ppm",out); write_ppm(p);
  { State stale=s;  // readings older than the freshness window -> --
    for(int b=0;b<2;b++){ stale.bank[b].rpm.at_ms=1000;
      for(int i=0;i<10;i++)stale.bank[b].ch[i].at_ms=1000; }
    stale.trans.at_ms=1000; stale.voltage.at_ms=1000; stale.speed.at_ms=1000;
    stale.gear.at_ms=1000; stale.cd_rpm.at_ms=1000;
    stale.cd_coolant.at_ms=1000; stale.cd_oil.at_ms=1000;
    render_gauges(fb,stale,0,10000);
    snprintf(p,sizeof p,"%s/gauges-stale.ppm",out); write_ppm(p); }
  { Settings pkset; pkset.show_peaks=true;
    render_gauges(fb,s,0,0,pkset,pk);
    snprintf(p,sizeof p,"%s/gauges-peaks-on.ppm",out); write_ppm(p); }
  Settings imp; set_units(imp,true);
  render_gauges(fb,s,2,0,imp,pk);
  snprintf(p,sizeof p,"%s/gauges-fuelling-imperial.ppm",out); write_ppm(p);
  Settings alt; alt.pressure_bar=true; alt.temp_f=true;
  render_gauges(fb,s,0,0,alt,pk);
  snprintf(p,sizeof p,"%s/gauges-sim-bar-f.ppm",out); write_ppm(p);
  render_gauges(fb,s,1,0,alt,pk);
  snprintf(p,sizeof p,"%s/gauges-sim-bar-f-page2.ppm",out); write_ppm(p);
  // Touch press feedback: finger down on OPTIONS, then a settings row.
  render_gauges(fb,s,0,0,Settings(),pk,kOptionsBtn.x+80,kOptionsBtn.y+17);
  snprintf(p,sizeof p,"%s/gauges-touch.ppm",out); write_ppm(p);
  m=MenuState(); menu_open(m); m.sel=2;
  { Rect r=menu_row_rect(1); m.press_x=r.x+r.w-60; m.press_y=r.y+20; }
  render_settings(fb,s,set,m,0);
  snprintf(p,sizeof p,"%s/gauges-touch-settings.ppm",out); write_ppm(p);
  // Fuelling alert state: lambda lean (>1.05) + voltage overvoltage
  // (>15.2 V) red zones, 4-digit rail, peaks on (tick + PK readout).
  { State alert=s;
    alert.bank[0].ch[8].value=1.12f; alert.bank[1].ch[8].value=1.08f;
    alert.voltage.value=15.6f;
    Peaks apk=pk; apk.bank[0][6].valid=true; apk.bank[0][6].value=235;
    apk.bank[1][6].valid=true; apk.bank[1][6].value=228;
    apk.bank[0][8].valid=true; apk.bank[0][8].value=1.18f;
    apk.bank[1][8].valid=true; apk.bank[1][8].value=1.15f;
    apk.voltage.valid=true; apk.voltage.value=15.7f;
    Settings pkset; pkset.show_peaks=true;
    render_gauges(fb,alert,2,0,pkset,apk);
    snprintf(p,sizeof p,"%s/gauges-fuelling-alert.ppm",out); write_ppm(p); }
  // PUSH confirmation armed (RESET DEFAULTS), then toast after firing.
  { Settings cs; MenuState cm; menu_open(cm); cm.sel=kMenuRows-1;
    menu_push(cm,cs);  // arm only, defaults untouched
    render_settings(fb,s,cs,cm,0);
    snprintf(p,sizeof p,"%s/gauges-settings-confirm.ppm",out); write_ppm(p);
    menu_push(cm,cs);  // confirm: fires, toast shows
    render_settings(fb,s,cs,cm,0);
    snprintf(p,sizeof p,"%s/gauges-settings-toast.ppm",out); write_ppm(p); }
  // Oil pressure single sensor: page 2 twin layout, peaks on.
  // DME1 41 psi big dial DME 12 / SINGLE SENSOR; DME2 7 psi
  // substitute in state must not appear, no delta pill.
  { Settings pkset; pkset.show_peaks=true;
    render_gauges(fb,s,1,0,pkset,pk);
    snprintf(p,sizeof p,"%s/gauges-oilpress-single-sensor.ppm",out); write_ppm(p); }
  // Single-DME auto layout: DME2 proven absent -> one big dial each.
  { State single=s; single.dme_presence[1]=kDmeAbsent;
    render_gauges(fb,single,0,0,Settings(),pk);
    snprintf(p,sizeof p,"%s/gauges-single-dme.ppm",out); write_ppm(p);
    render_gauges(fb,single,2,0,Settings(),pk);
    snprintf(p,sizeof p,"%s/gauges-single-dme-fuelling.ppm",out); write_ppm(p);
    Settings sm; MenuState mm; menu_open(mm); mm.sel=1;
    render_settings(fb,single,sm,mm,0);
    snprintf(p,sizeof p,"%s/gauges-settings-dme.ppm",out); write_ppm(p); }
  // Controller page-menu focus: page 2 dot, then OPTIONS, then EXIT.
  render_gauges(fb,s,0,0,Settings(),pk,-1,-1,1);
  snprintf(p,sizeof p,"%s/gauges-focus-page.ppm",out); write_ppm(p);
  render_gauges(fb,s,0,0,Settings(),pk,-1,-1,3);
  snprintf(p,sizeof p,"%s/gauges-focus-options.ppm",out); write_ppm(p);
  render_gauges(fb,s,0,0,Settings(),pk,-1,-1,4);
  snprintf(p,sizeof p,"%s/gauges-focus-exit.ppm",out); write_ppm(p);
  return 0; }
