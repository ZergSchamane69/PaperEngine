#include "engine/animation.hpp"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <stdexcept>

using namespace paper;
using namespace std::chrono_literals;

static void require(bool ok, const char* message) {
    if (!ok) throw std::runtime_error(message);
}

static Clip makeClip(const std::vector<int>& durations, bool loop = true) {
    auto data = std::make_shared<ClipData>();
    data->width = data->height = 1;
    MediaTime total{};
    for (int ms : durations) {
        total += std::chrono::milliseconds(ms);
        data->ends.push_back(total);
        data->cells.push_back(GlyphId(data->cells.size()%95));
    }
    return {data,{0,0,1,1},loop};
}

// Independent linear oracle over integer-ms source durations.
static size_t frameAt(const std::vector<int>& durations, MediaTime time) {
    int total = 0;
    for (int ms : durations) total += ms;
    auto remaining = (time % std::chrono::milliseconds(total)).count();
    for (size_t i=0; i<durations.size(); ++i) {
        remaining -= 1000*durations[i];
        if (remaining < 0) return i;
    }
    throw std::logic_error("invalid test timeline");
}

static void cadence(const std::vector<int>& durations, int hz, int speed, bool stall) {
    Scheduler slots(hz,Time{});
    PlaybackTime clock;
    clock.setSpeed(speed,0us);
    auto clip = makeClip(durations);
    Time due{}, lastWake{};
    uint64_t lastSlot = 0;
    size_t lastFrame = 0;
    const bool regularDense = durations==std::vector<int>{17,17,16} && hz==60 && speed==1000 && !stall;
    for (int i=0; i<800; ++i) {
        const auto wake = due + ((stall && i%37==9) ? 283ms : (i%3)*120us);
        require(slots.consume(wake) && !slots.consume(wake),"one evaluation per wake");
        auto active = std::chrono::duration_cast<MediaTime>(slots.activeTime(wake));
        auto media = clock.mediaAt(active);
        require(media.count()==active.count()*speed/1000,"absolute media time");
        auto sample = clip.prepare(media);
        require(sample.visualId==frameAt(durations,media),"frame valid at actual wake");
        auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(wake.time_since_epoch()).count();
        uint64_t slot = (static_cast<uint64_t>(ns+1)*hz-1)/1000000000;
        require(!i || slot>lastSlot,"at most one evaluation per nominal slot");
        if (regularDense && i) {
            require(sample.visualId==(lastFrame+1)%3,"all dense frames in order");
            require(wake-lastWake>=15ms && wake-lastWake<=18ms,"regular dense cadence");
        }
        lastSlot = slot;
        lastWake = wake;
        lastFrame = sample.visualId;
        auto next = std::get<At>(sample.next).time;
        auto boundary = slots.atActiveTime(clock.activeAtOrAfter(next));
        due = slots.clipDeadline(boundary);
        require(due>=boundary && due>=slots.deadline(),"never select a future frame");
        // Directly enumerate nominal slots, independent of the production grid inverse.
        const Time epoch{};
        uint64_t n = slot+1;
        auto slotTime = [&](uint64_t index) { return epoch+std::chrono::nanoseconds(index*1000000000/hz); };
        while (slotTime(n)+1ms<boundary) ++n;
        require(due==std::max(boundary,slotTime(n)),"earliest eligible slot, no polling");
    }
}

