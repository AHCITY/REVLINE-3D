#include "Paths.h"
#include "Crew.h"
#include <algorithm>
#include <fstream>
#include <iomanip>

namespace median {
Tiles splitTiles(int w,int h,int n,int layout) {
    Tiles tiles{};
    // Coordinates are UI top-left. Adjacent tiles share their integer boundary.
    const int x=w/2,y=h/2;
    const bool wide=layout==2||(layout==0&&w>h*2);
    if(n==2) {
        tiles[0]={0,0,wide?x:w,wide?h:y};
        tiles[1]=wide?Tile{x,0,w-x,h}:Tile{0,y,w,h-y};
    } else if(n==3&&wide) {
        for(int i=0;i<3;++i) tiles[i]={w*i/3,0,w*(i+1)/3-w*i/3,h};
    } else if(n==3) {
        tiles[0]={0,0,w,y}; tiles[1]={0,y,x,h-y}; tiles[2]={x,y,w-x,h-y};
    } else {
        tiles[0]={0,0,x,y}; tiles[1]={x,0,w-x,y};
        tiles[2]={0,y,x,h-y}; tiles[3]={x,y,w-x,h-y};
    }
    return tiles;
}
int Crew::choice(int slot) const {
    for(size_t i=0;i<roster.size();++i) if(roster[i].id==seats[slot].car) return static_cast<int>(i);
    return 0;
}
bool Crew::clashes(int slot,const Controls& proposed) const {
    for(int j=0;j<count;++j)
        if(j!=slot&&conflict(proposed,seats[j].input)) return true;
    return false;
}
std::string Crew::issue(const Buttons& b) const {
    for(int i=0;i<count;++i) {
        const auto& seat=seats[i];
        if(!connected(seat.input.device,b))
            return seat.name+" needs "+deviceName(seat.input.device)+". Reconnect or change input.";
        for(int j=0;j<i;++j) {
            if(seat.name==seats[j].name) return "Choose a different name for P"+std::to_string(i+1)+".";
            if(conflict(seat.input,seats[j].input))
                return "Input conflict between P"+std::to_string(j+1)+" and P"+std::to_string(i+1)+".";
        }
    }
    return {};
}
void Crew::load(const std::filesystem::path& file,int paint,int camera) {
    roster.clear();
    const bool extra=!content.garage.empty();
    roster.push_back({extra?content.garage[0].car:content.player,Body::Coupe,"-"});
    CarModel saloon;
    saloon.style=CarModel::Style::Sable;
    saloon.name="Sable GT"; saloon.halfWidth=.91f; saloon.halfLength=2.34f;
    saloon.beamHeight=.60f; saloon.front=1.32f;
    roster.push_back({saloon,Body::Sedan,"@gt"});
    CarModel hatch;
    hatch.style=CarModel::Style::Rally;
    hatch.name="Rally RS"; hatch.halfWidth=.88f; hatch.halfLength=1.98f;
    hatch.front=1.07f; hatch.rear=1.11f; hatch.tire=.322f;
    roster.push_back({hatch,Body::Hatch,"@rs"});
    for(size_t i=1;i<content.garage.size();++i)
        roster.push_back({content.garage[i].car,Body::Coupe,content.garage[i].id});
    // Append after managed entries to keep existing roster indices stable.
    CarModel sport;
    sport.name="Kestrel R";sport.style=CarModel::Style::Kestrel;
    sport.halfWidth=.957f;sport.halfLength=2.23f;sport.beamHeight=.478f;sport.tailHeight=.61f;
    sport.tire=.34f;sport.front=1.29f;sport.rear=1.29f;
    roster.push_back({sport,Body::Coupe,"@kestrel"});
    CarModel touring=saloon;
    touring.name="Arden Touring";touring.style=CarModel::Style::Arden;
    touring.halfWidth=.93f;touring.halfLength=2.39f;touring.front=touring.rear=1.405f;
    touring.beamHeight=.628f;touring.tailHeight=.69f;
    roster.push_back({touring,Body::Sedan,"@arden"});
    solo=defaults(0);
    for(int i=0;i<4;++i) seats[i]={"Player "+std::to_string(i+1),roster[i%3].id,
        i?(paint+std::array<int,4>{0,1,7,5}[i])%kPaintCount:paint,camera,defaults(i)};
    std::ifstream input(file);
    if(!input) return;
    auto read=[&](Controls& c){
        input>>c.device;
        for(auto& v:c.binds) input>>v;
        return input&&c.device>=0&&c.device<=9&&valid(c);
    };
    Crew fresh=*this;
    std::string magic;
    int type=0;
    if(!(input>>magic>>fresh.count>>fresh.layout>>type>>fresh.collisions)||magic!="REVLINE1"||
        fresh.count<2||fresh.count>4||type<0||type>2||fresh.layout<0||fresh.layout>2||!read(fresh.solo)) return;
    fresh.mode=static_cast<Mode>(type);
    for(auto& seat:fresh.seats) {
        if(!(input>>std::quoted(seat.name)>>seat.car>>seat.paint>>seat.camera)||
           seat.name.empty()||seat.name.size()>12||seat.car.size()>64||
           seat.name.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 _-.")!=std::string::npos||
           seat.paint<0||seat.paint>=kPaintCount||seat.camera<0||seat.camera>3||!read(seat.input)) return;
    }
    for(auto& group:fresh.best) for(auto& v:group) if(!(input>>v)||v<0) return;
    *this=std::move(fresh);
}
bool Crew::save(const std::filesystem::path& file) const {
    std::error_code ec;
    std::filesystem::create_directories(file.parent_path(),ec);
    auto temp=file; temp+=L".tmp";
    std::ofstream out(temp);
    const auto write=[&](const Controls& c){
        out<<c.device;
        for(auto v:c.binds) out<<' '<<v;
        out<<'\n';
    };
    out<<"REVLINE1 "<<count<<' '<<layout<<' '<<static_cast<int>(mode)<<' '<<collisions<<'\n';
    write(solo);
    for(auto& seat:seats) {
        out<<std::quoted(seat.name)<<' '<<seat.car<<' '<<seat.paint<<' '<<seat.camera<<' ';
        write(seat.input);
    }
    for(const auto& group:best) out<<group[0]<<' '<<group[1]<<'\n';
    out.close();
    return out&&replaceFile(temp,file);
}
} // namespace median
