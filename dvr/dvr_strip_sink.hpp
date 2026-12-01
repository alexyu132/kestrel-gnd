#pragma once
// One strip's recording, as a consumer of that strip's VideoOut.
//
// Each strip is its own Wave5 encoder instance on the air unit, with its own
// VPS/SPS/PPS declaring the strip's height and its own reference pictures, so
// a strip's pictures are a valid HEVC stream on their own - a picture of the
// strip's rows, one slice - and need no reassembly on the device. One of
// these sits on each strip VideoOut (radio/strip_video.cpp) while a
// strip-tracks recording runs (DVR > Stream Mode STRIP TRACKS), and feeds
// that strip's pictures to its own track of the one .mp4 the recorder writes
// (RecordingTarget::feed_track, track = the strip's index, top to bottom).
// A PC joins the tracks later; nothing here joins, re-encodes or repairs.
//
// Like DvrSink: on the radio thread it only queues each picture - a reference
// to its pool buffer, or a copy while the pool runs low - and wakes its own
// thread, which waits for the keyframe a recording starts on and hands the
// pictures to the recorder. Unlike DvrSink it runs no HEVC repair: a lost
// strip picture is a missing sample in that track only (the other tracks keep
// their pictures, and a repeat would be a guess at the join, not a repair),
// and the tracks are not played back on the goggle. Its thread is ordinary
// scheduling (SCHED_OTHER) by explicit set, not by inheritance: a recording
// must never preempt the radio/screen/strip threads above it.
//
// A recording starts on a keyframe AND on parameter sets: the strip's SPS is
// what sizes its track, and the track's writer refuses pictures before it.
// Both come with the IDR the sink asks for (the air unit prepends each
// strip's own VPS/SPS/PPS to its IDR and forces a keyframe on every strip
// encoder at once), so while either is missing the sink keeps asking.
#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <thread>
#include <vector>

#include "base/bus.hpp"
#include "base/video_codec.hpp"
#include "dvr/recording_target.hpp"

namespace dvr {

class StripDvrSink : public bus::VideoSink {
public:
    // strip: this sink's strip, 0..3, top to bottom. strip_mode: whether
    // strip-tracks recording is on (DVR > Stream Mode STRIP TRACKS); off, the
    // sink takes nothing and the whole-picture path is untouched.
    StripDvrSink(VideoCodec codec, RecordingTarget& target, int strip,
                 std::function<bool()> strip_mode = {});
    ~StripDvrSink() override;
    StripDvrSink(const StripDvrSink&) = delete;
    StripDvrSink& operator=(const StripDvrSink&) = delete;

    // The radio thread.
    void on_picture(const bus::PictureRef& pic) override;
    void on_parameter_sets(const std::vector<std::vector<uint8_t>>& ps) override;
    // A recording waiting for its keyframe: the radio asks the air unit.
    // The strip VideoOuts poll this after each of their pictures, and all of
    // them reach the one air-side IDR request.
    bool take_keyframe_request() override { return keyframe_wanted_.exchange(false); }
    // This sink records strips, never whole pictures: it wants none.
    bool needs_stream() const override { return false; }

private:
    using ParamSets = std::shared_ptr<const std::vector<std::vector<uint8_t>>>;
    struct Item {
        enum Kind : uint8_t { Picture, Stopped, Params };
        Kind kind = Picture;
        bus::PictureRef pic;                          // the picture, in the pool...
        std::shared_ptr<std::vector<uint8_t>> copy;   // ...or a copy of it
        uint64_t pts = 0;
        uint64_t session = 0;
        ParamSets ps;                                 // Params: the strip's new VPS/SPS/PPS
    };

    // ---- the radio thread ----
    bool post(Item&& it);            // false: the queue was full, it is dropped (and counted)
    bool rec_queued_ = false;        // pictures went to a recording since the last stop
    ParamSets ps_owed_;              // parameter sets a full queue had no room for: first in

    // ---- the sink's thread ----
    void run();
    void take(Item& it);
    bool has_keyframe(const uint8_t* au, size_t n) const;
    const VideoCodec codec_;
    RecordingTarget& target_;
    const int strip_;
    uint64_t session_ = 0;
    std::function<bool()> strip_mode_;
    bool keyed_ = false;            // the recording running has had its keyframe
    bool rec_was_ = false;          // a recording was running at the last picture
    std::atomic<bool> ps_seen_{false};   // this strip's parameter sets have arrived
    uint64_t idr_asked_ms_ = 0;     // the last keyframe asked for it
    std::atomic<bool> keyframe_wanted_{false};   // asked of the radio, not taken yet

    bus::Ring<Item, 64> ring_;      // ~1 s at 60 pictures a second
    bus::Waker wake_;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

}  // namespace dvr
