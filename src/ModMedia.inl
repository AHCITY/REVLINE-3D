// Manifest helpers, inside Content.cpp's loader namespace.
void addElement(Content& next,const std::string& line){
    auto a=split(line,',');
    require((a.size()==10||a.size()==13)&&next.elements.size()<96,"element expects layer,type,field,x,y,width,height,RGB,alpha,maximum[,field,low,high] (96 total)");
    require(a[0]=="hud"||a[0]=="popup","expected hud or popup layer");
    auto& k=a[1]; auto& field=a[2];
    static const std::set<std::string> fields={"speed","mph","gear","rpm","score","distance","time","load","combo","integrity","district","best","chain","fps"};
    if(k=="label") label(field,64);
    else if(k=="action"){
        require(a[0]=="popup"&&(field=="weather"||field=="fps"||field=="camera_fx"||field=="layout"),"invalid popup action");
        for(auto& e:next.elements)require(e.kind!="action"||e.field!=field,"duplicate popup action "+field);
    }else if(k=="panel") require(field=="-","panel field must be -");
    else {
        require((k=="text"||k=="bar"||k=="dial"||k=="lights")&&fields.count(field),"unknown HUD field or element");
        require(field!="district"||k=="text","district needs text");
    }
    float x=value(a[3],0,1279),y=value(a[4],0,719);
    float w=value(a[5],1,1280-x),h=value(a[6],1,720-y);
    if(k=="dial")require(w==h&&w>=48,"dial must be square, at least 48 px");
    if(k=="text"||k=="label"||k=="action")require(h>=10&&h<=128,"text height must be 10 to 128");
    next.elements.push_back({a[0]=="popup",k,field,x,y,w,h,value(a[9],.01,1e9),
        (color(a[7])<<8)|unsigned(integer(a[8],1,255))});
    if(a.size()==13){
        require(k!="action"&&fields.count(a[10])&&a[10]!="district","conditions need a numeric field on a visual element");
        auto& item=next.elements.back();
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
