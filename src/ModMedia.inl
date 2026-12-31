// Bind HUD-only variables after reading the package. Values cannot reach any
// other package, profile, input device, or remote peer.
bool localField(const std::string& f) {
    return f.size()>6&&f.size()<=26&&f.rfind("local.",0)==0&&
        f.find_first_not_of("abcdefghijklmnopqrstuvwxyz0123456789_",6)==std::string::npos;
}
void bindLocalFields(Content& next,size_t first){
    auto& v=next.elements;
    auto slot=[&](const std::string& f){
        if(!localField(f))return -1;
        for(size_t i=first;i<v.size();++i)
            if(v[i].interactive()&&v[i].field==f)return int(i);
        throw std::runtime_error("No popup control for "+f);
    };
    for(size_t i=first;i<v.size();++i){
        if(v[i].kind!="label")v[i].fieldSlot=slot(v[i].field);
        v[i].conditionSlot=slot(v[i].condition);
        v[i].secondSlot=slot(v[i].second);
    }
}
void addElement(Content& next,const std::string& line,size_t first,int api){
    auto a=split(line,',');
    require((a.size()==10||a.size()==13||(api>=3&&a.size()==16))&&next.elements.size()<HudElement::maxItems,"element expects layer,type,field,x,y,width,height,RGB,alpha,maximum[,field,low,high] (256 total, API 3 allows two conditions)");
    const auto& layer=a[0];
    bool popup=layer=="popup"||layer.rfind("popup@",0)==0;
    const bool anchoredHud=api>=3&&layer.rfind("hud@",0)==0;
    require(layer=="hud"||anchoredHud||popup,"expected hud or popup layer (hud@ requires API 3)");
    int ax=0,ay=0;
    if(anchoredHud||(popup&&layer!="popup")){
        const size_t start=popup?6:4;
        require(layer.size()==start+2&&std::string("tcb").find(layer[start])!=std::string::npos&&
            std::string("lcr").find(layer[start+1])!=std::string::npos,"anchor must use t/c/b and l/c/r");
        ay=layer[start]=='t'?-1:layer[start]=='b'?1:0;
        ax=layer[start+1]=='l'?-1:layer[start+1]=='r'?1:0;
    }
    bool centered=api>=3&&(a[1]=="text_center"||a[1]=="label_center");
    if(centered)a[1].resize(a[1].size()-7);
    const auto& k=a[1];const auto& field=a[2];
    static const std::set<std::string> fields={"speed","mph","gear","rpm","score","distance","time","load","combo","integrity","district","best","chain","fps"};
    const auto known=[&](const std::string& name){
        static const std::set<std::string> telemetry={"steer","slip","long_g","impact","offroad","lane_offset"};
        return fields.count(name)||(api>=3&&telemetry.count(name));
    };
    const bool toggle=field=="weather"||field=="fps"||field=="camera_fx"||field=="layout";
    const bool local=localField(field);
    if(k=="label")label(field,64);
    else if(k=="action"||k=="toggle"||k=="slider"||k=="button"){
        require(popup&&a.size()==10,"controls require an unconditional popup layer");
        if(k=="slider")require(local||field=="master"||field=="engine"||field=="cockpit_fov"||field=="chase_fov"||field=="music"||field=="traffic_volume"||field=="weather_volume"||field=="effects","invalid slider");
        else if(k=="button"){
            const bool panel=field=="practice.next"||field=="practice.previous"||field=="host.caution"||
                             field=="player.1"||field=="player.2"||field=="player.3"||field=="player.4";
            require(field=="close"||(api>=3&&panel),"invalid popup button");
        }
        else require(toggle||(k=="toggle"&&local),"invalid popup toggle");
        for(size_t i=local?first:0;i<next.elements.size();++i){
            const auto& e=next.elements[i];
            require(!e.interactive()||e.field!=field,"duplicate popup control "+field);
        }
    }else if(k=="panel"||k=="glass")require(field=="-","panel field must be -");
    else {
        require((k=="text"||k=="bar"||k=="dial"||k=="lights")&&(known(field)||local),"unknown HUD field or element");
        require(field!="district"||k=="text","district needs text");
    }
    float x=value(a[3],0,1279),y=value(a[4],0,719);
    float w=value(a[5],1,1280-x),h=value(a[6],1,720-y);
    if(k=="dial")require(w==h&&w>=48,"dial must be square, at least 48 px");
    if(k=="text"||k=="label"||k=="action")require(h>=10&&h<=128,"text height must be 10 to 128");
    if(k=="toggle"||k=="slider"||k=="button")require(w>=104&&h>=(k=="slider"?32:22),"popup control too small");
    next.elements.push_back({popup,k,field,x,y,w,h,value(a[9],.01,1e9),
        (color(a[7])<<8)|unsigned(integer(a[8],1,255))});
    auto& item=next.elements.back();
    item.anchorX=ax;item.anchorY=ay;
    item.centered=centered;
    if(a.size()==16){
        require((known(a[13])||localField(a[13]))&&a[13]!="district","Second condition needs a numeric field");
        item.second=a[13];item.secondLow=value(a[14],-1e9,1e9);item.secondHigh=value(a[15],item.secondLow,1e9);
    }
    if(a.size()>=13){
        require((known(a[10])||localField(a[10]))&&a[10]!="district","conditions need a numeric field on a visual element");
        item.condition=a[10];item.low=value(a[11],-1e9,1e9);item.high=value(a[12],item.low,1e9);
    }
}

std::vector<float> pcm(const std::string& raw,const std::string& file){
    const std::string error=file+" needs 48 kHz mono 16-bit PCM WAV (0.05 to 20 seconds)";
    auto u16=[&](size_t i){return unsigned((unsigned char)raw[i])|(unsigned((unsigned char)raw[i+1])<<8);};
    auto u32=[&](size_t i){return u16(i)|(u16(i+2)<<16);};
    require(raw.size()>=44&&raw.compare(0,4,"RIFF")==0&&raw.compare(8,4,"WAVE")==0&&u32(4)==raw.size()-8,error);
    size_t start=0,n=0;
    bool format=false;
    for(size_t i=12;i<raw.size();){
        require(raw.size()-i>=8,error);
        size_t size=u32(i+4),p=i+8;
        require(size+(size&1)<=raw.size()-p,error);
        if(raw.compare(i,4,"fmt ")==0){
            require(!format&&size>=16&&u16(p)==1&&u16(p+2)==1&&u32(p+4)==48000&&u32(p+8)==96000&&u16(p+12)==2&&u16(p+14)==16,error);
            format=true;
        }else if(raw.compare(i,4,"data")==0){
            require(!start&&size%2==0,error);
            start=p;n=size/2;
        }
        i=p+size+(size&1);
    }
    require(format&&n>=2400&&n<=960000,error);
    std::vector<float> out(n);
    for(size_t i=0;i<n;++i){
        int s=int(u16(start+2*i));
        float fade=float(std::min<size_t>({i,n-1-i,160}))/160;
        out[i]=float(s>=32768?s-65536:s)*fade/32768.f;
    }
    return out;
}
