#pragma once
#include "base/bus.hpp"
#include <memory>
#include <vector>
// The radio's picture pool keeps this many buffers free for the pictures
// still to come: below it a queued reference would starve them (the card is
// behind), so a recording takes a copy instead. DvrSink, DvrRecorder and
// StreamRecorder all judge it by this.
inline constexpr int kRecordingPoolReserve = 8;

// A stream recording destination, independent of screen capture hardware.
// DvrSink shares keyframe recovery and HEVC repair across receiver platforms.
class RecordingTarget {
public:
    virtual ~RecordingTarget() = default;
    virtual bool is_recording() const = 0;
    virtual void set_parameter_sets(const std::vector<std::vector<uint8_t>>&) = 0;
    virtual void feed(std::shared_ptr<std::vector<uint8_t>>,uint64_t us) = 0;
    virtual void feed(const bus::PictureRef&,uint64_t us) = 0;
    virtual uint64_t session() const { return 0; }
    // One strip's stream, as its own track of a multi-track recording
    // (dvr/dvr_strip_sink.hpp): track is the strip's index, top to bottom.
    // The default drops them: a target that cannot write tracks (the legacy
    // DVR class) must not merge a strip into its one whole-picture track.
    virtual void set_parameter_sets_track(int, const std::vector<std::vector<uint8_t>>&) {}
    virtual void feed_track(int, std::shared_ptr<std::vector<uint8_t>>, uint64_t) {}
    virtual void feed_track(int, const bus::PictureRef&, uint64_t) {}
};
