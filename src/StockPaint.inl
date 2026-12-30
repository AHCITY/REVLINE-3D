// Exterior paint triangles use the same shell cross-sections as Vehicles.cpp.
inline Mesh stockPaint(int style){
    using V=Vertex;
    struct Shape {
    float hood, rear, roof, windshieldBase, windshieldTop, backTop, backBase;
    float cabinWidth, tire, axle;
};

    constexpr Shape shapes[] {
    {.72f,.80f,1.32f,-.92f,-.41f,.40f,1.20f,.71f,.335f,1.31f},
    {.79f,.83f,1.43f,-.93f,-.56f,.55f,1.26f,.73f,.335f,1.26f},
    {.74f,.93f,1.43f,-.92f,-.54f,.98f,1.87f,.76f,.322f,1.22f},
    {.99f,1.00f,1.72f,-.95f,-.60f,1.31f,1.92f,.80f,.383f,1.30f},
    {1.06f,1.13f,1.99f,-1.46f,-1.11f,1.74f,2.03f,.84f,.365f,1.26f},
    {1.05f,1.06f,1.89f,-1.69f,-1.46f,-.86f,-.71f,.85f,.39f,1.30f},
    {.67f,.85f,1.21f,-1.14f,-.39f,.30f,1.16f,.735f,.34f,1.29f},
    {.82f,.93f,1.49f,-1.06f,-.53f,1.43f,1.98f,.779f,.335f,1.305f},
    {.80f,.885f,1.52f,-1.08f,-.62f,.69f,1.42f,.75f,.338f,1.31f},  // cab
    {.735f,.915f,1.49f,-1.24f,-.50f,1.34f,1.98f,.776f,.316f,1.33f},
    {1.04f,1.01f,1.744f,-1.22f,-.68f,.41f,.53f,.827f,.388f,1.35f},
    {1.06f,1.07f,2.21f,-1.53f,-1.17f,1.97f,2.063f,.875f,.366f,1.31f},
    {1.086f,1.056f,1.795f,-1.05f,-.72f,1.66f,2.035f,.815f,.389f,1.355f},
    {.821f,.863f,1.375f,-1.145f,-.523f,.612f,1.638f,.775f,.34f,1.37f},
    {1.05f,1.06f,1.955f,-1.69f,-1.46f,-.86f,-.71f,.85f,.39f,1.30f}
};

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
