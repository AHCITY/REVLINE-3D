#include "Profile.h"

#include <windows.h>
#include <algorithm>
#include <fstream>

namespace median {

bool Profile::load() {
    std::ifstream file(path_);
    std::string header;
    int version{};
    if (!(file >> header >> version) || header != "MEDIAN_SHIFT" || (version!=1&&version!=2)) return false;
    Settings next;
    if(version==1) {
        int resolution{};
        bool fullscreen{};
        if (!(file >> next.quality >> resolution >> next.camera >> next.paint >> next.volume
              >> next.engine >> next.sensitivity >> next.weather >> fullscreen >> next.fps)) return false;
        next.display.width=960+std::clamp(resolution,0,2)*320;
        next.display.height=540+std::clamp(resolution,0,2)*180;
        next.display.mode=fullscreen ? DisplayMode::Borderless : DisplayMode::Windowed;
    } else {
        int mode{};
        if (!(file >> next.quality >> next.camera >> next.paint >> next.volume
            >> next.engine >> next.sensitivity >> next.weather >> next.fps >> next.vehiclePack
            >> next.firstPersonFov >> next.chaseFov >> mode >> next.display.width >> next.display.height)) return false;
        next.display.mode=static_cast<DisplayMode>(std::clamp(mode,0,2));
        next.display.width=std::clamp(next.display.width,640,16384);
        next.display.height=std::clamp(next.display.height,360,8640);
    }
    next.quality=std::clamp(next.quality,0,2);
    next.camera=std::clamp(next.camera,0,3);
    next.paint=std::clamp(next.paint,0,kPaintCount-1);
    next.vehiclePack=0; // Reserved v2 field. Retire the Road Collection without losing scores or paint.
    next.firstPersonFov=std::clamp(next.firstPersonFov,50,95);
    next.chaseFov=std::clamp(next.chaseFov,45,80);
    next.volume=std::clamp(next.volume,0,100);
    next.engine=std::clamp(next.engine,0,100);
    next.sensitivity=std::clamp(next.sensitivity,0,100);
    auto rows=records;
    for (auto& group : rows) {
        for (auto& row : group) {
            if (!(file >> row.score >> row.chain >> row.close >> row.seconds >> row.distance >> row.seed)
                || !std::isfinite(row.distance) || row.distance<0 || row.score<0 ||
                row.chain<0 || row.close<0 || row.seconds<0) return false;
        }
        std::stable_sort(group.begin(), group.end(), [](const Record& a,const Record& b) {return a.score>b.score;});
    }
    std::string marker;
    bool handling=false,hud=false;
    if((file>>marker)&&marker=="OPTIONS"&&(file>>handling>>hud)) {
        std::string model;
        if((file>>model)&&model.size()<=64) next.model=model;
        bool automatic{};
        if(file>>automatic) {
            next.autoBlinkers=automatic;
            bool fx{};
            if(file>>fx){next.cameraFx=fx;bool legacy{};if(file>>legacy)next.classicAudio=legacy;}
        }
        next.classicHandling=handling;
        next.classicHud=hud;
    }
    settings=next;
    records=rows;
    return true;
}

bool Profile::save() const {
    if (path_.empty()) return true;
    std::error_code error;
    std::filesystem::create_directories(path_.parent_path(),error);
    auto pending=path_;
    pending+=L".tmp";
    {
        std::ofstream file(pending,std::ios::trunc);
        const auto& s=settings;
        file << "MEDIAN_SHIFT 2\n" << s.quality << ' ' << s.camera << ' ' << s.paint << ' '
             << s.volume << ' ' << s.engine << ' ' << s.sensitivity << ' ' << s.weather << ' ' << s.fps << ' '
             << s.vehiclePack << ' ' << s.firstPersonFov << ' ' << s.chaseFov << ' '
             << static_cast<int>(s.display.mode) << ' ' << s.display.width << ' ' << s.display.height << '\n';
        for (const auto& group : records)
            for (const auto& r : group)
                file << r.score << ' ' << r.chain << ' ' << r.close << ' ' << r.seconds
                     << ' ' << r.distance << ' ' << r.seed << '\n';
        file<<"OPTIONS "<<s.classicHandling<<' '<<s.classicHud<<' '<<s.model<<' '<<s.autoBlinkers<<' '<<s.cameraFx<<' '<<s.classicAudio<<'\n';
        file.close();
        if (!file) return false;
    }
    return MoveFileExW(pending.c_str(),path_.c_str(),MOVEFILE_REPLACE_EXISTING|MOVEFILE_WRITE_THROUGH)!=0;
}

int Profile::best(Mode mode) const {
    if (mode==Mode::Practice) return 0;
    return records[static_cast<int>(mode)][0].score;
}

bool Profile::add(Mode mode, Record record) {
    if (mode==Mode::Practice || record.score<=0) return false;
    auto& group=records[static_cast<int>(mode)];
    const auto at=std::find_if(group.begin(), group.end(),
                               [&](const Record& prior){return prior.score<record.score;});
    if (at==group.end()) return false;
    const bool best=at==group.begin();
    std::move_backward(at,group.end()-1,group.end());
    *at=record;
    return best;
}

} // namespace median
