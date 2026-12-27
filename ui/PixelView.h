#pragma once
#include "Pixels.h"

namespace bvui {
using namespace pixel;

class PixelView : public Editor {
  static Color tint(double delta) {
    return std::abs(delta) <= 10 ? Mint : std::abs(delta) <= 25 ? Amber : Red;
  }

  void key(Box rect, const char* label, bool selected = false, int size = 1) {
    const auto [x,y,r,b] = rect;
    const int w = r-x, h = b-y;
    canvas.fill(x,y,w,h,Black);
    canvas.fill(x+1,y+1,w-2,h-3,selected ? Mint : Shade);
    canvas.fill(x+1,y+1,w-2,1,selected ? White : Border);
    canvas.fill(x+1,y+1,1,h-3,selected ? White : Border);
    canvas.fill(x+1,b-3,w-2,1,selected ? GreenDim : Line);
    canvas.center(rect.MW(),rect.MH()-1,label,selected ? Black : Ice,size);
  }

  void stepper(Box rect, const char* label, bool enabled) {
    canvas.box(rect.L,rect.T,rect.W(),rect.H(),Line,Black);
    if (enabled && !running) {
      key({rect.L,rect.T,rect.L+stepWidth,rect.B},"-",false,2);
      key({rect.R-stepWidth,rect.T,rect.R,rect.B},"+",false,2);
    }
    canvas.center(rect.MW(),rect.MH(),label,enabled ? White : Muted);
  }

  void header() {
    auto& c = canvas;
    c.fill(0,0,width,42,Panel);
    c.fill(0,41,width,1,Line);
    constexpr int bars[]{2,6,10,4,8,3};
    for (int i=0; i<6; ++i)
      c.fill(13+i*5,20-bars[i],3,2*bars[i]+1,i < 3 ? Mint : Cyan);
    c.text(52,14,"BEAT",White,2,1);
    c.text(100,14,"VERNIER",Mint,2,1);
    c.text(197,16,"V0.4",Muted);
    const unsigned active = demo ? unsigned(lastStep/2 % 4)+1 :
      running && !calibrating && (!noStream || settings.mode == Mode::Internal) ? beat : 0;
    for (unsigned i=1; i<=4; ++i) {
      const int x = 241 + i*22;
      c.box(x,15,17,12,Black,i == active ? Mint : Line);
      c.fill(x+2,17,13,1,i == active ? White : Border);
    }
    const char* state = demo ? "SIMULATED" : calibrating ? (measuringNoise ? "NOISE CHECK" : "DELAY CHECK") :
        settings.mode == Mode::First ? "FIRST HIT" : settings.mode == Mode::Host ? "DAW SYNC" :
        audibleClick && !noStream ? "CLICK ON" : "VISUAL CLOCK";
    c.center(420,21,state,demo ? Amber : Cyan);
    key({source.L,source.T,source.MW(),source.B},"LIVE",!demo);
    key({source.MW(),source.T,source.R,source.B},"DEMO",demo);
  }

  void scope(const Frame& f) {
    auto& c = canvas;
    c.box(12,49,616,161,Border,Black);
    c.fill(13,50,614,36,Panel);
    c.text(26,62,"<< RUSH",Cyan);
    c.text(553,62,"DRAG >>",Amber);
    char buf[40];
    if (f.visible && !f.waiting) {
      const double ms = reading(f.index,0);
      std::snprintf(buf,sizeof buf,"%+.1f MS",ms);
      c.center(320,68,buf,tint(ms),4);
    } else c.center(320,68,message(),White,2);

    constexpr int dx = 54;
    c.fill(320-dx,86,dx*2+1,100,GreenBase);
    for (int i=-5; i<=5; ++i) {
      int x = 320 + i*dx;
      if (!i) c.fill(x-1,86,2,103,Mint);
      else for (int y=87; y<186; y+=4)
        c.fill(x,y,1,2,std::abs(i)==1 ? GreenDim : Line);
      std::snprintf(buf,sizeof buf,i ? "%+d" : "%d",i*10);
      c.center(x,199,buf,i ? Ice : Mint);
    }
    for (int i=0; i<9; ++i) {
      int y = 92 + 10*i;
      for (int x=23; x<620; x+=12) c.fill(x,y,1,1,x>266 && x<374 ? GreenDim : Base);
      c.fill(14,y,5,1,Border);
      c.fill(621,y,5,1,Border);
    }
    c.fill(13,186,614,1,Line);
    for (int i=-50; i<=50; ++i) {
      int x = 320 + i*dx/10;
      c.fill(x,187,1,i%5 ? 2 : 5,i%5 ? Line : Muted);
    }
    for (int i=f.visible-1; i>=0; --i) {
      double ms = reading(f.index,i);
      const int x = 320 + std::lround(std::clamp(ms,-50.,50.)*dx/10);
      const int y = 180 - int((i+f.phase)*10);
      auto color = tint(ms);
      if (!i) {
        c.fill(x-7,y-5,15,11,Black);
        c.fill(x-9,y-3,19,7,Black);
        c.fill(x-5,y-3,11,7,color);
        c.fill(x-3,y-4,7,9,color);
        c.fill(x-2,y-1,5,3,Black);
        c.fill(x-14,y,5,1,color);
        c.fill(x+10,y,5,1,color);
      } else if (y >= 90) {
        c.box(x-4,y-3,9,7,Black,color);
        if (i>=5) c.fill(x-2,y-1,5,3,Black);
      }
    }
    if (!f.visible) {
      c.fill(177,119,287,26,Black);
      if (calibrating && running) {
        for (unsigned i=0; i<5; ++i) c.fill(250+i*30,128,21,8,i<display.phase ? Mint : Line);
      } else {
        const char* hint = running ? "AWAITING INPUT" : "PRESS START TO BEGIN";
        if (calibrating && measuringNoise && display.state == State::Unstable) hint = "GATE UNCHANGED / PRESS AUTO";
        if (noStream) hint = settings.mode == Mode::Internal ? "CLOCK ONLY / NO INPUT" : "NO INPUT STREAM";
        c.center(320,132,hint,Muted);
      }
    }
  }

