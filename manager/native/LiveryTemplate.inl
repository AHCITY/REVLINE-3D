// One square per orthographic projector. Keep both axes at the same scale.
namespace atlas {
constexpr int tile=768,W=3*tile,H=2*tile;
using Pixels=std::vector<unsigned char>;
struct Panel {
    int x,y;
    wrap::Layer layer;
    bool used=false;
    float u(float a)const{return x+tile*(.5f+(a-layer.x)/layer.width);}
    float v(float b)const{return y+tile*(.5f-(b-layer.y)/layer.width);}
};
Panel layout(const LiveryView& car,int i){
    Panel p{i%3*tile,i/3*tile,{}};
    float a=1e6f,b=a,c=-a,d=-a;
    for(auto& t:*car.mesh)if(t.rgb==0x1000000&&wrap::panel(t)==i)for(auto vertex:t.v){
        auto q=wrap::project(vertex,i);
        a=std::min(a,q.x);b=std::min(b,q.y);c=std::max(c,q.x);d=std::max(d,q.y);
    }
    if(c>a&&d>b){
        p.used=true;p.layer.side=i;p.layer.x=(a+c)/2;p.layer.y=(b+d)/2;
        p.layer.width=std::max(.05f,std::max(c-a,d-b)*tile/(tile-96));
        require(p.layer.width<=12&&std::abs(p.layer.x)<=6&&std::abs(p.layer.y)<=6,"Model exceeds the livery projection limits.");
    }
    return p;
}
std::string png(const unsigned char* data,int w=W,int h=H){
    std::string out;
    require(stbi_write_png_to_func([](void* ctx,void* bytes,int n){
        static_cast<std::string*>(ctx)->append(static_cast<char*>(bytes),n);
    },&out,w,h,4,data,W*4)!=0,"PNG encoding failed.");
    return out;
}
void caption(Pixels& image,int x,int y,const std::string& text){
    for(char ch:text){
        auto rows=median::glyph(ch);
        for(int j=0;j<21;++j)for(int k=0;k<15;++k)
            if(rows[j/3]&(16>>(k/3)))std::fill_n(&image[((y+j)*W+x+k)*4],4,255);
        x+=18;
    }
}
void guide(const LiveryView& car,const Panel& p,Pixels& image){
    // Only the nearest surface can take paint from this direction.
    std::vector<int> dist(tile*tile);
    std::vector<float> depth(tile*tile,-1e9f);
    for(auto& t:*car.mesh){
        bool paint=t.rgb==0x1000000&&wrap::panel(t)==p.layer.side;
        float u[3],v[3],z[3];
        for(int j=0;j<3;++j){
            auto q=wrap::project(t.v[j],p.layer.side);u[j]=p.u(q.x)-p.x;v[j]=p.v(q.y)-p.y;z[j]=q.z;
        }
        auto edge=[&](int j,float x,float y){
            int k=(j+1)%3;
            return (x-u[j])*(v[k]-v[j])-(y-v[j])*(u[k]-u[j]);
        };
        float sign=edge(0,u[2],v[2]);
        if(std::abs(sign)<1e-6f)continue;
        int bottom=std::min(tile-1,int(std::max({v[0],v[1],v[2]})));
        int right=std::min(tile-1,int(std::max({u[0],u[1],u[2]})));
        for(int y=std::max(0,int(std::min({v[0],v[1],v[2]})));y<=bottom;++y)
            for(int x=std::max(0,int(std::min({u[0],u[1],u[2]})));x<=right;++x){
                float a=edge(1,x+.5f,y+.5f)/sign,b=edge(2,x+.5f,y+.5f)/sign,c=edge(0,x+.5f,y+.5f)/sign;
                if(a<0||b<0||c<0)continue;
                int index=y*tile+x;
                float d=a*z[0]+b*z[1]+c*z[2];
                if(d>=depth[index]){
                    depth[index]=d;
                    dist[index]=paint?tile:0;
                }
            }
    }
    for(int k=tile;k<tile*tile;++k)dist[k]=std::min(dist[k],1+std::min(dist[k-1],dist[k-tile]));
    for(int k=tile*tile-tile-1;k>=0;--k)if(dist[k]){
        int d=dist[k]=std::min(dist[k],1+std::min(dist[k+1],dist[k+tile]));
        auto* rgb=&image[((p.y+k/tile)*W+p.x+k%tile)*4];
        rgb[0]=d<=8?247:39;rgb[1]=d<=2?110:178;rgb[2]=d<=8?94:165;
    }
}
void kit(const LiveryView& car,const fs::path& dir){
    Pixels image(W*H*4);
    write(dir/"Blank.png",png(image.data()));
    write(dir/"Template.rvlivery",wrap::pack(car.id,{}));
    for(int i=0;i<W*H;++i){
        image[4*i]=22;image[4*i+1]=25;image[4*i+2]=34;image[4*i+3]=255;
    }
    std::ostringstream map;map.imbue(std::locale::classic());map.precision(9);
    map<<"{\"model\":\""<<car.id<<"\",\"width\":"<<W<<",\"height\":"<<H
       <<",\"origin\":\"top-left\",\"safeInsetPx\":8,\"panels\":[";
    const char* names[]={"LEFT","RIGHT","TOP","FRONT","REAR"};
    const char* directions[]={"FRONT LEFT","FRONT RIGHT","FRONT UP","CAR LEFT ON RIGHT","CAR LEFT ON LEFT"};
    for(int i=0;i<5;++i){
        auto p=layout(car,i);
        if(p.used)guide(car,p,image);
        caption(image,p.x+18,p.y+14,std::to_string(i+1)+"  "+names[i]+"   "+(p.used?directions[i]:"NO PAINT"));
        write(dir/(std::string(names[i])+".png"),png(image.data()+4*(p.y*W+p.x),tile,tile));
        map<<(i?",":"")<<"{\"name\":\""<<names[i]<<"\",\"orientation\":\""<<directions[i]
           <<"\",\"paint\":"<<(p.used?"true":"false")<<",\"rectXYWH\":["<<p.x<<","<<p.y<<","<<tile<<","<<tile
           <<"],\"centerXY\":["<<p.layer.x<<","<<p.layer.y<<"],\"pixelsPerUnit\":"<<tile/p.layer.width<<"}";
    }
    caption(image,2*tile+40,tile+200,"REVLINE   TEMPLATE GUIDE");
    caption(image,2*tile+40,tile+280,"TEAL    SAFE PAINT");
    caption(image,2*tile+40,tile+330,"GOLD    EDGE BUFFER");
    caption(image,2*tile+40,tile+380,"CORAL   PROJECTION SEAM");
    caption(image,2*tile+40,tile+470,"PAINT ON BLANK PNG");
    caption(image,2*tile+40,tile+520,"HIDE GUIDE BEFORE EXPORT");
    write(dir/"Guide.png",png(image.data()));
    write(dir/"Panels.json",map.str()+"]}\n");
}
wrap::Layers decode(const LiveryView& car,const std::string& bytes){
    int w,h,n;
    auto data=reinterpret_cast<const unsigned char*>(bytes.data());
    require(bytes.size()>=33&&bytes.size()<=wrap::maxFile&&bytes.compare(0,8,"\x89PNG\r\n\x1a\n")==0
        &&stbi_info_from_memory(data,int(bytes.size()),&w,&h,&n)&&w==W&&h==H,
        "Choose a 2304 x 1536 painted template PNG. Keep the original canvas size.");
    std::unique_ptr<unsigned char,decltype(&stbi_image_free)> pixels(
        stbi_load_from_memory(data,int(bytes.size()),&w,&h,&n,4),stbi_image_free);
    require(pixels&&w==W&&h==H,"Cannot decode template PNG.");
    wrap::Layers result;
    for(int i=0;i<5;++i){
        auto p=layout(car,i);
        if(!p.used)continue;
        auto start=pixels.get()+4*(p.y*W+p.x);
        bool ink=false;
        for(int y=0;y<tile&&!ink;++y)for(int x=0;x<tile;++x)if(start[(y*W+x)*4+3]){ink=true;break;}
        if(ink)wrap::add(result,p.layer,png(start,tile,tile));
    }
    require(!result.empty(),"No paint found. Paint on Blank.png and hide the guide before importing.");
    return result;
}
void importSide(LiveryView& car,int side,const fs::path& path){
    require(side>=0&&side<5&&plain(path),"Choose a panel PNG.");
    auto p=layout(car,side);
    require(p.used,"This car has no painted faces on that side.");
    auto next=car.layers;
    require(next.size()<10,"Remove a layer before adding another panel.");
    auto bytes=read(path,wrap::maxFile);
    wrap::add(next,p.layer,std::move(bytes));
    auto& art=*next.back().art;
    require(art.w==tile&&art.h==tile,"Keep the panel at 768 x 768. Use Import full canvas for all five sides.");
    art.upload(true);
    require(std::any_of(art.coverage.begin(),art.coverage.end(),[](auto a){return a!=0;}),"The PNG is empty. Paint on a new layer above the guide.");
    require(std::any_of(art.coverage.begin(),art.coverage.end(),[](auto a){return a!=255;}),"Hide the reference layer and export a PNG with transparent margins.");
    car.remember();car.layers=std::move(next);car.active=int(car.layers.size())-1;car.selected=true;car.focus(side);
}
void exportKit(const LiveryView& car,const fs::path& path){
    Temporary temp(path.parent_path());
    kit(car,temp.dir);
    liveryZip::Writer zip;
    for(auto name:{"LEFT","RIGHT","TOP","FRONT","REAR"}){
        auto file=std::string(name)+".png";
        zip.add("Side guides/"+file,read(temp.dir/file,wrap::maxFile));
    }
    for(auto name:{"Blank.png","Guide.png","Panels.json"})zip.add(std::string("Full canvas/")+name,read(temp.dir/name,wrap::maxFile));
    zip.add("Template.rvlivery",read(temp.dir/"Template.rvlivery",wrap::maxFile));
    zip.add("Read me.txt","Open a side guide. Paint on a new transparent layer above it. Hide the guide and export a 768 x 768 transparent PNG. In Template choose Import side PNG and pick that side. Repeat for other sides. For one combined design, use Full canvas and Import full canvas instead.");
    zip.save(path);
}
void verifyLayout(const LiveryView& car){
    for(int i=0;i<5;++i){
        auto p=layout(car,i);
        if(!p.used)continue;
        for(auto& t:*car.mesh)if(t.rgb==0x1000000&&wrap::panel(t)==i)for(auto v:t.v){
            auto q=wrap::project(v,i);
            float right[]={v.z,-v.z,v.x,-v.x,v.x};
            require(q.x==right[i]&&q.y==(i==2?-v.z:v.y)&&std::abs(q.x-p.layer.x)<p.layer.width/2&&
                std::abs(q.y-p.layer.y)<p.layer.width/2,"Grid orientation or bounds failed");
        }
    }
}
void verify(LiveryView& car,const fs::path& dir){
    auto design=wrap::pack(car.id,car.layers);
    liveryZip::Writer archive;archive.add("Livery/Design.rvlivery",design);archive.save(dir/"Share.zip");
    require(liveryZip::design(read(dir/"Share.zip",liveryZip::limit))==design,"ZIP lost artwork");
    bool badZip=false;try{liveryZip::design("PKbad");}catch(...){badZip=true;}
    require(badZip,"Accepted broken ZIP");
    exportKit(car,dir/"Kit.zip");
    require(wrap::unpack(car.id,liveryZip::design(read(dir/"Kit.zip",liveryZip::limit))).empty(),"Invalid template ZIP");
    Pixels side(W*tile*4);
    caption(side,100,200,"LEFT 123");
    write(dir/"Panel.png",png(side.data(),tile,tile));
    importSide(car,1,dir/"Panel.png");
    require(car.layers.size()==2&&car.layers.back().side==1&&car.layers.back().width==layout(car,1).layer.width,"Wrong side or lost layer");
    car.history(false);require(wrap::pack(car.id,car.layers)==design,"Panel undo failed");
    kit(car,dir);
    require(wrap::unpack(car.id,read(dir/"Template.rvlivery",wrap::maxFile)).empty(),"Template contains decals");
    bool rejected=false;
    try{decode(car,read(dir/"Blank.png",wrap::maxFile));}catch(const std::runtime_error&){rejected=true;}
    require(rejected,"Empty import should not wipe existing layers");
    Pixels grid(W*H*4);
    for(int y=0;y<H;++y)for(int x=0;x<W;++x){
        int k=(y*W+x)*4;
        grid[k]=x/96;grid[k+1]=y/96;grid[k+2]=y/tile*3+x/tile;grid[k+3]=255;
    }
    for(int y=0;y<H;y+=96)for(int x=0;x<W;x+=96)
        caption(grid,x+20,y+30,std::to_string(y/96*(W/96)+x/96));
    auto layers=wrap::unpack(car.id,wrap::pack(car.id,decode(car,png(grid.data()))));
    require(layers.size()==5,"Grid missed a projection");
    for(int i=0;i<5;++i){
        auto& l=layers[i];int w,h,n;
        auto raw=stbi_load_from_memory((const unsigned char*)l.art->png.data(),int(l.art->png.size()),&w,&h,&n,4);
        std::unique_ptr<unsigned char,decltype(&stbi_image_free)> owner(raw,stbi_image_free);
        require(raw&&w==tile&&h==tile&&l.side==i&&!l.mirror&&!l.angle,"Invalid grid transform");
        for(int y=0;y<h;++y)require(std::equal(raw+y*w*4,raw+(y+1)*w*4,
            grid.data()+((i/3*tile+y)*W+i%3*tile)*4),"Grid flipped or resampled");
        auto p=layout(car,i);
        require(l.x==p.layer.x&&l.y==p.layer.y&&l.width==p.layer.width,"Template transform changed");
    }
}
void importPaint(LiveryView& car,const fs::path& file){
    require(file.filename()!="Guide.png","Import the painted PNG with the guide hidden.");
    auto next=decode(car,read(file,wrap::maxFile));
    for(auto& l:next)l.art->upload(true);
    car.remember();car.layers=std::move(next);car.active=0;car.selected=true;car.focus(-1);
}
}