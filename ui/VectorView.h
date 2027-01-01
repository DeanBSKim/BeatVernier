#pragma once
namespace bvui {
const auto ink = IColor::FromColorCode(0xF2F5F6);
const auto muted = IColor::FromColorCode(0xA2ADB9);
const auto line = IColor::FromColorCode(0x303943);
const auto mint = IColor::FromColorCode(0x56E6BA);
const auto bg = IColor::FromColorCode(0x10151C);
class AnalyzerView final : public IControl, private Editor
{
  IColor tint(double ms) const
  {
    if (std::abs(ms) <= settings.pocketMs()) return mint;
    return IColor::FromColorCode(std::abs(ms) <= settings.alertMs() ? 0xFFBB60 : 0xFF746D);
  }

public:
  AnalyzerView(const IRECT& bounds, bv::Input& stream, bv::Settings& config)
    : IControl(bounds), Editor(stream, config) { mDblAsSingleClick = true; }

  bool IsDirty() override { return Editor::changed() || IControl::IsDirty(); }
  void OnMouseDown(float x, float y, const IMouseMod& mod) override {
    if (mod.L) click(x, y, mod.S, mod.C);
  }

  void Draw(IGraphics& g) override
  {
    const auto [index, phase, visible, n, avg, good, waiting] = snapshot();
    auto hit = [&](int age) { return reading(index, age); };
    auto text = [&](const char* s, float x, float y, float size, IColor c, EAlign a = EAlign::Near) {
      const float left = x - (a == EAlign::Near ? 0 : a == EAlign::Far ? 300 : 150);
      g.DrawText(IText(size, c, DEFAULT_FONT, a), s, {left, y-30, left+300, y+30});
    };

    g.FillRect(bg, mRECT);
    for (int i = 0; i < 5; ++i) {
      const float h = i == 2 ? 13 : i % 2 ? 8 : 4;
      g.FillRoundRect(mint, {32.f+i*6, 36-h, 35.f+i*6, 36+h}, 1.5f);
    }
    text("BeatVernier", 72, 36, 23, ink);
    const bool host = settings.mode == Mode::Host;
    const bool first = settings.mode == Mode::First;
    const char* label = demo ? "SIMULATED DATA" : calibrating ? (measuringNoise ? "NOISE CHECK" : "DELAY CHECK") :
      first ? "FIRST HIT" : host ? "DAW SYNC" : "VISUAL CLOCK";
    text(label, 543, 36, 14, muted, EAlign::Far);
    if (!demo && !calibrating) {
      for (unsigned i = 1; i <= 4; ++i) {
        const bool active = running && i == beat && (!noStream || settings.mode == Mode::Internal);
        g.FillCircle(active ? mint : line, 243 + 33*i, 36, active ? 8 : 5);
      }
    }
    g.FillRoundRect(line, source, 8);
    const float tab = demo ? source.MW() : source.L;
    g.FillRoundRect(mint, {tab+3, source.T+3, tab+source.W()/2-3, source.B-3}, 6);
    text("Live", source.L+source.W()/4, 36, 16, demo ? muted : bg, EAlign::Center);
    text("Demo", source.R-source.W()/4, 36, 16, demo ? bg : muted, EAlign::Center);
    g.DrawLine(line, 32, 72, 728, 72);
    text("RUSH", 32, 100, 14, muted);
    text("DRAG", 728, 100, 14, muted, EAlign::Far);

    char value[32];
    if (visible && !waiting) {
      std::snprintf(value, sizeof value, "%+.1f ms", hit(0));
      text(value, 380, 105, 36, tint(hit(0)), EAlign::Center);
    } else {
      text(message(), 380, 105, 24, ink, EAlign::Center);
    }
    const float band = 6.4f * settings.pocketMs();
    g.FillRoundRect(IColor::FromColorCode(0x15312F), {380.f - band, 143, 380.f + band, 287}, 6);
    for (int i = -5; i <= 5; ++i) {
      float x = 380.f + 64*i;
      g.DrawLine(i ? line : mint, x, 143, x, 287);
      std::snprintf(value, sizeof value, i ? "%+d" : "%d", 10*i);
      text(value, x, 307, 14, i ? muted : mint, EAlign::Center);
    }
    for (int age = visible-1; age >= 0; --age) {
      float x = 380 + 6.4f*std::clamp(hit(age), -50., 50.);
      float y = 278 - 15*(age + phase);
      auto color = tint(hit(age));
      color.A = 255 - 25*age;
      if (!age) g.DrawCircle(color, x, y, 9);
      g.FillCircle(color, x, y, age ? 4 : 5);
    }
    if (calibrating && running) {
      for (unsigned i = 0; i < 5; ++i)
        g.FillCircle(i < display.phase ? mint : muted, 320 + 30*i, 215, 7);
    }
    g.DrawLine(line, 32, 334, 728, 334);
    text("LAST 8 HITS", 32, 363, 12, muted);
    if (n) std::snprintf(value, sizeof value, "%+.1f ms avg", avg);
    text(n ? value : "--", 32, 387, 20, ink);
    std::snprintf(value, sizeof value, "WITHIN %d ms", settings.pocketMs());
    text(value, 210, 363, 12, muted);
    std::snprintf(value, sizeof value, "%d / %d", good, n);
    text(n ? value : "--", 210, 387, 20, ink);
    if (demo) {
      g.DrawRoundRect(line, mode, 8);
      g.FillCircle(smooth ? muted : mint, mode.L + 20, mode.MH(), 4);
      text(smooth ? "Smooth motion" : "Eco refresh", mode.MW()+7, mode.MH(), 16, ink, EAlign::Center);
    } else {
      text(overflow ? "HITS LOST" : noStream ? "NO INPUT STREAM" : "INPUT",
           mode.L, 363, 12, overflow || noStream ? tint(settings.alertMs() + 5) : muted);
      for (int i = 0; i < 15; ++i) {
        float x = mode.L + 11*i;
        g.FillRoundRect(i < meter ? mint : line, {x, 382, x+8, 392}, 2);
      }
    }
    g.FillRoundRect(mint, button, 8);
    const char* action = demo ? (running ? "Pause demo" : "Run demo") : (running ? "Stop" : "Start");
    text(action, button.MW(), button.MH(), 17, bg, EAlign::Center);
    g.DrawLine(line, 32, 413, 728, 413);
    if (demo) {
      text("Switch to Live to measure your input.", 380, 453, 16, muted, EAlign::Center);
    } else {
      auto field = [&](const IRECT& r, bool stepper) {
        g.DrawRoundRect(line, r, 8);
        text(value, r.MW(), r.MH(), 17, ink, EAlign::Center);
        if (stepper && !running) {
          text("-", r.L+20, r.MH(), 24, mint, EAlign::Center);
          text("+", r.R-20, r.MH(), 22, mint, EAlign::Center);
        }
      };
      if (!host) std::snprintf(value, sizeof value, "%d BPM", settings.bpm);
      else if (running && !calibrating && display.value)
        std::snprintf(value, sizeof value, "%.1f BPM", display.value / 10.);
      else std::snprintf(value, sizeof value, "DAW tempo");
      field(tempo, !host);
      std::snprintf(value, sizeof value, "Grid  1/%d", 4*settings.division);
      field(grid, false);
      std::snprintf(value, sizeof value, "%d dB", settings.gateDb);
      field(gate, true);
      g.FillRoundRect(line, {mic.L,mic.T,direct.R,direct.B}, 8);
      g.FillRoundRect(mint, settings.mic ? mic : direct, 8);
      text("Mic", mic.MW(), mic.MH(), 16, settings.mic ? bg : ink, EAlign::Center);
      text("DI", direct.MW(), direct.MH(), 16, settings.mic ? ink : bg, EAlign::Center);
      if (settings.mic) g.DrawRoundRect(line, autoGate, 8);
      text(settings.mic ? "Auto" : "Manual", autoGate.MW(), autoGate.MH(), 15,
           settings.mic && !running ? mint : muted, EAlign::Center);
      const char* names[] = {"First hit", "Internal", "DAW"};
      g.FillRoundRect(line, reference, 8);
      const float w = reference.W()/options;
      for (int i = 0; i < options; ++i) {
        float left = reference.L + i*w;
        const bool selected = settings.mode == Mode(i);
        if (selected) g.FillRoundRect(mint, {left+3, 500, left+w-3, 538}, 6);
        text(names[i], left+w/2, 519, 16, selected ? bg : muted, EAlign::Center);
      }
      if (first) {
        text("Relative timing  /  No delay correction", 728, 519, 15, muted, EAlign::Far);
      } else {
        std::snprintf(value, sizeof value, "%+.1f ms", settings.offset / 10.);
        field(delay, true);
        g.DrawRoundRect(line, measure, 8);
        text(calibrating && !measuringNoise && running ? "Measuring..." : "Measure delay", measure.MW(), 519,
             16, running ? muted : mint, EAlign::Center);
      }
    }
    // The Linux display timer checks dirty controls without clearing them.
    SetClean();
  }
};
}
