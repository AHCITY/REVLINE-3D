// Bake fixed parts once so the regular, PBR and split-view paths share exactly
// the same geometry. A wheel stays separate in the rotating axle frame.
void mountBody(CarModel& car,const Manifest& m){
    struct Socket {float x,y,z,c,s;};
    std::map<std::string,Socket> sockets;
    for(auto& [key,v]:m.entries){
        if(key=="finish.tandem"){
            car.tandem=value(v,2*car.tire+.04f,car.halfLength-car.tire-car.rear);
        }else if(key=="finish.wheel_mesh"){
            auto wheel=mesh(v);
            require(wheel->size()<=4096,"Wheel mesh exceeds 4096 triangles");
            float left=0,right=0;
            unsigned sectors=0;
            for(const auto& t:*wheel)for(auto p:t.v){
                const float r=std::hypot(p.y,p.z);
                require(r<=1.015f&&std::abs(p.x)<=.155f,"Wheel outside axle envelope");
                left=std::min(left,p.x);right=std::max(right,p.x);
                if(r>=.925f){
                    int sector=int((std::atan2(p.z,p.y)+3.141593f)*12.f/6.283186f);
                    sectors|=1u<<(sector%12);
                }
            }
            require(sectors==4095&&left<=-.035f&&right>=.035f&&std::abs(right+left)<.025f,
                    "Wheel needs a centered tread covering the full circumference");
            car.wheelMesh=wheel;
        }else if(key.rfind("finish.socket.",0)==0){
            auto a=split(v,',');
            require(a.size()==4,"Socket requires x,y,z,yaw");
            const float yaw=value(a[3],-180,180)*.01745329252f;
            sockets.emplace(key.substr(14),Socket{value(a[0],-car.halfWidth,car.halfWidth),value(a[1],.05,3.9),
                value(a[2],-car.halfLength,car.halfLength),std::cos(yaw),std::sin(yaw)});
        }
    }
    for(const auto& [key,v]:m.entries)if(key.rfind("finish.",0)==0&&key.find("_camera")!=key.npos){
        const int index=key=="finish.chase_camera"?0:key=="finish.cabin_camera"?1:key=="finish.hood_camera"?2:3;
        if(v=="auto")continue;
        auto a=split(v,',');
        require(a.size()==4,"Camera expects auto or right,height,forward,pitch_degrees");
        const float width=index==0?1.5f:car.halfWidth-.06f;
        const float lo=index==0?-18.f:index==3?car.halfLength+.10f:index==2?0.f:-car.halfLength+.12f;
        const float hi=index==0?-car.halfLength-2.5f:index==3?car.halfLength+1.f:car.halfLength-.08f;
        car.cameras[index]={value(a[0],-width,width),value(a[1],index==0?1.3:.28,index==0?5.1:4.5),
                            value(a[2],lo,hi),value(a[3],-30,12)*.01745329252f};
    }
    if(sockets.empty())return;
    require(bool(car.body),"No body for attachment");
    auto body=std::make_shared<std::vector<Triangle>>(*car.body);
    size_t mounted=0;
    for(const auto& [key,v]:m.entries)if(key.rfind("finish.part.",0)==0){
        const auto& socket=sockets.at(key.substr(12));
        const auto a=split(v,',');
        const float scale=value(a[1],.05,5);
        const auto source=mesh(a[0]);
        mounted+=source->size();
        require(mounted<=16000&&mounted+car.body->size()<=faceLimit,"Body attachment budget exceeded");
        float nearest=100;
        for(auto triangle:*source){
            for(auto& p:triangle.v){
                const float x=p.x*scale,y=p.y*scale,z=p.z*scale;
                nearest=std::min(nearest,x*x+y*y+z*z);
                p={socket.x+x*socket.c+z*socket.s,socket.y+y,socket.z+z*socket.c-x*socket.s};
                require(std::abs(p.x)<=car.halfWidth+.10f&&std::abs(p.z)<=car.halfLength+.12f&&
                        p.y>=.04f&&p.y<=3.9f,"Body attachment outside vehicle envelope: "+key);
                car.bodyHeight=std::max(car.bodyHeight,p.y);
                if(p.z<=-car.hoodMount())car.hoodTop=std::max(car.hoodTop,p.y);
            }
            const auto& a=triangle.v[0];const auto& b=triangle.v[1];const auto& c=triangle.v[2];
            const float nx=(b.y-a.y)*(c.z-a.z)-(b.z-a.z)*(c.y-a.y);
            const float ny=(b.z-a.z)*(c.x-a.x)-(b.x-a.x)*(c.z-a.z);
            const float nz=(b.x-a.x)*(c.y-a.y)-(b.y-a.y)*(c.x-a.x);
            const float len=std::sqrt(nx*nx+ny*ny+nz*nz);
            if(len<1e-7f)continue;
            triangle.shade=.71f+(.19f*nx+.40f*ny+.1f*nz)/len;
            body->push_back(triangle);
        }
        require(nearest<=.36f,"Attachment needs geometry within 60 cm of its socket: "+key);
    }
    car.body=std::move(body);
}