  void metrics(const Frame& f) {
    auto& c = canvas;
    char buf[32];
    c.fill(12,218,468,42,Panel);
    c.fill(172,224,1,30,Line);
    c.center(92,228,"LAST 8 / AVG",Muted);
    std::snprintf(buf,sizeof buf,"%+.1f MS",f.avg);
    c.center(92,247,f.n ? buf : "--",White,2);
    c.center(254,228,"WITHIN 10 MS",Muted);
    std::snprintf(buf,sizeof buf,"%d / %d",f.good,f.n);
    c.center(254,247,f.n ? buf : "--",Mint,2);
    if (demo) key(mode,smooth ? "SMOOTH MOTION" : "ECO REFRESH");
    else {
      c.fill(mode.L,224,1,30,Line);
      c.center(mode.MW(),228,overflow ? "HITS LOST" : noStream ? "NO INPUT" : "INPUT",
               overflow || noStream ? Red : Muted);
      for (int i=0; i<15; ++i)
        c.fill(349+8*i,241,6,10,i>=meter ? Line : i<11 ? Mint : i<14 ? Amber : Red);
    }
    key(button,demo ? (running ? "PAUSE" : "RUN DEMO") : (running ? "STOP" : "START"),true,2);
  }

  void settingsPanel(const Frame& f) {
    auto& c = canvas;
    char buf[40];
    if (demo) {
      c.box(12,272,616,74,Line,Panel);
      c.text(26,284,"RECENT HITS / MS",Muted);
      for (int i=0; i<8; ++i) {
        double delta = reading(f.index,7-i);
        std::snprintf(buf,sizeof buf,"%+.0f",delta);
        c.center(61+74*i,308,buf,tint(delta),2);
      }
      c.text(26,329,"DEMO DATA ONLY",Amber);
      c.text(280,329,"SWITCH TO LIVE TO MEASURE YOUR INPUT",Ice);
      return;
    }
    const bool host = settings.mode == Mode::Host, first = settings.mode == Mode::First;
    if (!host) std::snprintf(buf,sizeof buf,"%d BPM",settings.bpm);
    else if (running && !calibrating && display.value)
      std::snprintf(buf,sizeof buf,"DAW %.1f BPM",display.value/10.);
    else std::snprintf(buf,sizeof buf,"DAW TEMPO");
    stepper(tempo,buf,!host);
    std::snprintf(buf,sizeof buf,"GRID 1/%d",settings.division*4);
    key(grid,buf);
    std::snprintf(buf,sizeof buf,"%d DB",settings.gateDb);
    stepper(gate,buf,true);
    key(mic,"MIC",settings.mic);
    key(direct,"DI",!settings.mic);
    if (settings.mic) key(autoGate,"AUTO",calibrating && measuringNoise && running);
    else c.center(autoGate.MW(),288,"AUTO",Border);
    constexpr const char* labels[]{"FIRST HIT","INTERNAL","DAW"};
    for (int i=0; i<options; ++i) {
      const auto& r = reference;
      key({r.L+r.W()*i/options,r.T,r.L+r.W()*(i+1)/options,r.B},labels[i],settings.mode==Mode(i));
    }
    if (first) c.center(480,330,"FIRST HIT / NO DELAY OFFSET",Muted);
    else {
      std::snprintf(buf,sizeof buf,"%+.1f MS",settings.offset/10.);
      stepper(delay,buf,true);
      key(measure,calibrating && !measuringNoise && running ? "MEASURING..." : "MEASURE DELAY");
    }
  }

protected:
  bool audibleClick = false;
  Canvas canvas;
  PixelView(bv::Input& stream, bv::Settings& config) : Editor(stream,config) {}
  void draw() {
    const auto frame = snapshot();
    canvas.pixels.fill(Base);
    header();
    scope(frame);
    metrics(frame);
    settingsPanel(frame);
  }
};
} // namespace