int main() try {
    for (auto durations : std::vector<std::vector<int>>{
            {16,16,16},{17,17,16},{33,33,34},{83,83,84},{42,41,42},{40,40},{20,20},
            {8,8,9},{1,99,5,171,19,7,83}}) {
        for (int hz : {30,60,120,144})
            for (int speed : {375,1000,1750})
                for (bool stall : {false,true}) cadence(durations,hz,speed,stall);
    }
    for (int hz : {15,30,60,120,144}) {
        Time start{17ms};
        Scheduler slots(hz,start);
        auto future = start+std::chrono::hours(24*365);
        require(slots.consume(future) && slots.deadline()==future+Clock::duration(1s)/hz,
                "absolute slots retain phase after one year");
        slots.pause(true,future);
        slots.setRate(30,future+1h);
        slots.pause(false,future+2h);
        require(slots.activeTime(future+2h)==future-start,"pause and rate change retain time");
    }
    PlaybackTime clock;
    Scheduler slots(60,Time{});
    auto clip = makeClip({17,17,16});
    auto mediaAt = [&](Time t) {
        return clock.mediaAt(std::chrono::duration_cast<MediaTime>(slots.activeTime(t)));
    };
    slots.pause(true,Time{}+34ms);
    require(clip.prepare(mediaAt(Time{}+9h)).visualId==2,"held clip during pause");
    slots.pause(false,Time{}+9h);
    require(clip.prepare(mediaAt(Time{}+9h+16ms)).visualId==0,"resume at next boundary");
    clock.restart(50ms);
    clip = makeClip({1,40,90,7},false);
    require(clip.prepare(mediaAt(Time{}+9h+16ms)).visualId==0,"new source starts at zero");
    require(std::holds_alternative<Hold>(clip.prepare(mediaAt(Time{}+10h)).next),"end sleeps");
    require(std::holds_alternative<Hold>(makeClip({37}).prepare(7h).next),"single frame sleeps");
    auto variable = makeClip({33,33,34});
    Scheduler changing(30,Time{});
    PlaybackTime scaled;
    for (auto [offset,hz] : {std::pair{19ms,60}, {83ms,144}, {217ms,30}, {407ms,120}}) {
        const auto now=Time{}+offset;
        const auto active=std::chrono::duration_cast<MediaTime>(changing.activeTime(now));
        const auto before=scaled.mediaAt(active);
        changing.setRate(hz,now);
        scaled.setSpeed(hz==144 ? 500 : 1250,active);
        require(changing.consume(now) && scaled.mediaAt(active)==before,"live rate/tempo preserve position");
        auto state=variable.prepare(before);
        auto boundary=changing.atActiveTime(scaled.activeAtOrAfter(std::get<At>(state.next).time));
        auto wake=changing.clipDeadline(boundary);
        require(changing.consume(wake),"rate change schedules the next clip transition");
        auto media=scaled.mediaAt(std::chrono::duration_cast<MediaTime>(changing.activeTime(wake)));
        require(variable.prepare(media).visualId==frameAt({33,33,34},media),"live changes retain clip timing");
    }
    // Generate actual production deadlines once, then let four independent virtual
    // scan-outs observe the most recent submission. A missed wake crosses several frames.
    const std::vector<int> durations{17,17,16,41,9};
    auto displayClip = makeClip(durations);
    Scheduler mixed(60,Time{});
    std::vector<std::pair<Time,size_t>> submissions;
    Time due{};
    while (due<Time{}+15s) {
        auto wake = due + (submissions.size()%47==9 ? 86ms : 140us);
        require(mixed.consume(wake),"one global tick for all displays");
        auto t = std::chrono::duration_cast<MediaTime>(mixed.activeTime(wake));
        auto sample = displayClip.prepare(t);
        if (submissions.empty() || submissions.back().second!=sample.visualId)
            submissions.emplace_back(wake,sample.visualId);
        due = mixed.clipDeadline(mixed.atActiveTime(std::get<At>(sample.next).time));
    }
    for (int displayHz : {30,60,120,144}) {
        size_t current=0, repeats=0, skipped=0;
        for (int refresh=1; refresh<=10*displayHz; ++refresh) {
            auto display = Time{}+std::chrono::microseconds((1000000LL*refresh)/displayHz + (refresh%5)*73);
            size_t before = current;
            while (current+1<submissions.size() && submissions[current+1].first<=display) ++current;
            repeats += before==current;
            if (current>before+1) skipped += current-before-1;
            const auto& [stamp,frame] = submissions[current];
            require(stamp<=display && frame==frameAt(durations,std::chrono::duration_cast<MediaTime>(
                        stamp.time_since_epoch())),"scan-out observes a valid submitted source snapshot");
        }
        if (displayHz==30) require(skipped>0,"slow monitor misses source submissions");
        if (displayHz>=120) require(repeats>0,"fast monitor repeats submissions");
    }
    return 0;
} catch (const std::exception& e) { std::cerr << e.what() << '\n'; return 1; }
