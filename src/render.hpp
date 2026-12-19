// Software renderer 1440x540, shared by native app (GL texture blit) and
// desktop simulator (PPM). Premium automotive theme: deep navy-black
// gradient, ice-blue primary, white values, slate muted, amber/red only
// for warnings. Real anti-aliased type from the embedded Montserrat atlas
// (font.hpp, OFL). Identical copy in gauges/ and shift/.
#pragma once
#include "core.hpp"
#include "font.hpp"
#include <string.h>
#include <stdio.h>
namespace mdeck {
struct FB { static const int W=1440,H=540; uint8_t px[H][W][3];
  void blend(int x,int y,float a,uint8_t r,uint8_t g,uint8_t b){
    if(x<0||y<0||x>=W||y>=H||a<=0)return; if(a>1)a=1;
    px[y][x][0]=(uint8_t)(px[y][x][0]*(1-a)+r*a);
    px[y][x][1]=(uint8_t)(px[y][x][1]*(1-a)+g*a);
    px[y][x][2]=(uint8_t)(px[y][x][2]*(1-a)+b*a); }
};
struct Col{uint8_t r,g,b;};
static const Col kBgTop={14,17,22},  kBgBot={11,13,17},
  kCardTop={24,29,37}, kCardBot={18,22,29},
  kWhite={243,244,246}, kMuted={139,148,158}, kFaint={92,102,114},
  kIce={0,102,177},     kIceLite={77,163,221}, kNavy={11,42,74},
  kAmber={255,85,0},    kRed={225,29,72},
  kBorder={38,45,55},   kBorderSoft={27,33,43},
  kTrack={35,42,53},    kFace={15,19,25}, kBlack={0,0,0},
  kRow={22,27,34};  // #161B22 telemetry row fill
inline Col zone_col(Zone z){
  return z==kWarn?kAmber:z==kDanger?kRed:z==kInvalid?kFaint:kIceLite; }
inline Col lerp_col(Col a,Col b,float t){
  Col c={(uint8_t)(a.r+(b.r-a.r)*t),(uint8_t)(a.g+(b.g-a.g)*t),
         (uint8_t)(a.b+(b.b-a.b)*t)}; return c; }

// ---- background: gradient + top glow + vignette, built once ----
inline void paint_bg(FB&f){
  static FB bg; static bool ready=false;
  if(!ready){ ready=true;
    for(int y=0;y<FB::H;y++) for(int x=0;x<FB::W;x++){
      Col c=lerp_col(kBgTop,kBgBot,(float)y/(FB::H-1));
      float gx=(x-720)/780.0f, gy=(y-60)/430.0f;
      float glow=expf(-(gx*gx+gy*gy)*2.4f);
      float rad=expf(-(((x-720)/900.0f)*((x-720)/900.0f)+
                       ((y-250)/380.0f)*((y-250)/380.0f))*1.6f);
      float vx=(x-720)/720.0f, vy=(y-270)/270.0f;
      float vig=1.0f-0.20f*(vx*vx*0.6f+vy*vy*0.4f);
      bg.px[y][x][0]=(uint8_t)((c.r+rad*5+glow*1)*vig);
      bg.px[y][x][1]=(uint8_t)((c.g+rad*6+glow*4)*vig);
      bg.px[y][x][2]=(uint8_t)((c.b+rad*7+glow*9)*vig); } }
  memcpy(f.px,bg.px,sizeof f.px); }

// ---- primitives ----
// Fast span fill: interior pixels at full alpha, exact AA only on
// the 1-2 edge pixels per row. The old per-pixel sqrtf over the
// whole bounding box cost ~28 ms/frame for Gauges on the host (more
// on the head unit) and, with the fixed 40 ms sleep, capped the
// dials near 10 fps -- the choppiness Moe saw. Same shapes/AA.
inline void span(FB&f,int y,int x0,int x1,Col c,float a){
  if(y<0||y>=FB::H||a<=0) return;
  if(x0<0)x0=0; if(x1>=FB::W)x1=FB::W-1;
  if(a>=1){ for(int x=x0;x<=x1;x++){
    f.px[y][x][0]=c.r; f.px[y][x][1]=c.g; f.px[y][x][2]=c.b; } }
  else { float ia=1-a; uint8_t*row=f.px[y][0];
    for(int x=x0;x<=x1;x++){ uint8_t*q=row+x*3;
      q[0]=(uint8_t)(q[0]*ia+c.r*a); q[1]=(uint8_t)(q[1]*ia+c.g*a);
      q[2]=(uint8_t)(q[2]*ia+c.b*a); } } }
inline void disc(FB&f,float cx,float cy,float rad,Col c,float a=1){
  if(!(rad>0)||rad>400||!(fabsf(cx)<4000)||!(fabsf(cy)<4000)) return;
  for(int y=(int)(cy-rad-1);y<=cy+rad+1;y++){
    float dy=y-cy; if(dy>rad+0.5f||dy<-rad-0.5f) continue;
    float half=sqrtf((rad+0.5f)*(rad+0.5f)-dy*dy);
    int x0=(int)ceilf(cx-half), x1=(int)floorf(cx+half);
    float ri=rad-0.5f;
    if(ri>0&&dy<ri&&dy>-ri){
      float hi=sqrtf(ri*ri-dy*dy);
      int ix0=(int)ceilf(cx-hi), ix1=(int)floorf(cx+hi);
      span(f,y,ix0,ix1,c,a);
      for(int x=x0;x<ix0;x++){ float d=sqrtf((x-cx)*(x-cx)+dy*dy);
        f.blend(x,y,(rad-d+0.5f)*a,c.r,c.g,c.b); }
      for(int x=ix1+1;x<=x1;x++){ float d=sqrtf((x-cx)*(x-cx)+dy*dy);
        f.blend(x,y,(rad-d+0.5f)*a,c.r,c.g,c.b); }
    } else for(int x=x0;x<=x1;x++){
      float d=sqrtf((x-cx)*(x-cx)+dy*dy);
      f.blend(x,y,(rad-d+0.5f)*a,c.r,c.g,c.b); } } }
inline void ring(FB&f,float cx,float cy,float rad,float w,Col c,float a=1){
  if(!(rad>0)||rad>400||!(fabsf(cx)<4000)||!(fabsf(cy)<4000)) return;
  float ro=rad+w/2, ri=rad-w/2;
  for(int y=(int)(cy-ro-1);y<=cy+ro+1;y++){
    float dy=y-cy; if(dy>ro+0.5f||dy<-ro-0.5f) continue;
    float half=sqrtf((ro+0.5f)*(ro+0.5f)-dy*dy);
    int x0=(int)ceilf(cx-half), x1=(int)floorf(cx+half);
    // Interior band where AA alpha is full: ri+0.5 <= d <= ro-0.5.
    float fo=ro-0.5f, fi=ri+0.5f;
    if(fo>0&&dy<fo&&dy>-fo){
      float ho=sqrtf(fo*fo-dy*dy);
      int ox0=(int)ceilf(cx-ho), ox1=(int)floorf(cx+ho);
      if(fi>0&&dy<fi&&dy>-fi){
        float hii=sqrtf(fi*fi-dy*dy);
        int ix0=(int)floorf(cx-hii), ix1=(int)ceilf(cx+hii);
        span(f,y,ox0,ix0,c,a); span(f,y,ix1,ox1,c,a);
        for(int x=x0;x<ox0;x++){ float d=fabsf(sqrtf((x-cx)*(x-cx)+dy*dy)-rad);
          f.blend(x,y,(w/2-d+0.5f)*a,c.r,c.g,c.b); }
        int ib0=(int)floorf(cx-fi-1.5f), ib1=(int)ceilf(cx+fi+1.5f);
        for(int x=ix0+1;x<=ib0;x++){ float d=fabsf(sqrtf((x-cx)*(x-cx)+dy*dy)-rad);
          f.blend(x,y,(w/2-d+0.5f)*a,c.r,c.g,c.b); }
        for(int x=ib1;x<ix1;x++){ float d=fabsf(sqrtf((x-cx)*(x-cx)+dy*dy)-rad);
          f.blend(x,y,(w/2-d+0.5f)*a,c.r,c.g,c.b); }
        for(int x=ox1+1;x<=x1;x++){ float d=fabsf(sqrtf((x-cx)*(x-cx)+dy*dy)-rad);
          f.blend(x,y,(w/2-d+0.5f)*a,c.r,c.g,c.b); }
      } else {
        span(f,y,ox0,ox1,c,a);
        for(int x=x0;x<ox0;x++){ float d=fabsf(sqrtf((x-cx)*(x-cx)+dy*dy)-rad);
          f.blend(x,y,(w/2-d+0.5f)*a,c.r,c.g,c.b); }
        for(int x=ox1+1;x<=x1;x++){ float d=fabsf(sqrtf((x-cx)*(x-cx)+dy*dy)-rad);
          f.blend(x,y,(w/2-d+0.5f)*a,c.r,c.g,c.b); } }
    } else for(int x=x0;x<=x1;x++){
      float d=fabsf(sqrtf((x-cx)*(x-cx)+dy*dy)-rad);
      f.blend(x,y,(w/2-d+0.5f)*a,c.r,c.g,c.b); } } }
inline void arc(FB&f,float cx,float cy,float rad,float w,float a0,float a1,
                Col c,float alpha=1){
  if(!(rad>0)||rad>400||!(a0==a0)||!(a1==a1)) return;
  float stp=w*0.35f; if(stp<1.5f)stp=1.5f;
  float sweep=fabsf(a1-a0)*rad/stp; if(!(sweep<2000))sweep=2000;
  int steps=(int)sweep+8;
  for(int i=0;i<=steps;i++){ float a=a0+(a1-a0)*i/steps;
    disc(f,cx+rad*cosf(a),cy+rad*sinf(a),w/2,c,alpha); } }
inline void line(FB&f,float x0,float y0,float x1,float y1,float w,Col c,
                 float a=1){
  float len=sqrtf((x1-x0)*(x1-x0)+(y1-y0)*(y1-y0));
  if(!(len==len)||len>4000) return;  // NaN/huge geometry guard
  float stp=w*0.35f; if(stp<0.8f)stp=0.8f; int s=(int)(len/stp)+1;
  for(int i=0;i<=s;i++)
    disc(f,x0+(x1-x0)*i/s,y0+(y1-y0)*i/s,w/2,c,a); }
inline void rect(FB&f,int x,int y,int w,int h,Col c,float a=1){
  for(int j=y;j<y+h;j++) span(f,j,x,x+w-1,c,a); }
// Rounded rect, scanline spans. Two-colour form lerps top->bottom.
inline void rrect(FB&f,float x,float y,float w,float h,float r,
                  Col c0,Col c1,float a=1){
  if(!(w>0)||w>4000||!(h>0)||h>4000||!(fabsf(x)<4000)||
     !(fabsf(y)<4000)||!(r>=0)) return;  // NaN/huge guard
  if(r>w/2)r=w/2; if(r>h/2)r=h/2;
  for(int j=(int)floorf(y);j<y+h;j++){
    float inset=0, cy=j+0.5f;
    // dy can exceed r on the first truncated row: clamp, or
    // sqrt(negative) -> NaN inset -> UB int cast (UBSan caught this
    // in the community Shift header mark, every frame).
    if(cy<y+r){ float dy=y+r-cy; if(dy>r)dy=r;
      inset=r-sqrtf(r*r-dy*dy); }
    else if(cy>y+h-r){ float dy=cy-(y+h-r); if(dy>r)dy=r;
      inset=r-sqrtf(r*r-dy*dy); }
    Col c=lerp_col(c0,c1,h>1?(j-y)/(h-1):0);
    span(f,j,(int)(x+inset),(int)ceilf(x+w-inset)-1,c,a); } }
inline void rrect(FB&f,float x,float y,float w,float h,float r,Col c,
                  float a=1){ rrect(f,x,y,w,h,r,c,c,a); }
// Rounded-rect outline (for the shift flash frame).
inline void rrect_stroke(FB&f,float x,float y,float w,float h,float r,
                         float sw,Col c,float a=1){
  if(!(w>0)||w>4000||!(h>0)||h>4000||!(fabsf(x)<4000)||
     !(fabsf(y)<4000)||!(r>=0)) return;  // NaN/huge guard
  if(r>w/2)r=w/2; if(r>h/2)r=h/2;
  for(int j=(int)floorf(y);j<y+h;j++){
    float cy=j+0.5f, inset=0;
    if(cy<y+r){ float dy=y+r-cy; if(dy>r)dy=r;
      inset=r-sqrtf(r*r-dy*dy); }
    else if(cy>y+h-r){ float dy=cy-(y+h-r); if(dy>r)dy=r;
      inset=r-sqrtf(r*r-dy*dy); }
    bool band=(cy<y+sw||cy>y+h-sw);
    for(int i=(int)(x+inset);i<x+w-inset;i++)
      if(band||i<x+inset+sw||i>=x+w-inset-sw) f.blend(i,j,a,c.r,c.g,c.b); } }
// Card: soft shadow, 1px border, vertical gradient, top highlight.
inline void card(FB&f,float x,float y,float w,float h,Col border=kBorder,
                 float border_a=1){
  rrect(f,x+2,y+5,w,h,22,kBlack,0.28f);
  rrect(f,x,y,w,h,22,border,border_a);
  rrect(f,x+1,y+1,w-2,h-2,21,kCardTop,kCardBot);
  rect(f,(int)x+24,(int)y+1,(int)w-48,1,kIceLite,0.07f); }

// ---- text (embedded Montserrat atlas; y = cap top) ----
inline const FontSet& font_for(int size){
  int best=0,bd=100000;
  for(int i=0;i<kFontSetCount;i++){
    int d=(int)kFontSets[i].size-size; if(d<0)d=-d;
    if(d<bd){bd=d;best=i;} }
  return kFontSets[best]; }
inline const Glyph* glyph_for(const FontSet&fs,uint16_t cp){
  for(int i=0;i<fs.count;i++) if(fs.glyphs[i].cp==cp) return &fs.glyphs[i];
  return NULL; }
inline uint16_t next_cp(const char*&s){  // ASCII + 2-byte UTF-8 (deg, dot, delta)
  uint8_t b=(uint8_t)*s++;
  if(b<0x80) return b;
  if((b&0xE0)==0xC0 && (*s&0xC0)==0x80)
    return (uint16_t)(((b&0x1F)<<6)|((uint8_t)*s++&0x3F));
  return ' '; }
inline float text_w(const char*s,int size,float tracking=0){
  const FontSet&fs=font_for(size); float w=0; int n=0;
  while(*s){ const Glyph*g=glyph_for(fs,next_cp(s));
    w+=g?g->adv:size*0.4f; n++; }
  return n?w+tracking*(n-1):0; }
inline void text(FB&f,float x,float y,const char*s,int size,Col c,
                 float tracking=0,float alpha=1){
  if(!s||!(fabsf(x)<4000)||!(fabsf(y)<4000)) return;
  const FontSet&fs=font_for(size);
  const Glyph*cap=glyph_for(fs,'H'); if(!cap)cap=glyph_for(fs,'0');
  float pen_y=y-(cap?cap->dy:0), pen_x=x;
  while(*s){ const Glyph*g=glyph_for(fs,next_cp(s));
    if(!g){ pen_x+=size*0.4f+tracking; continue; }
    for(int j=0;j<g->h;j++) for(int i=0;i<g->w;i++){
      uint32_t idx=g->off+(uint32_t)(j*g->w+i);
      uint8_t byte=kFontData[idx/2];
      int nib=(idx%2==0)?(byte>>4):(byte&15);
      if(nib) f.blend((int)(pen_x+g->dx+i),(int)(pen_y+g->dy+j),
                      nib/15.0f*alpha,c.r,c.g,c.b); }
    pen_x+=g->adv+tracking; } }
inline void text_c(FB&f,float cx,float y,const char*s,int size,Col c,
                   float tracking=0,float alpha=1){
  text(f,cx-text_w(s,size,tracking)/2,y,s,size,c,tracking,alpha); }
inline void text_r(FB&f,float rx,float y,const char*s,int size,Col c,
                   float tracking=0,float alpha=1){
  text(f,rx-text_w(s,size,tracking),y,s,size,c,tracking,alpha); }
// Centred pill with auto width; returns width.
inline float pill(FB&f,float cx,float cy,const char*s,int size,Col fg,
                  Col border,float tracking=2){
  float w=text_w(s,size,tracking)+30, h=size+17;
  rrect(f,cx-w/2,cy-h/2,w,h,h/2,border,0.85f);
  rrect(f,cx-w/2+1,cy-h/2+1,w-2,h-2,h/2-1,kFace,0.92f);
  text_c(f,cx,cy-size*0.36f,s,size,fg,tracking);
  return w; }

// "--" as two slim rounded dashes (hyphen glyph is blocky at value sizes).
inline void dashes(FB&f,float cx,float cy,float w,float h,Col c){
  rrect(f,cx-w-4,cy-h/2,w,h,h/2,c,0.85f);
  rrect(f,cx+4,cy-h/2,w,h,h/2,c,0.85f); }
// ---- dial ----
inline void fmt_val(char*buf,size_t n,const Channel&c,const Reading&r){
  if(!r.valid){ snprintf(buf,n,"--"); return; }
  if(c.decimals==0) snprintf(buf,n,"%.0f",r.value);
  else if(c.decimals==1) snprintf(buf,n,"%.1f",r.value);
  else snprintf(buf,n,"%.2f",r.value); }
inline const char* unit_label(const Channel&c){
  if(!strcmp(c.unit,"C")) return "°C";
  if(!strcmp(c.unit,"psi")) return "PSI";
  if(!strcmp(c.unit,"bar")) return "BAR";
  if(!strcmp(c.unit,"deg")) return "DEG";
  return c.unit; }
// One ratio -> angle mapping for needle, value-arc endpoint, red
// zones and peak ticks: they cannot desync, they are the same number.
static const float kDialA0=2.356f;        // 135 deg, gap at bottom
static const float kDialSweep=4.712f;     // 270 deg sweep
static const float kDialArcW=10;          // thick value/track arc (was 7)
inline float dial_frac(const Channel&c,float v){
  if(!(v==v)) return 0;  // NaN guard: never feed geometry
  float t=(v-c.lo)/(c.hi-c.lo);
  return t<0?0:(t>1?1:t); }
inline float dial_angle(const Channel&c,float v){
  return kDialA0+kDialSweep*dial_frac(c,v); }
// Thick dashboard track/value arc (enlarged, thickened dials),
// amber/red only in warn/danger, visible red zone, bold needle + hub,
// huge value below hub, small unit under it.
inline void dial(FB&f,float cx,float cy,float rad,const Channel&c,
                 const Reading&r,int value_size=54,const char*value_override=NULL){
  const float a0=kDialA0,a1=kDialA0+kDialSweep;
  disc(f,cx,cy,rad+11,kFace,0.45f);
  ring(f,cx,cy,rad+11,2,kBorderSoft,0.65f);
  float tick_in=rad>80?20:15, arc_w=rad>80?kDialArcW:7;
  for(int i=0;i<=20;i++){ float a=a0+(a1-a0)*i/20;
    bool major=(i%5==0); float r1=rad-tick_in, r0=r1-(major?16:9);
    line(f,cx+r0*cosf(a),cy+r0*sinf(a),cx+r1*cosf(a),cy+r1*sinf(a),
         major?3.2f:2.2f,kMuted,major?0.55f:0.32f); }
  arc(f,cx,cy,rad,arc_w,a0,a1,kTrack,0.95f);
  // Red zones just outside the thick track, clear of its edge
  // (rad+5) and bezel face (rad+11): wide/bright enough to read at
  // a glance (lambda lean >1.05, voltage >15.2 V, other danger bands).
  if(c.danger_hi<c.hi)
    arc(f,cx,cy,rad+8,5,dial_angle(c,c.danger_hi),a1,kRed,0.95f);
  if(c.danger_lo>c.lo)
    arc(f,cx,cy,rad+8,5,a0,dial_angle(c,c.danger_lo),kRed,0.95f);
  Zone z=zone_of(c,r); Col zc=zone_col(z);
  if(r.valid){ float a=dial_angle(c,r.value);  // needle == arc endpoint
    arc(f,cx,cy,rad,arc_w,a0,a,zc);          // value arc, ends at a
    float ca=cosf(a),sa=sinf(a);
    line(f,cx-8*ca,cy-8*sa,cx+(rad-24)*ca,cy+(rad-24)*sa,
         rad>80?5.0f:4.0f,kWhite,0.97f);    // needle tip points at arc end
    disc(f,cx+rad*ca,cy+rad*sa,arc_w*0.5f,zc,0.95f);  // exact arc endpoint
  }
  float hub=rad*0.10f; if(hub<8)hub=8; if(hub>14)hub=14;
  disc(f,cx,cy,hub+1.5f,r.valid?kIceLite:kFaint,r.valid?0.9f:0.5f);
  disc(f,cx,cy,hub,kFace);
  disc(f,cx,cy,hub*0.34f,r.valid?kIceLite:kFaint);
  char buf[32]; fmt_val(buf,sizeof buf,c,r);
  if(value_override) snprintf(buf,sizeof buf,"%s",value_override);
  Col vc=!r.valid?kFaint:(z==kDanger?kRed:kWhite);
  float vy=cy+rad*0.17f;
  text_c(f,cx+1,vy+2,buf,value_size,kBlack,0,0.55f);  // soft shadow
  text_c(f,cx,vy,buf,value_size,vc);
  const char*u=unit_label(c);
  if(u[0]) text_c(f,cx,vy+value_size*0.80f+7,u,15,
                  r.valid?kMuted:kFaint,3); }


// ---- original MDeck mark: twin dial rings with needles ----
// Drawn from primitives only (no bitmap, no third-party artwork).
// Height h, returns drawn width. Used in the header and as the
// selected-row marker in settings.
inline float mdeck_mark(FB&f,float x,float y,float h){
  float r=h*0.42f, cy=y+h*0.5f;
  float c1=x+r+1, c2=x+r*3+5;
  ring(f,c1,cy,r,h*0.11f,kIceLite,0.95f);
  ring(f,c2,cy,r,h*0.11f,kWhite,0.85f);
  line(f,c1,cy,c1-r*0.55f,cy-r*0.55f,h*0.10f,kWhite,0.95f);
  line(f,c2,cy,c2+r*0.55f,cy-r*0.55f,h*0.10f,kIceLite,0.95f);
  disc(f,c1,cy,h*0.09f,kWhite);
  disc(f,c2,cy,h*0.09f,kIceLite);
  return c2+r+1-x; }

// ---- chrome ----
// Header right edge (rule + panels end here). EXIT is pinned flush to
// it (kExitBtn in settings.hpp, x=1298 w=104); the status pill ends at
// kStatusRight and grows leftwards, so SIM/LIVE/NO DIAG width changes
// never shift EXIT.
static const int kHeaderRight=1402;
static const int kStatusRight=1282;  // 16px clear of EXIT at x=1298
inline void header(FB&f,const char*title,const State&s){
  paint_bg(f);
  float lw=mdeck_mark(f,38,12,26);  // original twin-dial mark
  text(f,38+lw+16,13,title,28,kMuted,6);
  rect(f,38,50,FB::W-76,1,kBorderSoft,0.9f);
  rect(f,38,50,150,2,kIce,0.85f);
#ifdef MDECK_SIM
  const char*tag=s.sim?"SIM":(s.diag_ok?"LIVE":(s.car_data_ok?"CAR DATA":"NO DIAG"));
  Col tc=s.sim?kAmber:(s.diag_ok?kIceLite:(s.car_data_ok?kAmber:kRed));
#else
  const char*tag=s.diag_ok?"LIVE":(s.car_data_ok?"CAR DATA":"NO DIAG");
  Col tc=s.diag_ok?kIceLite:(s.car_data_ok?kAmber:kRed);
#endif
  float w=text_w(tag,15,2.5f)+52, x1=kStatusRight, x0=x1-w;
  rrect(f,x0,10,w,30,15,tc,0.65f);
  rrect(f,x0+1,11,w-2,28,14,kFace,0.92f);
  disc(f,x0+21,25,9,tc,0.18f);
  disc(f,x0+21,25,4.5f,tc);
  text(f,x0+34,18,tag,15,tc,2.5f); }
inline void footer(FB&f,int page,int pages){
  // No debug/scaling text in UI (scaling still unproven, see README).
  if(pages>1){
    float total=0; for(int i=0;i<pages;i++) total+=(i==page?27:8)+10;
    float x=FB::W/2-total/2+5;
    for(int i=0;i<pages;i++){
      if(i==page){ rrect(f,x,520,27,7,3.5f,kIceLite); x+=37; }
      else { disc(f,x+4,523.5f,3.6f,kFaint,0.55f); x+=18; } }
    char b[16]; snprintf(b,sizeof b,"%d / %d",page+1,pages);
    text_r(f,FB::W-38,515,b,15,kFaint,2); } }
} // namespace mdeck
