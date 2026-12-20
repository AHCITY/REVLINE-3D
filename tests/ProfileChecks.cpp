#include "Profiles.h"
#include <algorithm>

namespace manager {
void verifyProfiles(Library& lib) {
    // Isolated loadouts. Never change the invoking library or its captures.
    Temporary temp(lib.home);
    Library source(temp.dir/"library",lib.game);
    source.init();
    Profiles profile(source);
    auto rejects=[](auto action) {
        try {action();} catch(const std::exception&) {return;}
        throw std::runtime_error("Invalid profile operation succeeded.");
    };
    require(profile.list().front().builtin,"Vanilla missing.");
    source.save({"sprint.gt","amber.dials"});
    const auto selected=source.active;
    profile.save("My garage");
    auto exported=profile.exportFile("My garage");
    rejects([&]{profile.save("my GARAGE");});
    rejects([&]{profile.save("Vanilla");});
    rejects([&]{profile.remove("Vanilla");});
    rejects([&]{profile.save("../escape");});
    rejects([&]{profile.apply("../escape");});
    profile.apply("Vanilla");
    auto points=profile.list();
    require(source.active.empty()&&points.size()==3&&points.back().restore&&points.back().ids==selected,
            "Missing pre-switch restore point.");
    profile.apply(points.back().name);
    require(source.active==selected,"Restore failed.");
    auto manual=profile.snapshot();
    profile.apply("Vanilla");
    profile.apply(manual);
    profile.remove("My garage");
    profile.importFile(exported);
    auto copy=profile.importFile(exported);
    require(copy!="My garage"&&source.active==selected,"Duplicate import replaced original.");
    source.load();
    profile.apply(copy);
    require(source.active==selected,"Export and import changed the selection.");

    auto bad=temp.dir/"bad.rvprofile";
    auto invalid=[&](std::string rows) {
        write(bad,"REVLINE PROFILE 1\n"+rows);
        rejects([&]{profile.importFile(bad);});
    };
    invalid("../outside\nEND\n");
    invalid("Test\n../escape 1.0\nEND\n");
    invalid("Test\nsprint.gt 1.0\n");
    invalid("Test\nsprint.gt 1.0\nsprint.gt 1.0\nEND\n");
    invalid("Test\nEND\nextra\n");
    write(bad,"REVLINE PROFILE 1\r\nDrift\r\nsprint.gt 9.9.9\r\nEND\r\n");
    profile.importFile(bad);
    rejects([&]{profile.apply("Drift");});
    write(bad,"REVLINE PROFILE 1\nMissing\nabsent 1.0.0-rc.2+QA\nEND\n");
    profile.importFile(bad);
    rejects([&]{profile.apply("Missing");});
    auto all=profile.list();
    require(std::count_if(all.begin(),all.end(),[](auto& p){return !p.problem.empty();})==2,
            "Missing profile diagnostics.");
    profile.verifyActive(copy);
    auto ini=source.root/"sprint.gt"/"mod.ini";
    write(ini,read(ini,median::maxManifestBytes)+"\nx.test=changed\n");
    rejects([&]{profile.verifyActive(copy);});
    rejects([&]{profile.apply(copy);});
    source.load();
    require(source.active==selected,"Profile error changed activation.");
}
} // namespace manager
