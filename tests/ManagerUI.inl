// Exercise the actual SDL/ImGui window with isolated library and save files.
static void verifyUI(App& app,const fs::path& capture) {
    auto& io=ui::GetIO();
    io.ConfigInputTrickleEventQueue=false;
    auto draw=[&](const char* file=nullptr,ImGuiKey key=ImGuiKey_None,bool down=false,int mouse=-1,ImVec2 pos={}) {
        SDL_PumpEvents();
        ImGui_ImplOpenGL2_NewFrame();ImGui_ImplSDL3_NewFrame();
        if(key!=ImGuiKey_None)io.AddKeyEvent(key,down);
        if(mouse>=0){io.AddMousePosEvent(pos.x,pos.y);io.AddMouseButtonEvent(0,mouse==1);}
        ui::NewFrame();
        app.frame();ui::Render();
        int w,h;SDL_GetWindowSizeInPixels(app.window,&w,&h);
        glViewport(0,0,w,h);glClear(GL_COLOR_BUFFER_BIT);
        ImGui_ImplOpenGL2_RenderDrawData(ui::GetDrawData());
        if(file) {
            std::vector<unsigned char> pixels(w*h*4);
            glReadPixels(0,0,w,h,GL_RGBA,GL_UNSIGNED_BYTE,pixels.data());
            auto surface=SDL_CreateSurfaceFrom(w,h,SDL_PIXELFORMAT_RGBA32,pixels.data(),w*4);
            bool ok=surface&&SDL_FlipSurface(surface,SDL_FLIP_VERTICAL)&&
                SDL_SaveBMP(surface,(capture/file).u8string().c_str());
            SDL_DestroySurface(surface);
            require(ok,"UI capture failed");
        }
        SDL_GL_SwapWindow(app.window);
        require(glGetError()==GL_NO_ERROR,"UI graphics error");
    };
    auto click=[&](float x,float y){
        for(int event:{0,1,0})draw(nullptr,ImGuiKey_None,false,event,app.pt(x,y));
    };
    auto press=[&](ImGuiKey key){draw(nullptr,key,true);draw(nullptr,key,false);};
    auto wait=[&](auto ready){
        auto start=SDL_GetTicks();
        do{draw();SDL_Delay(10);require(SDL_GetTicks()-start<15000,"UI timed out");}while(!ready());
    };
    auto ready=[&]{return app.images.count(app.hero)&&app.images.at(app.hero).id;};
    auto& library=app.lib;
    std::ofstream log(capture/"manager.txt",std::ios::app);
    // External examples can be staged in the disposable test library only.
    std::string item="strata.rs";
    for(auto& [id,p]:library.items)if(p.gallery.size()>1)item=id;
    const auto pages=std::max(2,int(library.items.at(item).gallery.size()));
    app.setTheme(Theme{});app.go("Library");app.clearFilters();app.choose(item);app.sectionAt=0;
    app.browser.grid=false;app.reveal=true;
    wait(ready);
    auto width=io.DisplaySize.x/app.scale,height=io.DisplaySize.y/app.scale;
    auto pane=std::min(width-495.f,std::clamp((width-70)*.374f,366.f,610.f));
    auto ph=std::min({(pane-42)*9/16,height-386,315.f});
    auto& pic=app.images.at(app.hero);
    float center=width-pane/2,mid=178+ph/2;
    auto dx=std::min((pane-144)/2,(pane-42-std::min(pane-42,ph*pic.w/pic.h))/2+10);
    draw("Gallery-first.bmp");
    click(width-21-dx-18,mid);
    require(app.page==1&&!app.inspecting,"The next arrow did not advance the gallery");
    wait(ready);draw("Gallery-second.bmp");
    click(center,mid);
    require(app.inspecting,"Expanded gallery did not open");
    draw();draw();
    for(int i=2;i<=pages;++i){
        press(ImGuiKey_RightArrow);wait(ready);
        require(app.page==i%pages,"Wrong enlarged gallery page");
    }
    press(ImGuiKey_LeftArrow);wait(ready);
    require(app.page==pages-1,"Previous did not wrap");
    SDL_Delay(175);draw("Gallery-expanded.bmp");
    press(ImGuiKey_Escape);
    require(!app.inspecting||app.closeAt,"Escape did not initiate close");
    wait([&]{return !app.inspecting;});
    require(!app.closeAt,"Viewer close timer remained active");
    log<<"PASS gallery mouse, keyboard, enlargement and wrap, pages "<<pages<<std::endl;
    SDL_strlcpy(app.find,"rs fastback",sizeof app.find);app.commandList();
    require(!app.choices.empty()&&app.choices.front().id=="strata.rs","Command ranking");
    SDL_strlcpy(app.find,"enable strata",sizeof app.find);app.commandList();
    require(app.choices.size()==1&&app.choices.front().id=="strata.rs","Enable command");
    app.choices.clear();
    auto dir=createProject(library,"work.test","hud");
    app.setProject(dir);
    app.runJob("Validation",[&]{return validateProject(library,dir);});
    wait([&]{return !app.job.valid();});
    require(app.log.find("Validated work.test")!=std::string::npos,"Workshop validation");
    draw("Project.bmp");
    write(dir/"mod.ini","api=2\nid=work.test\nversion=1.0.0\nrequires=missing.content\n");
    app.runJob("Validation",[&]{return validateProject(library,dir);});
    wait([&]{return !app.job.valid();});
    require(!app.prompts.empty()&&app.prompts.front().heading=="Validation failed","Missing workshop error");
    SDL_Delay(180);draw("Error.bmp");press(ImGuiKey_Enter);
    require(app.prompts.empty()&&app.status!="Details copied","Error acknowledgement");
    bool accepted=false;
    app.confirm("Archive package?","This test must leave the library unchanged.","Archive",[&]{accepted=true;});
    draw();SDL_Delay(180);draw("Confirm.bmp");press(ImGuiKey_Escape);
    require(!accepted&&app.prompts.empty(),"Cancel triggered a destructive action");
    app.confirm("Archive package?","Test the accept callback.","Archive",[&]{accepted=true;});
    draw();SDL_Delay(180);draw();
    // With a single wrapped line the centered dialog is 183 logical pixels high.
    click(width/2+160,height/2+55);
    require(accepted&&app.prompts.empty(),"Confirm callback did not run");
    log<<"PASS ranked commands, validation, error acknowledgement, dialog cancel and accept"<<std::endl;
}
