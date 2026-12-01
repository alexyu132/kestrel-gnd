#include "dvr/dvr_strip_sink.hpp"

#include <pthread.h>

#include <cstdio>
#include <ctime>

namespace dvr {

static uint64_t now_ms() {
    timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (uint64_t)ts.tv_sec * 1000ULL + ts.tv_nsec / 1000000ULL;
}

// The radio's pool keeps this many buffers free (dvr/recording_target.hpp).
static constexpr int kPoolReserve = kRecordingPoolReserve;

StripDvrSink::StripDvrSink(VideoCodec codec, RecordingTarget& target, int strip,
                           std::function<bool()> strip_mode)
    : codec_(codec), target_(target), strip_(strip), strip_mode_(std::move(strip_mode)) {
    ring_.set_waker(&wake_);
    thread_ = std::thread(&StripDvrSink::run, this);
}

StripDvrSink::~StripDvrSink() {
    stop_.store(true);
    wake_.poke();
    thread_.join();
}

// ---- the radio thread ----------------------------------------------------------------

bool StripDvrSink::post(Item&& it) {
    if (ps_owed_) {                                // the parameter sets first, in order
        Item p;
        p.kind = Item::Params;
        p.ps = ps_owed_;
        if (!ring_.push(std::move(p))) return false;
        ps_owed_.reset();
    }
    return ring_.push(std::move(it));
}

void StripDvrSink::on_parameter_sets(const std::vector<std::vector<uint8_t>>& ps) {
    ps_seen_.store(true);
    ps_owed_ = std::make_shared<const std::vector<std::vector<uint8_t>>>(ps);   // the newest wins
    Item p;
    p.kind = Item::Params;
    p.ps = ps_owed_;
    if (ring_.push(std::move(p))) ps_owed_.reset();
}

// pic->pts is the picture's time: its capture stamp, else its arrival. Every
// strip of one picture carries the same capture stamp, so the tracks stay in
// step with each other.
void StripDvrSink::on_picture(const bus::PictureRef& pic) {
    if (!target_.is_recording()) {
        if (rec_queued_) {                         // the end of one: the sink's thread winds it up
            Item it;
            it.kind = Item::Stopped;
            if (post(std::move(it))) rec_queued_ = false;
        }
        return;
    }
    if (strip_mode_ && !strip_mode_()) return;    // whole-picture mode: this sink takes nothing
    rec_queued_ = true;
    Item it;
    it.pts = pic->pts;
    it.session = target_.session();
    if (pic->pool->free_count() < kPoolReserve) {
        static uint64_t copied = 0;
        if (++copied <= 3 || copied % 1000 == 0)
            printf("DVR: strip %d behind - picture copied out of the radio's pool (%llu so far)\n",
                   strip_, (unsigned long long)copied);
        it.copy = std::make_shared<std::vector<uint8_t>>(pic->data(), pic->data() + pic->len);
    } else {
        it.pic = pic;
    }
    post(std::move(it));
}

// ---- the sink's thread -----------------------------------------------------------------

void StripDvrSink::run() {
    // Ordinary scheduling, set here rather than inherited: this thread is
    // born on the main thread, which is ordinary today, but a recording
    // started from a real-time thread must not lift it (or the file writer
    // it feeds) above the radio/screen/strip threads. Failure to set it is
    // logged, not fatal - the inherited priority is the fallback.
    char name[16];
    snprintf(name, sizeof(name), "dvr_strip%d", strip_);
    pthread_setname_np(pthread_self(), name);
    struct sched_param p = {};
    if (pthread_setschedparam(pthread_self(), SCHED_OTHER, &p) != 0)
        printf("DVR: strip %d thread could not take ordinary scheduling\n", strip_);
    Item it;
    uint64_t dropped = 0;
    while (!stop_.load()) {
        wake_.wait(500000);
        while (ring_.pop(it)) {
            take(it);
            it = Item();                           // the pool buffer goes back now, not at the next one
        }
        const uint64_t d = ring_.drops();
        if (d != dropped) {
            printf("DVR: strip %d: %llu pictures came faster than the recording took them (%llu so far)\n",
                   strip_, (unsigned long long)(d - dropped), (unsigned long long)d);
            dropped = d;
        }
    }
}

void StripDvrSink::take(Item& it) {
    if (it.kind == Item::Params) {
        target_.set_parameter_sets_track(strip_, *it.ps);
        return;
    }
    if (it.kind == Item::Stopped) {
        rec_was_ = false;
        keyed_ = false;
        return;
    }
    RecordingTarget &rec = target_;
    if (!rec.is_recording() || it.session != rec.session()) return;
    if (session_ != it.session) {session_=it.session; rec_was_=false; keyed_=false;}
    if (!rec_was_) {
        rec_was_ = true;
    }
    const uint8_t* data = it.copy ? it.copy->data() : it.pic->data();
    const size_t len = it.copy ? it.copy->size() : it.pic->len;
    // A recording starts on a keyframe with its parameter sets: the track's
    // writer takes no picture before either (its SPS sizes the track). With
    // intra refresh the air unit sends no keyframe unless asked, so while
    // either is missing one is asked for every second, as the resync does.
    // The air unit forces a keyframe on every strip encoder at once, and
    // prepends each strip's own parameter sets to its IDR.
    if (!keyed_) {
        if (ps_seen_.load() && has_keyframe(data, len)) {
            keyed_ = true;
            printf("DVR: strip %d recording to its track\n", strip_);
        } else if (now_ms() - idr_asked_ms_ >= 1000) {
            idr_asked_ms_ = now_ms();
            if (!ps_seen_.load())
                printf("DVR: strip %d recording without its parameter sets yet - asking for a keyframe\n", strip_);
            keyframe_wanted_.store(true);   // the radio asks, after its next picture
        }
    }
    if (!keyed_) return;
    // No repair here (see the header): a lost strip picture is a missing
    // sample in this track only.
    if (it.copy) rec.feed_track(strip_, it.copy, it.pts);
    else rec.feed_track(strip_, it.pic, it.pts);
}

bool StripDvrSink::has_keyframe(const uint8_t* au, size_t n) const {
    for (size_t i = 0; i + 3 < n; i++) {
        if (au[i] != 0 || au[i + 1] != 0 || au[i + 2] != 1) continue;
        const uint8_t h = au[i + 3];
        if (keyframe_nal(codec_, codec_ == VideoCodec::H265 ? (h >> 1) & 0x3F : h & 0x1F)) return true;
        i += 3;
    }
    return false;
}

}  // namespace dvr
