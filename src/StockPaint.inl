// Exterior paint triangles use the same shell cross-sections as Vehicles.cpp.
inline Mesh stockPaint(int style){
    using V=Vertex;
    using shells::shapes;

    using Ring = std::array<V,8>;
auto waist=[](float z,float w,float top,float bottom)->Ring {
    return {{{-w*.85f,top,z},{w*.85f,top,z},{w,top-.10f,z},{w,bottom+.09f,z},
             {w*.87f,bottom,z},{-w*.87f,bottom,z},{-w,bottom+.09f,z},{-w,top-.10f,z}}};
};
    const int index[]={0,1,2,6,7};
    const auto sh=shapes[index[style]];
    const bool rig=false;
    const float tail=2.18f;
    Ring rings[] {waist(-2.22f,.78f,sh.hood-.08f,.32f),
                  waist(-1.95f,.91f,sh.hood,.25f),
                  waist(-1.37f,.95f,sh.hood+.025f,.22f),
                  waist(-.80f,.89f,sh.hood+.06f,.23f),
                  waist(rig ? -.71f : .96f,.89f,sh.rear,.23f),
                  waist(rig ? -.65f : 1.50f,.95f,sh.rear+.015f,.23f),
                  waist(rig ? -.63f : 1.96f,.92f,sh.rear-.02f,.25f),
                  waist(tail,.82f,sh.rear-.08f,.31f)};

    auto mesh=std::make_shared<std::vector<Triangle>>();
    auto tri=[&](V a,V b,V c,unsigned rgb=0x1000000){mesh->push_back({{a,b,c},rgb,1});};
    auto quad=[&](V a,V b,V c,V d,unsigned rgb=0x1000000){tri(a,b,c,rgb);tri(a,c,d,rgb);};
    for(int i=0;i<7;i++)for(int j=0;j<8;j++){
        int n=(j+1)%8;
        quad(rings[i][j],rings[i][n],rings[i+1][n],rings[i+1][j]);
    }
    for(int i:{0,7})for(int j=1;j<7;j++)tri(rings[i][0],rings[i][j],rings[i][j+1]);
    const float w=sh.cabinWidth;
    const V fl{-w,sh.hood+.04f,sh.windshieldBase}, fr{w,sh.hood+.04f,sh.windshieldBase};
    const V tl{-w*.82f,sh.roof-.03f,sh.windshieldTop}, tr{w*.82f,sh.roof-.03f,sh.windshieldTop};
    const V rl{-w*.86f,sh.roof,sh.backTop}, rr{w*.86f,sh.roof,sh.backTop};
    const V bl{-w,sh.rear-.018f,sh.backBase}, br{w,sh.rear-.018f,sh.backBase};

    quad(tl,tr,rr,rl);
    quad(fl,fr,tr,tl,0x263444);quad(rl,rr,br,bl,0x263444);
    quad(fl,tl,rl,bl,0x263444);quad(fr,tr,rr,br,0x263444);
    return mesh;
}
