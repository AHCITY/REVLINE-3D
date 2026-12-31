#include "Paths.h"
#include "Profile.h"

#include <algorithm>
#include <fstream>

namespace median {

bool Profile::load() {
    std::error_code err;
    if(isLink(path_)||!std::filesystem::is_regular_file(path_,err)||
       std::filesystem::file_size(path_,err)>65536||err)return false;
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
    next.quality=std::clamp(next.quality,0,3);
    next.camera=std::clamp(next.camera,0,4);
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
            if(file>>fx){next.cameraFx=fx;bool legacy{};if(file>>legacy)next.classicAudio=legacy;
                int traffic;if(file>>traffic&&traffic>=0&&traffic<=2)next.traffic=traffic;}
        }
        next.classicHandling=handling;
        next.classicHud=hud;
    }
    unsigned bits{};
    achievements=(file>>marker && marker=="AWARDS" && file>>bits)?bits:0;
    unsigned off{};
    if(file>>marker && marker=="GRAPHICS" && file>>off) next.disabledEffects=off&63u;
    if(file>>marker && marker=="HUD_OFF")file>>next.hideHud;
    int level=0;
    if(file>>marker&&marker=="DIFFICULTY"&&file>>level&&level>=0&&level<=3&&!next.classicHandling)
        next.difficulty=level;
    int x,y;bool center;
    if(file>>marker&&marker=="CAMERA"&&file>>x>>y>>center){
        next.cameraX=std::clamp(x,-100,100);next.cameraY=std::clamp(y,-75,150);next.orbitCenter=center;
    }
    int m,t,w,e;
    if(file>>marker&&marker=="MIX"&&file>>m>>t>>w>>e){
        next.music=std::clamp(m,0,100);next.trafficVolume=std::clamp(t,0,100);
        next.weatherVolume=std::clamp(w,0,100);next.effects=std::clamp(e,0,100);
    }
    int u,d,c,passenger;bool manual;
    if(file>>marker&&marker=="DRIVING"&&file>>manual>>passenger>>u>>d>>c&&
       u>0&&u<256&&d>0&&d<256&&c>0&&c<256&&u!=d&&u!=c&&d!=c){
        next.gears={u,d,c};next.manual=manual;next.passenger=std::clamp(passenger,0,2);
    }
    settings=next;
    records=rows;
    return true;
}

std::string Profile::loadOrRecover() {
    namespace fs=std::filesystem;
    if(path_.empty()||load()) return {};
    std::error_code ec;
    const bool exists=fs::exists(path_,ec);
    if(ec||isLink(path_)||(exists&&!fs::is_regular_file(path_,ec))) {
        readOnly_=true;
        return "Cannot read the profile. Saving is disabled. Check file permissions.";
    }
    auto backup=path_;backup+=".bak";
    Profile last(backup);
    bool recovered=last.load();
    if(!exists&&!recovered)return {};
    if(exists) {
        auto damaged=path_;damaged+=".damaged";
        // Never overwrite evidence or replace a profile we could not back up.
        if(fs::file_size(path_,ec)>65536||ec||!fs::copy_file(path_,damaged,fs::copy_options::none,ec)){
            readOnly_=true;
            if(recovered){settings=last.settings;records=last.records;achievements=last.achievements;}
            return "Damaged profile. Saving disabled to preserve your files.";
        }
    }
    if(recovered){settings=last.settings;records=last.records;achievements=last.achievements;}
    if(!save())return "Profile recovery could not save. Check file permissions.";
    return recovered?"Restored the last valid profile backup.":"Profile unreadable. Original saved as .damaged. Using defaults.";
}

bool Profile::save() const {
    if(readOnly_)return false;
    if (path_.empty()) return true;
    std::error_code error;
    std::filesystem::create_directories(path_.parent_path(),error);
    auto pending=path_;
    pending+=L".tmp";
    if(error||isLink(pending)||isLink(path_))return false;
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
        file<<"OPTIONS "<<s.classicHandling<<' '<<s.classicHud<<' '<<s.model<<' '<<s.autoBlinkers<<' '<<s.cameraFx<<' '<<s.classicAudio<<' '<<s.traffic<<'\n';
        file<<"AWARDS "<<achievements<<'\n';
        file<<"GRAPHICS "<<s.disabledEffects<<'\n';
        file<<"HUD_OFF "<<s.hideHud<<'\n';
        file<<"DIFFICULTY "<<s.difficulty<<'\n';
        file<<"CAMERA "<<s.cameraX<<' '<<s.cameraY<<' '<<s.orbitCenter<<'\n';
        file<<"MIX "<<s.music<<' '<<s.trafficVolume<<' '<<s.weatherVolume<<' '<<s.effects<<'\n';
        file<<"DRIVING "<<s.manual<<' '<<s.passenger<<' '<<s.gears[0]<<' '<<s.gears[1]<<' '<<s.gears[2]<<'\n';
        file.close();
        if (!file) return false;
    }
    if(Profile(path_).load()) {
        auto backup=path_;backup+=".bak";
        auto stage=backup;stage+=".tmp";
        if(isLink(backup)||isLink(stage)||
           !std::filesystem::copy_file(path_,stage,std::filesystem::copy_options::overwrite_existing,error)||
           !replaceFile(stage,backup))return false;
    }
    return replaceFile(pending,path_);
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
