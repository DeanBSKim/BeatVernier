#pragma once
#include "Reference.h"

#if defined(CLAP_API) || defined(BV_TEST_HOST)
#include <clap/clap.h>

namespace bv {
inline Transport readClap(const clap_process& data) {
  const auto* t = data.transport;
  // A new transport at a nonzero sample invalidates a single-block timeline.
  // Skip this block rather than scoring across an unknown seek.
  if (data.in_events) {
    const auto* events = data.in_events;
    const auto count = events->size(events);
    for (uint32_t i = 0; i < count; ++i) {
      const auto* e = events->get(events, i);
      if (e && e->space_id == CLAP_CORE_EVENT_SPACE_ID && e->type == CLAP_EVENT_TRANSPORT) {
        if (e->time || e->size < sizeof(clap_event_transport_t)) return {};
        t = reinterpret_cast<const clap_event_transport_t*>(e);
      }
    }
  }
  constexpr auto mask = CLAP_TRANSPORT_HAS_TEMPO | CLAP_TRANSPORT_HAS_BEATS_TIMELINE;
  if (!t || (t->flags & mask) != mask) return {};
  return {double(t->song_pos_beats) / CLAP_BEATTIME_FACTOR, t->tempo, t->tempo_inc,
          bool(t->flags & CLAP_TRANSPORT_IS_PLAYING)};
}
}
#endif

#if defined(VST3_API) || defined(BV_TEST_HOST)
#include <pluginterfaces/vst/ivstprocesscontext.h>
namespace bv {
inline Transport readVst(const Steinberg::Vst::ProcessContext* t) {
  using Context = Steinberg::Vst::ProcessContext;
  constexpr auto mask = Context::kProjectTimeMusicValid | Context::kTempoValid;
  if (!t || (t->state & mask) != mask) return {};
  return {t->projectTimeMusic, t->tempo, 0, bool(t->state & Context::kPlaying)};
}
}
#endif
