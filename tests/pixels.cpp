#include <chrono>
#include <cstdio>
#include <cstdlib>
#include "Timing.h"
#include "ui/Editor.h"
#include "ui/PixelView.h"

#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%d: %s\n", __LINE__, #cond); std::exit(1); } } while (0)

struct TestView : bvui::PixelView {
  TestView(bv::Input& stream, bv::Settings& config) : PixelView(stream,config) {}

  void test() {
    using namespace pixel;
    CHECK(changed());
    draw();
    CHECK(!changed());
    CHECK(canvas.pixels[0] == Panel);
    CHECK(canvas.pixels[100*width+275] == GreenBase);
    CHECK(canvas.pixels[100*width+320] == Mint);
    // Latest hit, both sides of the tolerance band and its inclusive edges.
    count = 5;
    history = {4, -15, 15, -10, 10};
    draw();
    CHECK(canvas.pixels[180*width+345] == Mint);
    CHECK(canvas.pixels[170*width+239] == Amber);
    CHECK(canvas.pixels[160*width+401] == Amber);
    CHECK(canvas.pixels[150*width+266] == Mint);
    CHECK(canvas.pixels[140*width+374] == Mint);
    click(594,21,false,false);
    CHECK(changed() && demo && !running);
    draw();
    CHECK(!changed());
    auto frame = snapshot();
    CHECK(frame.n == 8 && frame.good == 7);
    click(408,238,false,false);
    click(560,238,false,false);
    CHECK(smooth && running);
    click(560,238,false,false);
    draw();
    CHECK(!running && !changed());
    click(530,21,false,false);
    CHECK(!demo && smooth && count == 0);
    click(275,330,false,false);
    CHECK(settings.mode == bv::Mode::Host);
    click(175,288,false,false);
    CHECK(settings.bpm == 120);
    click(168,330,false,false);
    click(175,288,true,false);
    click(472,330,false,true);
    CHECK(settings.mode == bv::Mode::Internal && settings.bpm == 130 && settings.offset == 1);
    click(560,238,false,false);
    click(175,288,true,false);
    CHECK(running && settings.bpm == 130);
    draw();
    CHECK(*std::max_element(canvas.pixels.begin(),canvas.pixels.end()) < palette.size());
    click(560,238,false,false);
    click(560,330,false,false);
    CHECK(calibrating && running);
    draw();
    click(560,238,false,false);
    CHECK(!calibrating && !running);
    // Independent gate and delay values survive a profile switch.
    click(510,288,false,false);
    CHECK(settings.mic && settings.gateDb == -30 && settings.offset == 0);
    click(472,330,false,false);
    click(603,288,false,false);
    CHECK(running && measuringNoise && calibrating);
    click(554,288,false,false);
    CHECK(settings.mic);
    click(560,238,false,false);
    CHECK(!running && settings.gateDb == -30);
    for (float v : {0.f, .4f, .023f}) {
      click(603,288,false,false);
      std::array<float,480> samples;
      samples.fill(v);
      float* in[]{samples.data()};
      for (int i=0; i<300; ++i) input.process(48000,in,1,480);
      CHECK(changed() && !running && count == 0);
      CHECK(settings.gateDb == (v == .023f ? -23 : -30));
      CHECK(settings.offset == 10);
      draw();
    }
    click(554,288,false,false);
    CHECK(!settings.mic && settings.gateDb == -36 && settings.offset == 1);
    click(603,288,false,false);
    CHECK(!running);
    click(510,288,false,false);
    CHECK(settings.mic && settings.gateDb == -23 && settings.offset == 10);
    canvas.pixels.fill(Black);
    canvas.fill(-2,-3,3,4,White);
    canvas.fill(width-1,height-1,7,7,White);
    CHECK(canvas.pixels.front() == White && canvas.pixels.back() == White);
    CHECK(std::count(canvas.pixels.begin(),canvas.pixels.end(),White) == 2);
  }
};

int main() {
  bv::Input stream;
  bv::Settings config;
  TestView view(stream,config);
  view.test();
}
